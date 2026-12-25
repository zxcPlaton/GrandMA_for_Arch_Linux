# v1.38.0: проверка нативной сборки

Исполняемые файлы собраны из `a7fc9db38421d22316d0e50fede49bfb9455be1c`; последующий коммит добавляет только этот отчёт, ссылки и два снимка синтетического теста. Проверялась **независимая реализация поддержанного подмножества**, не двоичное приложение MA Lighting.

| Файл | SHA-256 |
|---|---|
| `gma2port-v1.38.0-linux-x86_64.tar.gz` (1 688 487 байт) | `e01c6169b9b35cb6e14c3cff6309177f60fe105f4ba820291328722a725536cb` |
| `bin/gma2-port` | `27c932aa2217ba521cba93410dc50d6318ca0103a4240bf2d0eabc1b2988316d` |
| `bin/gma2-show` | `4ec993500b1634c11c9b70c23023c0f8988b5f27e260e40abae42f679c2668fb` |

## Проверка, которую можно повторить руками

1. Распаковать архив, задать новый пользовательский профиль (или отдельного пользователя) и запустить `./bin/gma2-port` без аргументов. `fixtures/` и `shows/` содержат только памятки. Щёлкнуть на свободном месте командного экрана, выбрать **Other → Stage**: появляется Stage в 3D.
2. На **Screen 3** открыть Stage и оставить его в **Plan**. На **Screen 2** открыть Stage, нажать **Store → V1 → Please**, отметив только Screen 2. Сохранить Plan отдельно в V2 и вернуть 3D. В проверке использовалось и **Assign, Assign → V1** для изменения имени.
3. На Screen 2 открыть меню свободного места и нажать **Clear Screen**. **V1** вернёт Stage в 3D, **V2** — в Plan. Командный экран и Stage другого экрана не должны измениться. Закрыть программу, снова запустить без аргументов и вызвать V1/V2 на Screen 2.

[Снимок выбора Other → Stage](../evidence/quickstart-v1.38.0/other-menu.png) · [Screen 2 после вызова сохранённого вида](../evidence/quickstart-v1.38.0/screen2-recalled.png). Оба кадра с пустого нового шоу. Файл [архивной проверки](../tests/live_release_view_acceptance.py) сверяет области кадров, а не только логи; проверяются также все 720 образцов фактической миниатюры рабочего поля, сохранённой в пользовательском профиле.

## Среда и проверки

Обе программы нативные x86-64 ELF. Клиент и X-сервер для GUI-сценариев работали в пользовательской среде Arch Linux 2026.12.01 с её собственным X.Org Xvfb 21.1.26 и библиотеками. Для работы Xvfb использованы официальные пакеты Arch, подписи 40 архивов проверены. Извлечённый пакет и системный образ монтировались только для чтения; каждый сценарий использовал отдельный профиль. Хост подавал X-события и считывал кадры. Это не загрузка полноценного Arch с compositor/оконным менеджером.

Полная сборка CMake и **83/83 CTest** прошли. Сценарий обычного запуска распакованного архива дополнительно проверен отдельно, с нулём введённых в консоль приложения команд. Остальные перечисленные ниже проверки GUI запускают тот же ELF с `--new` и независимо сгенерированным тестовым материалом, если он необходим для сценария. Ни один запуск не включал Art-Net/sACN/USB/реальный DMX.

**17/17 операторских GUI-сценариев прошли:**

| Сценарий | Исполняемый тест |
|---|---|
| Backup: именованное новое шоу, сохранение, загрузка, подтверждение | [`live_backup_acceptance.py`](../tests/live_backup_acceptance.py) |
| Меню свободного места, окно Stage и независимые Views | [`live_basic_window_acceptance.py`](../tests/live_basic_window_acceptance.py) |
| Групповой patch 40 диммеров и отказ при пересечении адресов | [`live_batch_wizard_acceptance.py`](../tests/live_batch_wizard_acceptance.py) |
| Setup и редактирование patch | [`live_setup_acceptance.py`](../tests/live_setup_acceptance.py) |
| Импорт тестового FixtureType XML и выбор именованного ChannelSet | [`live_fixture_catalog_acceptance.py`](../tests/live_fixture_catalog_acceptance.py) |
| Пулы, группа и цвет | [`live_pool_color_acceptance.py`](../tests/live_pool_color_acceptance.py) |
| Типизированные пресеты, Selective/Global и ссылки | [`live_scoped_preset_acceptance.py`](../tests/live_scoped_preset_acceptance.py) |
| Fixture Sheet и восстановление опций окна | [`live_fixture_sheet_defaults_acceptance.py`](../tests/live_fixture_sheet_defaults_acceptance.py) |
| Выбор cue для Update и Cue Only | [`live_update_acceptance.py`](../tests/live_update_acceptance.py) |
| Сохранённая ограниченная команда Goto между двумя последовательностями | [`live_cue_command_acceptance.py`](../tests/live_cue_command_acceptance.py) |
| Channel ID отдельно от адреса DMX | [`live_logical_channel_acceptance.py`](../tests/live_logical_channel_acceptance.py) |
| Десять проверок базового GUI, Stage и playback | [`live_x11_acceptance.py`](../tests/live_x11_acceptance.py) |
| Рабочие HSB/CMY/RGB-контролы и значения записи в cue | [`live_color_faders_acceptance.py`](../tests/live_color_faders_acceptance.py) |
| Девять перемещаемых тестовых приборов с непоследовательными ID | [`live_moving_heads_wizard_acceptance.py`](../tests/live_moving_heads_wizard_acceptance.py) |
| Операторский проход глав 4–7: 40 каналов, группы, пустой executor, два cue | [`live_quickstart_04_07_acceptance.py`](../tests/live_quickstart_04_07_acceptance.py) |
| Три точности физического энкодера | [`live_encoder_precision_acceptance.py`](../tests/live_encoder_precision_acceptance.py) |
| High/LTP и восстановление базового выхода после Off | [`live_executor_priority_acceptance.py`](../tests/live_executor_priority_acceptance.py) |

## Что из этого не следует

Не устанавливались `makepkg` или полный desktop, не подключались оригинальная консоль и аппаратура. Не проводилось новое A/B-сравнение с оригинальным onPC. Не заявляется полная замена MA2, поддержка всех файлов, Windows-программы или всех пунктов руководства. В частности, универсальные пресеты, Width 2 и Rate/Rate1, точная оптика и сохранение ракурса камеры не подтверждены. Серые пункты не засчитывались. [Подробно по всем главам](official-quickstart-acceptance.md).
