[English](RELEASE-0.1.7.md) · [Русский](RELEASE-0.1.7.ru.md)

# BLUEWARD 0.1.7

BLUEWARD 0.1.7 fixes resource-revision detection for the 3283940 game update. It does not touch the
game files, the patch layout or the feed.

## What changed

- `DeltaCandidates` (`src/core/gamepath.cpp`) accepts several manifests per package instead of
  requiring exactly one. The game writes the new manifest beside the superseded one and deletes it
  later; the 3283940 update left both `0release_raw_base_package_3273853.bytes` and
  `..._3283940.bytes` in `.res\raw_base_package\ManifestFiles`, which made the old `files.size() != 1`
  check reject the whole tree and the UI report `Ресурсы неизвестна`.
- The highest valid revision per package wins, and the builtin/delta precedence is unchanged: the
  highest revision across all candidates is reported, and an equal revision from both roots still
  reports `Builtin`.
- Every delta candidate is validated before it can contribute a revision:
  - the file name must be `0release_<package>_<digits>.bytes` with `<digits>` at most 12 characters
    and the package equal to the directory that holds it;
  - the `.hash` sibling must exist, be exactly 32 hex characters, and equal the MD5 of the `.bytes`;
  - the `.bytes` must start with the YooAsset header (`OOY\0` magic, a numeric file version) whose
    package and revision strings repeat the file name. The version string is checked for shape, not
    pinned to `2.3.1`, so a YooAsset bump does not make every manifest unrecognised.
  A candidate that fails any check still refuses the whole tree, so a half-written manifest cannot
  promote a made-up revision.
- `FilesWithPattern` scans up to 64 entries per package (it stopped at three before), and a package
  that reaches 64 manifests is refused rather than silently truncated.
- New MD5 helpers in `src/core/sha256.cpp` (`Md5String`, `Md5File`) through CNG BCrypt, streamed in
  1 MiB chunks like the existing SHA-256 path.
- `kMaxEntries` in `src/core/zip.cpp` is 16 instead of 6, so the ten-payload r7/r8 archives open; the
  count check now reads `the archive must have 1 to 16 entries`.
- The primary button carries one action word — `Установить перевод`, `Обновить перевод` or
  `Переустановить перевод` — instead of the compound `Установить / Обновить перевод`, which was
  clipped in the half-width column of the 480 px card.
- Version `0.1.7` in `src/core/version.h` and `CMakeLists.txt`; the User-Agent string follows the
  constant.

The `.hash` check costs one sequential read of every package manifest. On the installed 3283940
tree that is about 60 MB, measured at 105–106 ms per detection on this machine; the probe below
prints its own timing.

## Artifact

`launcher-v0.1.7` is the Latest release. `manifest.json` and `manifest-3273853.json` were regenerated
with the 0.1.7 launcher block; `manifest-3283940.json` is the r8 manifest, unchanged.

| File | Size | SHA-256 |
| --- | ---: | --- |
| `BLUEWARD.exe` | 5,103,616 | `6c220632325647ec618aca23202569b20f234b5551b560c61710a7c59e63d74f` |
| `manifest.json` | 2,560 | `56bc7e51ea5a6cb8ac7a8d3ddafd6bb9de4c168eea95b4c80e39f57bb0e87c03` |
| `manifest-3273853.json` | 4,499 | `0445cd36e9bce6640c85a3f92c36a8d8934e93638300390017e063635fed25e1` |
| `manifest-3283940.json` | 4,501 | `764a4155a76becdb071f71fcdcbc1e9a8245eb8d5216c5f9ed675aec0be0745e` |

File version resource: `0.1.7`. `manifest.json` keeps the 3219598 compatibility patch block with the
r1 URL, `manifest-3273853.json` keeps the r7 patch block, and `manifest-3283940.json` selects r8.

## Upgrade

0.1.2 and newer self-update to 0.1.7 from the Latest release. 0.1.1 and older still need one manual
download. Nothing in this build changes the installed payloads.

## Verification

| Check | Result |
| --- | --- |
| `build.cmd` (clean Release build, then `blueward_tests.exe`) | 1087 checks, 0 failed |
| `ctest --test-dir build --output-on-failure` | `core` passed, 1/1 |
| Revision detection against the installed 3283940 client (read-only probe, no window) | `3283940`, `Delta`, five packages |
| MD5 vectors (`""`, `"abc"`, a 3 MiB file) | match the published digests |

The 19 cases from `game-inspect/revision-3283940/REPORT.md` section 4.5 are in
`tests/test_gamepath.cpp` as R-01…R-19, plus a second `.hash` case for a swapped sibling and a case
pinning the unpinned YooAsset version check. They cover the live tree, the stale lower revision that
caused the bug, three manifests in one package, a builtin/delta tie, a mixed delta set, empty and
non-numeric revisions, a manifest of the wrong package, a missing or malformed `.hash`, a wrong
magic, a header that disagrees with the file name, a 13-digit revision, an empty delta root, a
missing game marker and the 64-entry cap.

## Limitations

- Only the manifest header is parsed. The client's serializer differs from stock YooAsset after the
  package note, so the body (asset and bundle records) is not read and cannot be validated here.
- The rejection rule is deliberately strict: any manifest in a package that fails its name, `.hash`
  or header check makes the revision unknown. A complete update always passes; a partially written
  one reports "unknown" instead of guessing, which is the intended failure mode.
- The probe that confirmed the installed game is a throwaway program outside the repository, not a
  shipped command-line mode and not part of the test suite.
- Moving `.apbak` backups out of the game tree (the 29.11 update deleted three of them with their
  targets) is designed but not implemented. See section 5 of
  `game-inspect/launcher-0.1.7/REPORT.md`.
