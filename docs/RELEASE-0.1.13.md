[English](RELEASE-0.1.13.md) · [Русский](RELEASE-0.1.13.ru.md)

# BLUEWARD 0.1.13

BLUEWARD 0.1.13 stops treating an already installed patch as a corrupted game. Gate B now
classifies every target as `before`, `after`, `previous` or `unknown`: a target that already
carries this patch's output is skipped, a mix repairs only the pristine files, and a target that
belongs to another translation stops the job with a sentence naming the file and asking for
`Вернуть оригинал`. It also adds an optional loopback feed for acceptance tests.

> Status: built from this tree, **not published**. No tag, release or asset was created.

## What changed

- `src/core/installer.cpp`: `CheckBefore` now computes one `TargetState` per plan file. `After` is
  the exact `size`/`sha256` of this patch, `Before` is the vanilla identity (or the supported
  managed update over the installed translation with a valid `.apbak`), `Previous` matches a
  translation recorded in `install.json`'s `files` or `previous` block, and everything else is
  `Unknown`. The old raw size/hash mismatch text is replaced by
  `Сначала верните оригинал: <file> изменён другим переводом…` or
  `Файл <file> изменён неизвестным образом. Сначала верните оригинал…`.
- `src/core/installer.cpp`: all targets `After` → `GateResult::AlreadyInstalled` and the success
  line `Перевод уже установлен`. This no longer requires `install.json` or its originals, so a
  repeated «Обновить перевод» after the state folder was wiped is a no-op, not a SHA error.
- `src/core/installer.cpp`: a mixed tree writes only the `Before` targets. `After` targets get no
  new backup, keep an existing vanilla original when one is present, and are marked
  `already_installed` in the journal so a rollback leaves them alone. `Unknown` and `Previous`
  targets are never overwritten and nothing is written before the gate passes.
- `src/app/app.cpp`: the preflight reports the same three outcomes as the installer, so the UI no
  longer downloads an archive or fails with a generic SHA message for an already installed tree.
- `src/core/config.cpp`, `src/core/manifest.cpp`, `src/core/feed.cpp`: `config.json` gains
  `feed_url`. Empty means the canonical GitHub latest manifest; a loopback URL ending in
  `/manifest.json` is accepted for local acceptance tests. The per-revision and v2 URLs are derived
  from that base, and a schema-2 manifest may name its `patch.url` and `patch.fallback.url` on the
  same loopback host. Every other host is still refused.
- `test-feed/` (local, gitignored): r19 manifests rewritten to `http://127.0.0.1:8765/`, a stdlib
  server with `Content-Length` and `Range`, `config.test.json` and the run instructions.
- `src/core/version.h`, `CMakeLists.txt`: `0.1.13`; the User-Agent and the README follow.

## Compatibility

The manifest format, the archive format and the target list are unchanged. `feed_url` is optional
and an empty value preserves the 0.1.12 behaviour. An unknown file still fails Gate B; the
difference is the message and the explicit restore step, not a relaxed check.

## Test result

- `build\blueward_tests.exe`: 2547 checks, 0 failed.
- `build\blueward_legacy_tests.exe`: 51 checks, 0 failed.
- `ctest`: `core` and `legacy` pass.

The new installer cases cover all-after with and without `install.json`, all-after with the
originals deleted, a mixed before/after tree with a successful restore, an unknown hash, a
`previous`-version hash, and the exact two user-facing sentences. `test_manifest.cpp` parses a
schema-2 document whose archives are on loopback and derives v2 siblings from a loopback base;
`test_config.cpp` round-trips `feed_url`.

## Artifact

Local build from this tree with the background clip, not published:

| File | Size | SHA-256 |
| --- | ---: | --- |
| `dist\BLUEWARD.exe` | 5,489,152 | `BEB053786FA106C9160176685B5ADAD73AD1FED53CFFF7AF941F6F6DAD96B1D4` |

The build is warning-free with `/W4 /permissive- /utf-8`, keeps the static CRT and has no
`d3dcompiler_*.dll` dependency. A source-only build without the clip is smaller and has a different
hash; the PE timestamp is not reproducible.

## Not verified

- A live install or restore on the installed game. Every installer test runs on a synthetic tree
  under `%TEMP%`; the game was not opened or written.
- The r19 delta applied to the real 3330236 client. The local feed, the 39-file manifest, both
  archive sizes and SHA-256 values, and the delta round-trip through `accept_r19.py` were verified;
  the game transaction was not.
- A 0.1.12 → 0.1.13 self-update from the public feed, because nothing was published.
- The manual UI pass at 100/125/150 % DPI and the real `Вернуть оригинал` → `Обновить перевод`
  sequence for a user who already has r18.
