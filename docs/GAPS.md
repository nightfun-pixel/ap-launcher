[English](GAPS.md) · [Русский](GAPS.ru.md)

# Test gaps

The test matrix uses T-001…T-139 case numbers; the delta path adds D-01…D-03, the previous-version path P-01…P-04 and the old-launcher path O-01…O-03. The CTest suite (`build\blueward_tests.exe`, 2952 checks at the time of this edit) automates the mechanical part. A second binary, `build\blueward_legacy_tests.exe` (51 checks), compiles the real 0.1.9 parser and feed from `tests/old/` and checks what an installed launcher does with today's documents. This page lists what neither automates, so a green run is not read as full coverage.

## Covered headlessly

| Area | Test IDs (partial where noted) |
| --- | --- |
| Source scan: no GitHub API host, no compiled revision | T-002 |
| Config, Telegram, log rotation/format | T-013, T-014, T-016 |
| Page models and exact UI states | T-019, T-020 (model only), T-021 (model only) |
| Game discovery, path rejection, version detection, builtin/delta revision selection | T-024, T-025, T-026, T-027, T-029, T-030 |
| Latest/fallback manifest selection, 404 no-patch state, independent launcher update | T-017 (feed), T-032 (model) |
| Manifest schema, limits, targets, hashes, canonical URLs | T-035, T-036, T-037, T-038, T-039, T-040, T-041 |
| Delta manifest schema 2, unknown codec/frame, delta size bounds, v2-first feed order | D-01 (manifest and feed) |
| Old-launcher compatibility: the 0.1.9 parser and feed on the 15-file r14 document, the 32-file schema 1 refusal, the 32-file schema 2 acceptance, and a loopback feed that never serves a v2 document to an old client | O-01, O-02 |
| The wide schema 2 window: 29, 32 and 64 parse, 65 is refused; a 29-file install plan holds every file | D-01, O-03 |
| ZIP entry window: a 29-entry and a 64-entry archive extract completely, 65 is `E_ZIP_COUNT` | T-080 |
| Prefab auto-sizing: 813 components in 22 bundles move only `m_enableAutoSizing`, `m_fontSizeMin` and `m_fontSizeMax`; every other object keeps its bytes, and every changed pack gets a manifest patch | G-01 (typetree) |
| zstd round trip, base/hash/size failures, truncated and padded frames, 256 MiB window limit | D-01 (fixtures) |
| Delta install, rollback, unpack identity, fallback archive and managed switch | D-02 (synthetic) |
| HTTP loopback, URL allowlist, redirect refusal, truncated body | T-043 (partial), T-045 (partial), T-046 (partial), T-052 (UA and encoding only) |
| Resumable download, 206/200/416, hash deletion | T-055, T-056 |
| Gate A, Gate B and exact gate text, managed reinstall | T-065, T-066, T-067, T-068, T-070, T-071, T-072, T-073 (partial) |
| ZIP container, traversal, extraction, payload identity | T-079, T-080, T-081, T-082, T-083, T-084, T-086, T-087 |
| Process refusal, install, rollback, install state | T-090, T-091, T-094 (partial), T-096, T-099, T-102, T-103 |
| Restore, idempotence, partial retry, running refusal | T-108, T-109, T-111, T-112, T-113 |
| Previous-version snapshot over a managed install, restore round-trip and undo, rotation with three versions, size and SHA-256 refusal, running refusal, mid-swap rollback | P-01 (synthetic) |
| Self-update versioning, handoff, rollback, cleanup, missing-current-exe fallback | T-117, T-121, T-122, T-123 (partial), R-02 (synthetic callback) |
| Unknown-file repair: repairable gate text/code, pristine `.apbak` identity, download/size/hash/write codes, cancel, locked target, repair-then-install | R-01 (loopback and synthetic tree) |
| `patch.repair` schema 1/2 validation and the schema 1/schema 2 launcher block pair | R-03 (parser, publisher functions and fake `gh`) |
| Repair-pack completeness: 39/39 sources, subset, duplicate, extra, 404, size and hash mismatch all refuse with `E_REPAIR_PACK` before upload; a v2 without repair needs no pack | R-04 (fake `gh` and real loopback HTTP) |
| SHA-256 vectors and progress | T-131 |

## Not automated

| Test IDs | What is missing | Why |
| --- | --- | --- |
| T-001, T-003, T-005 | PE headers, imports, resource sizes, `strings` scans | Run by the release checklist against `dist\BLUEWARD.exe`; not part of CTest. Verified for this build: PE32+ GUI x64, static CRT, `RT_RCDATA` 101 = 4,128,422 bytes, version block correct, zero banned strings. |
| T-004 | Icon visual review | Visual; the icon has 16/24/32/48/64/128/256 px, all 32 bpp. |
| T-006, T-007, T-008, T-009, T-018 | Video loop/audio, gradient fallback, DPI, keyboard focus, window drag | Need a desktop session; see the manual protocol. |
| T-010, T-012, T-028 | Telegram launch, asset provenance review, folder picker | Desktop actions. |
| T-011 | Full message-catalog iteration | The gate strings are tested exactly; the rest of the catalog is reviewed by reading `src/core/messages.h`. |
| T-015 | Registry-write monitoring | Instrumentation only. The code calls no registry API. |
| T-017, T-092 | Second-instance activation and per-game mutex contention | Unit test covers the named mutex; the UI activation and 30 s wait need two real processes. |
| T-022 | Process watcher updating the idle UI | The process probe is tested; the polling UI is manual. |
| T-023, T-119, T-120 | Real UAC, elevated/non-elevated fixtures | The `asInvoker` read path is tested; a `requireAdministrator` fixture and real tokens are manual. |
| T-031, T-032, T-033, T-034 | Revision display on the real tree, game-version preflight, installed status, read-only idempotence | Partially covered by models and synthetic trees; the real tree is at delta 3273853 and the r3 manifest is published, but the in-game acceptance run is still manual. |
| T-042, T-044 | Manifest revision code path, manifest SHA-256 in `install.json` | Revisions 3075915, 3219598 and 3273853 are accepted as data; the state file carries `manifest_sha256`, but no test asserts the saved value yet. |
| T-047, T-051 | TLS negative matrix, connect/body stall timeouts | Would need a TLS loopback with generated certificates and a stalling server; WinHTTP keeps validation on. |
| T-048, T-049, T-050 | Five-hop chain, loop detection, 429/503 `Retry-After`, 5xx retry counts | Redirect allowlist/refusal is tested; retries exist but are not exercised by a status-sequence server except the loopback cases. |
| T-053, T-054, T-057 | Exact 256 KiB manifest cap, launcher/archive caps, lying `Content-Length` | Streaming caps are implemented; the tests cover a truncated body but not every boundary. |
| T-058, T-125 | Capture-proxy host/path audit | Instrumentation only. |
| T-059, T-060, T-061, T-062, T-063, T-064, T-069, T-074, T-075 | Exact/fallback/ambiguity combinations, reparse fixtures, post-download recheck, full zero-write snapshot | The resolver and gate are implemented and partly tested; creating junctions and a deterministic mid-download mutation needs more fixtures. |
| T-076, T-077, T-078, T-085 | One-byte-short/long archive, cancel at 40/90 %, declared-size overrun | Download/verify logic is implemented; boundary and cancel-throttle cases are manual. |
| T-088, T-089 | Staging cleanup and write-path instrumentation | Cleanup is implemented; instrumentation is not. |
| T-093, T-095, T-097, T-098, T-100, T-101 | Disk-space refusal, backup conflict, `ReplaceFileW` failure, locked target, disk-full rollback, incomplete rollback | Not injected by the suite. |
| T-104, T-105, T-106 | Cancel after backup, kill recovery banner, 2 updates/s latency | Manual or a harness with a controllable clock. |
| T-107, T-116 | ACL deny and locked restore | Needs ACL setup and a held handle. |
| T-110, T-114, T-115 | Missing target restore, wrong-GR/corrupt state, reinstall after restore | Implementation exists; only the corrupt-backup and running cases are tested. |
| T-118 | Launcher asset hash/size boundary | The self-update verifies size and SHA-256; a loopback asset test is not in the suite. |
| T-124 | Self-update while busy or with a lower version | The busy guard and version comparison are implemented; the UI path is manual. |
| T-126, T-127, T-128, T-129, T-130 | Shell/process instrumentation, handle audit, reparse fixtures, path fuzzing | Code review and instrumentation, not CTest. |
| T-132, T-133, T-134, T-135, T-136, T-137, T-138, T-139 | Size/line count, startup/CPU/RAM, OS matrix, locale, CI, real-game acceptance, manifest cache | Manual, CI or the real game. |
| D-01 | The real multi-megabyte delta archive (71 MB measured) applied to the live 3273853 tree | Only a committed 100-byte zstd frame against a 33 KB base is automated; a live run needs the game closed, an owner-approved backup and the published delta release. |
| D-02 | Managed re-install switching to `patch.fallback` on a real previous output | The switch is tested against a synthetic `install.json` and full archive; the real 0.1.9 → 0.1.10 state is one data point, not a matrix. |
| D-03 | Peak memory and disk during a 134 MB base patch | The 256 MiB window and 512 MiB base cap are code limits; no runtime measurement or low-memory machine run. |
| R-01 | A live `repair-<revision>` release and a real 100+ MiB pristine payload download | The repair path is exercised over a loopback server with real sockets, size/hash failures and a locked `ReplaceFileW`; the published repair pack and a full-size game payload are not downloaded in the suite. |
| R-02 | Deleting or moving the running launcher image in a real desktop session | The fallback to `BLUEWARD-<version>.exe` is tested with injected handoff callbacks and real files under `%TEMP%`; a real process whose own image is deleted after start is manual. |
| R-03 | A live release whose schema 1 and `manifest-<revision>-v2.json` carry different launcher blocks | The publisher refuses the pair in `check_launcher_blocks_match` and in a fake-`gh` `publish_delta` test, including a wide v2 against Latest `manifest.json`; no real `gh` release is created to prove the refusal end to end. |
| R-04 | A live `repair-<revision>` release with a real 39-asset pack and full-size payloads | Completeness and all refusal codes are tested with a fake `gh` release and a real loopback HTTP server; no real repair release or 100+ MiB download is published by this step. |
| O-01 | A real 0.1.9 or 0.1.10 binary updating itself to 0.1.11 from the live feed | The parser and the feed code are the 0.1.9 originals compiled in `tests/old/`, but the self-update download, UAC handoff and restart are the current code, not the old process. |
| O-02 | A live 0.1.9 client on the r16 revision | Only a loopback feed is used: the old feed is shown the new revision, the missing schema 1 sibling and a v2 document it never requests. The real client with the real feed is the acceptance run. |
| O-03 | A 29-payload delta archive applied to the live game | The plan holds 29 files on a synthetic tree; the download, the zstd apply and the backup/rollback transaction have not run on a wide set. |
| G-01 | Live TMP auto-sizing on the 22 screens | The typetree is byte-exact and the after hashes are re-read, but only the owner's in-game pass shows that the Russian text shrinks inside the box, stays legible and keeps the intended font weight on every screen. |
| P-02 | Real multi-version acceptance: install over a previous translation, roll back, undo, then restore vanilla on the live 3273853 tree | The synthetic suite covers the mechanics; the live tree has no second translation version yet, and the run needs the game closed and an owner-approved backup. |
| P-03 | Kill during a previous-version restore, then `Завершить откат` | The journal and the rollback are the install path, which is exercised by failure injection, but no test kills the process mid-swap. |
| P-04 | Same-size snapshot corruption detected before the click | The action is offered on presence and size only; a full pass over about 234 MB on every UI refresh is not acceptable, so the transaction re-hashes the snapshot and reports `E_PREVIOUS_SNAPSHOT` without writing. |
| L-01…L-06 | Official-launcher patch on a live install: translate, restart, restore, launcher running, launcher updated by Yostar, non-writable folder | The asar writer, pack application, adoption, restore and refusal paths are covered by `tests/test_launcher_patch.cpp` on synthetic archives, and the real 1.8.1 archive was patched and restored byte-identically in a temporary copy. A live install needs the launcher closed, and the official launcher runs as `requireAdministrator`. |

## Old launchers and wide payload sets

Schema 1 keeps the 5..16 window of every launcher ever shipped. 0.1.9 and 0.1.10 refuse a 17th
entry with `E_MANIFEST_SCHEMA` before they read the launcher block, so a wide document there costs
the user the update button as well as the patch. The studio publisher therefore never writes more
than 16 files as schema 1; a 32-payload release travels only in `manifest-<revision>-v2.json`.

The wide set keeps the resource revision and gets its own release tag, `patch-<revision>-r<N>`
(`patch-3299062-r16`). Schema 2 accepts both the bare and the suffixed tag, with
`patch.url` and `patch.fallback.url` under the same tag; schema 1 accepts only the bare one, so the
r14 document keeps resolving to `patch-3299062.zip` and nothing old reaches the wide archive. The
feed asks for `manifest-<revision>-v2.json` first even when the latest schema-1 manifest already
names the local revision — that is what makes a same-revision wide release reachable.

`kMaxPayloads` (16) is the schema 1 limit and must not grow. `kMaxPayloadsV2` (64) is the schema 2
limit, read by 0.1.11 and newer. The ZIP reader's `kMaxEntries` is 64 as well: the r16 archive has
32 entries, and 0.1.9/0.1.10 still stop at 16 with `E_ZIP_COUNT`, which is why the wide archive is
published on its own `patch-<revision>-r<N>` tag that old clients never resolve. The installer plan uses the limit of the document it was built
from, so a 29-file schema 2 plan is accepted while a 29-file schema 1 document is not.

`tests/old/` holds the 0.1.9 `manifest.cpp`, `feed.cpp` and their headers, copied verbatim from tag
`launcher-v0.1.9` with only the include of the copied header changed. `tests/test_legacy.cpp` links
them into a separate executable and runs the same document bytes through the old parser and the old
feed. Do not edit those copies to "fix" a test: if they need a change, the compatibility claim is
false.

The release note for a wide set follows `docs/RELEASE-NOTES-TEMPLATE.md`, which carries the required
compatibility clause.

## Official launcher checks

The button's mechanical part is automated; these still need a person:

| Case | Expected |
| --- | --- |
| L-01 | Launcher open → click `Перевести лаунчер` → `Закройте официальный лаунчер`; `app.asar` unchanged (same size and write time). |
| L-02 | Launcher closed, Japanese install → patch → the row turns `русский перевод`, the launcher starts with Russian UI, tabs and news. |
| L-03 | Patch again → `Перевод лаунчера уже установлен.`, no write. |
| L-04 | `Вернуть лаунчер` → the row turns `японский`, the launcher starts in Japanese; the SHA-256 equals the pre-patch copy. |
| L-05 | Launcher updated by Yostar so `resources\app.asar` changed → the row says `изменён другим инструментом`; patch refuses with a stable code and writes nothing. |
| L-06 | `C:\YostarGames` not writable for the current user → patch reports the write failure, the original archive is untouched. |

## UI feedback checks

The page model, status strings, cancellation flags, retry target and layout rectangles are covered headlessly by `tests/test_pages.cpp` (including 760x660, 900x660 and 1100x820). These still need a desktop:

| Case | Expected |
| --- | --- |
| U-01 | Click `Обновить перевод`, `Вернуть оригинал`, `Вернуть лаунчер` or `Обновить BLUEWARD` → the status line changes on the same click, the action grid is replaced by one `Отмена`, enabled for install and self-update and disabled for restore and launcher patch. |
| U-02 | Disable the network and click `Обновить перевод` → the error card is fully readable above the buttons at 100 %, 125 % and 150 % DPI and at the 760x660 minimum; `Показать полностью` shows all of it and `Скопировать ошибку`/Ctrl+C puts the code, text and log path on the clipboard. |
| U-03 | With that error, `Повторить` repeats the install (not a different action); after a successful install the line reads `Готово: перевод <version> установлен · <date> <time> UTC` and `Играть` is enabled. |
| U-04 | Enter activates the focused button, Tab/Shift+Tab moves focus, Esc cancels an install or self-update, does nothing during restore or launcher patch, and the window title carries the current status or error for a screen reader. |

## Hosting

The repository and its releases are public; anonymous requests for `manifest.json`, `manifest-3273853.json` and `BLUEWARD.exe` return HTTP 200. GitHub serves release assets through `release-assets.githubusercontent.com`; 0.1.2 follows that redirect, while 0.1.1 and older reject it and must be replaced manually once.

## Real-client gaps

- A clean install whose game has never finished downloading resources carries the builtin `3075915` markers only. The player report of 2026-12-02 (client 1.0.2, in-game `3075915.3299062.3299062.3299062.3299062`, while BLUEWARD 0.1.9 showed `3075915` and `патч не выпущен`) is reproduced by a synthetic tree whose manifests sit in `StreamingAssets\.res\<pkg>\ManifestFiles`: 0.1.9 read `.bytes` from `AzurPromiliaJP_Data\.res` only. Both trees and every package are scanned now, `.hash` is optional when the header matches the file name, and a tree without a single delta manifest gets "resources not downloaded yet, launch the game once" instead of "no patch". Verified on synthetic trees and on the local game (delta `3299062`); the player's own tree is not available, so its exact layout is unconfirmed.
- The local game has builtin `3075915` plus delta `3273853`; detection reports `3273853`. `manifest-3273853.json` and `patch-3273853` are published; the in-game install and restore are not yet accepted.
- No schema-2 document or delta archive is published yet. The delta path has only run against the committed zstd fixture and synthetic trees; the measured 71 MB delta set has not been downloaded by the launcher.
- The real 233,942,380-byte archive, GitHub redirect chain and Range support (T-048, T-055, T-076) have not been exercised; only loopback equivalents have.
- The five targets have not been accepted by the running game, and ACE/repair behaviour is unknown. Do not run the acceptance test while logged into the game.

