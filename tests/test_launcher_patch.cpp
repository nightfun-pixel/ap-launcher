#include "check.h"
#include "helpers.h"

#include <string>
#include <vector>

#include "core/asar.h"
#include "core/fileio.h"
#include "core/launcher_pack.h"
#include "core/launcher_patch.h"
#include "core/messages.h"
#include "core/sha256.h"

namespace {

const char* kRenderer =
    "const messages = {\n"
    "  \"en\": { \"a\": (ctx) => { const { normalize: _normalize } = ctx; return _normalize([\"English one\"]); } },\n"
    "  \"ja\": {\n"
    "    \"a\": (ctx) => { const { normalize: _normalize } = ctx; return _normalize([\"JP-один\"]); },\n"
    "    \"b\": (ctx) => { const { normalize: _normalize } = ctx; return _normalize([\"JP-два\"]); },\n"
    "    \"c\": (ctx) => { const { normalize: _normalize } = ctx; return _normalize([\"JP-три\"]); }\n"
    "  }\n"
    "};\n"
    "const langConfig = \"ja\";\n"
    "const locale = Object.keys(resources).includes(systemLocale) ? systemLocale : langConfig || \"en\";\n";

const char* kCss =
    ".game-control-container{display:flex}\n"
    ".game-control-container .button-order-wrapper{display:flex}\n";

const char* kMain =
    "const locale = Object.keys(resources).includes(systemLocale) ? systemLocale : langConfig || \"en\";\n"
    "const menu = { show: \"ランチャー表示\", exit: \"ランチャーを終了する\" };\n"
    "tray.setToolTip(\"アズールプロミリア\");\n";

const char* kNews =
    "const requestBannerAndNews = async () => {};\n"
    "const getData = async () => {\n"
    "  typeList.push(item.typeLabel);\n"
    "  newsMap.value[item.typeLabel] = 1;\n"
    "  typeList.push(typeItem.notice_type);\n"
    "  newsMap.value[typeItem.notice_type] = 1;\n"
    "  const a = rows.map((item2) => ({ date: 1, link: 2, title: item2.title }));\n"
    "  const b = rows.map((newsItem) => ({ date: 1, link: 2, title: newsItem.notice_title }));\n"
    "};\n";

const char* kHtml = "<!doctype html><title>アズールプロミリア</title><div id=\"app\"></div>\n";

std::string PackJson() {
    return R"({
  "schema": 1,
  "launcher_version": "1.8.1",
  "pack": "test-1",
  "messages": [["JP-один", "RU-один"], ["JP-два", "RU-два"], ["JP-три", "RU-три"]],
  "ui": {"@ui.button.official-website": "Официальный сайт", "@ui.button.start": "Старт"},
  "news": {
    "labels": {"最新情報": "Обновления", "お知らせ": "Объявления"},
    "titles": {"「アズールプロミリア」正式サービス開始！豪華...": "«Azur Promilia»: официальный запуск!…"}
  }
})";
}

std::vector<std::pair<std::string, std::string>> SyntheticFiles(const std::string& renderer = kRenderer,
                                                               const std::string& news = kNews) {
    return {
        {"out/renderer/assets/windowDrag-deadbeef.js", renderer},
        {"out/renderer/assets/GameControl-abc123.css", kCss},
        {"out/renderer/assets/main-abc123.js", news},
        {"out/renderer/assets/btn_start-aa11.png", "OLD-NORMAL-PNG"},
        {"out/renderer/assets/btn_start_h-bb22.png", "OLD-HOVER-PNG"},
        {"out/renderer/assets/bg-cc33.png", "BACKGROUND-NOT-TOUCHED"},
        {"out/main/index.js", kMain},
        {"out/renderer/main/index.html", kHtml},
        {"package.json", "{\"version\":\"1.8.1\"}"},
    };
}

struct Fixture {
    std::wstring root;
    std::wstring stateDir;
    std::wstring asarPath;
    std::wstring asarBakPath;
    blueward::LauncherPack pack;
    blueward::OfficialLauncher launcher;
};

bool MakeFixture(const std::wstring& name, Fixture& out, const std::string& renderer = kRenderer,
                 const std::string& news = kNews) {
    out.root = testutil::Path(name);
    out.stateDir = out.root + L"\\state";
    const std::wstring dir = out.root + L"\\AZUPRO_JP_Gamelauncher";
    out.asarPath = dir + L"\\resources\\app.asar";
    out.asarBakPath = out.asarPath + L".bak";
    blueward::MakeDirs(blueward::ParentDir(out.asarPath));
    std::string error;
    if (!blueward::CreateAsar(SyntheticFiles(renderer, news), out.asarPath, error)) return false;
    if (!blueward::ParseLauncherPack(PackJson(), "NEW-NORMAL-PNG", "NEW-HOVER-PNG", out.pack, error)) return false;
    out.launcher.dir = dir;
    out.launcher.asarPath = out.asarPath;
    return true;
}

std::string EntryBytes(const std::wstring& asarPath, const std::string& entry) {
    blueward::Asar asar;
    std::string error, text;
    if (!asar.Open(asarPath, error)) return {};
    if (!asar.ReadPath(entry, text, error)) return {};
    return text;
}

bool NoRunner() { return false; }

}  // namespace

void RunLauncherTests() {
    {
        // Normalisation used by the news lookup.
        CHECK(blueward::NormalizeNewsKey("「アズールプロミリア」正式サービス開始！ 豪華…") ==
              "「アズールプロミリア」正式サービス開始！豪華...");
        CHECK(blueward::NormalizeNewsKey("お知らせ") == "お知らせ");
        CHECK(blueward::NormalizeNewsKey("a b\tc") == "abc");
    }
    {
        // asar round-trip: a small archive keeps its entries and offsets.
        const std::wstring path = testutil::Path(L"asar-roundtrip\\app.asar");
        std::string error;
        CHECK(blueward::CreateAsar({{"a.txt", "alpha"}, {"dir/b.txt", "beta"}, {"dir/sub/c.bin", "gamma"}}, path, error));
        blueward::Asar asar;
        CHECK_MSG(asar.Open(path, error), error);
        CHECK(asar.files().size() == 3);
        CHECK(EntryBytes(path, "a.txt") == "alpha");
        CHECK(EntryBytes(path, "dir/b.txt") == "beta");
        CHECK(EntryBytes(path, "dir/sub/c.bin") == "gamma");
        const std::wstring second = testutil::Path(L"asar-roundtrip\\second.asar");
        CHECK_MSG(asar.WriteWith({{"dir/b.txt", "BETA-LONGER-CONTENT"}}, second, error), error);
        CHECK(EntryBytes(second, "a.txt") == "alpha");
        CHECK(EntryBytes(second, "dir/b.txt") == "BETA-LONGER-CONTENT");
        CHECK(EntryBytes(second, "dir/sub/c.bin") == "gamma");
        // A replacement that names no entry is refused.
        blueward::Asar secondArchive;
        CHECK(secondArchive.Open(second, error));
        CHECK(!secondArchive.WriteWith({{"dir/missing.txt", "x"}}, testutil::Path(L"asar-roundtrip\\third.asar"), error));
        CHECK(error == "E_ASAR_NOT_FOUND");
    }
    {
        Fixture fx;
        CHECK(MakeFixture(L"launcher-patch", fx));
        const std::string originalBytes = testutil::Read(fx.asarPath);

        blueward::LauncherPatchReport report;
        std::wstring message;
        CHECK_MSG(blueward::ApplyOfficialLauncherPatch(fx.launcher, fx.stateDir, fx.pack, NoRunner, report, message),
                  blueward::Narrow(message));
        CHECK(report.changed);
        CHECK(report.newsPatched);
        CHECK(report.messages == 3);
        CHECK(blueward::ReadOfficialLauncherState(fx.stateDir, fx.launcher) == blueward::OfficialLauncherState::Patched);

        const std::string renderer = EntryBytes(fx.asarPath, "out/renderer/assets/windowDrag-deadbeef.js");
        CHECK(renderer.find("RU-один") != std::string::npos);
        CHECK(renderer.find("RU-два") != std::string::npos);
        CHECK(renderer.find("RU-три") != std::string::npos);
        CHECK(renderer.find("JP-один") == std::string::npos);
        CHECK(renderer.find("English one") != std::string::npos);  // the en block is untouched
        CHECK(renderer.find("const locale = \"ja\";") != std::string::npos);
        CHECK(renderer.find("AZUPROMILIA_RU:") != std::string::npos);

        const std::string css = EntryBytes(fx.asarPath, "out/renderer/assets/GameControl-abc123.css");
        CHECK(css.find("AZUPROMILIA_RU_CSS:") != std::string::npos);
        CHECK(css.find("Официальный сайт") != std::string::npos);
        CHECK(css.find(".game-control-container .button-order-wrapper::after") != std::string::npos);

        CHECK(EntryBytes(fx.asarPath, "out/renderer/assets/btn_start-aa11.png") == "NEW-NORMAL-PNG");
        CHECK(EntryBytes(fx.asarPath, "out/renderer/assets/btn_start_h-bb22.png") == "NEW-HOVER-PNG");
        CHECK(EntryBytes(fx.asarPath, "out/renderer/assets/bg-cc33.png") == "BACKGROUND-NOT-TOUCHED");

        const std::string main = EntryBytes(fx.asarPath, "out/main/index.js");
        CHECK(main.find("Показать главное окно") != std::string::npos);
        CHECK(main.find("Выход из лаунчера") != std::string::npos);
        CHECK(main.find("tray.setToolTip(\"Azur Promilia\")") != std::string::npos);
        CHECK(main.find("const locale = \"ja\";") != std::string::npos);

        CHECK(EntryBytes(fx.asarPath, "out/renderer/main/index.html").find("<title>Azur Promilia</title>") !=
              std::string::npos);

        const std::string news = EntryBytes(fx.asarPath, "out/renderer/assets/main-abc123.js");
        CHECK(news.find("typeList.push(__azupRu(item.typeLabel));") != std::string::npos);
        CHECK(news.find("newsMap.value[__azupRu(typeItem.notice_type)] =") != std::string::npos);
        CHECK(news.find("title: __azupRu(item2.title)") != std::string::npos);
        CHECK(news.find("title: __azupRu(newsItem.notice_title)") != std::string::npos);
        CHECK(news.find("const __azupRuMap = {") != std::string::npos);
        CHECK(news.find("объявления") == std::string::npos);  // lower-case input is not invented
        CHECK(news.find("Объявления") != std::string::npos);
        CHECK(news.find("AZUPROMILIA_RU_NEWS:") != std::string::npos);

        // A second pass is a no-op and leaves the archive untouched.
        const std::string patchedBytes = testutil::Read(fx.asarPath);
        blueward::LauncherPatchReport again;
        std::wstring againMessage;
        CHECK(blueward::ApplyOfficialLauncherPatch(fx.launcher, fx.stateDir, fx.pack, NoRunner, again, againMessage));
        CHECK(!again.changed);
        CHECK(againMessage == blueward::msg::FromUtf8(blueward::msg::kLauncherAlready));
        CHECK(testutil::Read(fx.asarPath) == patchedBytes);

        // Restore brings the exact original bytes back and drops the state file.
        std::wstring restored;
        CHECK_MSG(blueward::RestoreOfficialLauncher(fx.launcher, fx.stateDir, NoRunner, restored),
                  blueward::Narrow(restored));
        CHECK(testutil::Read(fx.asarPath) == originalBytes);
        CHECK(blueward::ReadOfficialLauncherState(fx.stateDir, fx.launcher) == blueward::OfficialLauncherState::Original);
        CHECK(!testutil::Exists(fx.stateDir + L"\\launcher\\state.json"));
        CHECK(!testutil::Exists(fx.stateDir + L"\\launcher\\originals\\app.asar"));

        // Restore without state is an informational no-op.
        std::wstring none;
        CHECK(blueward::RestoreOfficialLauncher(fx.launcher, fx.stateDir, NoRunner, none));
        CHECK(none == blueward::msg::FromUtf8(blueward::msg::kLauncherRestoreNone));
    }
    {
        Fixture fx;
        CHECK(MakeFixture(L"launcher-running", fx));
        blueward::LauncherPatchReport report;
        std::wstring message;
        CHECK(!blueward::ApplyOfficialLauncherPatch(fx.launcher, fx.stateDir, fx.pack, [] { return true; }, report, message));
        CHECK(report.code == "E_LAUNCHER_RUNNING");
        CHECK(message == blueward::msg::FromUtf8(blueward::msg::kLauncherRunning));
    }
    {
        // A launcher build the pack does not describe is refused, and nothing is written.
        Fixture fx;
        CHECK(MakeFixture(L"launcher-version", fx));
        const std::string originalBytes = testutil::Read(fx.asarPath);
        blueward::LauncherPack other;
        std::string error;
        std::string pack = PackJson();
        const std::string needle = "JP-один";
        pack.replace(pack.find(needle), needle.size(), "JP-UNKNOWN");
        CHECK(blueward::ParseLauncherPack(pack, "NEW-NORMAL-PNG", "NEW-HOVER-PNG", other, error));
        blueward::LauncherPatchReport report;
        std::wstring message;
        CHECK(!blueward::ApplyOfficialLauncherPatch(fx.launcher, fx.stateDir, other, NoRunner, report, message));
        CHECK(report.code == "E_LAUNCHER_VERSION");
        CHECK(testutil::Read(fx.asarPath) == originalBytes);
        CHECK(!testutil::Exists(fx.stateDir + L"\\launcher\\originals\\app.asar"));
    }
    {
        // An archive that is not the official launcher at all is reported as broken, not patched.
        Fixture fx;
        CHECK(MakeFixture(L"launcher-foreign", fx));
        std::string error;
        CHECK(blueward::CreateAsar({{"index.js", "console.log(1)"}}, fx.asarPath, error));
        blueward::LauncherPatchReport report;
        std::wstring message;
        CHECK(!blueward::ApplyOfficialLauncherPatch(fx.launcher, fx.stateDir, fx.pack, NoRunner, report, message));
        CHECK(report.code == "E_LAUNCHER_FORMAT");
    }
    {
        // A translation applied by the Node patcher is adopted: the sibling app.asar.bak is the base.
        Fixture fx;
        CHECK(MakeFixture(L"launcher-adopt", fx));
        CHECK(!blueward::LauncherStatePresent(fx.stateDir));
        const std::string originalBytes = testutil::Read(fx.asarPath);
        CHECK(testutil::Write(fx.asarBakPath, originalBytes));
        std::string patched = originalBytes;
        patched.replace(patched.find("JP-один"), 6, "RU-один");
        CHECK(testutil::Write(fx.asarPath, patched));

        blueward::LauncherPatchReport report;
        std::wstring message;
        CHECK_MSG(blueward::ApplyOfficialLauncherPatch(fx.launcher, fx.stateDir, fx.pack, NoRunner, report, message),
                  blueward::Narrow(message));
        CHECK(report.changed);
        CHECK(blueward::LauncherStatePresent(fx.stateDir));
        const std::string renderer = EntryBytes(fx.asarPath, "out/renderer/assets/windowDrag-deadbeef.js");
        CHECK(renderer.find("RU-два") != std::string::npos);
        CHECK(testutil::Read(fx.stateDir + L"\\launcher\\originals\\app.asar") == originalBytes);
    }
    {
        // Restore without our state but with the Node patcher's app.asar.bak beside the archive.
        Fixture fx;
        CHECK(MakeFixture(L"launcher-restore-bak", fx));
        const std::string originalBytes = testutil::Read(fx.asarPath);
        CHECK(testutil::Write(fx.asarBakPath, originalBytes));
        CHECK(testutil::Write(fx.asarPath, "AZUPROMILIA_RU: fake translated archive"));
        std::wstring message;
        CHECK(!blueward::RestoreOfficialLauncher(fx.launcher, fx.stateDir, NoRunner, message));  // not a valid asar
        CHECK(testutil::Read(fx.asarPath) == "AZUPROMILIA_RU: fake translated archive");
    }
    {
        // News anchors missing: the rest of the translation still applies, the news block is left alone.
        Fixture fx;
        CHECK(MakeFixture(L"launcher-news-absent", fx, kRenderer, "const somethingElse = 1;\n"));
        blueward::LauncherPatchReport report;
        std::wstring message;
        CHECK_MSG(blueward::ApplyOfficialLauncherPatch(fx.launcher, fx.stateDir, fx.pack, NoRunner, report, message),
                  blueward::Narrow(message));
        CHECK(report.changed);
        CHECK(!report.newsPatched);
        CHECK(EntryBytes(fx.asarPath, "out/renderer/assets/main-abc123.js") == "const somethingElse = 1;\n");
    }
}
