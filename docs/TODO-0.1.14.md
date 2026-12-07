[English](TODO-0.1.14.md) · [Русский](TODO-0.1.14.ru.md)

# BLUEWARD 0.1.14 — fixes after the 3330236 release

Status: planned. Nothing here is published yet.

## 1. Self-update must survive a missing current exe

Observed: a launcher started from `D:\Download\BLUEWARD(2).exe`; the file was moved/deleted while
running. Self-update downloaded 0.1.13, then failed with
`E_SELFUPDATE_START: the current launcher is missing`.

Fix: when `GetModuleFileName` no longer exists, save the downloaded build as
`BLUEWARD-<version>.exe` beside the path, start it with the same arguments, and exit. Never fail
with a raw «current launcher is missing».

Test: synthetic update with the running exe deleted after start; the new file appears and starts.

## 2. Repair mode for an unknown file

Observed: `E_VERSION_BEFORE` + «Файл dtjhng…r изменён неизвестным образом», while «Вернуть оригинал»
is disabled because `install.json`/`.apbak` has no backup. The official launcher does not repair
this delta bundle.

Fix:
- add a `repair` block to the **v2** manifest: `{source, url, sha256, size}` for every payload of
  the revision. The parser also accepts it in schema 1 for forward compatibility, but a published
  schema 1 document never carries it: 0.1.9/0.1.10 reject the extra key, and the publisher refuses
  a schema 1 document with `patch.repair` (`E_MANIFEST_SCHEMA`/`E_MANIFEST_REPAIR`);
- when Gate B classifies a file as `Unknown` and a repair entry exists, show
  «Скачать оригинал» / «Восстановить файл»;
- download only that file, verify `before_sha256`, replace it atomically, then continue the install;
- keep a local `.apbak` before replacing;
- if no repair entry exists, keep the current message and name the exact file.

Test: unknown hash + repair entry → file restored and install proceeds; repair hash mismatch →
`E_REPAIR_HASH`, nothing written.

## 3. Manifest consistency

- Latest `manifest.json` (schema 1) and `manifest-3330236-v2.json` must carry the **same**
  `launcher` block. This is the pair the launcher actually reads, not two documents on the same
  tag: a wide v2 is published beside whatever Latest schema 1 says, and a stale Latest block made
  0.1.13 think it was current while v2 offered 0.1.13.
- Add a publisher check that downloads the Latest schema 1 document, compares its launcher block
  with v2, and refuses before the first upload with `E_MANIFEST_LAUNCHER_MISMATCH`.
- Test: matching v2 + Latest schema 1 launcher 0.1.14 uploads; a mismatch fails the upload, and
  the same-tag pair is not a substitute for the Latest pair.

## 4. Error text and buttons

- Unknown file with a repair entry: «Файл <name> изменён неизвестным образом. Нажмите
  „Скачать оригинал“.» with a «Скачать оригинал» button. Without an entry, keep the existing
  «Сначала верните оригинал» sentence.
- `E_VERSION_BEFORE` must not say «обновите игру до 3330236» when the revision already matches.
  A missing target on an equal revision says `Не найден файл: <name>.` (missing/damaged file), not
  a game-update instruction. The revision sentence remains only when the local revision differs.
- `E_VERSION_BEFORE_REPAIRABLE` carries the «Скачать оригинал» button and maps to
  `Action::Repair`; a plain `E_VERSION_BEFORE` has no repair button.
- Keep «Показать полностью» and «Скопировать ошибку» on every error.

## 5. Repair pack

Publish `repair-3330236` with the pristine files of all payloads of r19 and a `repair.json`
mapping source → asset URL/hash. The launcher downloads only the needed file. Keep the pack
private? No: the files are the game's originals, already on every client; the pack is a repair
convenience, not a redistribution of the translation.

## 6. Tests and release

- `build.cmd` + `blueward_tests.exe` + legacy tests;
- synthetic: missing exe self-update, unknown file repair, schema1/v2 launcher mismatch,
  publisher refusal of schema 1 `patch.repair`, Latest-vs-wide launcher match, the
  `E_VERSION_BEFORE_REPAIRABLE` repair button, and the equal-revision missing-file message;
- version 0.1.14, release notes EN/RU, attestation;
- publish only after the owner's check.

## 7. TDD process (fixed before the tests)

1. **Contract first.** `docs/CONTRACT-0.1.14.md` fixes the public types, signatures and error codes.
   Tests use only that contract and existing APIs. The code agent may change a signature only by
   returning the change to the test agent with a written reason; it never edits tests itself.
2. **Test bugs have an escalation path.** If the code agent believes a test is wrong, it writes
   `state/test-issues.md` with the key, the expected behaviour and evidence, and returns the task.
   The test agent fixes the test (or the contract) and only then coding resumes. The code agent does
   not add a workaround to satisfy a broken test.
3. **Real OS, not mocks.** Rename/lock/atomicity tests use real files under `%TEMP%`; repair HTTP
   tests use a loopback server with real sockets. Mocked filesystem tests do not count as evidence
   for these cases.
4. **Review loop.** The reviewer runs the suite, tries to break the scenarios, and on a finding
   adds a **new failing test** and returns the pipeline to the code step. The release is blocked
   until the new test is green and the reviewer approves.

