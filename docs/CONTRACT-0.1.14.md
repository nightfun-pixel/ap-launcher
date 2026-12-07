[English](CONTRACT-0.1.14.md) · [Русский](CONTRACT-0.1.14.ru.md)

# BLUEWARD 0.1.14 — fixed public contract for TDD

This file is the contract the tests and the implementation both use. The code agent may change a
signature only by returning the change to the test agent with a written reason; it never edits the
tests itself.

## Manifest

```cpp
struct RepairEntry {
    std::string source;   // payload source name, unique, same grammar as PatchFile::source
    std::string url;      // canonical GitHub release asset, or loopback in tests
    std::string sha256;   // lower-case hex of the pristine file
    std::uint64_t size = 0;
};

struct PatchInfo {
    // existing fields...
    std::vector<RepairEntry> repair;  // optional in both schemas; empty when absent
};
```

`ParseManifest`:
- accepts an optional `patch.repair` array in schema 1 and schema 2; absent = empty;
- each entry has exactly `source`, `url`, `sha256`, `size`; unknown keys are rejected as today;
- `source` must be unique and match one of `patch.files[].source`;
- `sha256` and `size` must equal that file's `before_sha256`/`before_size`; a mismatch is
  `E_MANIFEST_REPAIR`;
- `url` must pass `IsAllowedDownloadUrl` and point to a `.r`/`.bytes`/`.assets` asset;
- `sha256` lower-case 64 hex; `size` in `1..kPayloadSizeLimit`;
- on failure `code` is `E_MANIFEST_REPAIR`.

Publication rule: a published schema 1 document **never** carries `patch.repair`. The parser keeps
accepting the key in schema 1 for forward compatibility, but `publish_launcher_release.py` refuses a
schema 1 document with it (`E_MANIFEST_SCHEMA`/`E_MANIFEST_REPAIR`). The repair array is published
only in `manifest-<revision>-v2.json` (schema 2); 0.1.9/0.1.10 reject a schema 1 document with the
extra key before they read the launcher block.

## Install plan and gate

```cpp
struct InstallPlan {
    // existing fields...
    std::vector<RepairEntry> repair;
};
const RepairEntry* FindRepair(const InstallPlan& plan, std::string_view source);
```

`CheckBefore` keeps `TargetState {Before, After, Previous, Unknown}`. For `Unknown`:
- if `FindRepair(plan, file.source)` exists, the result is `NeedsRestore` with the sentence
  «Файл <name> изменён неизвестным образом. Нажмите „Скачать оригинал“.» and `code`
  `E_VERSION_BEFORE_REPAIRABLE`;
- otherwise the current sentence with «Сначала верните оригинал» and `E_VERSION_BEFORE`.

`GateResult::Missing`: when the local revision already equals `plan.resourceRevision`, the detail
is `Не найден файл: <name>.` and no «обновите игру до <rev>» sentence is prepended. The revision
sentence remains only when the local revision differs from the plan.

## Repair

```cpp
bool RepairFile(const InstallPlan& plan, const ResolvedFile& file, const std::wstring& stateRoot,
                const std::wstring& backupsRoot, HttpClient& http, const ProgressFn& progress,
                std::atomic<bool>& cancel, std::wstring& message, std::string* code = nullptr);
```

Behavior:
1. find the entry by `file.source`; absent → `E_REPAIR_NONE`, no write;
2. download to a temp file, progress phases `repairing`/`verifying`, cancel-aware;
3. verify size then SHA-256; a size mismatch is `E_REPAIR_SIZE`, a hash mismatch is
   `E_REPAIR_HASH`; delete temp, target untouched;
4. save the **downloaded verified pristine file** as
   `<state>\originals\<revision>\<basename>.apbak` and index it (the backup is the before identity,
   never the unknown file); then replace the target atomically;
5. replace via the same `.blueward-new` + `ReplaceFileW` path as install; failure is
   `E_REPAIR_WRITE` and the target stays untouched;
6. after success the target and the `.apbak` both equal `file.beforeSha256`; a later install may
   proceed without a backup conflict.

Codes: `E_REPAIR_NONE`, `E_REPAIR_DOWNLOAD`, `E_REPAIR_URL`, `E_REPAIR_SIZE`, `E_REPAIR_HASH`,
`E_REPAIR_WRITE`.

## UI

`E_VERSION_BEFORE_REPAIRABLE` shows the «Скачать оригинал» button, and that button maps to
`Action::Repair`. A plain `E_VERSION_BEFORE` has no repair button.

## Self-update with a missing current exe

`ApplyUpdateFiles(currentExe, downloadedExe, arguments, callbacks, error)`:
- if `currentExe` does not exist, do **not** fail; copy `downloadedExe` to
  `Sibling(currentExe, L"BLUEWARD-" + version + L".exe")`, call `callbacks.spawn` on it, return true;
- the version comes from the downloaded file name (`BLUEWARD-<version>.exe`);
- normal path unchanged; a failed spawn is `E_SELFUPDATE_START`.

## Publisher

A release pair is the **Latest** schema 1 `manifest.json` and the new
`manifest-3330236-v2.json`, not merely two documents on the same patch tag.
`studio/ops/publish_launcher_release.py` (or the packer) downloads the Latest schema 1 document,
compares its `launcher.version/sha256/size` with the v2 block, and refuses before the first upload
when they differ. Code: `E_MANIFEST_LAUNCHER_MISMATCH`.

Schema 1 is never published with `patch.repair`; the repair array exists only in the v2 document.
The publisher refuses a schema 1 document carrying it with `E_MANIFEST_SCHEMA`/`E_MANIFEST_REPAIR`.

When the v2 document carries `patch.repair`, the publisher also refuses unless the repair pack is
complete:
- a `repair.json` asset exists in the repair release for the revision;
- it lists **every** `patch.files[].source` exactly once, with `sha256`/`size` equal to that file's
  `before_sha256`/`before_size`;
- every asset URL returns HTTP 200, with the declared size, and its SHA-256 matches;
- missing file, extra file, duplicate, 404, size/hash mismatch, or a pack with only a subset of the
  payloads → `E_REPAIR_PACK`, before any upload.

`repair.json` is an array of `{source,url,sha256,size}`; a loopback release may serve it in tests.

The pack check streams the response body through SHA-256; it does not trust HEAD, `Content-Length`
alone, ETag, or a CDN digest header.

`refresh_manifest` is idempotent: re-running it for an already published revision preserves a valid
`patch.repair`, does not depend on the order of entries in `repair.json`, and produces the same
document semantics on the second run.

## Test rules

- Integration tests use real files under `%TEMP%`; no mocked filesystem for rename/lock/atomicity.
- HTTP repair tests use a loopback server, real sockets, real Content-Length/Range.
- A test that cannot compile because an API is missing is a red test, not a reason to add a stub.
- If a test is wrong, the code agent writes `state/test-issues.md` with the key and evidence and
  returns it; the test agent fixes the test; only then the code agent continues.
