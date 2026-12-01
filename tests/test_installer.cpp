#include "check.h"
#include "helpers.h"
#include "synthetic.h"

#include <string>
#include <vector>

#include "core/backup.h"
#include "core/fileio.h"
#include "core/installer.h"
#include "core/json.h"
#include "core/messages.h"
#include "core/text.h"

namespace {

blueward::InstallOptions Options(bool running = false) {
    blueward::InstallOptions options;
    options.gameRunning = [running] { return running; };
    return options;
}

struct Fixture {
    testgame::Synthetic patch;
    blueward::InstallPlan plan;
    std::wstring root, state, backups, staging;
    std::string error;

    bool Build(const std::wstring& name, const std::wstring& revision = L"3219598", std::size_t payloadCount = 5) {
        root = testutil::Path(name);
        if (!testgame::Build(root, revision, patch, error, payloadCount)) return false;
        state = root + L"\\state";
        backups = root + L"\\backups";
        staging = root + L"\\staging";
        blueward::MakeDirs(state);
        blueward::MakeDirs(backups);
        return blueward::BuildPlan(patch.manifest, patch.gameDir, plan, error);
    }

    // A schema-2 delta release over the same synthetic tree; the full archive stays as fallback.
    bool BuildDelta(const std::wstring& name, const std::wstring& revision = L"3273853", std::size_t payloadCount = 5) {
        root = testutil::Path(name);
        if (!testgame::BuildDelta(root, revision, patch, error, payloadCount)) return false;
        state = root + L"\\state";
        backups = root + L"\\backups";
        staging = root + L"\\staging";
        blueward::MakeDirs(state);
        blueward::MakeDirs(backups);
        return blueward::BuildPlan(patch.manifest, patch.gameDir, plan, error);
    }

    const std::string& Target(std::size_t index) const { return patch.manifest.patch.files[index].target; }
    std::wstring Sibling(std::size_t index) const { return patch.TargetPath(index) + L".apbak"; }

    // The state-folder slot for one payload, derived exactly as the installer derives it.
    std::wstring Slot(std::size_t index) const {
        std::wstring slot;
        std::string slotError;
        blueward::OriginalsPath(state, patch.manifest.patch.resourceRevision, Target(index), slot, slotError);
        return slot;
    }

    bool Install() {
        blueward::InstallReport report;
        std::wstring message;
        return blueward::ApplyInstall(plan, patch.zipPath, staging, state, backups, Options(), report, message);
    }
};

std::wstring RevisionMessage(const std::wstring& revision) { return blueward::msg::RevisionUpdate(revision); }

std::size_t IndexEntries(const std::wstring& state) {
    std::vector<blueward::OriginalEntry> entries;
    blueward::ReadOriginalsIndex(state, entries);
    return entries.size();
}

std::string IndexOrigin(const std::wstring& state, const std::string& target) {
    std::vector<blueward::OriginalEntry> entries;
    blueward::ReadOriginalsIndex(state, entries);
    for (const blueward::OriginalEntry& entry : entries)
        if (entry.target == target) return entry.origin;
    return {};
}

// Rewrites install.json the way 0.1.7 wrote it: schema 1, no originals_root, no backup_rel.
bool DowngradeState(const std::wstring& path) {
    std::string bytes;
    if (!blueward::ReadFileBytes(path, bytes)) return false;
    blueward::Json document;
    std::string error;
    if (!blueward::ParseJson(bytes, document, error) || !document.isObject()) return false;
    document.Set("schema", blueward::Json::Int(1));
    document.Erase("originals_root");
    const blueward::Json* files = document.Find("files");
    if (!files || !files->isArray()) return false;
    blueward::Json rewritten = blueward::Json::Array();
    for (const blueward::Json& entry : files->items()) {
        blueward::Json copy = entry;
        copy.Erase("backup_rel");
        rewritten.Push(std::move(copy));
    }
    document.Set("files", std::move(rewritten));
    return blueward::WriteFileAtomic(path, blueward::DumpJson(document), error);
}

bool ReplaceBackupRel(const std::wstring& path, std::size_t index, const std::string& value) {
    std::string bytes;
    if (!blueward::ReadFileBytes(path, bytes)) return false;
    blueward::Json document;
    std::string error;
    if (!blueward::ParseJson(bytes, document, error) || !document.isObject()) return false;
    const blueward::Json* files = document.Find("files");
    if (!files || !files->isArray() || index >= files->items().size()) return false;
    blueward::Json rewritten = blueward::Json::Array();
    for (std::size_t i = 0; i < files->items().size(); ++i) {
        blueward::Json copy = files->items()[i];
        if (i == index) copy.Set("backup_rel", blueward::Json::String(value));
        rewritten.Push(std::move(copy));
    }
    document.Set("files", std::move(rewritten));
    return blueward::WriteFileAtomic(path, blueward::DumpJson(document), error);
}

}  // namespace

void RunInstallerTests() {
    {
        // T-065, T-094, T-096, T-102: clean install, then the same install is a no-op.
        Fixture fixture;
        CHECK_MSG(fixture.Build(L"install-ok"), fixture.error);
        CHECK(fixture.plan.files.size() == 5);
        CHECK(fixture.plan.resRoot == testgame::ResRootOf(fixture.patch.gameDir));
        std::wstring message;
        CHECK(blueward::CheckGameRevision(fixture.plan, message));
        std::string code;
        bool managed = false;
        CHECK(blueward::CheckBefore(fixture.plan, fixture.state, message, &code, &managed) == blueward::GateResult::Ok);
        CHECK(!managed);
        CHECK(!blueward::CheckAfter(fixture.plan));

        blueward::InstallReport report;
        CHECK_MSG(blueward::ApplyInstall(fixture.plan, fixture.patch.zipPath, fixture.staging, fixture.state, fixture.backups,
                                         Options(), report, message),
                  blueward::Narrow(message));
        CHECK(report.installed == 5);
        CHECK(report.code.empty());
        CHECK(blueward::HasInstallState(fixture.state));
        {
            std::wstring journal;
            CHECK(!blueward::FindUnfinishedJournal(fixture.patch.gameDir, fixture.state, fixture.backups, journal));
        }
        for (std::size_t i = 0; i < 5; ++i) {
            const std::wstring target = fixture.patch.TargetPath(i);
            CHECK(testutil::Read(target) == fixture.patch.after[i]);
            CHECK(testutil::Read(fixture.Slot(i)) == fixture.patch.before[i]);
            CHECK(!testutil::Exists(fixture.Sibling(i)));
            CHECK(testutil::HashFile(target) == fixture.patch.manifest.patch.files[i].sha256);
        }
        CHECK(IndexEntries(fixture.state) == 5);
        CHECK(IndexOrigin(fixture.state, fixture.Target(0)) == "install");
        // Schema-2 round trip: originals_root and one backup_rel per entry.
        {
            std::string stateBytes;
            blueward::Json document;
            std::string jsonError;
            CHECK(blueward::ReadFileBytes(blueward::InstallStatePath(fixture.state), stateBytes));
            CHECK(blueward::ParseJson(stateBytes, document, jsonError));
            const blueward::Json* schema = document.Find("schema");
            CHECK(schema && schema->asInt() == 2);
            const blueward::Json* root = document.Find("originals_root");
            CHECK(root && root->isString() && root->asString() == "originals");
            const blueward::Json* files = document.Find("files");
            CHECK(files && files->isArray() && files->items().size() == 5);
            if (files && files->isArray()) {
                for (const blueward::Json& entry : files->items()) {
                    const blueward::Json* rel = entry.Find("backup_rel");
                    CHECK(rel && rel->isString() && rel->asString().size() > 6);
                    if (rel && rel->isString()) {
                        CHECK(rel->asString().rfind("3219598\\", 0) == 0);
                        CHECK(rel->asString().size() >= 6 &&
                              rel->asString().compare(rel->asString().size() - 6, 6, ".apbak") == 0);
                        CHECK(testutil::Exists(fixture.state + L"\\originals\\" + blueward::Widen(rel->asString())));
                    }
                }
            }
        }
        CHECK(blueward::CheckAfter(fixture.plan));
        // The managed rule allows a follow-up check against the installed tree.
        message.clear();
        managed = false;
        CHECK(blueward::CheckBefore(fixture.plan, fixture.state, message, &code, &managed) == blueward::GateResult::Ok);
        CHECK(managed);

        blueward::InstallReport again;
        message.clear();
        CHECK(blueward::ApplyInstall(fixture.plan, fixture.patch.zipPath, fixture.staging, fixture.state, fixture.backups, Options(),
                                     again, message));
        CHECK(again.alreadyCurrent);
        CHECK(message == blueward::msg::FromUtf8(blueward::msg::kAlreadyInstalled));

        // T-108, T-115: restore keeps every original in the state folder (FR-58) and no sibling.
        message.clear();
        CHECK_MSG(blueward::RestoreInstall(fixture.patch.gameDir, fixture.state, fixture.backups, [] { return false; }, message, &code),
                  blueward::Narrow(message));
        CHECK(code.empty());
        for (std::size_t i = 0; i < 5; ++i) {
            const std::wstring target = fixture.patch.TargetPath(i);
            CHECK(testutil::Read(target) == fixture.patch.before[i]);
            CHECK(testutil::Exists(fixture.Slot(i)));
            CHECK(!testutil::Exists(fixture.Sibling(i)));
        }
        CHECK(!blueward::HasInstallState(fixture.state));
        CHECK(IndexEntries(fixture.state) == 5);
        // T-109: a second restore is an informational no-op.
        message.clear();
        code.clear();
        CHECK(blueward::RestoreInstall(fixture.patch.gameDir, fixture.state, fixture.backups, [] { return false; }, message, &code));
        CHECK(code == "E_RESTORE_NONE");
        CHECK(message == blueward::msg::FromUtf8(blueward::msg::kRestoreNone));
    }
    {
        // T-066: a missing target produces the exact primary message and detail.
        Fixture fixture;
        CHECK(fixture.Build(L"install-gate-missing"));
        CHECK(blueward::RemoveFile(fixture.patch.TargetPath(2)));
        std::wstring message;
        std::string code;
        CHECK(blueward::CheckBefore(fixture.plan, fixture.state, message, &code) == blueward::GateResult::Missing);
        const std::wstring basename = blueward::BaseName(fixture.patch.TargetPath(2));
        CHECK_MSG(message == blueward::msg::GateDetailMissing(basename), blueward::Narrow(message));
        blueward::InstallReport report;
        CHECK(!blueward::ApplyInstall(fixture.plan, fixture.patch.zipPath, fixture.staging, fixture.state, fixture.backups, Options(), report,
                                      message));
        CHECK(report.code == "E_VERSION_BEFORE");
        CHECK_MSG(message == RevisionMessage(L"3219598") + L" " + blueward::msg::GateDetailMissing(basename), blueward::Narrow(message));
        CHECK(!blueward::HasInstallState(fixture.state));
        CHECK(IndexEntries(fixture.state) == 0);
    }
    {
        // T-067, T-068: hash and size mismatches, size checked before hashing.
        Fixture fixture;
        CHECK(fixture.Build(L"install-gate-mismatch"));
        CHECK(testgame::Damage(fixture.patch.gameDir, 1, std::string(testgame::BeforeBody(1).size(), 'z')));
        std::wstring message;
        std::string code;
        CHECK(blueward::CheckBefore(fixture.plan, fixture.state, message, &code) == blueward::GateResult::Mismatch);
        const std::wstring basename = blueward::BaseName(fixture.patch.TargetPath(1));
        CHECK_MSG(message == blueward::msg::GateDetailHash(basename), blueward::Narrow(message));

        Fixture sizeFixture;
        CHECK(sizeFixture.Build(L"install-gate-size"));
        const std::string original = testgame::BeforeBody(2);
        CHECK(testgame::Damage(sizeFixture.patch.gameDir, 2, original.substr(0, original.size() - 1)));
        message.clear();
        CHECK(blueward::CheckBefore(sizeFixture.plan, sizeFixture.state, message, &code) == blueward::GateResult::Mismatch);
        const std::wstring sizeBasename = blueward::BaseName(sizeFixture.patch.TargetPath(2));
        CHECK_MSG(message == blueward::msg::GateDetailSize(sizeBasename, sizeFixture.plan.files[2].beforeSize, original.size() - 1),
                  blueward::Narrow(message));
    }
    {
        // T-064, T-069: Gate A at 3075915 uses M_VERSION with no detail.
        Fixture fixture;
        CHECK(fixture.Build(L"install-version-mismatch", L"3075915"));
        fixture.patch.manifest.patch.resourceRevision = "3219598";
        CHECK(blueward::BuildPlan(fixture.patch.manifest, fixture.patch.gameDir, fixture.plan, fixture.error));
        std::wstring message;
        std::string code;
        CHECK(!blueward::CheckGameRevision(fixture.plan, message, &code));
        CHECK(code == "E_VERSION_REVISION");
        CHECK(message == RevisionMessage(L"3219598"));
        blueward::InstallReport report;
        CHECK(!blueward::ApplyInstall(fixture.plan, fixture.patch.zipPath, fixture.staging, fixture.state, fixture.backups, Options(),
                                      report, message));
        CHECK(report.code == "E_VERSION_REVISION");
        CHECK(report.installed == 0);
        CHECK(!blueward::HasInstallState(fixture.state));
        CHECK(IndexEntries(fixture.state) == 0);
    }
    {
        // T-090, T-091: a running game refuses before any write.
        Fixture fixture;
        CHECK(fixture.Build(L"install-running"));
        blueward::InstallReport report;
        std::wstring message;
        CHECK(!blueward::ApplyInstall(fixture.plan, fixture.patch.zipPath, fixture.staging, fixture.state, fixture.backups, Options(true),
                                      report, message));
        CHECK_MSG(report.code == "E_GAME_RUNNING", report.code);
        CHECK_MSG(message == blueward::msg::FromUtf8(blueward::msg::kGameRunning), blueward::Narrow(message));
        for (std::size_t i = 0; i < 5; ++i) CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.before[i]);
        CHECK(!blueward::HasInstallState(fixture.state));
    }
    {
        // T-099: a mid-install failure rolls every committed target back and drops its original.
        Fixture fixture;
        CHECK(fixture.Build(L"install-rollback"));
        blueward::InstallOptions options = Options();
        options.failCommit = [](int index) { return index == 2; };
        blueward::InstallReport report;
        std::wstring message;
        CHECK(!blueward::ApplyInstall(fixture.plan, fixture.patch.zipPath, fixture.staging, fixture.state, fixture.backups, options, report,
                                      message));
        CHECK(!message.empty());
        for (std::size_t i = 0; i < 5; ++i) {
            CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.before[i]);
            CHECK(!testutil::Exists(fixture.Sibling(i)));
            CHECK(!testutil::Exists(fixture.Slot(i)));
        }
        CHECK(!blueward::HasInstallState(fixture.state));
        CHECK(IndexEntries(fixture.state) == 0);
    }
    {
        // T-086: a payload that does not match the manifest fails before any game write.
        Fixture fixture;
        CHECK(fixture.Build(L"install-unpack"));
        std::string error;
        std::string code;
        CHECK(blueward::UnpackAndVerify(fixture.plan, fixture.patch.zipPath, fixture.staging, error, &code));
        fixture.plan.files[0].sha256 = std::string(64, '0');
        error.clear();
        CHECK(!blueward::UnpackAndVerify(fixture.plan, fixture.patch.zipPath, fixture.staging, error, &code));
        CHECK(code == "E_PAYLOAD_HASH");
        CHECK(!error.empty());
    }
    {
        // T-111, T-112: a corrupt original fails only that entry and the state keeps it for retry.
        Fixture fixture;
        CHECK(fixture.Build(L"install-restore-hash"));
        CHECK(fixture.Install());
        CHECK(testutil::Write(fixture.Slot(0), "corrupted backup"));
        std::string code;
        std::wstring message;
        CHECK(!blueward::RestoreInstall(fixture.patch.gameDir, fixture.state, fixture.backups, [] { return false; }, message, &code));
        CHECK(code == "E_RESTORE_PARTIAL");
        CHECK(message.find(L"резервная копия") != std::wstring::npos);
        CHECK(blueward::HasInstallState(fixture.state));
        // Fix the original and retry: only the failed entry remains in the state.
        CHECK(testutil::Write(fixture.Slot(0), fixture.patch.before[0]));
        message.clear();
        code.clear();
        CHECK(blueward::RestoreInstall(fixture.patch.gameDir, fixture.state, fixture.backups, [] { return false; }, message, &code));
        CHECK(!blueward::HasInstallState(fixture.state));
        for (std::size_t i = 0; i < 5; ++i) CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.before[i]);
    }
    {
        // T-113: restore refuses while the game runs.
        Fixture fixture;
        CHECK(fixture.Build(L"install-restore-running"));
        CHECK(fixture.Install());
        std::string code;
        std::wstring message;
        CHECK(!blueward::RestoreInstall(fixture.patch.gameDir, fixture.state, fixture.backups, [] { return true; }, message, &code));
        CHECK(code == "E_GAME_RUNNING");
        CHECK(message == blueward::msg::FromUtf8(blueward::msg::kGameRunning));
        CHECK(blueward::HasInstallState(fixture.state));
    }
    {
        // T-019/T-031: the offline idle gate is revision-driven, with no compiled target baseline.
        Fixture old;
        CHECK(old.Build(L"local-gate-old", L"3075915"));
        blueward::LocalGate gate = blueward::EvaluateLocalState(old.patch.gameDir, old.state);
        CHECK(gate.state == blueward::LocalState::Ready);
        CHECK(gate.canInstall);
        CHECK(gate.detail.empty());

        Fixture unknown;
        CHECK(unknown.Build(L"local-gate-unknown", L"3075915"));
        for (const wchar_t* package : {L"default_package", L"raw_base_package", L"raw_streaming_package", L"static_package"})
            CHECK(blueward::RemoveFile(testgame::BuiltinVersionPath(unknown.patch.gameDir, package, L"3075915")));
        gate = blueward::EvaluateLocalState(unknown.patch.gameDir, unknown.state);
        CHECK(gate.state == blueward::LocalState::NeedsGameUpdate);
        CHECK(!gate.canInstall);
        CHECK(gate.detail.find(L"ревизи") != std::wstring::npos);

        Fixture fixture;
        CHECK(fixture.Build(L"local-gate-ready"));
        gate = blueward::EvaluateLocalState(fixture.patch.gameDir, fixture.state);
        CHECK(gate.state == blueward::LocalState::Ready);
        CHECK(gate.canInstall);
        CHECK(gate.detail.empty());

        CHECK(fixture.Install());
        gate = blueward::EvaluateLocalState(fixture.patch.gameDir, fixture.state);
        CHECK(gate.state == blueward::LocalState::Installed);
        CHECK(gate.canInstall);
    }
    {
        // The gate is driven by the synthetic 3273853 manifest, not by a compiled revision.
        Fixture fixture;
        CHECK(fixture.Build(L"install-3273853", L"3273853"));
        CHECK(fixture.plan.resourceRevision == "3273853");
        std::wstring message;
        std::string code;
        CHECK(blueward::CheckGameRevision(fixture.plan, message, &code));
        CHECK(blueward::CheckBefore(fixture.plan, fixture.state, message, &code) == blueward::GateResult::Ok);
        const blueward::LocalGate local = blueward::EvaluateLocalState(fixture.patch.gameDir, fixture.state);
        CHECK(local.state == blueward::LocalState::Ready);
        CHECK(local.canInstall);

        const std::wstring missing = fixture.patch.TargetPath(2);
        CHECK(blueward::RemoveFile(missing));
        blueward::InstallReport report;
        CHECK(!blueward::ApplyInstall(fixture.plan, fixture.patch.zipPath, fixture.staging, fixture.state, fixture.backups, Options(),
                                      report, message));
        CHECK(report.code == "E_VERSION_BEFORE");
        CHECK_MSG(message == RevisionMessage(L"3273853") + L" " + blueward::msg::GateDetailMissing(blueward::BaseName(missing)),
                  blueward::Narrow(message));
        for (std::size_t i = 0; i < fixture.patch.before.size(); ++i) {
            if (i == 2) continue;
            CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.before[i]);
            CHECK(!testutil::Exists(fixture.Sibling(i)));
            CHECK(!testutil::Exists(fixture.Slot(i)));
        }
        CHECK(!blueward::HasInstallState(fixture.state));

        CHECK(testgame::RestoreOriginal(fixture.patch.gameDir, 2));
        CHECK(testgame::Damage(fixture.patch.gameDir, 1, std::string(testgame::BeforeBody(1).size(), 'z')));
        message.clear();
        CHECK(!blueward::ApplyInstall(fixture.plan, fixture.patch.zipPath, fixture.staging, fixture.state, fixture.backups, Options(),
                                      report, message));
        CHECK(report.code == "E_VERSION_BEFORE");
        CHECK_MSG(message == RevisionMessage(L"3273853") + L" " + blueward::msg::GateDetailHash(blueward::BaseName(fixture.patch.TargetPath(1))),
                  blueward::Narrow(message));
        CHECK(!blueward::HasInstallState(fixture.state));
        for (std::size_t i = 0; i < fixture.patch.before.size(); ++i) {
            if (i != 1) CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.before[i]);
            CHECK(!testutil::Exists(fixture.Sibling(i)));
        }
    }
    {
        // Eleven payloads install end to end; every original lands in the state folder.
        Fixture fixture;
        CHECK_MSG(fixture.Build(L"install-eleven", L"3273853", 11), fixture.error);
        CHECK(fixture.plan.files.size() == 11);
        CHECK(fixture.Install());
        CHECK(IndexEntries(fixture.state) == 11);
        for (std::size_t i = 0; i < 11; ++i) {
            CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.after[i]);
            CHECK(testutil::Read(fixture.Slot(i)) == fixture.patch.before[i]);
            CHECK(!testutil::Exists(fixture.Sibling(i)));
        }
        std::wstring message;
        std::string code;
        CHECK(blueward::RestoreInstall(fixture.patch.gameDir, fixture.state, fixture.backups, [] { return false; }, message, &code));
        for (std::size_t i = 0; i < 11; ++i) CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.before[i]);
    }
    {
        // Sixteen payloads are the upper bound; seventeen are refused by the plan.
        Fixture fixture;
        CHECK_MSG(fixture.Build(L"install-sixteen", L"3273853", 16), fixture.error);
        CHECK(fixture.plan.files.size() == 16);
        CHECK(fixture.patch.manifest.patch.files.size() == 16);

        blueward::Manifest wide = fixture.patch.manifest;
        const std::size_t before = wide.patch.files.size();
        for (std::size_t i = before; i < blueward::kMaxPayloads + 1; ++i) wide.patch.files.push_back(wide.patch.files[0]);
        CHECK(wide.patch.files.size() == 17);
        blueward::InstallPlan plan;
        std::string error;
        CHECK(!blueward::BuildPlan(wide, fixture.patch.gameDir, plan, error));
        CHECK(plan.errorCode == "E_MANIFEST_SCHEMA");
    }
    {
        // Legacy sibling backups are copied into the state folder on first run; the sibling is kept
        // and the game files are never written by migration.
        Fixture fixture;
        CHECK(fixture.Build(L"originals-migrate"));
        CHECK(fixture.Install());
        CHECK(DowngradeState(blueward::InstallStatePath(fixture.state)));
        for (std::size_t i = 0; i < 5; ++i)
            CHECK(testutil::Write(fixture.Sibling(i), fixture.patch.before[i]));
        CHECK(blueward::DeleteTree(fixture.state + L"\\originals"));
        CHECK(IndexEntries(fixture.state) == 0);

        CHECK(blueward::MigrateOriginals(fixture.patch.gameDir, fixture.state) == 5);
        for (std::size_t i = 0; i < 5; ++i) {
            CHECK(testutil::Read(fixture.Slot(i)) == fixture.patch.before[i]);
            CHECK(testutil::Exists(fixture.Sibling(i)));
            CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.after[i]);
        }
        CHECK(IndexEntries(fixture.state) == 5);
        CHECK(IndexOrigin(fixture.state, fixture.Target(0)) == "migrated-sibling");
        // Idempotent: a second run copies nothing.
        CHECK(blueward::MigrateOriginals(fixture.patch.gameDir, fixture.state) == 0);
        // The migrated state restores from the state folder.
        std::wstring message;
        std::string code;
        CHECK_MSG(blueward::RestoreInstall(fixture.patch.gameDir, fixture.state, fixture.backups, [] { return false; }, message, &code),
                  blueward::Narrow(message));
        for (std::size_t i = 0; i < 5; ++i) CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.before[i]);
    }
    {
        // A missing state original falls back to the sibling, heals the state copy and records it.
        Fixture fixture;
        CHECK(fixture.Build(L"originals-fallback"));
        CHECK(fixture.Install());
        CHECK(blueward::RemoveFile(fixture.Slot(1)));
        CHECK(testutil::Write(fixture.Sibling(1), fixture.patch.before[1]));
        std::wstring message;
        std::string code;
        CHECK_MSG(blueward::RestoreInstall(fixture.patch.gameDir, fixture.state, fixture.backups, [] { return false; }, message, &code),
                  blueward::Narrow(message));
        for (std::size_t i = 0; i < 5; ++i) CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.before[i]);
        CHECK(testutil::Read(fixture.Slot(1)) == fixture.patch.before[1]);
        CHECK(testutil::Exists(fixture.Sibling(1)));
        CHECK(IndexOrigin(fixture.state, fixture.Target(1)) == "migrated-sibling");
    }
    {
        // A lost original is a distinct error: the patched file cannot be reverted, and the entry
        // stays in install.json for a later retry.
        Fixture fixture;
        CHECK(fixture.Build(L"originals-missing"));
        CHECK(fixture.Install());
        CHECK(blueward::RemoveFile(fixture.Slot(2)));
        std::wstring message;
        std::string code;
        CHECK(!blueward::RestoreInstall(fixture.patch.gameDir, fixture.state, fixture.backups, [] { return false; }, message, &code));
        CHECK(code == "E_RESTORE_NO_ORIGINAL");
        CHECK(message.find(L"оригинал утерян") != std::wstring::npos);
        CHECK(blueward::HasInstallState(fixture.state));
        CHECK(testutil::Read(fixture.patch.TargetPath(2)) == fixture.patch.after[2]);
        for (std::size_t i = 0; i < 5; ++i)
            if (i != 2) CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.before[i]);
    }
    {
        // A tampered backup_rel cannot escape the originals folder; the state is refused.
        Fixture fixture;
        CHECK(fixture.Build(L"originals-traversal"));
        CHECK(fixture.Install());
        CHECK(ReplaceBackupRel(blueward::InstallStatePath(fixture.state), 0, "..\\..\\evil.apbak"));
        std::wstring message;
        std::string code;
        CHECK(!blueward::RestoreInstall(fixture.patch.gameDir, fixture.state, fixture.backups, [] { return false; }, message, &code));
        CHECK(code == "E_STATE_READ");
        CHECK(blueward::HasInstallState(fixture.state));
        for (std::size_t i = 0; i < 5; ++i) CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.after[i]);
    }
    {
        // Delta install: each archive entry is a zstd frame against the file already on disk, and
        // the result is verified by size and SHA-256 before the swap. Restore is unchanged.
        Fixture fixture;
        CHECK_MSG(fixture.BuildDelta(L"install-delta"), fixture.error);
        CHECK(fixture.plan.deltaArchive);
        CHECK(fixture.plan.hasFallback);
        CHECK(fixture.plan.files.size() == 5);
        CHECK(fixture.plan.files[0].hasDelta);
        CHECK(fixture.plan.archiveUrl.find("-delta.zip") != std::string::npos);
        CHECK(fixture.plan.archiveUrl != fixture.patch.manifest.patch.fallback.url);
        std::wstring message;
        std::string code;
        bool managed = false;
        CHECK(blueward::CheckBefore(fixture.plan, fixture.state, message, &code, &managed) == blueward::GateResult::Ok);
        CHECK(!managed);

        blueward::InstallReport report;
        CHECK_MSG(blueward::ApplyInstall(fixture.plan, fixture.patch.zipPath, fixture.staging, fixture.state, fixture.backups,
                                         Options(), report, message),
                  blueward::Narrow(message));
        CHECK(report.code.empty());
        CHECK(report.installed == 5);
        for (std::size_t i = 0; i < 5; ++i) {
            CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.after[i]);
            CHECK(testutil::Read(fixture.Slot(i)) == fixture.patch.before[i]);
            CHECK(!testutil::Exists(fixture.Sibling(i)));
        }
        CHECK(blueward::CheckAfter(fixture.plan));

        message.clear();
        code.clear();
        CHECK_MSG(blueward::RestoreInstall(fixture.patch.gameDir, fixture.state, fixture.backups, [] { return false; }, message, &code),
                  blueward::Narrow(message));
        for (std::size_t i = 0; i < 5; ++i) CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.before[i]);
    }
    {
        // A delta entry whose size or hash disagrees with the manifest is refused during unpack.
        Fixture fixture;
        CHECK_MSG(fixture.BuildDelta(L"install-delta-unpack"), fixture.error);
        blueward::InstallPlan broken = fixture.plan;
        broken.files[0].deltaSha256 = std::string(64, '0');
        std::string error;
        std::string code;
        CHECK(!blueward::UnpackAndVerify(broken, fixture.patch.zipPath, fixture.staging, error, &code));
        CHECK_MSG(code == "E_DELTA_HASH", code);
        broken = fixture.plan;
        broken.files[1].deltaSize += 1;
        error.clear();
        code.clear();
        CHECK(!blueward::UnpackAndVerify(broken, fixture.patch.zipPath, fixture.staging, error, &code));
        CHECK_MSG(code == "E_DELTA_SIZE", code);
        for (std::size_t i = 0; i < 5; ++i) CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.before[i]);
    }
    {
        // A mid-install failure rolls a delta install back exactly like a full one.
        Fixture fixture;
        CHECK_MSG(fixture.BuildDelta(L"install-delta-rollback"), fixture.error);
        blueward::InstallOptions options = Options();
        options.failCommit = [](int index) { return index == 2; };
        blueward::InstallReport report;
        std::wstring message;
        CHECK(!blueward::ApplyInstall(fixture.plan, fixture.patch.zipPath, fixture.staging, fixture.state, fixture.backups, options,
                                      report, message));
        CHECK(!message.empty());
        for (std::size_t i = 0; i < 5; ++i) {
            CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.before[i]);
            CHECK(!testutil::Exists(fixture.Sibling(i)));
            CHECK(!testutil::Exists(fixture.Slot(i)));
        }
        CHECK(!blueward::HasInstallState(fixture.state));
        CHECK(IndexEntries(fixture.state) == 0);
    }
    {
        // A managed install holds the previous translation's output, which is not the delta base:
        // the plan switches to patch.fallback, and the delta path itself refuses with E_DELTA_BASE.
        Fixture fixture;
        CHECK_MSG(fixture.BuildDelta(L"install-delta-managed"), fixture.error);
        CHECK(fixture.Install());

        blueward::InstallPlan plan;
        CHECK(blueward::BuildPlan(fixture.patch.manifest, fixture.patch.gameDir, plan, fixture.error));
        for (blueward::ResolvedFile& file : plan.files) file.sha256 = std::string(64, 'f');
        std::wstring detail;
        std::string code;
        bool managed = false;
        CHECK(blueward::CheckBefore(plan, fixture.state, detail, &code, &managed) == blueward::GateResult::Ok);
        CHECK(managed);
        blueward::InstallReport report;
        std::wstring message;
        CHECK(!blueward::ApplyInstall(plan, fixture.patch.zipPath, fixture.staging, fixture.state, fixture.backups, Options(), report,
                                      message));
        CHECK_MSG(report.code == "E_DELTA_BASE", report.code);
        CHECK(message == blueward::msg::FromUtf8(blueward::msg::kDeltaNeedsFull));
        for (std::size_t i = 0; i < 5; ++i) CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.after[i]);

        std::string selectError;
        CHECK(blueward::SelectFullPatch(plan, selectError));
        CHECK(!plan.deltaArchive);
        CHECK(plan.archiveUrl == fixture.patch.manifest.patch.fallback.url);
        CHECK(plan.zipSha256 == fixture.patch.manifest.patch.fallback.sha256);
        CHECK(plan.zipSize == fixture.patch.manifest.patch.fallback.size);
        selectError.clear();
        CHECK(blueward::SelectFullPatch(plan, selectError));  // already full: a no-op
        CHECK(plan.zipSha256 == fixture.patch.manifest.patch.fallback.sha256);
    }
    {
        // The fallback archive installs the same patch whole, even though the entries carry delta
        // metadata. This is the path a managed re-install takes.
        Fixture fixture;
        CHECK_MSG(fixture.BuildDelta(L"install-delta-fallback"), fixture.error);
        std::string selectError;
        CHECK(blueward::SelectFullPatch(fixture.plan, selectError));
        CHECK(fixture.plan.archiveUrl == fixture.patch.manifest.patch.fallback.url);
        CHECK(fixture.plan.zipSize == fixture.patch.manifest.patch.fallback.size);
        CHECK(fixture.plan.zipSha256 == fixture.patch.manifest.patch.fallback.sha256);
        blueward::InstallReport report;
        std::wstring message;
        CHECK_MSG(blueward::ApplyInstall(fixture.plan, fixture.patch.fullZipPath, fixture.staging, fixture.state, fixture.backups,
                                         Options(), report, message),
                  blueward::Narrow(message));
        for (std::size_t i = 0; i < 5; ++i) CHECK(testutil::Read(fixture.patch.TargetPath(i)) == fixture.patch.after[i]);
    }
    {
        // Without a fallback a schema-2 plan cannot be switched; the caller gets a typed failure.
        blueward::InstallPlan plan;
        plan.deltaArchive = true;
        std::string error;
        CHECK(!blueward::SelectFullPatch(plan, error));
        CHECK(plan.errorCode == "E_MANIFEST_SCHEMA");
        CHECK(!error.empty());
    }
}
