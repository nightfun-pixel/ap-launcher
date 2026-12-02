[English](RELEASE-0.1.11.md) · [Русский](RELEASE-0.1.11.ru.md)

# BLUEWARD 0.1.11

BLUEWARD 0.1.11 makes the payload window depend on the document instead of the launcher. Schema 1
keeps the 5..16 window every shipped launcher has; schema 2 carries 5..64 payloads, so one release
can translate the whole remaining set without dropping the clients that can only read 16. It also
keeps the translation version it replaces and offers `Вернуть предыдущую версию`.

> Status: source complete, **not published**. No tag, release or asset was created from this tree.

## What changed

- `src/core/manifest.cpp`: schema 2 accepts 5..64 payloads; schema 1 still refuses a 17th entry with
  `E_MANIFEST_SCHEMA`. `kMaxPayloadsV2` is a separate constant, so the schema 1 limit cannot grow by
  accident.
- `src/core/manifest.cpp`: schema 2 alone accepts the wide set's own tag, `patch-<revision>-r<N>`,
  for `patch.url` and `patch.fallback.url`. Schema 1 accepts only the bare `patch-<revision>`, so an
  old launcher cannot resolve a wide archive even if it reads the document.
- `src/core/feed.cpp`: `manifest-<localRevision>-v2.json` is requested first even when the latest
  schema 1 manifest already names the local revision, and a 404/410 there falls back to that latest
  document and then to `manifest-<localRevision>.json`. That is what makes a same-revision wide
  release reachable; 0.1.9 and 0.1.10 keep their short-circuit and never ask.
- `src/core/zip.cpp`: the ZIP reader accepts 1..64 entries instead of 1..16, and the error text follows.
- `src/core/installer.cpp`: the install plan takes its payload limit from the document it was built
  from, so a 32-file schema 2 plan is accepted and a 32-file schema 1 document is still
  `E_MANIFEST_SCHEMA`.
- Previous version: before the journal and before the first game write, the translation version on
  disk is copied to `%LOCALAPPDATA%\BLUEWARD\originals\prev\<version>\<basename>` and verified
  against the identity `install.json` recorded. `install.json` gains the `previous` block;
  `Вернуть предыдущую версию` re-hashes the snapshot and every target, journals the swap like an
  install and reports `E_PREVIOUS_SNAPSHOT`, `E_PREVIOUS_TARGET` or `E_GAME_RUNNING` without writing.
  At most two snapshots stay on disk.
- `tests/old/` holds the 0.1.9 `manifest.cpp`, `feed.cpp` and their headers, copied verbatim from tag
  `launcher-v0.1.9`. `tests/test_legacy.cpp` builds them into `blueward_legacy_tests.exe` and runs
  the same document bytes through the old parser and the old feed; `build.cmd` runs both binaries.
- Version `0.1.11` in `src/core/version.h` and `CMakeLists.txt`; the User-Agent and the README
  follow the constant.

## Compatibility

The launcher itself installs from every document it could install before: schema 1 keeps its exact
keys and its 5..16 window, and the schema 1 feed is unchanged. A schema 2 document above 16 payloads
is installed by 0.1.11 and newer only. 0.1.9 and 0.1.10 refuse a 17th payload with
`E_MANIFEST_SCHEMA` before they read the launcher block, which is why the publisher writes a wide set
only as schema 2 on its own `patch-<revision>-r<N>` tag; those clients keep the 15-file schema 1
release and update themselves to 0.1.11 first.

`tests/test_feed.cpp` covers the v2-first order and the fallback, `tests/test_manifest.cpp` the
29/32/64 windows and the suffixed tag, `tests/test_zip.cpp` the 29/64-entry archives and the 65th
entry, `tests/test_installer.cpp` the 29-file plan, and `tests/test_legacy.cpp` the 0.1.9 parser and
feed on the same bytes.

## Test result

- `build\blueward_tests.exe`: 2046 checks, 0 failed.
- `build\blueward_legacy_tests.exe`: 51 checks, 0 failed.
- CTest names `core` and `legacy` run the same two binaries.

Both run headless in `%TEMP%\blueward-tests-<pid>-<n>` with a loopback HTTP server and a synthetic
`AZUPRO_JP` tree; neither opens or writes the installed game.

## Artifact

Local build from this tree with the background clip, not published:

| File | Size | SHA-256 |
| --- | ---: | --- |
| `dist\BLUEWARD.exe` | 5,471,232 | `6B34C2038190DBAE742951A613033406B1661FFFD7BA1ABEE984832C9AEB96B6` |

The 0.1.10 artifact was 5,417,472 bytes. This build is warning-free with `/W4 /permissive- /utf-8`,
keeps the static CRT and has no `d3dcompiler_*.dll` dependency. A source-only build without the clip
is smaller and has a different hash; the PE timestamp is not reproducible.

## Not verified

- A live 0.1.9 or 0.1.10 binary updating itself to 0.1.11 from the real feed. The parser and the
  feed are the 0.1.9 originals, but the download, UAC handoff and restart are current code.
- A 32-payload archive applied to the live game. The plan, the extraction and the delta apply are
  tested on synthetic trees; the backup/rollback transaction has not run on a wide set.
- The previous-version action on the live tree: it has no second translation version yet, so
  snapshot creation, rotation and rollback have run on synthetic versions only.
