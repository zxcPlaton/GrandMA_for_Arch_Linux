# grandMA2 для Arch Linux — полный обзор проекта

Этот документ — карта проекта целиком: что сделано, чем это доказано, что
сломано, что не проверено и где лежат доказательства. Он не заменяет
[`README.md`](../README.md) (тот про использование) и
[`AGENTS.md`](../AGENTS.md) (тот про правила работы), а сводит их в одну картину
с честными границами.

**Актуальная ревизия и новый аудит:** [24.12.2026](audit-2026-12-24.md),
[границы поведения](stage3-behavior.md). Прежние числа, A/B и исторические варианты
реализации ниже сохранены как журнал, а не переименованы в свидетельства текущей сборки.

**Продолжение:** [независимое создание и повторное открытие собственного шоу](independent-show-roundtrip.md). Этот файл фиксирует более поздний этап и границы текущих проверок. Остальные замеры ниже относятся к указанным историческим ревизиям.

Всё ниже — либо команда, которой это получено, либо файл в `evidence/`.
Там, где доказательства нет, так и написано.

---

## 1. Что это такое

Нативная консоль управления светом для Linux, которая читает шоу-файлы
**grandMA2 onPC 3.9.63** и выводит DMX по **Art-Net** и **sACN**.

Это **не** grandMA2 и **не** эмулятор. Отдельная программа, написанная с нуля,
которая понимает формат шоу-файлов и повторяет поведение консоли в той части,
которая реализована. Неподделанное — отказывает по имени, а не притворяется
работающим.

### Ограничения маршрута (приняты осознанно)

| Запрещено | Почему |
|---|---|
| Wine / Windows / рантайм MA | маршрут «своя прога», а не запуск чужой |
| Qt / GTK / SDL | своё окно X11 и свой софтверный рендерер |
| Бинарники и шоу MA в репозитории | лицензия; публикация только через `git archive` |

Зависимости ровно три: `libx11`, `zlib`, `libc`. Из `packaging/PKGBUILD`:
`depends=('libx11' 'zlib' 'gcc-libs')`.

---

## 2. Состояние в цифрах

Проверено командами в конце раздела.

| Метрика | Значение |
|---|---|
| Версия пакета | **1.33.0** (`packaging/PKGBUILD`) |
| Коммитов в истории | **496** |
| Строк C/C++ | **58 475** |
| Файлов `port/src` | 47 |
| Заголовков `port/include/gma2port` | **47** |
| Тестовых бинарников | **54** (`ctest`: 60/60 по умолчанию; `cli-args` включается `GMA2_TEST_SHOW`) |
| Целей `add_test` | 61 (60 по умолчанию + `cli-args` при `GMA2_TEST_SHOW`) |
| Типов окон | **14** |
| Глаголов командной строки | **38** (`CommandKind`: 41 значение без `Invalid`/`Incomplete`/`Empty`) |
| Файлов доказательств `evidence/*.md` | 37 |
| Инструментов `tools/` | 32 |
| Теги | `v1.15.0`, `v1.16.0`, `v1.27.0`…`v1.33.0` |

```bash
git rev-list --count HEAD            # 496
find port include src tests -name '*.cpp' -o -name '*.hpp' | xargs wc -l | tail -1
ls port/include/gma2port/*.hpp | wc -l          # 47
grep -oE 'add_test\(NAME [a-z0-9-]+' CMakeLists.txt | wc -l
ls evidence/*.md | wc -l
```

> Число глаголов в `README.md` (28) устарело: `enum class CommandKind` содержит 41
> значение, из которых `Invalid`, `Incomplete` и `Empty` — служебные состояния, а не
> команды. Реальных глаголов 38. Здесь указано измеренное значение, а не прежнее.
> README не правился, чтобы разница была видна, а не затёрта.

---

## 3. Архитектура

Два независимых слоя, и это разделение — главное инженерное решение.

### Слой чтения шоу (`include/gma2/`, `src/`)

Разбирает контейнер `.show.gz` и восстанавливает из него объекты.

| Файл | Что делает |
|---|---|
| `container.hpp` | распаковка gzip-конверта, адресация блоков |
| `record.hpp` | заголовок записи: `class_id`, `payload_offset`, `end_offset` |
| `tree.hpp` | восстановление дерева объектов структурным доказательством |
| `cue.hpp` | cue, имена, тайминги |
| `cue_levels.hpp` | уровни каналов внутри `DB_CUE` |
| `show_file.hpp` | чтение шоу целиком |
| `root_start.hpp`, `effect_curve.hpp` | служебные структуры |

Восстановление дерева не гадает: `decode_children` принимает позицию ребёнка
только если весь блок детей заканчивается **точно** на `end_offset` родителя и
каждая запись корректна. Это структурное доказательство, а не подбор по
правдоподобию.

### Слой приложения (`port/`)

| Группа | Файлы |
|---|---|
| Исполнение команд | `command.cpp`, `command_line.cpp`, `programmer.cpp`, `console.cpp` |
| Воспроизведение | `fade.cpp`, `executor.cpp`, `masters.cpp`, `effect.cpp` |
| Вывод в сеть | `artnet.cpp`, `sacn.cpp`, `output.cpp`, `discovery.cpp` |
| Патч | `patch.cpp`, `patch_layers.cpp`, `edit_fixture.cpp`, `fixture_profile.cpp` |
| Хранение | `show_load.cpp`, `show_save.cpp`, `native_save.cpp`, `show_summary.cpp` |
| Отрисовка | `surface.hpp`, `text.cpp`, `theme.hpp`, `ui.cpp`, `workspace.cpp` |
| Окна | `browser`, `channel_sheet`, `dmx_sheet`, `playback_window`, `pool`, `presets`, `setup_bar`, `setup_tree`, `sheet_options`, `stage_view`, `console_panel`, `console_view`, `window_layout` |
| Точки входа | `main.cpp` (живое окно), `offscreen.cpp` (рендер в PNG) |

**Ключевое правило:** offscreen-рендерер и живое окно используют **один и тот
же** `draw_console_layout`. Двух рендереров нет, поэтому «на экране одно, в PNG
другое» невозможно по построению. Измерено: расхождение **0.0000 %**.

---

## 4. Что работает (и чем доказано)

### Чтение шоу

| Возможность | Доказательство |
|---|---|
| `.show.gz` | историческая выборка 33 шоу с диска, до 1218 cue (сейчас в `~/gma2-shows/shows` 36 файлов; записано по прогону 16–17.12.2026) |
| Имена cue/sequence | 160/314 cue в реальном шоу |
| Время fade/delay | шоу с выставленными 2.5 с / 1.0 с |
| Уровни каналов | `theatre`: cue 2 → каналы 50/51/52 = 65 %, связная RGB-картина |
| Патч, две формы | диммеры `DB_SUBFIXTURE+32`; головы/RGB `DB_CHANNEL+28`; **0 коллизий** на 66 приборах / 376 каналах |
| Имена атрибутов | класс 33: 233 имени (mean girls), 210 (theatre), 238 (surpriz); индекс атрибута на `+36` |
| Пулы | пресеты `тип.слот` (`5.1` = Color 1), имена типов из класса 31 |

Загружено уровней (в диапазоне / всего раскодировано):

```text
mean girls         5399 / 5719   (94 %)
theatre_demo_show   155 / 155    (все)
surpriz          136201 / 140996 (97 %)
for_my_deepseek   55822 / 57552  (97 %)
```

### Исполнение

| Возможность | Доказательство |
|---|---|
| Store → Go → фейд → Art-Net | захваченный по UDP реймп `0 64 128 191 255` |
| Загрузка cue в консоль | 515 cue из `for_my_deepseek` |
| Update | тайминг cue сохраняется, значения сливаются |
| Delete / Copy / Move / Label | тесты консоли + живое окно |
| Мультипоследовательности | у каждой свой fade-движок и мастер |
| Эффекты LFO | цикл `0 128 255 128 0` в сети |
| Исполнители | фейдер масштабирует кадр (UDP) |
| sACN | 7 тестов раскладки + живой приём 638 байт |
| Multiverse | две вселенных в одном кадре |
| DMX-вход | Art-Net + sACN, HTP-мерж, отказ на мусор |
| ArtPoll/Announce | `Nodes` находит ноды |

### Запись шоу

| Операция | Доказательство |
|---|---|
| Конверт байт-в-байт | mean girls: `Saved 314 cue(s), 4842 level(s) verified` |
| Добавление cue | секв. 6: `cues_added=1 levels_verified=1 wrong=0`, 314 → 315 |
| Удаление cue | 314 → 313, уровней 5719 → 5678 (ровно 41 удалённого) |
| Удаление из живого окна | theatre: 14 → 13 cue, 155 → 148 уровней (−7) |

Удаление отказывает, если вызвавший называет меньше половины cue файла —
этот случай поймал замер: тест с 9 cue из 314 чуть не стёр 310.

### Интерфейс

14 типов окон: Fixture Sheet, Channel Sheet, Cue Sheet, Playback, Setup, Patch,
DMX, Network, Empty, Pool, …, Stage View. Сетка окон с фокусом по клику,
страницы исполнителей, пулы, Sheet Options, командная строка с историей.

---

## 5. Что НЕ работает — и это важнее

Список честных ограничений. Он длиннее списка возможностей, потому что он про
доверие.

### Данные, которых нет

- **Уровни пресетов декодированы частично.** Читаются простые 52-байтные хвосты
  (f32 процент в `tail+0x10` или `tail+0x20` с id канала в `tail+0x1c`) и
  16-байтные записи мульти-пресетов (`[channel_id][0x????fffe][f32 percent][0]`);
  значения раскладываются в `(fixture, attribute)` через патч и таблицу класса 33.
  Поля `Fades`/`Delays`, флаги эффектов и смысл sentinel-тега не декодированы —
  sentinel никогда не превращается в значение. Значения загружаются в
  `Programmer` при открытии шоу (`load_presets_into`). Проверено на
  `theatre_demo_show`: `Preset 4.1` после `Select Fixture 1` даёт
  `Applied preset 4.1 to 1 fixture(s), 1 value(s)`; на `for_my_deepseek` —
  `Preset 2.2` (25%) и мульти-`5.1 red` (18 attribute-записей).
- **Точный номер консоли.** На скриншоте диммер с 10 каналами — прибор 101 с
  адреса `1:013`, загрузчик называет его fx2 с адреса 9. Числа 101 нет нигде в
  файле: ни в 174 payload'ах прибора, ни в dword заголовка, ни во всех 8.8 МБ.
  Значит номер вычисляет консоль при загрузке. Плотная нумерация с 1 —
  ближайшее воспроизводимое правило; смещение остаётся **записанным
  расхождением, а не угаданным**.
- **Вселенная.** Ни одно из 34 шоу не требует больше одной (максимум 508).
  Поэтому `universe 1` — не догадка, а единственное значение, дающее верный
  результат на каждом. Но у шоу со вселенной >512 это станет неверно.

### Функций нет

- **MA-Net2, CITP, Timecode, USB-крылья, 3D** — ноль строк кода.
  По решению оператора они **и не требуются**, но остаются в списке: снять
  требование — не то же самое, что сделать функцию.
- **Эффекты** — пять приближённых форм (SIN, RAMP, PULSE, RANDOM, LFO), не
  настоящие формы grandMA.
- **Исполнители** проще оригинала: фейдер и Flash, без temp/speed/кнопочных
  режимов.
- **Setup** — четыре вкладки из восьми; нет Live Setup как редактора ячеек.
- **Патч/DMX Profiles/Multi Patch** — не сделано.

### Не проверено вообще

- **На реальном оборудовании.** Art-Net и sACN проверены на сокете, никогда —
  на приборе и никогда с живым оператором.

---

## 6. Фаза A/B: сравнение с настоящей onPC

Это отдельная кампания измерений, начатая после аудита UI. Она про
**поведение**, не про пиксели.

Условия: onPC 3.9.63.11, окно 1552×928, одно и то же шоу
`for_my_deepseek.show.gz` (SHA-256 `5bb147df…`) в обеих программах, одинаковые
действия, firewall не менялся, шоу не сохранялось.

### Результат по 60 функциям

| Вердикт | Сколько |
|---|---|
| СОВПАДАЕТ | 11 |
| ИСПРАВЛЕНО | 30 |
| РЕАЛИЗОВАНО | 18 (включая 1 «РАСШИРЕНО») |
| ПОРТ ОТКАЗЫВАЕТ | 1 (иконка RDM Info — именованный отказ) |
| РАСХОЖДЕНИЕ | 0 |
| **НЕ ПРОВЕРЕНО** | **0** |

Все 60 строк имеют вердикт; строки 38/39 закрыты именованными отказами там, где
эталона onPC в репозитории нет. «РЕАЛИЗОВАНО» — наличие backend-а и тестов порта,
а не сверка с onPC: полная эквивалентность не заявлена.

Отчёт: [`evidence/ab-function-test.md`](../evidence/ab-function-test.md).

### Семь расхождений — перепроверка на одном шоу (в таблице 8 строк: добавлен №6)

Исходное подозрение было, что часть расхождений вызвана разными шоу. Проверка
на **одном** файле дала: **6 подтверждено, 1 опровергнуто, 0 списано на шоу.**

| # | Что | Состояние |
|---|---|---|
| 5 | Первый `Clear` стирает значения | **ОПРОВЕРГНУТО** — исправлено |
| 6 | Три `Clear`: конечное состояние | **ПОДТВЕРЖДЕНО** — исправлено (см. ниже) |
| 12 | Fixture Sheet без 5 кнопок и колонок атрибутов | **ИСПРАВЛЕНО** — колонки-фичи по данным шоу; все 5 title-кнопок включены и читаются (Fixture Sort, Feature Sort, Readout, Active Only, Prog Only) |
| 24 | Stage View: точки вместо wireframe + нет панелей | **ИСПРАВЛЕНО** — панель (5 кнопок), баг координат (11/13 в нуле), и wireframe сценических объектов через связь class 57 `model_id` → class 55 меш (12/13 объектов на deepseek) |
| 36 | Effect pool: неверные объекты и номера слотов | **ИСПРАВЛЕНО** — слот = индекс в цепочке 79→80→81, совпало 3/3 |
| 42 | LayerMask: 4 поля вместо 5, нет Select Layer | **ИСПРАВЛЕНО частично** — 5 полей; `Select Layer` переключает слой (A3 Layer Control), `Select Mask`/запись фильтра отказывают по имени (нет writer модели фильтра) |
| 44 | Title Buttons: 16 вместо 17 | **ИСПРАВЛЕНО** — 12 + страница Set (17 ячеек) |
| 45 | Mask(Local): 4 настройки вместо редактора правил 2×4 | **ИСПРАВЛЕНО частично** — 13 ячеек редактора; локальные правила применяются (с учётом Enable/Follow), часть ячеек без backend-а отказывает по имени |

---

## 7. Что исправлено по итогам A/B

### Clear — три ступени, а не две

Это лучший пример того, зачем вообще нужен A/B: ошибка была не в коде, а в
**модели**.

Замер на настоящей onPC, одно шоу:

| Шаг | onPC |
|---|---|
| `Fixture 1 At 37` | 37.0 видно, red **138** |
| `Clear` №1 | 37.0 видно, red **138**, выделение 280 → 0 |
| `Clear` №2 | 37.0 **всё ещё видно**, red → **54** |
| `Clear` №3 | закрыто, red **0** |

То есть у консоли три состояния: **активно → отпущено (видно, но не светит) →
пусто**. Порт сжимал это в два и на втором нажатии удалял уровень сразу.

Смоделировано **отдельной картой `released_`**, и это принципиально:
`raw_values()` кормит DMX и фейды, поэтому отпущенный уровень обязан не
попадать в свет. Он добавлен в `values()` (которое печатает лист) и не
добавлен в `raw_values()`. Проверены обе половины:

```text
Fixture 1 At 37  raw(1)=37
Clear            raw(1)=37                    (ещё активно)
Clear            raw(1)=-   rel(1)=37         (отпущено)
Clear            raw(1)=-   rel(1)=-
после Clear#2:   released=1, dmx lit channels=0
```

Коммиты: `9b6a960` (первая ступень), `0e7b1da` (вторая ступень).

### Effect pool — не тот класс, потом не та структура

Две ошибки подряд, и вторая объясняет, почему первая не помогла.

**Первая:** порт читал класс **78**, а это **эффектные формы** (Sin, Cos, Ramp,
Phase 1..3, Random) — библиотека волн, не пул. Настоящий `DB_EFFECT` = **81**
(`evidence/show-registry.tsv`: `DB_EFFECT_POOL_COLLECT 79`, `DB_EFFECT_POOL 80`,
`DB_EFFECT 81`). Это дало правильные имена и неверные номера: `Dimmer Sin` в
слоте 1 вместо 4.

**Вторая, настоящая причина:** пул — **вложенная цепочка 79 → ровно один 80 →
81**, а общий обход дерева её схлопывает. `decode_children` принимает блок только
если он кончается точно на конце родителя, и среди подходящих берёт **самый
большой**. Для класса 79 подходят оба прочтения: payload записи пула начинается
со своего счётчика детей, поэтому плоский список стартует на 4 байта позже и
приходит в тот же endpoint. Дерево по своему правилу право; пулу нужен вложенный
ответ.

Номер слота — это **1-based позиция в массиве детей класса 80**, и пустой слот
**сохраняет номер**. Проверено на одном шоу, три точки, которые мерил A/B:

| Слот | onPC | Порт |
|---|---|---|
| 1, 15 | пусто | пусто |
| 4 | Dimmer Sin | Dimmer Sin |
| 12 | RGB Chase | RGB Chase |
| 27 | P/T Circle | P/T Circle |

Совпало на трёх независимых шоу (127 слотов, те же имена на 4/12/27), и ключи
самого exe называют ту же иерархию: `EffectsPool` / `DB_EFFECT_POOL_COLLECT` /
`DB_EFFECT_POOL` / `DB_EFFECT`.

Побочно найден и исправлен настоящий дефект: в legacy-формате endpoint 4 байта,
а не 8. `mean girls` отдавал **0** эффектов, потому что широкий ридер не находил
ни одного блока — это честный отказ неверной ширины, а не пустой пул.

---

### LayerMask — четыре поля вместо пяти

Спецификация (`key_of_sheet_options_layer_mask.html`) перечисляет для Channel и
Fixture пять опций: **Select Layer, Select Mask, Enable Mask, Follow Selected
Mask, Save Mask Always**. У порта не было `Select Layer`, а `Select Mask` был
кнопкой вместо выпадающего списка («one of the six predefined masks»).

Обе вкладки теперь несут все пять; `Select Layer` и `Select Mask` — Choice.
`Select Mask` + `Enable Mask` применяют выбранный `DB_FILTER` к строкам Fixture и
Channel Sheet (маска — little-endian bitset `ceil(N/32)` слов, бит `i` =
`DB_ATTRIBUTE.attribute_index == i`; см. ниже). `Select Layer` теперь живой: выпадающий список из восьми имён Layer Control bar
(`kSheetLayers` = `Workspace::layer_label`, «Value Layer» … «Special»), клик пишет
`SessionState::active_value_layer` — то же поле, что подсвечивает панель и читает
поворот энкодера (`Workspace::layer_encoder_command`). Offscreen:
`GMA2_OFFSCREEN_LAYER=1` против 0 — diff 4 940 px (подсветка слоя + подписи
Eff.Layer на энкодерах). `Follow Selected Mask`, `Save Mask Always` по-прежнему
отказывают по имени: хранилища масок в порте нет.

### Уточнение именованных отказов Title Buttons (Fixture/Channel)

По официальной `key_of_sheet_options_title_buttons.html`: на Channel/Fixture Sheet кнопки
`Prog Only`, `Active Only`, `Parked`, `Seq+`, `Seq−` — это стартовые маски (по умолчанию
назначенные на `Set1..Set5`), а сами `Set1..Set5` «function as masks that can be toggled On or
Off»; на Sequence Executor Sheet `Set1..Set5` — наборы колонок (реализованы). `Prog Only`/
`Active Only` имеют backend фильтра строк; `Parked` (нет парковок в модели), `Seq±` (нет
флагов start/stop последовательностей на каналах), а также произвольное переназначение маски
на `Set1..Set5` (нет хранилища масок на кнопку) отказывают по имени с указанием, что именно
отсутствует — прежние формулировки про «фиксированный список колонок» для Fixture/Channel были
неверны и заменены.

### Marker (Sheet Options Display, Fixture/Channel)

Официальная справка (`key_of_sheet_options_display.html`, `key_ws_colors_marker.html`): цветные
маркеры у строк показывают, что влияет на значения; «By default, the markers are enabled»;
«Red markers indicate active programmer values», «Small yellow markers ... indicate values from a
sequence». Реализовано: `FixtureDisplay::markers` и `ChannelDisplay::markers` (по умолчанию on,
как у onPC), клик `Display → Marker` переключает. Рендер Fixture/Channel рисует 2-пиксельную
полосу слева строки: красную, если у фикстуры есть активное значение в программере
(`raw_values().count(fx)`), жёлтую, если значение пришло из последовательности
(`tracked_values(current_sequence)`). Формы `Square`/`Thin Line` и остальные цвета (Parked,
effect, preset-from-cue, stomp, DMX profile, ...) требуют происхождения значения по атрибутам,
которого порт не декодирует, и не рисуются. Offscreen `Fixture 1 At 50`: маркер включён против
`GMA2_OFFSCREEN_MARKER=off` — diff 20 px (красная полоса 2×10). Тест
`sheet_options_tests.cpp`: backend на Fixture/Channel, причина отказа удалена.

### Link Encoders (DMX Sheet)

Справка (`h_key_of_sheet_options_tools.html`): «If this option is on then activating the sheet
(by tapping inside the sheet) will change the Encoder Toolbar. DMX Sheet: The Encoder Toolbar will
turn into the DMX tester». И `key_patch_dmx_testing.html`: три энкодера тестера — Universe,
DMX address, Test Output; кнопка Release/Retain и Park Current/Unpark Current. Реализовано:
`SessionState::dmx_link_encoders` (+ `dmx_tester_address`, `dmx_tester_output`); клик
`Tools/Title Buttons → Link Encoders` на DMX Sheet ставит флаг. При включённом флаге и
сфокусированном DMX-окне панель энкодеров показывает `Universe` / `DMX Address` / `Test Output`
(`console_view.cpp`), а поворот энкодера пишет тот же `Console` tester (`set_tester_level`) и
Universe, что и команда `DMX n At x`. На `Sequence Executor` Link Encoders — именованный отказ
(у листа нет собственной панели энкодеров). Offscreen: `GMA2_OFFSCREEN_DMX_LINK=1` против
обычного `Window 1 DMX` — diff 965 px (все три подписи энкодеров). Release/Retain и
Park/Unpark Current пока не моделируются; отдельные кнопки не выведены.

### Follow Selected Mask / Follow Mask

Справка (`layermask_help.html`): «When this option is On, then the sheet will activate masks and
the sheet will use the mask selected in the Mask Pool». Выбранная маска в порте —
`SessionState::mask_filter_name` (её пишут `Select Mask` и Mask Control bar). Реализовано:
`FixtureDisplay::follow_mask` / `ChannelDisplay::follow_mask` + `mask_active() = enable_mask ||
follow_mask`; рендер Fixture/Channel (и `channel_visible_indices`-путь) читает `mask_active()`,
поэтому Follow Selected Mask (Layer Mask) и его Title Button `Follow Mask` включают фильтрацию
строк по выбранной маске и следуют за сменой выбора. `Save Mask Always` остаётся именованным
отказом (хранилища масок нет). Offscreen на `theatre_demo_show` (`Minus Position`):
Follow Mask — diff 877 px, Enable Mask — 888 px к кадру без маски. Тесты:
`sheet_options_tests.cpp` (backend на Fixture/Channel, `mask_active()`, причина удалена).

### Title Buttons — 16 вместо 17

Сетка на консоли 5×7, ровно **17** заполненных ячеек: двенадцать фиксированных
кнопок плюс **пять кнопок `Set` текущей страницы**. Это не догадка: в exe есть
само состояние страницы (`ViewButtonPage`, `CurrentButtonPage`,
`DB_VIEW_BUTTON_PAGE`) и подпись `Set%d`; на снимке видна страница 6–10.

Порт держал `Set1..Set10` как десять отдельных кнопок — механизм страницы,
развёрнутый в фальшивый ряд, — и терял пять именованных: `Prog Only`,
`Active Only`, `Parked`, `Seq+`, `Seq−` (плюс `MixColor Readout`).

Теперь список — двенадцать фиксированных плюс пять слотов страницы.
`Prog Only`/`Active Only` реализованы как фильтр строк по состоянию программатора
(живые / живые+отпущенные значения), `Fixture Sort`/`Feature Sort`/`Readout`
читаются рендером. `Parked` требует отметки о парковке из шоу, `Seq±` — контекста
последовательности, `Set` — набора колонок, которого у листа нет; они отказывают
по имени.

**Layer Control** (§A2/A3 Tools): переключатель скрывает/показывает нижний ряд
атрибутов (полоса слоёв) в обоих рендерах через `SessionState::layer_control` →
`Workspace::render(..., show_layers)`; при Off ряд не рисуется и клики по нему не
попадают в слой (`layer_at` отключён). Проверено: `Layer Control -> Off` в логе
клика, кадр offscreen с `show_layers=false` без полосы.

### Sheet Style: Horizontal / Vertical

`Display → Sheet Style` из двух документированных значений. Horizontal — Fixture
Sheet как раньше (приборы — строки). Vertical — транспонированная раскладка
(`fixture_vertical_layout` в `cell_edit`): приборы становятся столбцами (шапка —
номер прибора), строки — Dimmer и атрибутные колонки; тот же `fixture_sort_order`
и тот же `readout_text`. Клик резолвится `fixture_column_at_point` (та же
геометрия, что рисует рендерер). Проверено: `GMA2_OFFSCREEN_STYLE=vertical`
печатает `fixture: vertical style (2 columns, 13 rows)`, кадр отличается от
Horizontal на 3223 px; unit-тест на геометрию колонок.

### Mask (Local) — не те четыре настройки

Вкладка на консоли — **редактор локальной маски**: матрица 2×4 (Fixture /
Attribute × Show if / Hide if × invert) плюс действия. В exe это один блок
строк: `Fixture Mask`, `Invert`, `Rule`, `Attrib Mask`, `Invert`, `Rule`,
`Show if~Hide if`, `Clear Fixture Mask`, `Clear Attribute Mask`, `Save`,
`Save|Always`, `Loaded: %s`, `Load from:`.

Порт показывал здесь четыре **display**-настройки (Readout, Preset Readout,
Symbol Output, Cue Colors) — содержимое вкладки Display, скопированное в
вкладку, которая на самом деле редактирует маску. Теперь 13 ячеек редактора.
`Fixture Mask` / `Invert` / `Show if` / `Hide if`, `Attribute Mask` / `Invert` /
`Show if` / `Hide if` и `Clear …` — рабочая in-memory матрица
(`LocalMaskRules`): обе таблицы (Fixture/Channel) применяют её к строкам через
выбранный в `Select Mask` `DB_FILTER` (`filter_kept_rows` /
`local_mask_kept_rows`), Show-if и Hide-if взаимоисключающие. `Save`,
`Save Always`, `Load from` отказывают по имени: запись `DB_FILTER` обратно в шоу
не реализована (формат записи не декодирован).

### Fixture Sheet и Stage View

**Fixture Sheet (#12):** консоль в состоянии по умолчанию рисует в заголовке
**пять** title-кнопок; порт рисовал **ноль**, потому что значения опций
обнулялись до первого открытия диалога. Теперь опции засеваются при создании
окна (и для стартовых окон, и для `Window n Type`), из одной функции. Включены
все пять и все пять **читаются**: `Fixture Sort` (сначала выделенные),
`Feature Sort` (порядок по самой ранней фиче), `Readout` (формат значений),
`Active Only` (только живые значения программатора), `Prog Only` (живые плюс
отпущенные). Узкое окно 238 px физически вмещает 2–3 подписи; остальные
отрисованы, когда есть место, и на поведение это не влияет.

**Fixture Sheet, колонки (#12):** здесь была вторая ошибка, крупнее первой.
Порт писал «колонки атрибутов не сделаны, потому что нет значений». Значения
есть. 469 связей канал→атрибут на 83 фикстуры, 69 имён атрибутов — это **данные
шоу**, и программмер держит уровни по (фикстура, атрибут).

Но рисовать по колонке на имя нельзя: 69 колонок — это список служебных
каналов, а консоль показывает **восемь** (`ID F/C | Name | Dimmer | Position |
Gob01 | Gob02 | Color1 | MixColor`, OCR её заголовка). Колонка консоли — это
**фича**, а не атрибут: `Position` покрывает PAN и TILT, `Gob01` — колесо и его
позиционный канал. Поэтому атрибуты группируются в фичи (`feature_of_attribute`),
колонка создаётся только для фичи, которую шоу реально имеет, и в ячейке
печатается значение программмера или `-`. Никогда `0`: незанятое значение
отсутствует, а не равно нулю.

Отдельно найден и исправлен дефект раскладки: одиннадцать фич по 56 px требуют
872 px, а окно листа в дефолтной сетке шести окон — **238 px**. Старый
фиксированный `level_offset = 200` оставлял 32 px, то есть колонок не было
вообще, а лог печатал одиннадцать. Теперь ширина и число колонок считаются от
окна, и лог совпадает с картинкой.

**Патч (нашлось по ходу #12, крупнее обоих):** адрес фикстуры читался из её
подфикстуры по `+32`, а там лежит **номер фикстуры**, не адрес. На `mean girls`
подфикстура 177-й фикстуры имеет 177 и на `+32`, и на `+36`, а настоящий адрес
144 — на `+28`. Из-за этого 108 фикстур из 174 заявляли стартовым каналом свой
номер, сталкивались между собой, `set` отбраковывал перекрытия — и в таблицу
попадало **66 вместо 174**, причём попавшие шли по номеру записи, а не по
адресу. На `for_my_deepseek` — 76 из 83.

Адрес теперь берётся как минимальный `+28` среди каналов (класс 47) на любой
глубине: у обеих форм патча каналы есть либо прямо под фикстурой, либо под её
подфикстурой. Стало 83/83 и 170/174 (четыре отказа — честные: фикстуры
выходят за 512-й канал). Заодно нумерация перестала продвигаться только при
успехе: отказ раньше оставлял номер прежним, и следующая запись затирала
годную.

**Фильтры (#44/45/46/51/60): `DB_FILTER` (68) и `DB_FILTER_POOL` (66) читаются и
применяются.** Имя — length-prefixed (`u32 len` + байты): `+48/+52` у пуловых
фильтров, `+32/+36` у встроенных `All`/`Full`, `+20/+24` у третьей формы
(`arch_reference`). Сразу после имени: `u32 N` (число слотов атрибутов) и
`ceil(N/32)` little-endian `u32` слов маски; бит `i` соответствует
`DB_ATTRIBUTE.attribute_index == i` (индекс лежит в теле класса 33 после имени и
pretty-имени: `u32 0x18`, затем `u32 attribute_index`). Измерено: `vpu new show`
N=135 (5 слов), `theatre_demo_show` N=42 (2 слова), `for_my_deepseek` N=49
(2 слова), `gma2_start_show` N=1. Встроенные `All`/`Full` — pass-all.
`Select Mask` циклит фильтры из шоу, `Enable Mask` включает фильтрацию строк
Fixture Sheet (`filter_kept_rows` по атрибутам фикстуры) и Channel Sheet
(`filter_passes_attribute_name` по атрибуту канала). Непрочитанная/неприменимая
маска не пропускает строки (никогда не fail-open) и сообщает причину
`filter_application_gap`.

**Feature Sort (#59): реализован.** Сортировка фикстур по самой ранней фиче,
которую фикстура вообще может вести (`feature_sort_order`), используя те же
колонки, что рисует лист. Заодно нашлись два дефекта: `Fixture Sort` и
`Feature Sort` имели **два хранилища** — дефолт писал в `sheet_options`, клик в
`fixture_display`, а рендер читал только второе, поэтому свежий лист рисовал
`[Fixture Sort]` над неотсортированными строками. Теперь оба читаются через
`title_button_on`.

**Stage View (#24):** панель добавлена раньше (пять контролов, одна функция
геометрии на рендер и hit-test). Но при проверке нашлось хуже: **позиция не на
фиксированном `+96`**. Запись устроена как `+24 count, +28 длина имени (u32),
+32 имя`, а дальше поля фиксированной ширины. С двенадцатисимвольным именем
тройка попадает на `+96` — так её и измерили в первый раз; с
одиннадцатисимвольным — на `+95`, и константа читала на байт мимо.

Результат был тихим и правдоподобным: **11 из 13** объектов декодировались в
`(0,0,0)`, и план рисовал три настоящие позиции плюс кучу в начале координат.
После исправления (смещение = `32 + длина имени + 52`) читаются все 13, и
значения симметричны — `-5.20` слева против `+5.20` справа, что и должно быть у
портала. Совпало на трёх независимых шоу.

**Колонка Name показывала адрес.** `PatchEntry` не хранил имени фикстуры, и лист
под заголовком `Name` печатал DMX-адрес вида `U1 @ 1 +11`. Имя есть в шоу и
читается через `read_object_name` (оба формата тела, 83/83 и 174/174), но
фиксированное смещение `+24`/`+28` — верное только для legacy — давало пустоту
на modern-шоу. Заголовок листа был третьей частью этого: он читался
`FIXTURE   ADDRESS`, то есть описывал колонки, которых лист не рисует. Теперь
заголовок — `ID | Name | Dimmer | <фичи>` по тем же координатам, что и данные, а
имя едет через `.show` отдельной записью `fxname` (строка `patch` токенизирована
по пробелам, а имя с пробелами — норма: «WALL COLOR 2 R»).

**Wireframe сделан для сценических объектов.** Запись класса 57 несёт ссылку на
модель в `payload+24` (`u32 model_id`, `0xffffffff` — без модели), а запись
класса 55 `DB_3D_MODEL` — собственный id в `28+name_len` и треугольную сетку:
маркер `0x23`, `u32 nverts`, `nverts × 32`-байтных вершин (pos3, normal3, uv2),
`u32 nidx`, `nidx` `u16`-индексов. Связь проверена на 7 шоу: каждое не-`0xffffffff`
имя разрешается; на `for_my_deepseek` 12 из 13 объектов попадают на меши
(Stage Plane 1 → 1220 вершин / 3000 индексов, Curtain 2 → 8/12, Stairs 100 1 →
1220/3000). Оба рендера (offscreen и console) рисуют рёбра меша как wireframe в
позиции объекта с его масштабом и печатают `wireframe: N items drawn from
DB_3D_MODEL`. Проекция: `x` горизонтально, `y` глубина плана, `z` вверх (оси в
файле не помечены — соглашение задокументировано в `stage_project`). Если у шоу
нет разрешимых мешей, окно печатает `stage_wireframe_unavailable_reason()`
(отказ остаётся для fixture-символов: связь class 59/186/277 не декодирована).

### Pool-окна по видам и Timer

`pool_kind_from_name` (`pool.hpp/.cpp`) — общая таблица для живого окна (`main.cpp`) и offscreen-реплея
(`offscreen.cpp`): `Window 1 Group|Sequence|Macro|Effect|Timer|Preset|FixturePool` выбирает вид пула.
Раньше offscreen не менял `pool_kind`, поэтому все виды давали одинаковый кадр; теперь на
`theatre_demo_show` измерены разные данные и кадры (Group 1, Sequence 2, Macro 1, Effect 34,
Timer 1 «Stopwatch», Preset 84, Fixture 70; diff к базе 2351–4570 px, попарно 450–2734 px).
Timer-пул переведён с `pool_items = nullptr` на `show.timers` (class 297).

Таймеры (`console.hpp/.cpp`, по справке grandMA2 3.9 «Timer keyword» и «Timer Pool»):
Timer 1 — предопределённый, не редактируемый секундомер «Stopwatch»; `Assign Timer N
/name /timermode /whenrestarting /countdowntime = …` создаёт/меняет таймер (значения
проверяются; `/timeunit /exectrigger /alerttype /alertrange` — именованный отказ по
параметру); `Go Timer N`, `Pause Timer N` / `Pause On|Off Timer N`, `Top Timer N`,
`Restart Timer N` (уважает WhenRestarting), `Off Timer N`; `Timer N` выбирает и печатает
состояние. `Console::tick` двигает бегущие таймеры по дельте, обратный отсчёт сам
останавливается на нуле. Таймеры не влияют на DMX-кадр (unit
`test_timers_stopwatch_countdown_and_params`). `Edit Timer N` — именованный отказ: в порте
нет Edit Timer pop-up.

### Sheet Options → Tools: полосы Preset / Mask / Multi Control

`sheet_bars.hpp/.cpp`: `sheet_bars_height`, `sheet_bar_at`, `apply_sheet_bar_hit`,
`draw_sheet_bars`. Геометрия и hit-test общие для `ui.cpp::render_window` (рисует полосы внизу
тела Fixture/Channel Sheet и уменьшает высоту таблицы), `main.cpp` (клики в обоих окнах) и
`tests/sheet_options_tests.cpp` (`test_sheet_control_bars`).

- **Preset Control** — ячейки из `ShowSummary::preset_type_names` (class 31 шоу). Клик по типу
  1..8 выставляет `active_preset_type` и `active_attribute_tab`; тип 0 «All» снимает выбор;
  тип 9+ без атрибутной группы — именованный отказ.
- **Mask Control** — ячейки из `ShowSummary::filters` (class 66/67, те же, что Select Mask).
  Клик ставит `mask_filter_name`; неприменимая маска отказывает по `filter_application_gap()`.
- **Multi Control** — при On скрывает отдельные полосы и рисует заголовок Layer/Preset/Mask и
  одну раскрывающуюся секцию (Layer, Preset или Mask); клик по заголовку меняет секцию.

Тумблеры в Sheet Options Tools (`main.cpp`, Fixture и Channel) пишут `preset_control` /
`mask_control` / `multi_control` в `SessionState`. Offscreen-хук `GMA2_OFFSCREEN_BARS`
(`preset`, `mask`, `multi`) даёт замеренные диффы на `theatre_demo_show`: 12 657 / 11 695 / 9 528
px (preset+mask 8 603). `control_has_backend` для всех трёх true (label, Fixture, Channel).

### Sheet Options → Display: Columns (строка 48)

Официальная справка: Columns — числовое поле зеленого ввода в Channel, DMX, Fixture и Content
листах; в Fixture и Content оно применяется только в Vertical Sheet Style. В порте:
`ControlKind::Number` (не Toggle), дефолт 20; клик открывает числовой редактор (цифры, Backspace,
Enter, Esc отменяет только редактирование), Enter проверяет 1..512 и вызывает
`apply_sheet_number(session, kind, "Columns", v, msg)` — единственную точку записи в
`fixture_display.columns`, `channel_display.columns`, `dmx_columns`. Нечисловые метки и лист
Sequence Executor (Columns не входит в его список мануала) отказывают по имени; значение не
меняется. Геометрия и hit-test общие: `fixture_vertical_layout(..., columns_override)` (Fixture
Vertical), `channel_sheet_grid` / `channel_cell_at` (Channel; та же функция в рендере и клике),
`dmx_cell_rect(..., columns)` / `dmx_channel_at(..., columns)` (DMX). Offscreen-хук
`GMA2_OFFSCREEN_COLUMNS` на `theatre_demo_show`: Channel 20→4 — 8 722 px, DMX — 9 114 px,
Fixture Vertical — 4 361 px. Тесты: `sheet_options_tests`, `channel-sheet`, `cell-edit`,
`surface-unit`.

### Effect Layers (строка 56)

Официальная справка «Layers in Sheets – Channel Sheet and Fixture Sheet» перечисляет Effect
Layers: Form, Speed, Speed Group, Low, High, Phase, Width, Fade, Delay, Attack, Decay, ID;
`Layer Keyword` даёт ID/имена слоёв (4 EffectForm … 15 EffectID). В порте слой `Eff.Layer`
(индекс 1 в полосе слоёв) управляет выбранным эффектом через `EffectEngine`:
`Workspace::effect_layer_encoder_command` (+`effect_layer_encoder_name/value`) для четырёх
крутилок — **Form** (циклический перебор четырёх форм с реальными кривыми: Sin, Ramp, Pulse,
Random; `Effect::form` хранит имя), **Low**, **High**, **Width** (Low/High — границы
`base ± width/2`, `set_effect_low/high` держат противоположную границу точной). `console_view`
в слое Eff.Layer показывает на энкодерах Form/Low/High/Width и их значения (дуга 0..255) вместо
атрибутных подписей. Команда `Effect n Low x High y Form F Width W Base B Phase P` теперь
редактирует **существующий** эффект, не сбрасывая фикстуры и не названные поля; Low > High —
именованный отказ без изменения эффекта; параметрическая команда на несуществующий эффект —
отказ (`Effect n does not exist`); `Console::selected_effect` помнит последний
созданный/изменённый эффект. При пустом `EffectEngine` энкодер в Eff.Layer отказывает по имени
(«Eff.Layer: no effect selected — author one with `Effect n Fixture ...`»). Период эффекта в
секундах в модели ЕСТЬ (`Effect::period`, `Effect n Period s`), но энкодер Speed в слое
Eff.Layer для него не заведён; Speed Group, Fade, Delay, Attack, Decay, ID в модели эффекта
не заведены — их энкодеры не реализованы; сверки раскладки крутилок с onPC нет. Тесты: `console-tests`
(`Effect n Form/Low/High`), `console-layout-tests` (`effect_layer_encoder_*`).

### RDM Info (строка 58)

Официальная справка Display: «RDM Info is an option in Channel, and Fixture sheets. The RDM info
is a small RDM icon that will be displayed next to the fixture name or ID. Tapping the button opens
the small Select RDM Info pop-up … None / Warning / Alert / Warning & Alert». Контрол переделан из
`Toggle` в `Choice` из четырёх документированных значений (`kRdmInfo`) на вкладках Display листов
Fixture и Channel. Иконки нет: на четырёх реальных шоу class 320 — одна запись 12 420 байт без
печатаемых серий ≥4 байт, пофикстурных флагов warning/alert не декодировано, в demo shows class 320
отсутствует; `control_has_backend` = false, `control_unsupported_reason` называет это измерение
(«class 320 … no RDM icon backend exists»). Тест в `sheet_options_tests.cpp`.

### ScrollBar horizontal/vertical (строка 57)

Официальная справка: оба ScrollBar — опции Tools в Sheet Options; vertical — справа в Channel, DMX,
Fixture, Content, Executor, Tracking; horizontal — внизу в Fixture, Content, Executor, Tracking;
«The scroll bar is only visible if it is needed». Реализован общий модуль
`port/{include/gma2port,src}/sheet_scroll.{hpp,cpp}`: одна геометрия
(`scrollbar_vertical_rect`/`scrollbar_horizontal_rect`) для отрисовки, hit-test и drag. Трек 10 px
по краю body; thumb пропорционален `visible/total`, `scrollbar_needed(total, visible)` = `total >
visible` (не рисуется и не ловится, если всё помещается). Клик по треку — страница вверх/вниз на
`visible` строк (`scrollbar_click_scroll`, для Thumb возвращает -1 и начинается drag),
перетаскивание thumb — масштаб `(track − thumb) : (total − visible)` с клампом
(`scrollbar_drag_scroll`), колесо листает `fixture_scroll` (Fixture horizontal style) /
`channel_scroll` (Channel) / `cue_scroll` (Sequence Executor). Tools → ScrollBar vertical получил
per-sheet backend на Fixture, Channel, Sequence Executor и DMX (`ControlKind::Slider`), клик
циклит `sheet_scrollbar_vertical`; `console_view` рисует значение On/Off. Offscreen-хук
`GMA2_OFFSCREEN_SCROLLBAR=vertical`: Fixture Sheet theatre_demo_show 1 846 px, Channel Sheet
for_my_deepseek 3 928 px, Sequence Executor Sheet theatre_demo_show 1 846 px; тесты в
`sheet_options_tests.cpp`. DMX-лист: общая геометрия `dmx_grid_metrics()` (cols, cell_h,
visible_rows = (h−20)/cell_h, total_rows = ceil(512/cols)) читается рендером, hit-test
`dmx_channel_at_in()` и вертикальной полосой; `SessionState::dmx_scroll` — смещение в строках
сетки, колесо/трек/thumb-драг меняют его; offscreen-хук `GMA2_OFFSCREEN_DMX_SCROLL=<row>`:
`Window 1 DMX` + `SCROLLBAR=vertical` даёт diff 1 843 px, прокрутка на 5 строк — ещё 994 px.
Горизонтальный ScrollBar — именованный отказ (колонки листа умещаются по ширине,
горизонтального overflow нет). Сверки с onPC-скриншотом положения полосы нет.

### Preset Readout (Sheet Options Display, Fixture)

Официальная справка (`key_of_sheet_options_display`): «Preset Readout is used to change how the
preset ID is displayed in sheets. This is relevant when an attribute gets its values from a preset.
… Names / Numbers / Numbers & Names». `Programmer` теперь хранит ПРОИСХОЖДЕНИЕ значения:
`dimmer_preset_of(fixture)` и `attribute_preset_of(fixture, attr)` (ключ пресета); `apply_preset`
записывает источник для каждого применённого значения, `At` стирает источник для изменённого
значения (значение больше не из пресета — печатать ID было бы ложью), `Clear`/`Off`/второй Clear
чистят карты. `Programmer::preset_readout_text(key, format)` печатает `2.5` / `Warm` / `2.5 Warm`
(для безымянного пресета Names падает на номер). Fixture Sheet (`ui.cpp`): колонка Dimmer и
атрибутные ячейки печатают ID пресета вместо уровня, если источник записан и выбранный формат
включён; `FixtureDisplay::preset_readout` пишет клик `Display → Preset Readout` (Fixture);
Channel — именованный отказ (строки несут сырые байты, без происхождения из пресета).
Тесты: `programmer_tests.cpp::test_preset_readout_sources` (запись источника, три формата, сброс
при `At`, сохранение нетронутого атрибута); `sheet_options_tests.cpp` (Fixture backend / Channel
отказ). Offscreen: `Fixture 1 At Full → Store Preset 2.5 → 3×Clear → Fixture 1 → Preset 2.5` против
того же кадра без пресета — diff 111 px (ячейка печатает `2.5` вместо `100%`).

### Merge Same Values (Sheet Options Display, Fixture)

Официальная справка (`key_of_sheet_options_display`): «Some features can combine or merge the values
displayed in the sheets if the value is the same. For instance the MixColor attributes "R", "G", and
"B". If these three attributes have the same value then it is only displayed once - as a merged value.
If they have different values then they are split up». Реализовано в `attribute_cell(...,
merge_same)`: одинаковые подряд отображаемые значения атрибутов одной колонки печатаются один раз,
различные остаются через `/`. Флаг `FixtureDisplay::merge_same_values` пишет клик по
`Display → Merge Same Values` (Fixture Sheet; на Channel этого контрола нет — отказ по имени).
Тест `attribute_columns_tests.cpp`: `R=G=B=50%` → `128` с merge и `128/128/128` без; разные
`R/G/B` → `128/64/128` при включённом merge. Живой offscreen-диф с вводом трёх атрибутов не
измерялся: команда `At` в порте ставит один атрибут за раз, демо-шоу без staged-атрибутов.

Font на всех четырёх листах: Fixture/Channel (`fixture_sheet_layout`,
`fixture_vertical_layout`, `channel_sheet_grid`) и, с итерации аудита, DMX
(`dmx_cell_rect(..., font_h)`, glyph scale 2 при ≥18) и Sequence Executor
(`cue_column_layout(..., font_h)`), см. §Sheet Options: аудит, п. 7.

### Patch TYPE и Fixture Types (строки 38–39)

Raw копии `PatchEntry` не хранили формат класса 35, и колонка `TYPE` листа Patch печатала
`DIMMER` для каждой фикстуры любого шоу. Разбор class-35 на четырёх реальных шоу показал три
подряд идущие строки с u32-длиной: имя с `+24` (сама строка с `+28`), short name, производитель;
например `Cyan 6000XE` / `C6000XE1` / `Silver Star`. Пустая запись без имени пропускается (шаблон
шоу, не тип). Одинаковые display-имена различаются short-именем и номером `#N` в `display`
(`Cyan 6000XE (C6000XE1)`, `Cyan 6000XE (C6000XE5)`, `LED RGB 180 V2 (LEDRGB18) #2` —
в mean girls 15 типов, из них два `LED RGB 180 V2` с одинаковым short, оба сохранены).

Тип фикстуры в `PatchTable` теперь определяется из самого шоу в `load_patch_from`: шаблонная
фикстура `[Preset] <short>` даёт тип по short name; операторская — по сигнатуре каналов (число
каналов + отсортированные attribute index из class-47 `+36`, как в cue-levels). Сверено:
mean girls 170/170 (включая 22-канальный `WASH Test 35Ch` → 35-канальный `Cyan 6000XE`, а не
10-канальный режим), theatre_demo_show 70/70, for_my_deepseek 83/83, vpu new show 7/7; ни одна
фикстура не подписана `DIMMER` fallback'ом. Список Setup Types рисует `display` и производителя.
Тест `show_patch_tests.cpp` (на mean girls, когда файл доступен): метаданные class-35 (short,
дизамбигуация), все фикстуры патча типизированы, `DIMMER`-подстановок 0. Эталонных снимков
onPC для строк 38–39 нет — порядок строк списка и числа адресов с onPC не сверены.

### Store / Go / Off и окна

Unit-тест `test_store_go_off_delete_round_trip` (`console_tests`): пустой программер → Store
отказ; `At 37` + `Store Cue 999` + `Go Cue 999` → playhead 999, output 37.0; `Go Cue 5` → отказ
«does not exist», playhead не сдвинут; bare `Off` → программер и выход 0, playhead остаётся 999
(официальная справка: `Off` без объекта открывает Off Menu — порт этого не изображает и
документирует); `Off Executor N` освещает только свою sequence (`off_executor_tests`);
`Delete Cue 999` → Go afterwards отказ. Окна `Window 1 <тип>`: замерены offscreen-diff на
`for_my_deepseek` (1280×800) — Empty 19 471 px, Fixture Sheet 0 (базовый экран), Channel 8 286,
Cue 2 860, Playback 3 715, Setup 16 098, Patch 15 454, DMX 3 995, Network 3 742, Playback Big
6 027, Playback Small 6 525, Action Buttons 5 781, Pool 3 831, Stage View 13 209.

Macro-пул: `out.macros` раньше заполнялся `collect_names(93)`, но class 93 — `DB_SEQUENCE`
(`evidence/show-registry.tsv`), поэтому пул показывал имена последовательностей. Теперь
`decode_macro_pool` читает цепочку 87 (`DB_MACRO_POOL_COLLECT`) → 89 (`DB_MACRO`), сохраняя
пустые слоты (class 0): `rpu demo show` — 19 слотов (1 Setup … 9 Save Show, 7–8 пусты),
`theatre_demo_show` — 70, `vpu new show` — 4, `for_my_deepseek` — 2, `mean girls` — 0 (пустой
class 88). Effect-пул уже совпадал с эталоном на `for_my_deepseek` (4 Dimmer Sin, 12 RGB Chase,
27 P/T Circle; 127 слотов).

### Preview (`Prvw`) — view, не playback

Официальная справка: `Preview [Cue n|Executor n]` загружает cue в редактор Preview и включает
PreviewEdit, не меняя выход DMX; `Prvw Prvw` — переключатель PreviewEdit; `Esc` / `Off Prvw`
закрывает. Команды: `Preview`, `Preview Cue n`, `Preview n`, `Preview Executor n`,
`Preview Edit [On|Off]`, `PreviewEdit [On|Off]`, `Off Prvw`. Реализация в
`Console` (`preview_loaded_`, `preview_edit_`, `preview_sequence_`, `preview_cue_`,
`preview_values_/channels_/attributes_`) накапливает tracked-картину всех cue последовательности
до выбранной; ни `tick()`, ни `seats_`, ни playhead не читают эти поля. Проверено unit-тестом
`test_preview_loads_a_cue_without_changing_output`: `output_values()` и `dmx_frame(1)` до/после
`Preview Cue 2`, `PreviewEdit`, `Off Prvw` совпадают; на `theatre_demo_show` cue 2 даёт 7 уровней.
Кнопка `Prvw` (`main.cpp`) вызывает тот же путь через парсер (`Preview` → `PreviewEdit`), `Esc`
закрывает preview до `Clear`; `ConsolePanel::render` зажигает `Prvw` по `preview_on` (не по
`freeze`) и добавляет `PRVW ON/OFF` в ops-строку. Offscreen на `theatre_demo_show`: `Preview Cue 1`
меняет кадр на 1350 px относительно базового (подсветка `Prvw` и ops-строка `PRVW ON`), `Off Prvw`
возвращает diff 0; `Preview Cue 2` даёт 7 уровней в `Console::preview_values()` (diff кадра между
`Preview Cue 1` и `Preview Cue 2` = 0: картинка preview в окнах пока не рисуется, состояние и
подсветка — да).
Нереализованные опции `add/autoupdate/keepselection/keepprogrammer` отказаны по имени.

---

## 8. Аудит UI — закрыт

До фазы A/B был отдельный независимый аудит интерфейса: **30 находок**, все
закрыты в **v1.33.0**.

Что важно в этой истории: шесть находок стояли как «OPEN с причиной», и
**все шесть причин оказались неверны**. Это хуже, чем открытый пункт: неверная
причина закрывает находку, к которой больше никто не вернётся.

| Находка | Что было заявлено | Что оказалось |
|---|---|---|
| FIX-16 | номера вкладок — это артворк | порядковые цифры; чернила в левой трети у 8/8 вкладок |
| FIX-26 | три металла — палитра контролов | **бевел, разделённый по направлению**; 0.2 % 8-соседства, доминирование по полосам 71/38/65 % |
| FIX-22 | trackball нельзя изолировать цветом | **можно** через связные компоненты; ядро 116 px, центр `#F7CB00` |
| FIX-14 | метрики шрифта неизмеримы | измерены: cap 9 px / x-height 7 px = 0.78 |
| FIX-15 | у класса 57 «нет координат» | координаты на `+96/+100/+104` в метрах; 24 объекта декодированы |
| FIX-20 | «несовместимые единицы» нормализации | x/w и y/clientH — одна конвенция; требуется fx 0.3188, fy 0.3961 |

Таблица раскладки с 7 строками `CORRECTED` — в
[`evidence/ui-diff-report.md`](ui-diff-report.md).

---

## 9. Инженерные правила, добытые ценой ошибок

Это не стиль, а накопленные ограды. Каждое правило появилось после реального
провала.

- **Зелёная сборка не доказывает, что тест запускался.** Ищите строку `ok:`.
- **Offscreen-рендерер обязан совпадать с живым окном** — один рендерер, не два.
- **Две копии одной формулы геометрии расходятся.** Рендер и hit-test вызывают
  одну функцию.
- **Утверждение про один произвольный пиксель — плохой тест.** Trackball
  `#C29E01` (R=194) провалил тест с `R>200`. Проверять свойства фигуры.
- **Тест может закодировать ложное измерение как требуемое поведение.**
  `surface_tests` требовал, чтобы «stage» был неизвестен и отвергнут — это надо
  было исправить, а не сохранять.
- **Контрол, значение которого никто не читает, — это переключатель, который
  врёт.**
- **Неподдержанный контрол обязан ОТКАЗАТЬ ПО ИМЕНИ видимо.**
- **Мерить, а не оправдываться.** «Несовместимые единицы», «нельзя изолировать
  цветом», «координат нет» — все три были провалами метода, а не отсутствием
  данных.
- **Не подменять молча слабую модель на названную пользователем.**

---

## 10. Сборка, запуск, проверка

```bash
git clone https://github.com/zxcPlaton/GrandMA_for_Arch_Linux
cd GrandMA_for_Arch_Linux
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure    # ожидается 60/60
sudo cmake --install build
```

Через pacman: `cd packaging && makepkg -si`.

```bash
gma2-port "my show.show.gz"                        # просмотр, DMX не идёт
gma2-port --artnet 192.168.0.255:6454:0 show.gz    # вывод Art-Net
gma2-port --sacn 192.168.0.255 show.gz             # вывод sACN
gma2-port --check show.gz                          # что будет показано
gma2-show --tree show.gz                           # дерево объектов
```

Вывод включается **только** флагами `--artnet` / `--sacn`. Без них порт молчит:
запуск ради просмотра не должен ничего рассылать в сеть.

Проверка синтаксиса без сборки (авторитетнее, чем LSP-диагностика):

```bash
g++ -std=c++20 -Wall -Wextra -Wpedantic -Wconversion -Werror -fsyntax-only \
    -Iinclude -Iport/include port/src/*.cpp
```

Тесты **никогда** не собираются с `-DNDEBUG` — на всех тестовых целях стоит
`-UNDEBUG`, иначе `assert` исчезает и тест «проходит» пустым.

---

## 11. Где лежат доказательства

```
evidence/
  ab-function-test.md        A/B по 60 функциям: 11 совпадает / 30 исправлено / 18 реализовано / 1 отказ
  ab-function-test/          сырые PNG, логи, JSON замеров
  ui-diff-report.md          аудит 30 находок + 7 CORRECTED
  native-console-slice.md    сквозной Store → Go → фейд → Art-Net
  native-cue-timings-recovered.md   время cue на +0x2c/+0x34
  native-fixture-numbering.md       нумерация: 101 против fx2, включая мой неверный результат
  native-patch-structural-finding.md  две формы патча
  show-registry.tsv          карта классов объектов
  property-schema.tsv        схема свойств
  …                          всего 37 .md (замер `ls evidence/*.md | wc -l`)
```

Отдельно: **негативные результаты сохранены**. Три кандидата на смещение
времени cue были отброшены контрольными тестами и записаны как ошибки, а не
подогнаны. Числа, которые не удалось подтвердить (например «82 пресета»),
**убраны из README, а не объяснены**.

---

## 12. Честная граница на сегодня

**Сделано и проверено:** чтение шоу, патч (две формы), уровни cue, имена,
тайминги, Store/Update/Delete/Save/Load в формате grandMA, Art-Net и sACN,
эффекты-приближения, исполнители, 14 окон, интерфейс, закрытый аудит 30/30.

**Исправлено по A/B из 7 расхождений:** Clear (2 находки), Effect pool
(объекты **и** нумерация слотов), LayerMask (5 полей), Title Buttons (17),
Mask (Local) (редактор), Fixture Sheet (колонки-фичи + title-кнопки),
Stage View (панель + **баг координат 11/13 в нуле**). Коммиты этой сессии —
см. `git log`.

**Остаётся сломано, с честной причиной:**

- **Stage View, fixture-символы** — сценические объекты рисуются wireframe
  (class 57 `model_id` → class 55 меш), но символы приборов (связь class
  59/186/277) не декодированы; для шоу без разрешимых мешей окно печатает
  `stage_wireframe_unavailable_reason()`.
- **Mask (Local) / Select Layer** — `Select Mask` + `Enable Mask` применяют
  `DB_FILTER`; правила show-if/hide-if/invert работают in-memory и применены к
  строкам Fixture/Channel Sheet; запись маски в шоу (`Save Mask Always`,
  `Load from`) и выбор слоя отказывают по имени (формат записи `DB_FILTER` не
  декодирован).
- **Sheet Options: действия заголовка** — Close (X) закрывает диалог, оставляя
  окно; Delete Window опустошает ячейку; Save/Load to Default работают через
  общую функцию `apply_sheet_action` с отказом по имени при отсутствии default.
  Path продублирован в тестах и обработчике клика.
- **Please как терминатор** — кнопка `Please` это ENTER (submit буфера);
  набранное слово `Please` в конце строки снимается перед разбором
  (`Fixture 1 At 50 Please` = `Fixture 1 At 50`), в середине/отдельно остаётся
  ошибкой.
- **Слои энкодеров** — Value Layer/Value посылают `At`; Fade/Delay отказывают
  по имени (нет измеренного шага секунд; есть `Fade s`/`Delay s`);
  Eff.Layer — реальный блок Form/Low/High/Width над выбранным эффектом (см.
  «Effect Layers (строка 56)»); Align Off/MAtricks/Special — именованные отказы.

### Sheet Options: аудит именованных отказов (18.12.2026)

Сквозной аудит всех 114 контролов четырёх листов выявил и исправил четыре
несогласованности между таблицами `sheet_options.cpp`, обработчиком клика и
рендером:

1. **Ложные отказы над живыми переключателями.** `Title Buttons → Active Only`,
   `Prog Only`, `Feature Sort` отказывали как «no backend», хотя рендер их
   читает (`title_button_on` → `fixture_row_filter` / `feature_sort_order`) и
   дефолт листа Fixture включает их. Удалены из карт отказов, добавлены в
   per-sheet honoured-список Fixture.
2. **Sheet-aware причина отказа.** `control_unsupported_reason(SheetKind, label)`:
   для мёртвого на данном листе контрола возвращает причину именно этого листа
   (Fixture: Channel ID/Fixture ID; Channel/DMX: оставшиеся без модели), для
   живого — `nullptr`. Все ветки отказа в `main.cpp` зовут
   sheet-aware форму; Button-ветка без обработчика теперь тоже печатает
   конкретную причину, а не общее «no backend» (напр. `Seq+`/`Seq−`).
   Позже `Cue Colors/Namefield/Symbol Output/Preset Readout` (Channel) и
   `Readout` (DMX) получили backend — см. 6a/6b.
3. **Button-контролы сортировки.** `Display → Fixture Sort/Feature Sort` (Fixture)
   и `Channel Sort` (Channel) имеют вид `Button`, но флаги читает рендер.
   Клик теперь переключает `fixture_display.fixture_sort`/`feature_sort` (с
   синхронизацией одноимённой строки Title Buttons, чтобы два хранилища не
   расходились) и цикл `channel_display.sort` с `sort_channel_rows`.
4. **Исчерпывающий тест.** В `sheet_options_tests.cpp` — проверка по всем 114
   контролам: без backend ⇒ непустая причина, с backend ⇒ причины нет.
   Утверждения: `Readout` жив на Fixture/Channel/DMX; `Active Only/Prog
   Only/Feature Sort` honoured на Fixture и без причины.

Два следующих исправления из того же аудита:

5. **Cue Colors реально окрашивает значение.** Опция Display была кликабельной,
   но `ui.cpp` не читал `fixture_display.cue_colors`. Добавлены
   `CueColorRole`/`cue_color_role()` (cyan = изменено в активном cue,
   magenta = tracked из выбранного executor; правило из официальной
   `key_ws_colors_cue`) и цвета темы `cue_tracked`/`cue_altered`; Fixture Sheet
   (horizontal) красит ячейку LEVEL. Проверено: `Fixture 1 At 50`, `Store Cue
   10`, `Go Cue 10` → offscreen diff `GMA2_OFFSCREEN_CUECOLORS=1` = 72 px;
   без cue — 0 px.
6. **Title Button `Auto Scroll`.** Обработчик Sequence Executor ловил только
   `Autoscroll` (имя вкладки Display); кнопка Title Buttons «Auto Scroll»
   писала бит, который никто не применял. Оба имени теперь ведут в один
   `cue_autoscroll`, который читает рендер.

6a. **DMX `Readout` (19.12.2026).** `dmx_cell_text(...)` получил параметр
   `Readout` (default `Decimal`) и в ветке `OnlyValues` форматирует байт через
   общий `readout_text()`; `dmx_monitor` передаёт `session.readout`. Контрол
   `Display → Readout` на DMX Sheet переведён из отказа в honoured; клик
   циклит `session.readout` как на Fixture/Channel. Offscreen:
   `Window 1 DMX` (rpu demo show), `Channel 1 At 50`,
   `GMA2_OFFSCREEN_READOUT=hex` — diff 4 178 px против Decimal (Channel Sheet: `Channel 1` на demo-шоу нет в id-таблице —
   offscreen diff 0; модель одна, `readout_text`). Unit: `dmx_sheet_tests` (`128`/`50%`/`80`,
   ShowAddress не зависит от Readout).

6c. **Symbol Feature (Fixture + Channel Display, 19.12.2026).** Официальная
   `key_of_sheet_options_display`: «Each feature of the fixtures can have a small
   symbol displaying a graphic representations of the features value ... dimmer
   value is represented by a dimmer bar. The position values are represented by
   vertical and horizontal line intersecting. Gobos are displaying a small image
   of the gobo. Colors are displayed as small squares ... next to each color
   feature». `FixtureDisplay::symbol_feature` / `ChannelDisplay::symbol_feature`
   (default off), клик `Display → Symbol Feature` переключает; рендерер рисует
   глиф по реальному staged-проценту (position — крест, Gob01-03 — рамка, Color1/
   MixColor — квадрат с заливкой, остальное — вертикальная полоса); без
   staged-значения глиф не рисуется. Offscreen `theatre_demo_show`:
   `GMA2_OFFSCREEN_SYMBOL_FEATURE=1` Fixture — 546 px, Channel — 1 092 px. Unit:
   `sheet_options_tests` (`Symbol Feature` honoured на Fixture/Channel, пример
   отказа перенесён на `MixColor Readout`).

6b. **Channel Sheet Display: Namefield / Symbol Output / Cue Colors / Preset
   Readout (19.12.2026).** Все четыре документированы официальной
   `key_of_sheet_options_display` для Channel Sheet и теперь имеют backend:
   `ChannelDisplay::namefield` (по умолчанию on) добавляет колонку `NAME`
   (имя из `PatchTable::find(fixture)`, `-` для unpatched и без fixture),
   `Column → Namefield` переключает и перерисовывает заголовок;
   `symbol_output` рисует квадрат интенсивности справа в ячейке (как на
   Fixture); `cue_colors` красит value-токен по тому же `cue_color_role()`;
   `preset_readout` печатает `preset_readout_text(attribute_preset_of(...))`.
   Клик-обработчик пишет все четыре поля в `session.channel_display`.
   Offscreen на `theatre_demo_show`: `Namefield off` — 1 096 px,
   `Symbol Output=1` — 2 436 px, `Cue Colors` с `Fixture 6 At 50 → Store Cue
   10 → Go Cue 10` — 288 px (без cue — 0). Unit:
   `channel_sheet_tests` проверяет колонку `NAME` и её переключение.

7. **Font на всех листах (строка 47).** DMX и Sequence Executor больше не
   отказывают: `dmx_cell_rect/dmx_channel_at(..., font_h)` (высота ячейки
   font+4, glyph scale 2 при ≥18) и `cue_column_layout(..., font_h)`
   (header/row = max(14, font+2)); оба листа добавлены в per-sheet backend
   list. Offscreen `GMA2_OFFSCREEN_FONT=12 vs 22` (rpu demo show):
   DMX 9 280 px, Sequence Executor 6 903 px. Тесты в `surface_tests.cpp`
   и `cell_edit_tests.cpp`; из `sheet_options_tests` убрано требование
   причины отказа для Font.

**Не проверено:** 0 строк A/B из 60 (все 60 имеют вердикт); реальное оборудование.

**Не сделано по решению оператора:** MA-Net2, CITP, timecode, USB-крылья, 3D.

Правило, по которому это всё живёт: **не тот результат, который выглядит
правдоподобно, а тот, который подтверждён.**

---

## Лицензия

MIT. Проект не содержит и не распространяет файлы MA Lighting.

8. **Fixture Sheet Display: Fixture ID / Channel ID (19.12.2026).** Строка 52:
   `Fixture ID` и `Channel ID` на Fixture Sheet были отказом («строки несут
   номер, а не ID шоу»). В class-45 сразу после имени лежит пара
   `[u32 0x30][u32 fixture_id][u32 channel_id]`; замерено по всем
   патченным записям: mean girls 159/170 (11 шаблонов `[Preset] …` = 0),
   theatre 57/70, deepseek 72/83, vpu 3/7 (`channel_id=0` на vpu).
   `PatchEntry::fixture_id` / `channel_id` заполняются в `load_patch_from`
   (маркер `0x30` — защита от чтения соседних байтов). ST-проверка совпала с
   onPC-скриншотом: `Balc WASH 1` — 101/101, `LEDRGB18 1` — 667/91 (ID
   различаются). Текст ячейки — `fixture_sheet_id_text()` по правилу
   официальной `key_of_sheet_options_display`: одинаковые ID — одно число
   даже при обоих On, разные — `FixtureID:ChannelID`, по одному — один ID,
   без ID — `-`, оба Off — прежний плотный номер. Клик пишет
   `fixture_display.fixture_id`/`channel_id`; оба листа в honoured списке.
   Unit: `cell_edit_tests` (11 случаев правила). Offscreen на mean girls
   (`Fixture 20 At 50` — 101/101) diff 407 px; `Fixture 61 At 50` печатает
   `667:91`. Старая заметка «101 нигде в файле нет» опровергнута.

9. **Link Encoders на Sequence Executor + уточнение именованных отказов
   (19.12.2026).** Официальная `h_key_of_sheet_options_tools.html`:
   «Executor Sheet: … You need to add it as a title button to enable or
   disable it. It also opens the Executor Toolbar», а `key_exec_what_are.html`
   описывает нижний ряд энкодеров Executor Toolbar: **Master, Rate, Off
   Time** для связанной последовательности. Реализовано:
   `SessionState::cue_link_encoders` (Tools/Title Buttons, общий флаг);
   при активном Sequence Executor и `Link Encoders` On панель энкодеров
   показывает `Master / Rate / Off Time` вместо атрибутов программатора
   (`console_view.cpp`). Поворот ручки 0 двигает фейдер исполнителя и
   `Console::set_sequence_master` (реальный выход); Rate и Off Time
   отказывают по имени (у `FadeTiming` нет out-fade, у `Console` нет
   множителя скорости для cue-фейдов — только `effect_speed`).
   Offscreen `GMA2_OFFSCREEN_SEQ_LINK=1` на `for_my_deepseek`:
   diff 1 971 px (область панели энкодеров); сборка без предупреждений,
   `ctest` 60/60. Контрол `Link Encoders` на Sequence Executor переведён
   из отказа в honoured (`sheet_options_tests` обновлён). Тексты отказов
   `MixColor Readout`, `Cue Color Columns`, `ScrollBar horizontal` уточнены
   по официальной `key_of_sheet_options_display`/`h_key_of_sheet_options_tools`:
   MixColor — реальные шоу несут MixColor-атрибуты (mean girls `MixColor=1`),
   но нет модели преобразования RGB/CMY и пользовательской настройки;
   Cue Color Columns — нет декодированного поля Appearance у cue;
   ScrollBar horizontal — у листов нет горизонтального переполнения
   (колонки вписываются в ширину).

10. **Mask (Local) → Load from (19.12.2026).** Справка
    `key_wfm_create_mask.html`: «Load From: This button is available when you edit a
    mask from a sheet. This allows you to load a set of mask criterions from the mask
    pool», а `key_of_sheet_options_mask_local.html`: «The mask is applied when "Enable
    Mask" is On. If "Follow Selected Mask" is also on, then the local mask is not
    applied». Реализовано: `SessionState::local_mask_filter_name` +
    `local_mask_loaded`, отдельный от `mask_filter_name` (пуловая маска для
    Enable/Follow Selected Mask). Клик `Load from` в Fixture Sheet → Mask (Local)
    циклит по именам `summary.filters` (реальные DB_FILTER шоу), диалог печатает
    выбранное имя; локальная матрица правил (`LocalMaskRules`) читает именно
    загруженный фильтр (с прежним fallback на `mask_filter_name`, если ничего не
    загружено). `Load from` переведён из отказа в honoured (Fixture). Offscreen на
    `theatre_demo_show`: `Fixture 1 At 50` + `GMA2_OFFSCREEN_LOCAL_MASK=Minus` —
    diff 1 102 px (фильтр `All` — 580 px; `Dimmer` без proven маски — 0). Сборка
    без предупреждений, `ctest` 60/60. `Save`/`Save Always` по-прежнему отказ:
    запись DB_FILTER не декодирована.
11. **Уточнение отказов `Save Mask Always` и `Link Faders` (19.12.2026).** Тексты
    причин переписаны по официальной справке:
    `key_of_sheet_options_layer_mask.html` («If the sheet has a local mask loaded
    from the mask pool and this mask is not locked, then you can activate the Save
    Mask Always function if you want changes made in the local settings to be saved
    back into the mask in the pool») → «saves the local mask back into the mask
    object in the pool; DB_FILTER write bytes are not decoded here»;
    `key_of_sheet_options_title_buttons.html` («When Link Faders are active, the
    selected fixtures and the currently selected feature is used for the Dynamic
    Channel Pages») + `ch_pages.html` (ChannelFaders, Channel Pool, dynamic pages) →
    «needs Dynamic Channel Pages: the port's fader row always shows executors 201..,
    with no ChannelFader page model». Оба остаются именованным отказом; сборка без
    предупреждений, `ctest` 60/60, offscreen exit=0.

12. **Title Buttons Set1/Set2 — реальные алиасы Prog Only / Active Only (19.12.2026).**
    По официальной `key_of_sheet_options_title_buttons.html`: «Prog Only — This is the
    Set1 button with a default assigned mask... Active Only — This is the Set2 button
    with a default assigned mask» (Channel и Fixture Sheet). `Set1`/`Set2` переведены
    из отказа в honoured на Fixture и Channel; `sheet_title_button_on(session, kind,
    label)` читает строку Title Buttons той ячейки, чей `SheetOptionsState::kind()`
    совпадает с листом (открытый диалог либо первая ячейка этого вида), и для
    Fixture/Channel считает `Prog Only`/`Set1` и `Active Only`/`Set2` одной маской
    (OR). Клик по любому из двух рядов синхронизирует парный ряд
    (`main.cpp`, Toggle handler). Channel Sheet получил реальный фильтр строк
    `channel_row_filter(order, rows, active, released, active_only, prog_only)` в
    `channel_sheet.cpp` (активные — `Programmer::raw_values`, живые+отпущенные —
    `+released_values`; непропатченные строки `fixture == 0` отбрасываются; Active
    побеждает при обоих). Тот же фильтр применён в рендере (`ui.cpp`, ChannelSheet) и
    в hit-test (`main.cpp`, channel-click) до Hide Empty Cells; заголовок листа
    отражает состояние. Offscreen: `GMA2_OFFSCREEN_SETMASK=channel_set1|channel_set2`
    (применяется после replay команд — `Window n Channel` сбрасывает опции ячейки);
    `mean girls` + `Fixture 4 At 50`: `prog-only kept 1 rows` / `active-only kept 1 rows`,
    diff 49 818 байт против несфильтрованного листа. `Set3..Set5` (Parked / Seq+ / Seq−)
    по-прежнему именованный отказ: нет парковок и флагов start/stop последовательностей
    на каналах, произвольное переназначение маски на `Set` не моделируется. Тесты:
    `sheet_options_tests` (Set1/Set2 honoured на Fixture и Channel, `Set3..Set5` всё ещё
    отказ, алиас-чтение, дефолт Fixture), `channel_sheet_tests` (`channel_row_filter`:
    off / Active / Prog / оба / пустой программатор / out-of-range индексы). Сборка без
    предупреждений, `ctest` 60/60.

13. **ScrollBar horizontal (Fixture Sheet, 19.12.2026).** `ScrollBar horizontal` на Tools
    Fixture Sheet переведён в honoured: в горизонтальном Sheet Style колонки атрибутов
    сохраняют читаемую ширину (56 px, если две помещаются; иначе 34 px; иначе 0), и
    лишние колонки прокручиваются настоящей горизонтальной полосой
    (`scrollbar_horizontal_rect`, `GMA2_OFFSCREEN_SCROLLBAR=horizontal`,
    `GMA2_OFFSCREEN_FIXHS=n`). Геометрия одна: `fixture_hscroll_layout(session, body_w)`
    (`ui.hpp/.cpp`) — total (число feature-колонок шоу), visible (`room / cell_w`),
    `level_offset` (96 при узком теле, иначе 200), `cell_w`. Рендерер берёт срез
    колонок `[first, first+shown)`, печатает заголовки и значения этого среза и рисует
    полосу (`draw_scrollbar(..., false)`) только когда `total > visible` (руководство:
    «only visible if it is needed»). Клик/перетаскивание (main.cpp) использует ту же
    функцию и `scrollbar_horizontal_rect`: thumb, track-клик по странице, drag по X
    (`scrollbar_drag_horizontal`), сброс на ButtonRelease. Клик-обработчик Fixture
    Sheet проверяет полосу ДО вертикальной полосы и до row hit-test (трек лежит поверх
    нижней строки). Offscreen `mean girls`, `Window 1 Fixture` (238 px, cell=56):
    без опции колонки подгоняются (4 колонки по 34 px); с опцией — срез
    `first=0 shown=2 cell=56 total=10/2`, заголовок `Dimmer|Position|Gob01`,
    `FIXHS=2` — `Gob02|Gob03`; diff 6 834 байт (off→on) и 2 877 (scroll 0→2).
    Sequence Executor остаётся именованным отказом: `cue_column_layout` вписывает
    колонки в ширину, горизонтального переполнения нет (текст причины уточнён и
    привязан к Sequence Executor). Channel Sheet `ScrollBar horizontal` не содержит.
    Тесты: `sheet_options_tests` (honoured на Fixture, отсутствие на Channel,
    отказ на Channel; horizontal geometry/hit/drag; `fixture_hscroll_layout`:
    total=4, 900px visible==total, 238px visible==2, 120px cell==0; bar только при
    overflow; порог `checked >= 7` после перевода опции в honoured). Сборка без
    предупреждений, `ctest` 60/60, offscreen exit=0.

14. **Mask (Local) на Channel Sheet (19.12.2026).** Официальный `key_mask_local.html`:
    «This tab is available in the Channel, Fixture, Content, and Tracking Sheets».
    Вкладка `Mask (Local)` добавлена в `kChannelTabs` с тем же набором контролов
    `kFixtureMaskLocal` (2×4 правила + Clear Fixture/Attribute Mask + Save/Save Always +
    Load from). Клик-обработчик для Channel пишет `LocalMaskRules`
    (`fixture_mask/invert/show_if/hide_if`, `attribute_*`), `Clear Fixture/Attribute Mask`
    расширены на Channel, `Load from` и рендерер (`local_mask_kept_rows`) уже работали
    для Channel. `Save`/`Save Always` остаются именованным отказом (запись DB_FILTER не
    декодирована). Offscreen `theatre_demo_show`, `Window 1 Channel`,
    `GMA2_OFFSCREEN_LOCAL_MASK=Minus`: diff 6 612 байт против несфильтрованного листа.
    Тесты: `sheet_options_tests` (Channel теперь 5 вкладок: Tools/Layer Mask/Display/
    Title Buttons/Mask (Local); контролы Channel Mask (Local) honoured; Save/Save Always
    — отказ по имени). Сборка без предупреждений, `ctest` 60/60, offscreen exit=0.

15. **ScrollBar horizontal на Sequence Executor Sheet (19.12.2026).** `cue_column_layout`
    получил параметры `scroll_px` и `natural_width`: при включённой опции колонки
    сохраняют читаемую естественную ширину (`cue_hscroll_content_width` — 756 px при
    шрифте 12, таблица весов `kCueWeight`), таблица сдвигается на `session.cue_hscroll`
    пикселей, предел — `cue_hscroll_max`; полоса рисуется только при переполнении
    (мануал: «only visible if it is needed»). Hit-test: полоса горизонтального скролла
    проверяется до вертикальной и до ячеек в `main.cpp` (клик по треку/драг по X);
    ячейки, выделение и рамка активного cue обрезаются по телу листа. Offscreen
    `mean girls`, `Window 1 Cue`: `GMA2_OFFSCREEN_CUEHS=100` → 11 колонок
    (Number|Name|Trig|Trig Time|Fade|Out Fade|Delay|Out Delay|CMD|Info|Mode) против
    5 fitted, diff 6 582 байта. Channel Sheet `ScrollBar horizontal` в списке контролов вообще не имеет —
    по официальной справке `title buttons` горизонтальная полоса есть у Fixture,
    Content, Executor и Tracking Sheets, но не у Channel. Тесты: `sheet_options_tests`
    (honoured на Fixture и SequenceExec, Channel — отказ); сборка без предупреждений,
    `ctest` 60/60, offscreen exit=0.

16. **Аудит P0: Black/Off, потеря Channel при Store, потеря значений при Native Save (19.12.2026).**
    Внешний аудит (`~/ASTRA_AUDIT_FULL.md`) нашёл три P0-дефекта; все воспроизведены тестами
    без сети и исправлены:
    - **P0-1 (единый кадр, Black/Off/tester).** `Console::tick` теперь применяет grand master
      к карте ручных каналов `channels_` (раньше масштабировался только tracked-слой, поэтому
      `Channel 1 At 50 → Black` оставлял DMX[1]=128 при master=0). `tick` кэширует кадр
      (`last_output_`, `last_raw_`, `last_attrs_`), а `dmx_frame()` конвертирует ИМЕННО его —
      монитор и sink больше не считают кадр двумя разными путями. Три слоя разделены явно:
      ручной канал (`channels_`, под grand master), cue-трекинг (`tracked_channels_`, под
      `master_` и мастером последовательности) и DMX Tester (накладывается последним и
      намеренно вне grand master — локальная проверка адреса, не защита). `Off Channel N`
      и `Off Fixture N` больше не проваливаются в ветку `Off Sequence` («Off Sequence 1»):
      ветка обновляет копии `channels_`, `attributes_`, `seats_[1]` из programmer. B.O. в UI
      синхронизирует `session.grand_master` с `Console::master` на каждом redraw и в offscreen
      после команды. B.O. — мастер, не аварийная защита. Тесты: `console_tests`
      `test_manual_channel_follows_master_and_off_clears_it` (128→0, Off→0, tester 42 при
      master=0, контроль `Fixture 1 At 37 → 94 → 0`), `test_master_scales_sent_frame`,
      `test_dmx_monitor_frame_matches_the_wire`, `test_release_all_clears_the_tester_not_the_show`.
    - **P0-2 (Store терял Channel).** `Console::store` копирует `programmer.raw_channels()`
      в `StoredCue::channels` (overwrite/merge/block/release/remove и `Update`), а не только
      fixture-значения. Репродьюсер из аудита: `Channel 1 At 50 → Store Cue 1` → `channels={1:50}`,
      Go Cue 1 после Off Channel даёт DMX[1]=128. Тест: `test_store_captures_raw_channel_values`.
    - **P0-3 (Native Save терял значения).** `save_show_native` переписан: предварительная
      проверка ДО записи отказывает по имени при fixture/attribute-значениях, block-флагах,
      изменённых label/таймингах, отсутствующем/untracked cue, адресе без level-записи,
      исчезающих из console уровнях; пустой список cue — отказ (раньше `!cues.empty()` вообще
      не было защиты). Запись идёт во временный `.tmp`, затем семантическое перечитывание
      (`decode_cue_levels`/`read_sequences_from`) сверяет `cues_written`, `levels_verified`,
      `levels_wrong_after_write`, тайминги и отсутствие удалённых, и только потом `rename`.
      Удаление cue (позиционного) чинит позиции выживших cue при сверке; при удалении
      исходный файл остаётся байт-в-байт. Эффекты — отказ по имени. `Load` очищает
      `tracked_channels_` (раньше оставался чужой трекинг). Текстовый формат получил строку
      `ch <address> <percent>`; `Store`-перезапись сохраняет `label` существующего cue.
      Тесты: `test_native_save_refuses_unrepresentable_and_preserves_source`,
      `test_native_show_gz_round_trip` (обновлён: Save обязан ответить `verified`).
      Проверено вручную на копии `theatre_demo_show`: `Delete Cue 2 → Save` даёт
      `Saved 13 cue(s), 148 level(s) verified, 1 deleted`, повторный Load — 13 cue с
      верными уровнями; на `rpu demo show` fixture-значение отказывается до записи и
      файл не создаётся.
    Сборка без предупреждений, `ctest` 60/60, offscreen exit=0.

17. **Аудит P1-1: единая карта видимых строк Fixture/Channel Sheet (19.12.2026).**
    Рендер сортировал и фильтровал строки, а клик брал `fitems[frow]` напрямую (`main.cpp`), и
    Channel-клик пропускал Mask (Local)/Follow; Vertical пропускал Feature Sort и фильтры. Введены
    два публичных входа в `ui.hpp`: `fixture_visible_rows(session, show)` (Fixture Sort → Feature
    Sort → Active/Prog Only → Mask (Local) → Layer Mask) и `channel_visible_rows(session, show)`
    (Layer Mask → Mask (Local) → Layer Mask filter → Title Buttons Set1/Set2 → Hide Empty Cells).
    Их используют оба стиля рендера, рендер Channel и оба обработчика клика; клик Fixture
    индексирует `vrows[slot]` (а не позицию в патче) в обоих стилях. Тесты: `channel-sheet`
    (`fixture_visible_rows shares sort, filters, masks and title buttons`,
    `channel_visible_rows shares masks and Hide Empty with the click handler`). Сборка без
    предупреждений, `ctest` 60/60, offscreen exit=0.

18. **Аудит P1-2: Playback Big/Small/Action Buttons достижимы и нажимаются по общей сетке (19.12.2026).**
    Обработчик клика пропускал три типа Playback-окон (охранное условие содержало только
    Pool/ChannelSheet/Setup), поэтому ни открытие редактора экзекьютора, ни Direct Action не
    вызывались. Введена одна геометрия ячеек `playback_cell_grid` / `playback_cell_rect` /
    `playback_cell_at` / `playback_cell_middle` (`playback_window.hpp/.cpp`); рендер (`ui.cpp`) и
    клик (`main.cpp`) используют её. Промежуток 3 px относится к ряду (блоки по пять), а не к
    каждой ячейке. Средняя треть ячейки открывает редактор экзекьютора ДО проверки Direct Action;
    нажатие вне средней трети выполняет `Go Sequence N` (или отказывает по имени, если Direct
    Action off / нет назначенной последовательности / нет экзекьютора под курсором). Тесты:
    `playback-window` (round-trip геометрии, промежуток, граница тела, средняя треть). Сборка без
    предупреждений, `ctest` 60/60, offscreen `Window 1 PlaybackBig` exit=0.

19. **Аудит P1-3/P1-4: пул на окно, перечитывание шоу при Load, честный Macro-клик (19.12.2026).**
    Вид пула был один на сессию: `Window 1 Group` + `Window 2 Macro` рисовали один список. В
    `SessionState` добавлено `window_pool_kind[kWindowCells]` и `pool_kind_for(cell)`; рендер
    (`render_window(..., window_cell)`, вызов из `console_view.cpp` передаёт `i`) и клик
    (`main.cpp`) читают вид своей ячейки; `Window n Group/Macro` пишет его в обе стороны
    (`main.cpp` и `offscreen.cpp`). `Load другого.show.gz` обновляет только консоль, поэтому
    `main.cpp` после команд сравнивает `console.source_show()` с путём, из которого собран
    `ShowSummary`, и перечитывает summary/browser/executor bank/Channel Sheet (`refresh_show_if_loaded`
    в `redraw`). Macro-клик раньше отвечал success без исполнения; теперь пустой слот (пустое имя)
    не кликабелен, а непустой идёт через `Macro N` (`Console::run_macro`) и честно отказывает, если
    тело показа не декодировано. Тесты: `pool-tests` (`two pool windows of different kinds differ`
    350 px, `macro click refuses when unrun and runs a stored macro`). Сборка без предупреждений,
    `ctest` 60/60, offscreen `Window 1 Group` + `Window 2 Macro` exit=0 (GROUP 32 items, MACRO 0).

20. **Аудит P1-5/P1-6: клип Stage wireframe по телу окна и Defaults восстанавливают рабочие опции (19.12.2026).**
    Ребра меша и точки/подписи Stage View рисовались в абсолютных координатах, без клипа, и линии
    выходили за тело окна (поверх заголовка). Рисование переведено в `Surface::push_viewport(x, y,
    w, h)` с локальными координатами и `pop_viewport` после цикла items (`ui.cpp`). `Load from
    Default` восстанавливал только массив диалога; добавлена `apply_sheet_options_to_session()`
    (`ui.hpp/ui.cpp`), копирующая значения всех поддержанных контролов в рабочие поля сессии
    (стиль/сортировки/маски/Readout/Font/Columns/ScrollBar/DMX/Link Mode/Set1..5), и вызываемая
    из `SheetAction::LoadFromDefault`. `save_to_default()` теперь читает файл до записи
    (`read_defaults_once()`), чтобы сохранение одного типа не затирало defaults других типов.
    Тест `sheet-options`: `Defaults restore working sheet options and survive a later save of
    another kind`. Сборка без предупреждений, `ctest` 60/60, offscreen `Window 1 StageView` exit=0.
21a. **Аудит раунд 3, P1 (20.12.2026).** Пакет 1 (`916eb76`): `Load` декодирует во временную
    модель и не стирает сессию при ошибке; не-native `Load` очищает `source_show_`; `macros_`
    очищаются при `Load`; native `Save` отказывает до записи, если группы/пресеты нельзя
    представить; `B.O.` больше не проваливается в `parse_command`; голый `Off` снимает
    ручные/трекнутые значения; сырые fade/delay каналов доходят до кадра; Highlight
    подсвечивает выбранный прибор без уровня; локальная маска работает только при
    `enable_mask && !follow_mask`; `readout.cpp` без висячей ссылки.
    Пакет 2 (этот коммит): **Title Buttons** по мануалу `key_of_sheet_options_title_buttons` —
    галочка в Sheet Options только рисует кнопку в шапке, нажатие кнопки переключает опцию
    (`FixtureDisplay.active_only/prog_only`, `ChannelDisplay.active_only/prog_only`, старт
    `false`); `press_title_button` обрабатывает нажатие и отказывает по имени (`Link Faders`);
    `apply_sheet_options_to_session` пропускает вкладку Title Buttons (не затирает Readout);
    `Load from Default` пишет ответ в статус (`set_response` + `ok`); прокрутка листов
    ограничена видимыми строками (`fixture_visible_rows`/`channel_visible_rows`) и
    `sheet_clamp_scroll`; высота тела за вычетом нижних полос (`sheet_bars_height`);
    отработанные значения Dimmer рисуются `text_dim`; Stage View — два прохода (wireframe,
    затем подписи); offscreen: один `Programmer` на консоль и кадр, `Window` одна строка
    ответа, отсутствующий `.show.gz` — отказ exit 1 вместо SIGABRT; fader fill из реального
    уровня (`playback_fader_fill`), кнопка ячейки и страница (`playback_cell_button`,
    `playback_page_first`). Тесты: `sheet-options-tests` (видимость ≠ действие, Load from
    Default, clamp), `channel-sheet-tests`, `playback_window-tests` (fill 0/40/100%, кнопка,
    страница). Сборка без предупреждений, `ctest` 60/60, offscreen exit=0.

21. **Аудит P2: сверка счётчиков в документации (19.12.2026, на тот момент).** `docs/PROJECT.md`
    приведён к измеренным значениям: коммитов 479, строк C/C++ 56 023 (`find port include src tests -name
    '*.cpp' -o -name '*.hpp' | xargs wc -l`), `port/src` 47 файлов, `port/include/gma2port` 47
    заголовков, 37 файлов `evidence/*.md`, 32 инструмента `tools/`, 61 цель `add_test`;
    арифметика A/B исправлена: 11 СОВПАДАЕТ + 30 ИСПРАВЛЕНО + 18 РЕАЛИЗОВАНО (17 «РЕАЛИЗОВАНО»
    + 1 «РАСШИРЕНО», строка 32) + 1 ПОРТ ОТКАЗЫВАЕТ = 60, НЕ ПРОВЕРЕНО 0. В `README.md`
    строка `evidence/*.md` — 37, а не 49. `tests/sheet_options_tests.cpp` изолирован через
    собственный `XDG_CONFIG_HOME` (повторный прогон больше не падает на сохранённом в
    `~/.config` default из предыдущего запуска). Сборка без предупреждений, `ctest` 60/60
    (дважды подряд), offscreen exit=0.
22. **Аудит раунд 3, P0: native Save без источника, адресный Delete/Copy Preset (20.12.2026).**
    - **P0-1.** `Console` при `Save x.show.gz` без загруженного источника отказывает ДО открытия
      файла («no source show is loaded to edit») — раньше `wants_native` был ложен и вызов
      `save_show()` перезаписывал существующий `.show.gz` текстом `gma2port-show 1`, отвечая
      «Saved N cue(s)». В `offscreen.cpp` источник выставляется (`set_source_show(summary.file)`),
      как в `main.cpp`. Non-native запись идёт в `.tmp`, читается обратно (`load_show`) и только
      потом `rename`. Тест `console-tests`: `test_native_save_without_source_keeps_target_bytes`
      (байты/SHA цели неизменны, новый файл не создаётся).
    - **P0-2.** `Delete Preset 5.1` удалял плоский Preset 5: обработчик использовал
      `ranges.front().from`. Теперь `Delete` и `Copy/Move Preset` берут ключ из
      `preset_addresses` (`preset_key(type, slot)`), а парсер заполняет `preset_addresses` и у
      источника `Copy/Move`. Тест: `Delete/Copy Preset t.s address the typed slot, never flat
      preset t` (плоский 5 и его значения остаются; `5.1` исчезает; копирование `5.1` отказывает).
    Воспроизведение аудита на копии `for_my_deepseek`: `diff before/after` пуст, `Save` в
    offscreen пишет настоящий gzip (`1f 8b`). Сборка без предупреждений, `ctest` 60/60.
23. **Аудит раунд 3, P1 хвосты (20.12.2026).** Пресет-редактор пула (`pool_edit`) пишет
    `label_preset` по ключу `type.slot` вместо `label_group(row+1)` (раньше правка имени
    Preset переименовывала Group). Mask Control bar при неприменимой маске (битмаска не
    прочитана) сохраняет прежнюю рабочую маску и отказывает с текстом «refused …; keeping
    …» вместо подмены имени. Клик по Macro ячейке шоу-макроса без декодированного тела
    отвечает «exists in the show but its commands are not decoded in this port». Timer pool
    показывает и таймеры сессии (`Assign Timer`, `Console::timers()`), не только class-297
    из шоу; клик использует тот же объединённый список. Layer Control в `SessionState`
    стартует `false` (как значение Tools-галочки) — первый клик включает полосу. Тест:
    `sheet-options-tests` (refused mask keeps working filter). Сборка без предупреждений,
    `ctest` 60/60, offscreen exit=0.
24. **Аудит раунд 4, P0 (20.12.2026): перестать терять данные в Save/Load и адресах пресетов
    (`1a8f6dc`).** Типизированный ключ пресета стал инъективным (`kTypedPresetBase`,
    `kSlotStride=1000`, `kMaxType=2000000`): `type.slot ≥ 1000` и тип вне диапазона
    отказываются, плоское и типизированное пространства ключей не пересекаются;
    `preset_address_of` — обратное декодирование. Временный файл при Save создаётся
    ЭКСКЛЮЗИВНО рядом с целью (`mkstemp`/O_EXCL), проверяется обратным чтением и только
    потом заменяет цель — чужой `.tmp` не уничтожается; текст никогда не пишется поверх
    существующего native/gzip контейнера (определение по сигнатуре, не только суффиксу).
    `Load` (native и порт-формат) декодирует и валидирует во временные модели до замены
    сессии; числовой разбор без исключений; `programmer_values_` отделены от `seats_[1]`
    (выбор прибора больше не затирает playback cue 999), HTP-слияние в `tick()`;
    native-базы (`native_patch_entries_`, `native_patch_types_`, `native_channel_attributes_`,
    `native_macros_`, `native_timers_`) заставляют Save честно отказывать после правок,
    которые нельзя записать. Тесты `console_tests`/`show_save_tests`.
25. **Аудит раунд 4, P1 (20.12.2026): результаты команд, дефолты, правила фильтров, клип
    Stage (`57d239a`).** Пакет 1: слияние результатов команд (Store Group/Preset
    делегирует результату программиста), отказ дефолтов `ok=false`, правила локальной
    маски, клип Stage, гейты заголовков/дисплеев, порядок `response_ok`. Пакет 2 (рабочее
    дерево поверх `57d239a`):
    - **Один путь команд.** Экранные эффекты команд (`Edit`, `View`, `Page`, `Window`,
      `Select Executor`, диалог незавершённой команды, `preview_on`, очистка
      `programmer_refused`) вынесены в `apply_session_command` и вызываются и по typed
      Enter, и по экранной кнопке Please/Enter; `Window 1 DMX` больше не принимается
      одним путём и не отказывает другим. `Page`/`Fd Pg` синхронизируют `current_page`;
      `B.O.` не стирает набранную строку (`line.clear()` только у Clear и исполненной
      команды); Clear снимает визуальный выбор строки/ячейки.
    - **Дефолты и маски.** `SheetOptionsState` хранит имена выбранных масок
      (`mask_filter_name`/`local_mask_filter_name`), `SavedDefault` пишет/читает их
      отдельными строками (`mask k name`, `lmask k name`), `apply_sheet_action` захватывает
      живой выбор сессии при Save to Default, `apply_sheet_options_to_session`
      восстанавливает имена и `local_mask_loaded`. Тест в `sheet-options-tests`.
    - **Title Buttons — только видимость.** Гейт `title_tab`: переключение видимости
      кнопки вкладки Title Buttons больше не пишет в рабочую модель (Follow Mask, Enable
      Mask, Active Only, Font, Readout, DMX, Channel/Fixture Display и Sequence Executor).
      Дублирующие обработчики `Fixture Sort`/`Feature Sort`/`Channel Sort` в generic-блоках
      удалены: Display-клик переключает флаг один раз, но не трогает строку Title.
    - **Feature Sort = перенос колонок.** `feature_sort_columns()` (manual
      `key_of_sheet_options_display`, H:2688–2694) двигает колонки атрибутов текущей
      вкладки (Position/Gobo/Color/Beam/Focus) вперёд, а не сортирует строки приборов;
      `fixture_visible_rows` больше не переставляет строки. Offscreen-хуки
      `GMA2_OFFSCREEN_FEATURE_SORT`/`GMA2_OFFSCREEN_TAB` детерминированно показывают
      перестановку колонок (Gobo: bbox `(142,267,211,280)`).
    - **Энкодеры и readout.** `Workspace::EncoderView` несёт `Readout`, `encoder_value_text()`
      форматирует значение через `readout_text` (Hex/Percent), `draw_encoder_label`
      принимает готовую строку; ConsoleView заполняет readout у attribute/effect-энкодеров.
      Тест `encoder-tests`.
    - **Порт-формат хранит `cattr`.** `SavedShow::channel_attributes` пишется строками
      `cattr fixture offset name`, читается и восстанавливается в `staged_patch`/`restore`;
      round-trip тест `show_save_tests`.
    - **Пул на окно.** `window_pool_scroll`/`window_pool_selected` (доступ через
      `pool_scroll_for`/`pool_selected_for`) заменили общий `pool_scroll`/`pool_selected_row`;
      рендерер, клик и колесо работают с ячейкой окна; колесо прокручивает только Pool-окно и
      не уходит за последнюю строку (`pool_layout`). Тест `pool-tests`.
    - **Стек макросов.** `Console::run_macro` защищает `pop_back` после `Load` из макроса
      (стек мог быть очищен): сломано UB, теперь проверка глубины и последнего элемента.
    - **Статус отказов.** `set_response(text, ok)` вместо `response_ok=false` перед
      `set_response(text)` в Exec toolbar, Readout, Stage bar и Sheet Options — `shown_ok`
      больше не врёт при отказе.
    Проверено: сборка без предупреждений, `ctest` 60/60, offscreen `rpu demo show` exit=0,
    отсутствующий `.show.gz` exit=1, `Page 2` меняет bbox playback `(15,284,179,397)`.
