# v1.39.0: проверка импорта User Profile и Views

**Бинарная сборка:** `5bda7c89f18843586dc0e6ccf0203b01bb08b440` (включает независимые синтетические сценарии). Последующий коммит добавляет только этот отчёт и два снимка синтетического теста.

| Артефакт | SHA-256 |
|---|---|
| `gma2port-v1.39.0-linux-x86_64.tar.gz` (1 756 865 байт) | `21da10ffc552c72afbb6cfefa45e004708a1666c82e7d016aaf70040423e7c16` |
| `bin/gma2-port` | `8b8e3bc82bc2670adca711aa249fa89c6502c6b23b581059eff590f2c0a97caf` |
| `bin/gma2-show` | `4ec993500b1634c11c9b70c23023c0f8988b5f27e260e40abae42f679c2668fb` |

**85/85 CTest** прошли на собранном проекте. Архив содержит шесть файлов строго по списку: две нативные программы, INSTALL.md, LICENSE и памятки в пустых `fixtures/` и `shows/`. В архиве отсутствуют оригинальные программы, реальные шоу и типы приборов.

## Проверка GUI

Проверялись две нативные программы и реальные X-события в подписанной Arch-среде 2026.12.01 с её собственным Xvfb 21.1.26, а не только CLI или изображения UI. Это изолированный X11, не полноценный системный desktop и не реальная консоль/мониторы. Все физические выходы были отключены.

Генератор [синтетических файлов](../tests/synthetic_native_view_fixture.py) строит независимые `.show.gz` с различными расположениями, пустыми позициями, разными именами/ID, двумя профилями, разными назначениями и намеренно повреждёнными объектами. [Операторский тест](../tests/live_native_view_import_acceptance.py) прошёл все проверки:

- Обычный запуск без аргументов; Backup → Load двух оригинально-фреймированных синтетических файлов, выбор профиля и страницы мышью; явный CLI-выбор второго профиля даёт тот же результат.
- Рабочие дисплеи, реальные назначения V1/V4 и другие разнесённые слоты: повторный вызов View восстанавливает точный экран; соседний экран совпадает попиксельно. Ассиметричное расположение и пустая половина кадра проверяются изображением.
- Stage открывается в Plan, переключатель 3D/Plan реально работает, повторный recall восстанавливает Plan. Неизвестный виджет остаётся неподдерживаемым в сохранённой геометрии, а не подменяется.
- Pools → Views: вызван не назначенный кнопке сохранённый View; другой экран не затронут.
- Save As `.show`, повторное открытие: проверены cue/patch, сохранённый ViewStore и вызов видов обоих экранов. Для Stage сравнивается всё рабочее поле, кроме строки происхождения сцены, которая закономерно отличается в собственном формате.
- Неудачный Load целого повреждённого файла сохраняет действующий layout. Шоу без профиля и с повреждённым блоком профиля не наследуют старые виды. Сохранённые локальные виды независимого стартового профиля не повреждены. Исходные синтетические файлы совпали по SHA-256 до/после; ноль submitted командной строки и реальных выходов.

[Выбор профиля и страницы](../evidence/native-views-v1.39.0/profile-picker.png) · [Неназначенный сохранённый View в View Pool](../evidence/native-views-v1.39.0/view-pool.png). Оба кадра из синтетических файлов, никаких пользовательских данных.

Дополнительно в отдельном приватном тесте на неизменяемой копии разрешённого оригинального файла прошли обычный Backup → Load, выбор профиля/страницы, двукратный вызов реально сохранённой V-кнопки и независимость другого экрана. Оригинал и копия неизменны. Названия, содержимое, координаты пользовательского шоу и снимки не включены сюда. Это не независимая A/B проверка всех оригинальных типов.

Скачанная приватная копия архива проверена побайтно и отдельно запущена без аргументов в свежем профиле Arch: Other → Stage, Store/Clear/Recall V1/V2, 3D/Plan и независимость других экранов.

Ссылки на [границы реализации](native-view-import.md) и [доказательства независимой схемы](native-view-format-evidence.md). В частности, внешний grid, некоторые FourCC, все SheetSettings, активная страница/X-Keys, больше шести окон одновременно и полная оригинальная A/B эквивалентность не заявлены.

## Регрессия предыдущей версии

**17/17 прежних операторских сценариев** прошли на том же ELF; отдельный X11 gate состоит из 10 подзадач. Контрольные суммы замороженных исходников тестов и бинарного файла не изменились во время прогона.

- [`live_backup_acceptance.py`](../tests/live_backup_acceptance.py) — PASS.
- [`live_basic_window_acceptance.py`](../tests/live_basic_window_acceptance.py) — PASS.
- [`live_batch_wizard_acceptance.py`](../tests/live_batch_wizard_acceptance.py) — PASS.
- [`live_setup_acceptance.py`](../tests/live_setup_acceptance.py) — PASS.
- [`live_fixture_catalog_acceptance.py`](../tests/live_fixture_catalog_acceptance.py) — PASS.
- [`live_pool_color_acceptance.py`](../tests/live_pool_color_acceptance.py) — PASS.
- [`live_scoped_preset_acceptance.py`](../tests/live_scoped_preset_acceptance.py) — PASS.
- [`live_fixture_sheet_defaults_acceptance.py`](../tests/live_fixture_sheet_defaults_acceptance.py) — PASS.
- [`live_update_acceptance.py`](../tests/live_update_acceptance.py) — PASS.
- [`live_cue_command_acceptance.py`](../tests/live_cue_command_acceptance.py) — PASS.
- [`live_logical_channel_acceptance.py`](../tests/live_logical_channel_acceptance.py) — PASS.
- [`live_x11_acceptance.py`](../tests/live_x11_acceptance.py) — PASS.
- [`live_color_faders_acceptance.py`](../tests/live_color_faders_acceptance.py) — PASS.
- [`live_moving_heads_wizard_acceptance.py`](../tests/live_moving_heads_wizard_acceptance.py) — PASS.
- [`live_quickstart_04_07_acceptance.py`](../tests/live_quickstart_04_07_acceptance.py) — PASS.
- [`live_encoder_precision_acceptance.py`](../tests/live_encoder_precision_acceptance.py) — PASS.
- [`live_executor_priority_acceptance.py`](../tests/live_executor_priority_acceptance.py) — PASS.
