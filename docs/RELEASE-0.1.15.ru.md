[English](RELEASE-0.1.15.md) · [Русский](RELEASE-0.1.15.ru.md)

# BLUEWARD 0.1.15

0.1.15 — горячее исправление совместимости repair-выпуска. 0.1.14 публиковал `patch.repair` в
`manifest-3330236-v2.json`; 0.1.13 отвергает любой schema-2 документ с этим лишним ключом
(`E_MANIFEST_SCHEMA`), поэтому общий feed переставал работать у всех пользователей 0.1.13.
0.1.15 оставляет опубликованный v2 чистым и собирает repair-пакет из данных, которые 0.1.13 уже
принимает.

> Статус: исходники готовы; публикация — после проверок ниже.

## Что изменилось

- `src/core/feed.cpp`: для schema-2 патча, если `patch.repair` отсутствует, лаунчер создаёт по
  одной repair-записи на каждый `patch.files[]`. Source, `before_sha256` и `before_size` берутся
  из самого payload; URL — канонический ассет
  `releases/download/repair-<revision>/<source>`. Явный массив `repair` по-прежнему имеет
  приоритет.
- `src/core/manifest.cpp`, `src/core/manifest.h`: `IsAllowedRepairUrl` принимает и `.hash`,
  потому что `delta-manifest.hash` — настоящий payload из `patch.files[]`, и в repair-пакете он
  есть.
- Опубликованный `manifest-3330236-v2.json` не содержит ключа `repair`. 0.1.13 и 0.1.14 его
  читают и могут обновиться; 0.1.15 показывает «Скачать оригинал», потому что repair-записи
  строятся локально.
- `src/core/version.h`, `CMakeLists.txt`, README, FACTS и mapping целей: версия `0.1.15`,
  размер и хеш артефакта.

## Совместимость

В v2 ровно те ключи, которых ждёт 0.1.13:
`version, game_version, resource_revision, mode, url, sha256, size, fallback, files`.
Repair-выпуск `repair-3330236` не меняется: 39 ассетов с before-идентичностью, 502 019 680 байт,
плюс `repair.json`. Пользователь 0.1.13 по-прежнему видит `E_VERSION_BEFORE`; после обновления до
0.1.15 тот же файл даёт `E_VERSION_BEFORE_REPAIRABLE`, и кнопка ремонта скачивает чистые байты.

0.1.14 не умеет ремонтировать из чистого v2 (ему нужен явный массив), поэтому публичный ремонт
несёт именно 0.1.15. Пользователи 0.1.14 обновляются до 0.1.15 через тот же schema-1 блок
лаунчера.

## Результат тестов

- `build\blueward_tests.exe`: 2983 проверки, 0 ошибок.
- `build\blueward_legacy_tests.exe`: 51 проверка, 0 ошибок.
- `ctest --test-dir build`: 2/2.
- `studio/tools/docs_facts.py --check --check-dist`: OK.

Новый тест feed отдаёт чистый delta-v2, проверяет, что каждая repair-запись повторяет
before-идентичность payload и указывает на канонический ассет `repair-<revision>`, а schema-1
fallback остаётся без repair. Тест манифеста закрепляет repair-ассет `.hash`.

## Артефакт

| Файл | Размер | SHA-256 |
| --- | ---: | --- |
| `dist\BLUEWARD.exe` | 5 525 504 | `63A08B49CA7D5A13CA7A5BA682695A53709E688AC34C6724702CCB03983BD606` |

PE-таймстамп не воспроизводится; опубликованный хеш — тот, что записан здесь и в
`launcher-v0.1.15`.
