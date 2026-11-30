[English](RELEASE-0.1.8.md) · [Русский](RELEASE-0.1.8.ru.md)

# BLUEWARD 0.1.8

BLUEWARD 0.1.8 makes the payload list dynamic (5 to 16 entries) and moves the original files out of
the game folder into `%LOCALAPPDATA%\BLUEWARD\originals`. It does not change the manifest schema or
the patch archive layout, and nothing in this build installs itself.

## What changed

- The hardcoded `PayloadNames()` whitelist and `IsPayloadName` are gone. A source is now any
  root-level ZIP name matching `[A-Za-z0-9][A-Za-z0-9._-]{0,63}`; `IsPayloadSourceName` implements
  that grammar.
- `ParseManifest` accepts 5 to 16 files and refuses anything else with `E_MANIFEST_SCHEMA`. Sources
  must be unique case-insensitively, targets must be unique and keep unique basenames, and targets
  still pass `IsAllowedPatchTarget` (relative, forward-slash, under `AzurPromiliaJP_Data/`, at most
  240 characters, no reserved names, no `..`, no trailing dot or space).
- `BuildPlan` applies the same 5-to-16 bound, so a caller that bypasses the parser cannot smuggle a
  different count into the installer.
- The ZIP reader already accepted 16 entries in 0.1.7; the extraction comments now say "extra entry"
  instead of "sixth", because an archive can carry 5 to 16 payloads.
- Originals moved from `<target>.apbak` beside the game file to
  `%LOCALAPPDATA%\BLUEWARD\originals\<revision>\<basename>.apbak`, recorded in
  `originals\index.json` (`target`, `stored`, `before_sha256`, `before_size`, `revision`,
  `patch_version`, `stored_at`, `origin`). A game update deletes files under `.res`; the state folder
  survives it, and BLUEWARD never writes a backup inside `AzurPromiliaJP_Data`.
- `install.json` is schema 2: it gains `originals_root` and one `backup_rel` per file. Schema 1 is
  still read, and its entries derive the new slot from the recorded revision and target. The crash
  journal is schema 2 as well: each entry carries `backup_rel` and keeps the absolute `backup` field
  so a schema-1 journal can still be recovered.
- On first start, an existing sibling `<target>.apbak` named by `install.json` is copied into the
  state folder when its size and SHA-256 match `before_*`. The copy is verified before it is indexed
  as `origin: migrated-sibling`; the sibling is never deleted and the game folder is not written.
- Restore tries the state-folder original first, then the legacy sibling (a valid sibling heals the
  state copy). A target that already equals `before_sha256` needs no write. When no original exists
  anywhere and the target still equals the installed `sha256`, the entry fails with
  `E_RESTORE_NO_ORIGINAL` and the message says the original is lost and the game files must be
  re-downloaded. A corrupt backup, or a missing one whose target no longer matches the installed
  hash, keeps `E_RESTORE_PARTIAL` and the old wording.
- Version `0.1.8` in `src/core/version.h` and `CMakeLists.txt`; the User-Agent string follows the
  constant.
- `CompareVersions` splits an optional `-N` suffix and compares it numerically, so
  `2026.11.30-10` is newer than `2026.11.30-9`. The old string compare read `"30-10" < "30-9"`,
  hid the r9d update behind a "reinstall" label and never offered it.

## Artifact

The source is committed as `4a09c71`. The release binary was rebuilt cleanly after that commit; the
PE timestamp is not reproducible, so the published hash is the one below. Nothing was uploaded.

| File | Size | SHA-256 |
| --- | ---: | --- |
| `dist\BLUEWARD.exe` | 5,136,896 | `9156db861f6e39ae8e27cf8790a858216b6a6a77c9cdd8a62502cf1a50861934` |

File version resource: `0.1.8` (FileVersion and ProductVersion).

## Upgrade

The manifest schema is unchanged, so the same `manifest.json` and `manifest-<revision>.json` work.
0.1.2 and newer can self-update to 0.1.8 once it is published to the Latest release; 0.1.1 and older
still need one manual download. The first 0.1.8 start copies legacy sibling backups into the state
folder; that step only reads the game tree. Existing `install.json` files are read as schema 1 until
the next successful install writes schema 2.

## Verification

| Check | Result |
| --- | --- |
| `build.cmd` (clean Release build, then `blueward_tests.exe`) | 1331 checks, 0 failed |
| `ctest --test-dir build --output-on-failure` | `core` passed, 1/1, 5.69 s |
| Revision detection against the installed 3283940 client (read-only probe, no window) | `3283940`, `Delta`, five packages |
| `BLUEWARD.exe` byte scan for compiled revisions | `3075915`, `3219598`, `3273853` absent |

The new cases are in `tests/test_manifest.cpp`, `tests/test_backup.cpp` and `tests/test_installer.cpp`:

| Case | What it proves |
| --- | --- |
| 5, 6, 7, 8, 10, 11, 12, 16 payload manifests | the parser accepts every count in range and keeps entry order |
| 17 payloads | `E_MANIFEST_SCHEMA` |
| `2026.11.30-10` vs `2026.11.30-9`, `-2` vs `-10`, bare vs `-1` | the numeric suffix is newer, not a string compare |
| bad source (`bad name`, `.hidden`, `-lead`, `a/b`, empty, 65 characters) | `E_MANIFEST_SOURCE` |
| duplicate source (`vstring.bytes` twice, `VSTRING.bytes` against `vstring.bytes`) | `E_MANIFEST_SOURCE` |
| 11-payload install and restore | every original lands in `originals\<revision>\` and no sibling is created |
| 16-payload plan, 17-payload plan | the installer follows the parser's bound |
| schema-1 `install.json` plus five siblings | `MigrateOriginals` copies five, indexes them, keeps the siblings, writes no game file; a second run copies zero |
| restore with only state originals | targets return to `before_*`; originals stay |
| deleted state original plus a valid sibling | restore succeeds, heals the state copy and records `migrated-sibling` |
| deleted original, no sibling, target still patched | `E_RESTORE_NO_ORIGINAL`, entry stays for retry |
| `backup_rel` set to `..\..\evil.apbak` | `E_STATE_READ`, no game file written |
| `OriginalsPath` / `ResolveOriginalsRelative` with `..`, a drive letter, a forward slash, three segments, a non-numeric revision | refused |

## Limitations

- Backups no longer travel with a copied game folder. A user who moves `AZUPRO_JP` without
  `%LOCALAPPDATA%\BLUEWARD` loses the ability to restore; the launcher then reports the lost original
  instead of guessing.
- Clearing `%LOCALAPPDATA%` removes rollback data and every `index.json`. The game files stay patched
  until the game is re-downloaded or repaired.
- `index.json` is an index, not a lock: a missing or damaged index is treated as an empty list, and
  the files under `originals\` remain the source of truth. A file without an entry is not restored
  unless `install.json` names it.
- Migration only runs for entries named by `install.json`. A sibling backup from an install whose
  state file was already deleted has no revision or hash to adopt and is left alone.
- A schema-1 journal is recovered through its absolute `backup` field, because that is the only place
  a 0.1.7 journal records where its sibling lives. New journals use `backup_rel`.
- The 16-payload ceiling is hard. A manifest with 17 entries is refused, not truncated.
- The new backup location was exercised on synthetic `%TEMP%` trees only. No install or restore was
  run against the installed 3283940 client, and no `.res` file was read for writing.
