[English](CONTRACT-0.1.14.md) · [Русский](CONTRACT-0.1.14.ru.md)

# BLUEWARD 0.1.14 — фиксированный публичный контракт для TDD

Этот файл — контракт, по которому пишутся и тесты, и реализация. Кодовый агент может изменить
сигнатуру только вернув изменение тестовому агенту с письменным обоснованием; сам тесты он не
правит.

## Манифест

```cpp
struct RepairEntry {
    std::string source;   // имя payload'а, уникальное, та же грамматика, что PatchFile::source
    std::string url;      // канонический GitHub-ассет или loopback в тестах
    std::string sha256;   // нижний hex исходного файла
    std::uint64_t size = 0;
};

struct PatchInfo {
    // существующие поля...
    std::vector<RepairEntry> repair;  // необязателен в обеих схемах; пусто, если нет
};
```

`ParseManifest`:
- принимает необязательный массив `patch.repair` в schema 1 и schema 2; отсутствие = пусто;
- у записи ровно `source`, `url`, `sha256`, `size`; лишние ключи отклоняются, как сейчас;
- `source` уникален и совпадает с одним из `patch.files[].source`;
- `sha256` и `size` равны `before_sha256`/`before_size` этого файла; расхождение —
  `E_MANIFEST_REPAIR`;
- `url` проходит `IsAllowedDownloadUrl` и ведёт на `.r`/`.bytes`/`.assets`;
- `sha256` — нижний hex 64; `size` в `1..kPayloadSizeLimit`;
- при ошибке код `E_MANIFEST_REPAIR`.

Правило публикации: опубликованный документ schema 1 **никогда** не несёт `patch.repair`.
Парсер продолжает принимать ключ в schema 1 для совместимости вперёд, но
`publish_launcher_release.py` отклоняет документ schema 1 с ним
(`E_MANIFEST_SCHEMA`/`E_MANIFEST_REPAIR`). Массив repair публикуется только в
`manifest-<revision>-v2.json` (schema 2); 0.1.9/0.1.10 отклоняют документ schema 1 с лишним
ключом ещё до чтения блока launcher.

## План и Gate B

```cpp
struct InstallPlan {
    // существующие поля...
    std::vector<RepairEntry> repair;
};
const RepairEntry* FindRepair(const InstallPlan& plan, std::string_view source);
```

`CheckBefore` сохраняет `TargetState {Before, After, Previous, Unknown}`. Для `Unknown`:
- если `FindRepair` нашёл запись — `NeedsRestore` с фразой
  «Файл <name> изменён неизвестным образом. Нажмите „Скачать оригинал“.» и кодом
  `E_VERSION_BEFORE_REPAIRABLE`;
- иначе — текущая фраза «Сначала верните оригинал» и `E_VERSION_BEFORE`.

`GateResult::Missing`: если локальная ревизия уже равна `plan.resourceRevision`, деталь —
`Не найден файл: <name>.`, и фраза «обновите игру до <rev>» не добавляется. Фраза о ревизии
остаётся только при расхождении локальной ревизии с планом.

## Ремонт

```cpp
bool RepairFile(const InstallPlan& plan, const ResolvedFile& file, const std::wstring& stateRoot,
                const std::wstring& backupsRoot, HttpClient& http, const ProgressFn& progress,
                std::atomic<bool>& cancel, std::wstring& message, std::string* code = nullptr);
```

Поведение:
1. найти запись по `file.source`; нет — `E_REPAIR_NONE`, ничего не писать;
2. скачать во временный файл, фазы прогресса `repairing`/`verifying`, отмена учитывается;
3. проверить размер и SHA-256; несовпадение размера — `E_REPAIR_SIZE`, хеша — `E_REPAIR_HASH`,
   удалить temp, цель не трогать;
4. сохранить **скачанный проверенный оригинал** в
   `<state>\originals\<revision>\<basename>.apbak` и внести в индекс (бэкап — это before,
   а не неизвестный файл); затем заменить цель;
5. заменить атомарно через тот же `.blueward-new` + `ReplaceFileW`; ошибка — `E_REPAIR_WRITE`,
   цель остаётся нетронутой;
6. после успеха и цель, и `.apbak` равны `file.beforeSha256`; установка может продолжаться без
   конфликта бэкапа.

Коды: `E_REPAIR_NONE`, `E_REPAIR_DOWNLOAD`, `E_REPAIR_URL`, `E_REPAIR_SIZE`, `E_REPAIR_HASH`,
`E_REPAIR_WRITE`.

## Интерфейс

`E_VERSION_BEFORE_REPAIRABLE` показывает кнопку «Скачать оригинал», и она ведёт в
`Action::Repair`. У обычного `E_VERSION_BEFORE` кнопки ремонта нет.

## Самообновление при отсутствующем текущем exe

`ApplyUpdateFiles(currentExe, downloadedExe, arguments, callbacks, error)`:
- если `currentExe` не существует — не падать; скопировать `downloadedExe` в
  `Sibling(currentExe, L"BLUEWARD-" + version + L".exe")`, вызвать `callbacks.spawn`, вернуть true;
- версия берётся из имени скачанного файла (`BLUEWARD-<version>.exe`);
- обычный путь не меняется; неудачный spawn — `E_SELFUPDATE_START`.

## Издатель

Пара релиза — это **Latest** schema 1 `manifest.json` и новый `manifest-3330236-v2.json`, а не
просто два документа на одном теге патча. `studio/ops/publish_launcher_release.py` (или пакер)
скачивает Latest-документ schema 1, сравнивает его `launcher.version/sha256/size` с блоком v2 и
отказывается до первой загрузки при расхождении. Код: `E_MANIFEST_LAUNCHER_MISMATCH`.

Schema 1 никогда не публикуется с `patch.repair`; массив repair существует только в документе v2.
Издатель отклоняет документ schema 1 с ним кодом `E_MANIFEST_SCHEMA`/`E_MANIFEST_REPAIR`.

Если в v2 есть `patch.repair`, издатель также отказывается публиковать, пока repair-пакет не
комплектен:
- в релизе ревизии есть ассет `repair.json`;
- он перечисляет **каждый** `patch.files[].source` ровно один раз, с `sha256`/`size`, равными
  `before_sha256`/`before_size` этого файла;
- каждый URL ассета отдаёт HTTP 200, заявленный размер и совпадающий SHA-256;
- нет файла, лишний файл, дубликат, 404, несовпадение размера/хеша или пакет только с частью
  payload'ов → `E_REPAIR_PACK`, до любой загрузки.

`repair.json` — массив `{source,url,sha256,size}`; в тестах его может отдавать loopback-релиз.

Проверка пакета читает тело ответа потоком через SHA-256; HEAD, один `Content-Length`, ETag и
CDN-заголовок digest не считаются доказательством.

`refresh_manifest` идемпотентен: повторный запуск для уже опубликованной ревизии сохраняет валидный
`patch.repair`, не зависит от порядка записей в `repair.json` и даёт ту же семантику документа при
втором запуске.

## Правила тестов

- Интеграционные тесты — на реальных файлах в `%TEMP%`; никаких моков файловой системы для
  rename/lock/атомарности.
- HTTP-ремонт — через loopback-сервер, реальные сокеты, реальные Content-Length/Range.
- Тест, который не компилируется из-за отсутствующего API, — красный тест, а не повод добавить
  заглушку.
- Если тест ошибочен, кодовый агент пишет `state/test-issues.md` с ключом и доказательством и
  возвращает задачу; тестовый агент исправляет тест; только потом код продолжается.
