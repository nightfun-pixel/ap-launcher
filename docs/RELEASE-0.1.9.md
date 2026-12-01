[English](RELEASE-0.1.9.md) · [Русский](RELEASE-0.1.9.ru.md)

# BLUEWARD 0.1.9

BLUEWARD 0.1.9 adds the official launcher. One button on the main page finds the installed Yostar
launcher, rewrites its Japanese interface into Russian inside `resources\app.asar`, and puts the
original back on request. The same build completes the Russian translation of the launcher's news
block, whose tab labels and headlines are server data rather than vue-i18n strings.

## What changed

- A new main-page row `Лаунчер Yostar` and a button next to the game actions:
  `Перевести лаунчер` / `Вернуть лаунчер`. Detection tries the game folder's parent and
  grandparent, `%ProgramFiles%`, and `<drive>:\YostarGames\AZUPRO_JP_Gamelauncher`,
  `<drive>:\Games\YostarGames\AZUPRO_JP_Gamelauncher` and `<drive>:\AZUPRO_JP_Gamelauncher` on every
  fixed drive. The folder is accepted only when `AZUPRO_JP_Gamelauncher.exe` and
  `resources\app.asar` are both present.
- A native asar reader and writer (`src/core/asar.cpp`) parses the archive header, lists its 5,000+
  entries, reads one file, and rebuilds the archive with replaced entries and recomputed offsets.
  No Node.js, no helper executable, no temporary extraction of the whole archive.
- The translation pack is embedded as `RT_RCDATA` 110-112: `ru-pack.json`, `btn_start_ru.png` and
  `btn_start_h_ru.png`. It is generated from the launcher-ru sources by
  `launcher-ru/tools/build-pack.js`, so the button and the Node patcher always carry the same text.
- The patch rewrites the 104 vue-i18n messages of the `ja` block, the locale line, the tray labels
  and tooltip, the `<title>` of both pages, the site-button CSS overlay, both start-button PNGs and
  the news block. Every one of the 104 source strings must match the pack exactly; a single
  mismatch stops the job with `E_LAUNCHER_VERSION` before anything is written.
- The news block is server content: `最新情報` / `お知らせ` / `ニュース` and the published headlines
  are translated through a lookup appended to the renderer chunk. An unknown headline is returned
  unchanged, so a new announcement shows in Japanese and the launcher keeps working.
- Originals live in `%LOCALAPPDATA%\BLUEWARD\launcher\originals\app.asar`, described by
  `%LOCALAPPDATA%\BLUEWARD\launcher\state.json` (schema 1: install dir, launcher version, both
  SHA-256 values, size, write time, pack id, origin). Restore verifies the SHA-256 and swaps the file
  atomically.
- A launcher translated by the Node patcher has no BLUEWARD state. The button then re-applies the
  pack from `<resources>\app.asar.bak`, which launcher-ru keeps as the untouched original, and the
  state records `origin: sibling-bak`.
- `--launcher-patch` and `--launcher-restore` are development checks next to `--shoot`: they run the
  same core calls without the window and write the result to `launcher.log`.
- Version `0.1.9` in `src/core/version.h` and `CMakeLists.txt`; the User-Agent follows the constant.

## Artifact

The release binary was rebuilt cleanly from this tree. The PE timestamp is not reproducible, so the
published hash is the one below.

| File | Size | SHA-256 |
| --- | ---: | --- |
| `dist\BLUEWARD.exe` | 5,318,144 | `08e1ffc2541cbe483b0955a066ace8d45eae8a2efe2b45a537bec6c51e70e058` |

File version resource: `0.1.9` (FileVersion and ProductVersion).

## Upgrade

The manifest schema and the patch archive layout are unchanged, so the same `manifest.json` and
`manifest-<revision>.json` work. 0.1.2 and newer self-update to 0.1.9 once it is published to the
Latest release; 0.1.1 and older still need one manual download. The launcher pack is compiled into
the executable, so a pack update is a BLUEWARD release, not a manifest change.

## Verification

| Check | Result |
| --- | --- |
| `build.cmd` (clean Release build, then `blueward_tests.exe`) | 1423 checks, 0 failed |
| `ctest --test-dir build --output-on-failure` | `core` passed |
| Synthetic launcher archive (patch, re-patch, restore, adoption, wrong version, foreign archive, missing news anchors) | `tests/test_launcher_patch.cpp` |
| Real 1.8.1 archive (71,799,908 bytes, SHA-256 `4f0130…`), patched in a temp copy | 6,134 entries, 104 messages, news map; the archive opens with `@electron/asar` |
| Restore of the same copy | byte-identical to the original (`4f0130…`) |
| Rendered sandbox copy of the launcher | tabs `Обновления` / `Объявления` / `Новости`, headlines in Russian |

The live launcher was not modified by this build: it was running as `requireAdministrator` during
the work, and BLUEWARD (asInvoker) refuses to write while the launcher runs.

## Limitations

- The pack describes launcher `1.8.1`. A different build fails closed with `E_LAUNCHER_VERSION`
  instead of producing a half-translated archive.
- News headlines are a dictionary. A new announcement stays in Japanese until `news.json` and the
  embedded pack are regenerated in a later release.
- The official launcher manifest is `requireAdministrator`; BLUEWARD cannot stop it and returns
  `Закройте официальный лаунчер` while it runs. Closing it from the tray is the user's action.
- The translation of a replaced file drops its `asar` integrity block. The 1.8.1 launcher has the
  `EnableEmbeddedAsarIntegrityValidation` fuse off, so nothing validates those hashes at startup; a
  future launcher that turns the fuse on would reject a patched archive.
- Nothing is signed. SmartScreen warns on the first run of the downloaded executable.
- The button is not covered by a real-game acceptance run in this release; the checks above used the
  real archive in a temporary folder and a copied launcher.
