[English](RELEASE-0.1.10.md) · [Русский](RELEASE-0.1.10.ru.md)

# BLUEWARD 0.1.10

BLUEWARD 0.1.10 adds delta updates. A patch release may now ship a zstd `--patch-from` archive
instead of the full STORED ZIP (372.8 MB for the r14 set, 71.4 MB as a delta), and the launcher
rebuilds each target from the vanilla file already on disk. The schema-1 feed is untouched, so
0.1.9 and older keep installing full archives from the same `manifest.json` and
`manifest-<rev>.json`.

> Status: published as `launcher-v0.1.10` on 2026-12-01T23:23Z and Latest; the release carries
> `BLUEWARD.exe`, `manifest.json` and `manifest-3299062.json`.

## What changed

- `src/core/manifest.cpp` parses schema 2 beside schema 1. Schema 1 keeps exactly its seven patch
  keys and six file keys; a schema-1 document with any extra key is still refused. Schema 2 adds
  `mode`, `fallback` and an optional per-file `delta` block, and rejects an unknown codec or frame
  version with `E_DELTA_CODEC`.
- `src/core/delta.cpp` applies a zstd patch: the base is read whole, verified against
  `before_sha256`, used as the frame dictionary, and the result is streamed to
  `<target>.blueward-new`. The output must match the manifest size and SHA-256; the decoder is
  limited to a 256 MiB window and a 512 MiB base, and a frame asking for more is refused.
- `src/core/feed.cpp` asks for `manifest-<localRevision>-v2.json` first and falls back to the
  existing `manifest-<localRevision>.json` on 404/410. Two misses are still the normal no-patch
  state; a malformed v2 document is an error, not a silent downgrade.
- `src/core/installer.cpp` installs each file whole or as a delta from the same archive, re-hashes
  the base at commit time, and keeps the existing backup, journal, `ReplaceFileW` and rollback
  transaction. When `install.json` shows a managed re-install (the disk holds the previous
  translation's output), the plan switches to `patch.fallback` before the download; a base that
  changes later fails with `E_DELTA_BASE` and writes nothing.
- `third_party/zstd/zstddeclib.c` is the zstd 1.5.7 single-file decoder (BSD-3), decoder-only,
  compiled into `blueward_core`. The delta archive itself stays a regular STORED/deflate ZIP.
- Version `0.1.10` in `src/core/version.h` and `CMakeLists.txt`; the User-Agent follows the
  constant.

## Manifest contract (schema 2)

| Level | Keys |
| --- | --- |
| document | `schema` = `2`, `launcher`, `patch` |
| `launcher` | `version`, `url`, `sha256`, `size` |
| `patch` | `version`, `game_version`, `resource_revision`, `mode` = `"delta"`, `url`, `sha256`, `size`, `fallback`, `files` |
| `fallback` | `url`, `sha256`, `size` |
| `files[]` | `source`, `target`, `before_sha256`, `before_size`, `sha256`, `size`, optional `delta` |
| `delta` | `codec` = `"zstd-patch"`, `frame` = `1`, `sha256`, `size` |

`patch.url` is `releases/download/patch-<rev>/patch-<rev>-delta.zip`; `fallback.url` is the full
`patch-<rev>.zip` from the same tag. Each archive entry is named by `source`. `delta.sha256` and
`delta.size` identify the extracted frame, `sha256` and `size` the patched target. Every URL,
size, hash, source, target and payload-count rule of schema 1 still applies.

## Flow

Gate B checks all targets against `before_*` before the download. The selected archive is verified
by size and SHA-256, each entry is extracted and checked (CRC, then `delta.*` or the full payload),
and the base is re-hashed at commit time. A delta entry decodes into `<target>.blueward-new`, is
verified, and only then goes through the existing atomic replace; backup, journal and rollback are
unchanged.

## Artifact

Published as `launcher-v0.1.10` on 2026-12-01T23:23Z, Latest:

| File | Size | SHA-256 |
| --- | ---: | --- |
| `BLUEWARD.exe` | 5,417,472 | `3CF0D4A0409EA4A2E24492A9C8840BEA75D4D39FBD9583C8E24FFDA7219190E1` |
| `manifest.json` | 2,562 | `7181FB1F4E95213E129EA9E76632AF27BBAEFA2F2F1911888C56E83DF206A99B` |
| `manifest-3299062.json` | 6,416 | `624FDC80B4DEDD4A745FB85F0B056E1DE6A4ABBB84A09ED7954500BF1F31A296` |

The artifact built while this note was written was 5,408,256 bytes; the published release build is
5,417,472 bytes, and the hash above is the one to compare against. The 0.1.9 artifact was 5,318,144
bytes. File version resource: `0.1.10`.

## Upgrade

The schema-1 documents do not change. 0.1.2 and newer self-update to 0.1.10 once it is published to
the Latest release; the delta path is used only when `manifest-<rev>-v2.json` exists, and an older
launcher simply ignores it. A managed re-install (0.1.9 output on disk) downloads the full
`patch.fallback` archive.

## Verification

| Check | Result |
| --- | --- |
| `build.cmd` (clean Release build, then `blueward_tests.exe`) | 1686 checks, 0 failed |
| `ctest --test-dir build --output-on-failure` | `core` passed |
| Schema-2 parse, unknown codec/frame, delta size bounds, schema-1 strictness | `tests/test_manifest.cpp` |
| zstd round trip on a frame produced by the zstd 1.5.7 CLI, wrong base/hash/size, truncated and padded frames, 256 MiB window limit | `tests/test_delta.cpp` with `tests/fixtures/delta-*.{bin,zst}` |
| Delta install, rollback, unpack identity, fallback archive, managed switch | `tests/test_installer.cpp` |
| v2-first feed order, 404 fallback, malformed v2 refusal | `tests/test_feed.cpp` |

## Limitations

- The measured 71.4 MB delta set has not been downloaded or applied to the live 3273853 tree. Only
  a committed 100-byte frame against a 33 KB base and synthetic delta installs are automated.
- The managed path always takes the full fallback archive; it does not build a delta against a
  previous translation output.
- The window bound is 256 MiB, not the 128 MiB originally assumed: zstd's `--patch-from` sets
  `windowLog = highbit64(targetSize) + 1`, so the 130 MiB `vstring.bytes` frame is written as a
  256 MiB single-segment window. A 128 MiB cap would reject the largest real frame; 256 MiB is the
  smallest power of two that admits it.
- The 256 MiB window and 512 MiB base limits are enforced in code, but peak memory on a
  low-memory machine is not measured.
- Nothing is signed. SmartScreen warns on the first run of the downloaded executable.
- No schema-2 document or delta archive is published by this work; publishing is a separate,
  owner-approved step.
