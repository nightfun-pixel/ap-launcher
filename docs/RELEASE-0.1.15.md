[English](RELEASE-0.1.15.md) · [Русский](RELEASE-0.1.15.ru.md)

# BLUEWARD 0.1.15

0.1.15 is the compatibility hotfix for the repair release. 0.1.14 published `patch.repair` inside
`manifest-3330236-v2.json`; 0.1.13 rejects any schema-2 document with that extra key
(`E_MANIFEST_SCHEMA`), so the shared feed stopped working for every 0.1.13 user. 0.1.15 keeps the
published v2 clean and derives the repair pack from data 0.1.13 already accepts.

> Status: source complete; publication follows the checks below.

## What changed

- `src/core/feed.cpp`: for a schema-2 patch, if `patch.repair` is absent, the launcher builds one
  repair entry per `patch.files[]` payload. The source, `before_sha256` and `before_size` are the
  payload's own identity; the URL is the canonical
  `releases/download/repair-<revision>/<source>` asset. An explicit `repair` array still wins.
- `src/core/manifest.cpp`, `src/core/manifest.h`: `IsAllowedRepairUrl` also accepts a `.hash`
  asset, because `delta-manifest.hash` is a real `patch.files[]` payload and the repair pack
  contains it.
- The published `manifest-3330236-v2.json` has no `repair` key. 0.1.13 and 0.1.14 parse it and can
  update; 0.1.15 shows «Скачать оригинал» because the repair entries are synthesized locally.
- `src/core/version.h`, `CMakeLists.txt`, README, FACTS and the target mapping: version `0.1.15`,
  artifact size and hash.

## Compatibility

The v2 document keeps exactly the keys 0.1.13 expects:
`version, game_version, resource_revision, mode, url, sha256, size, fallback, files`. The repair
release `repair-3330236` is unchanged: 39 before-identity assets, 502,019,680 bytes, plus
`repair.json`. 0.1.13 users still see `E_VERSION_BEFORE`; after updating to 0.1.15 the same file is
`E_VERSION_BEFORE_REPAIRABLE` and the repair button downloads the pristine bytes.

0.1.14 cannot repair from a clean v2 (it requires the explicit array), so 0.1.15 is the release
that carries the repair action for the public feed. 0.1.14 users update to 0.1.15 through the same
schema-1 launcher block.

## Test result

- `build\blueward_tests.exe`: 2983 checks, 0 failed.
- `build\blueward_legacy_tests.exe`: 51 checks, 0 failed.
- `ctest --test-dir build`: 2/2 passed.
- `studio/tools/docs_facts.py --check --check-dist`: OK.

The new feed test serves a clean delta v2, checks that every repair entry repeats the payload's
before identity and names the canonical `repair-<revision>` asset, and that the schema-1 fallback
stays repair-free. The manifest test pins the `.hash` repair asset name.

## Artifact

| File | Size | SHA-256 |
| --- | ---: | --- |
| `dist\BLUEWARD.exe` | 5,525,504 | `63A08B49CA7D5A13CA7A5BA682695A53709E688AC34C6724702CCB03983BD606` |

The PE timestamp is not reproducible; the published hash is the one recorded here and in
`launcher-v0.1.15`.
