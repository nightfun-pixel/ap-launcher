[English](RELEASE-0.1.14.md) · [Русский](RELEASE-0.1.14.ru.md)

# BLUEWARD 0.1.14

BLUEWARD 0.1.14 can restore one payload that no longer matches any known identity. When the
manifest carries `patch.repair`, Gate B names the file and offers «Скачать оригинал»; the launcher
downloads the pristine bytes, verifies the manifest's `before_sha256`, keeps that verified file as
the `.apbak` original and replaces the target atomically. A launcher whose running image was moved
or deleted can now finish self-update as `BLUEWARD-<version>.exe` beside the original path. A missing
payload on the expected revision no longer repeats the game-update sentence.

> Status: source complete, **not published**. No tag, release or asset was created.

## What changed

- `src/core/manifest.h`, `src/core/manifest.cpp`: `RepairEntry`, `PatchInfo::repair` and an optional
  `patch.repair` array in schema 1 and 2. Every entry has exactly `source`, `url`, `sha256` and
  `size`; the source must be unique and name a `patch.files[]` payload; `sha256`/`size` must equal
  that payload's `before_sha256`/`before_size`; the URL must pass the canonical download allowlist
  and name a `.r`, `.bytes` or `.assets` asset. Failures use `E_MANIFEST_REPAIR`.
- `src/core/installer.cpp`, `src/core/installer.h`: `InstallPlan::repair`, `FindRepair` and
  `RepairFile`. `CheckBefore` classifies an unknown file with a repair entry as
  `E_VERSION_BEFORE_REPAIRABLE` and says «Файл <name> изменён неизвестным образом. Нажмите „Скачать
  оригинал“.». `RepairFile` downloads to a temporary file, reports `repairing`/`verifying`, verifies
  size then SHA-256 (`E_REPAIR_SIZE`, `E_REPAIR_HASH`), saves the downloaded pristine file as
  `originals\<revision>\<basename>.apbak` plus an index entry, and replaces the target through the
  existing `.blueward-new`/`ReplaceFileW` path (`E_REPAIR_WRITE`).
- `src/core/installer.cpp`, `src/app/app.cpp`: a `Missing` target on a tree whose local revision
  already equals the manifest revision reports only «Не найден файл: <name>.». The update-the-game
  prefix remains only for a real revision mismatch.
- `src/core/self_update.cpp`: when the current executable path no longer exists, the downloaded
  `BLUEWARD-<version>.exe` is copied beside it, the mutex is released, and that file is started with
  the original arguments. The normal rename/handoff path is unchanged.
- `src/app/app.cpp`, `src/app/window.cpp`, `src/ui/pages.h`, `src/ui/pages.cpp`: a «Скачать
  оригинал» action for the repairable gate result, with its own download/verify progress lines.
- `studio/ops/publish_launcher_release.py`: schema 1 with `patch.repair` is refused before upload;
  schema 2 validates the repair array; a wide v2 is compared with the launcher block of Latest
  `manifest.json` and a mismatch stops publication with `E_MANIFEST_LAUNCHER_MISMATCH`. A v2 with
  `patch.repair` is publishable only when the `repair-<revision>` release carries a `repair.json`
  that lists every `patch.files[]` source exactly once and every asset answers HTTP 200 with the
  declared size and SHA-256; any gap, duplicate, extra entry, 404 or mismatch stops publication with
  `E_REPAIR_PACK`. Each redirect hop is validated, duplicate JSON keys are refused, and a loopback
  manifest URL must name its own source. Asset names are limited to `.r/.bytes/.assets`, plus the
  one `.hash` payload (`delta-manifest.hash`).
- `src/core/version.h`, `CMakeLists.txt`, README and GAPS: version `0.1.14`, test counts, artifact
  size and the new coverage.

## Compatibility

The patch archive and target formats are unchanged, and 0.1.14 installs the same releases as 0.1.13.
The schema 1 document stays byte-compatible and never carries `patch.repair`; the publisher writes the
repair array only into `manifest-<revision>-v2.json`, where old launchers never look. The parser
accepts the optional array in both schemas because a future publisher may need the schema 1 form, but
no published schema 1 document gains a key.

## Test result

- `build\blueward_tests.exe`: 2952 checks, 0 failed.
- `build\blueward_legacy_tests.exe`: 51 checks, 0 failed.
- `ctest`: `core` and `legacy` pass.
- `studio/tests/test_delta.py`, `test_launcher_manifest_consistency.py` and `test_repair_pack.py`:
  52 passed.
- Full studio suite: 834 passed, 24 skipped.

The new launcher cases cover the repairable gate sentence and code, a pristine `.apbak` identity,
download/size/hash/write codes, cancellation, a locked target, repair followed by install, the
schema 1/2 repair block, and missing/deleted-current-exe self-update.

## Artifact

Local build from this tree with the background clip, not published:

| File | Size | SHA-256 |
| --- | ---: | --- |
| `dist\BLUEWARD.exe` | 5,523,456 | `28DF918862572AF2BF292A53689E70304B4B5819ADC969D2402F9BF14175B2A7` |

The build is warning-free with `/W4 /permissive- /utf-8`, keeps the static CRT and has no
`d3dcompiler_*.dll` dependency. The PE timestamp is not reproducible, so a rebuild has a different
hash.

## Not verified

- A live `repair-<revision>` release and a full-size pristine payload download. Repair is tested on a
  loopback server and synthetic trees only.
- Deleting or moving the image of a really running launcher in a desktop session. The fallback is
  tested with injected handoff callbacks and real files.
- A real GitHub release pair through the publisher. The schema 1/schema 2 comparison is tested
  through the publisher functions.
- A live install or restore on the installed game; no game file was opened or written.
