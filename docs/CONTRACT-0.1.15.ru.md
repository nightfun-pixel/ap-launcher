[English](CONTRACT-0.1.15.md) · [Русский](CONTRACT-0.1.15.ru.md)

# BLUEWARD 0.1.15 — контракт совместимости feed

Контракт фиксирует живую регрессию, найденную после 0.1.14: schema-2 документ с `patch.repair`
отвергается 0.1.13 ещё до чтения блока патча.

## Опубликованные документы

- Публичный `manifest-<revision>-v2.json` содержит под `patch` ровно
  `version, game_version, resource_revision, mode, url, sha256, size, fallback, files`. Ключа
  `repair` в нём нет.
- Schema-1 `manifest.json` сохраняет прежнюю форму из пяти файлов и никогда не несёт `repair`.
- Repair-пакет остаётся выпуском `repair-<revision>`: по одному ассету на каждый
  `patch.files[].source` плюс `repair.json`.

## Неявные repair-записи

`FetchFeed` собирает `PatchInfo::repair` для schema-2 патча, если разобранный массив пуст:

- одна `RepairEntry` на каждый `patch.files[]`, в порядке документа;
- `source` = `patch.files[].source`;
- `sha256` = `patch.files[].before_sha256`;
- `size` = `patch.files[].before_size`;
- `url` = `https://github.com/nightfun-pixel/ap-launcher/releases/download/repair-<revision>/<source>`;
- явный массив `patch.repair` сохраняется без изменений;
- schema-1 fallback остаётся без repair.

`IsAllowedRepairUrl` принимает `.r`, `.bytes`, `.assets` и `.hash`. Исключение для `.hash` нужно
для payload `delta-manifest.hash`.

## Тесты

- Чистый delta-v2, отданный через loopback, даёт 39 repair-записей на 39 payload'ов, каждая с
  before-идентичностью и каноническим repair-URL; schema-1 fallback не даёт ни одной.
- Repair-URL с `.hash` разбирается; `.zip` и ассет без расширения по-прежнему дают
  `E_MANIFEST_REPAIR`.
- `RepairFile` и поведение UI не меняются относительно 0.1.14; изменился только источник записей —
  теперь `patch.files[]`, а не документ.
