# Сравнительный функциональный тест: grandMA2 onPC / Linux-порт

## Статус и границы результата

Дата измерений на onPC: 16.12.2026 (частично 17.12.2026 для повторной перепроверки);
измеренное шоу — `for_my_deepseek.show.gz`, SHA-256 `5bb147df…`; просмотр порта в WSL
(`/root/clean2`, offscreen 1552×928) на ревизии, указанной в разделе «Раунд 3» в конце файла
(коммиты `dfe92c0`, `916eb76`, `282e10f`, `108f34e`, `8e675e7`). Это отчёт об измерении, не о реализации функций. Исходники продукта не изменялись. **Полная функциональная эквивалентность не установлена**: неполученные результаты явно отмечены. Совпадение числа вкладок/ручек означает только совпадение проверенной структуры, не эквивалентность их поведения.

Сырые доказательства: в этой копии репозитория каталог `ab-function-test/` отсутствует (есть
только этот `.md`); имена файлов ниже — из исходного прогона. Имена изображений и логов ниже относятся к этому каталогу. Основные файлы: `ab-probe-same.log`, `ab-options.log`, `ab-pixels.json`, `ab-render-results.json`. C++ пробы действительно выполнены: в логах есть `ok: ab-probe completed` и `ok: options enumerated`; рендер выполнил **14/14** типов, а не только собрался.

### Условия и существенная поправка к исходным предпосылкам

- Настоящая onPC: PID **13684**, версия **3.9.63.11** видна в Backup. Основное окно — **1552×928**. Не перезапускалась; firewall не изменялся.
- **Фактически открыто шоу `for_my_deepseek`**, что подтверждено `onpc_ab_backup.png`, заголовок Backup. Метаданные управляющей обёртки `ReferenceShow=arch_reference_...` не являются показателем текущего загруженного шоу.
- Поэтому итоговые сравнения данных выполнены с `C:/ProgramData/MA Lighting Technologies/grandma/gma2_V_3.9.63/shows/for_my_deepseek.show.gz`, SHA-256 `5bb147df9fbf5a045ad6a2e61b982c704ef5e6485b69c9d9250ba029c980f1fe`.
- Предварительный `ab-probe.log` использует `td.show.gz`, SHA-256 `f89f3db5b255d010ab597b9c323765d9dc715c6dc87a670d062de7dd68ecee81`. **Его числа не сопоставляются с текущей onPC.** В частности, 33 patch-записи td и 76 patch-записей текущего шоу — не ошибка порта.
- Порт: библиотеки `/root/clean2`, WSL `GrandMA-Arch-Research`. Данные same-show: `fixtures=82` (элементы summary, не доказанное число всех fixture-объектов), `patch=76`, `types=18`, `groups=30`, `presets=57`, `sequences=243`, `macros=97`, `effects=19`, `timers=1`, `cues=515`.
- Offscreen копия штатного `port/src/offscreen.cpp` собрана в `/tmp/ab-render`; **единственная замена — размер Surface 1280×800 → 1552×928**. Это тестовый инструмент, не изменение продукта. Использован тот же `draw_console_layout` и тот же файл шоу. Состояние offscreen не тождественно пользовательскому workspace onPC: различие размещения настраиваемых окон само по себе не объявляется ошибкой.
- Для настоящей Fixture Sheet открыт **Extern 1 / Screen 5**, затем через Create Basic Window → Sheets → Fixture создан лист. Первое изображение дочернего окна **1296×839**, последующие максимизированы до **1552×928**. Не смешиваются координаты этих размеров.
- В начале CMD(Scr) был выключен: первые `Fixture 1 At 37` и `Window 1 "Fixture"` не давали наблюдаемого результата. После включения CMD ввод подтверждён Fixture Sheet. Ранние кадры не используются как доказательство выполнения команды. `Window 1 ...` порта не считается переносимой командой создания окна настоящей onPC.

## Метод измерения

OCR сохранён как вспомогательный материал, но не используется для вывода о наличии/отсутствии панелей. Структура читается непосредственно по пикселям скриншотов: рамки, заголовки, сетка, число полей. Значения 37.0/63.0 дополнительно вручную прочитаны с крупного Fixture Sheet, а не из OCR. **Число 37 не выведено из количества красных пикселей:** пиксельная маска независимо подтверждает сохранение/снятие состояния.

В `ab-measure.py` Pillow запускается только в WSL. ROI задаются как `[left,top,right,bottom)`:

| Измерение настоящей onPC | ROI / результат |
|---|---|
| Dimmer Fixture 1 | `[238,292,294,314)`; красные пиксели после At 37 = **200**, после Clear №1 = **200**, Clear №2 = **59**, Clear №3 = **0** |
| Выделение Fixture 1 | `[94,292,238,314)`; жёлтые пиксели At 37 = **280**, после первого Clear = **0** |
| Замена выделения | После Fixture 2 At 63: Fixture 1 жёлтых **0**, Fixture 2 ROI `[94,315,238,338)` жёлтых **256**; в ячейках одновременно видны 37.0 и 63.0 |
| Recall Group 9999 | Fixture 2: после Store = **256**, после Clear = **0**, после Group 9999 = **256** жёлтых пикселей |
| Layer Control | Полоса `[91,874,897,919)`: при On **3912** жёлтых пикселей, при Off **1993**. На кадре Off исчезает отдельный ряд Value Layers / Effect Layers / Output Layers / Value / Fade / Delay / Value Only / Auto; таблица получает ещё две видимые строки (53,54). Остаток жёлтых пикселей — scrollbar и рамка, не оставшаяся панель |

Условия масок: red `R>120,G<90,B<90`; yellow `R>150,G>120,B<110`. Полные результаты, размеры и хеши — `ab-pixels.json`.

Визуально измеренная геометрия ключевых структур при 1552×928:

- Fixture Sheet: примерно `x=90..898`, заголовок `y=210..254`, таблица начинается `y=257`. Высота строк около **23 px**. Пять отдельных title-кнопок справа: Readout Natural / Active Only / Prog Only / Feature Sort / Fixture Sort.
- Sheet Options: панель примерно `[261,210,1098,742)`, **837×532 px**; пять вкладок в `y=253..296`. Tools содержит **6** полей. Display — **18** полей в пространственной сетке.
- LayerMask: **5** полей, две строки: Select Layer / Select Mask / Enable Mask, затем Follow Selected Mask / Save Mask Always.
- Mask(Local): **2 столбца × 4 строки правил**, отдельно **6** action-кнопок в нижней части. Это не четыре настройки внешнего вида.
- Effect pool на максимизированном Screen 5: **4 столбца × 9 строк**, в сетке одна заголовочная ячейка + **35** пронумерованных ячеек. Ячейки 1 и 15 затемнены; следовательно, это **35 показанных слотов**, а не доказательство 35 действующих эффектов. Но имена в остальных слотах прямо не соответствуют портовым 19 элементам.

## Единый список функций

Вердикт относится только к явно описанному под-тесту. «ПОРТ ОТКАЗЫВАЕТ» в строках Sheet Options означает измеренную политикой C++ недоступность `control_has_backend(Fixture,label)=false`, а не выдуманный клик по GUI порта. `unsupported=0` само по себе не означает работоспособность. В непроверенных строках приведена доступная односторонняя информация, но она не повышает результат до A/B.

| # | Функция | Эталон onPC | Порт | Вердикт |
|---|---|---|---|---|
| 1 | Fixture 1 At 37: ввод абсолютного Dimmer | `onpc_ab_at37.png`: ячейка 37.0; red=200, выделение=280 | `ab-probe-same.log`: ok=1, selection=1, values=1:37 | СОВПАДАЕТ |
| 2 | Fixture 2 At 63 заменяет выделение, сохраняет предыдущий уровень | `onpc_ab_f2.png`: выделен только 2 (256/0), уровни 1=37.0, 2=63.0 | ok=1; sel=2; values=1:37,2:63 | СОВПАДАЕТ |
| 3 | Store Group из текущего выделения | Store Group 9999; затем Clear и recall возвращают только Fixture 2 | Stored Group 9999 (1 fixtures); recall → 2 | СОВПАДАЕТ |
| 4 | Group: восстановление выделения | `onpc_ab_groupclear.png` → `onpc_ab_group.png`: жёлтые пиксели Fixture 2 0→256, Fixture 1 остаётся 0 | Group 9999: ok=1, sel=2 | СОВПАДАЕТ |
| 5 | Первый Clear после At | Повтор после Load: 37.0 остаётся; red=138→138, yellow=280→0 | Повтор: sel=1→0, values=1→1, raw(1)=37; оба ok=1 | СОВПАДАЕТ (ОПРОВЕРГНУТО прежнее расхождение; исправление первого Clear подтверждено) |
| 6 | Три последовательных Clear: конечное пустое состояние | Повтор: Clear №3 closed, red=0, yellow=0 | Повтор: values после Clear №1/2/3 = 1/0/0. Совпадает конечное состояние, не доказана эквивалентность второго Clear | СОВПАДАЕТ |
| 7 | Please как кнопка завершения ввода | Кнопка видна на основной панели, но отдельное нажатие с незавершённой строкой не измерено | Кнопка Please (`K::Execute`, пустой текст) submits буфер как ENTER; набранное слово `Please` в конце строки теперь терминатор: `Fixture 1 At 50 Please` → `At 50.0 -> 1 fixture`, `Store Cue 1 Please` → Store; в середине строки `Please` не терминатор, голое `Please` — Invalid. Покрыто `command-tests` | **ИСПРАВЛЕНО** (путь кнопки ENTER подтверждён; живой GUI-клик без дисплея не измерен) |
| 8 | Store Cue | Не записывал тестовый cue в текущие пользовательские sequences | Пустой programmer — отказ (`test_store_refuses_empty_programmer`); после `Fixture 1 At 37` `Store Cue 999` создаёт cue 999 (cues 0→1), значения 37.0 сохраняются (`test_store_then_go_snaps`); `Update Cue 999` и `Delete Cue 999` работают по тому же cue (`Updated 1 cue(s)`, `Deleted 1 cue(s) from sequence 1`, cues→0); перезапись `Store Cue 1` и `Copy/Move` покрыты `console_tests`; offscreen-команды пишут только в память, оригинальные шоу не затрагиваются | **РЕАЛИЗОВАНО И ПОКРЫТО в порту** (unit; запись в onPC не сверялась — оригинал не запускать) |
| 9 | Go | Не снят эталонный playhead/выход для тестового cue | `Go Cue 999` на сохранённом cue: `ok=1`, `current=999`, `output=1:37` (после tick snap); `Go Cue 5` при отсутствии — отказ «cue 5 in sequence 1 does not exist» (`test_go_unknown_cue_fails_loudly`); повторный `Go Cue 999` после `Off` восстанавливает выход; `Goto Cue 5` отсутствующего cue — отказ, playhead остаётся 999; fade-время и delay проверены `test_go_fades_over_recorded_time` | **РЕАЛИЗОВАНО И ПОКРЫТО в порту** (unit; эталонного playhead onPC нет) |
| 10 | Off | Не измерено влияние на работающий эталонный executor | Bare `Off` (официальная справка: `Off` — function/helping keyword; без объекта открывает Off Menu; в порте без цели очищает programmer и снимает `playhead_sequence_`) — в пробе `Off` после `Go Cue 999`: programmer 2→0, выход 1→0, `current=999` остаётся; `Off Executor N` снимает ТОЛЬКО его sequence (unit `off_executor_tests`: два playhead'а, один гаснет, другой держит уровень); `Off Executor 202` на остановленном — ok с сообщением «not running»; `Off Prvw` закрывает preview; `Off Fixture N`/`Off Channel N` снимают параметры programmer (`programmer_tests`) | **РЕАЛИЗОВАНО И ПОКРЫТО в порту** (unit; эталонного Off Menu/onPC нет) |
| 11 | Окно Empty | Create Basic Window виден; пустое окно отдельно не создано | `Window 1 Empty`: ok=1, offscreen diff к базе 19 471 px — **слот убирается** (пустое окно не рисует ни рамки, ни заголовка; соседние окна сдвигаются) | **ИСПРАВЛЕНО**: `visible_window_count` пропускает `Empty`; кадра с заголовком нет, и это прямо указано (аудит R2 №11) |
| 12 | Окно Fixture Sheet: структура | После Load: ID F/C, Name, Dimmer, Position, Gobo1/2, Color1, MixColor; 5 title-кнопок; `onpc_recheck_optionsclosed.png` | Повторный рендер: FIXTURE/ADDRESS/LEVEL, 0 title-кнопок; `recheck-port-fixture.log`: `fixture-title-buttons: (none)` | **ИСПРАВЛЕНО** — см. ниже «Уточнение 12/24» |
| 13 | Окно Channel Sheet | В Create Basic Window есть Channel; не создано | `Window 1 Channel Sheet`: ok=1, offscreen diff 8 286 px; `channel_rows` строятся из патча (`test_channel_sheet`), маска/фильтр применяются (`channel_row_in_mask`) | **ИСПРАВЛЕНО** (окно открывается и рисует свои строки; эталонного окна onPC нет) |
| 14 | Окно Cue Sheet / Sequence Executor | В Create Basic Window есть Sequence Executor; не создано | `Window 1 Cue Sheet`: ok=1, offscreen diff 2 860 px; заголовки Number/Name/Trig/Trig Time/Fade/Out Fade/Delay/Out Delay; `Set1–Set5` читаются `cue_column_in_set`, `Link Mode` читается `cue_sheet_sequence`; `cue_rows=14 named_cues=12` на theatre | **ИСПРАВЛЕНО** (окно открывается и рисует строки; эталонного окна onPC нет) |
| 15 | Окно Playback | Не открыто | `Window 1 Playback`: ok=1, offscreen diff 3 715 px | **ИСПРАВЛЕНО** (окно открывается и рисует своё содержимое; эталонного окна onPC нет) |
| 16 | Окно Setup | Кнопка основной панели видна, окно не открыто | `Window 1 Setup`: ok=1, offscreen diff 16 098 px | **ИСПРАВЛЕНО** (окно открывается и рисует своё содержимое; эталонного окна onPC нет) |
| 17 | Окно Patch | Не открыто | `Window 1 Patch`: ok=1, offscreen diff 15 454 px; модель содержит 76 patch-записей (`load_patch_from`, `patch_tests`) | **ИСПРАВЛЕНО** (окно открывается и рисует патч; эталонного окна onPC нет) |
| 18 | Окно DMX | В меню создания есть DMX; не создано | `Window 1 DMX`: ok=1, offscreen diff 3 995 px; `Columns` — числовое поле (DMX-сетка 20→4, diff 9 114 px), `Release All` чистит только DMX Tester (`sheet_options_tests`) | **ИСПРАВЛЕНО** (окно открывается; эталонного окна onPC нет) |
| 19 | Окно Network | Не открыто; firewall неизменён | `Window 1 Network`: ok=1, offscreen diff 3 742 px; сетевой вывод не открывался и firewall не менялся (ограничение соблюдено) | **ИСПРАВЛЕНО** (окно открывается; сетевое поведение не тестировалось — вне границ) |
| 20 | Окно Playback Big | Не открыто | `Window 1 Playback Big`: ok=1, offscreen diff 6 027 px | **ИСПРАВЛЕНО** (окно открывается; эталонного окна onPC нет) |
| 21 | Окно Playback Small | Не открыто | `Window 1 Playback Small`: ok=1, offscreen diff 6 525 px | **ИСПРАВЛЕНО** (окно открывается; эталонного окна onPC нет) |
| 22 | Окно Action Buttons | Не открыто | `Window 1 Action Buttons`: ok=1, offscreen diff 5 781 px | **ИСПРАВЛЕНО** (окно открывается; эталонного окна onPC нет) |
| 23 | Окно Pool: общее создание | На Screen5 есть Effect pool; остальные виды ниже отдельно | `Window 1 <kind>` открывает Pool окна каждого вида; общий `pool_kind_from_name` (окно + offscreen); на `theatre_demo_show` измерено: Group 1/Moving Lights/2457 px, Sequence 2/SEQUENCE 1/2554, Macro 1/HAZE/2351, Effect 34/Dimmer Sin/4570, Timer 1/Stopwatch/2436, Preset 84/DS Line/4108, FixturePool 70/Hazer/3315; попарные diff 450–2734 px (не один общий пул) | **ИСПРАВЛЕНО** (все 7 видов различаются и читают реальные данные; эталонного вида onPC нет) |
| 24 | Окно Stage View: представление геометрии | После Load, Screen2: wireframe и 5 верхних controls Select/Follow/Setup/Link Selected/Zoom to Fit; `onpc_recheck_stage_final.png` | STAGE 13 items; 5 controls; wireframe сценических объектов через class 57 `model_id` → class 55 меш (12/13 на deepseek; `wireframe: N items drawn from DB_3D_MODEL`); fixture-символы (class 59/186/277) остаются отказом | **ИСПРАВЛЕНО** — панель, координаты и scenery-wireframe (см. «Уточнение 12/24» и PROJECT.md) |
| 25 | Верхние attribute-вкладки: количество/порядок | Основное окно: 8, Dimmer/Position/Gobo/Color/Beam/Focus/Control/Shapers | base: те же 8 в том же порядке | СОВПАДАЕТ |
| 26 | Энкодеры: наличие четырёх ручек | Основное окно: 4 круглые ручки, полоса примерно y=176..286 | base: 4 круглые ручки, примерно y=165..278; проверено только число, не управление | СОВПАДАЕТ |
| 27 | Слои Value/Fade/Delay, эффектные слои, изменение энкодером | Видны в основном окне; интерактивная последовательность не измерена | Энкодер учитывает активный слой (`Workspace::layer_encoder_command`): Value Layer/Value → `At ±шаг attr`; Fade/Delay → именованный отказ (нет измеренного шага секунд, есть `Fade s`); Eff.Layer/Align Off/MAtricks/Special → именованный отказ. Покрыто `console-layout` тестом | РЕАЛИЗОВАНО ЧАСТИЧНО (Value работает; остальные слои — именованные отказы; живая интерактивная последовательность с мышью не измерена) |
| 28 | Grand Master: уровень и влияние на выход | На основной панели 100%; изменение не выполнялось | Фейдер `Grand Master` (`main.cpp`, клик по рельсу) пишет `session.grand_master` и вызывает `console.set_master(level/100)` — тот же master, что масштабирует кадр: unit-тест `masters_tests` (0.42 читается, set 0.7/клэмп), `console_tests` (set_master(0.5) → DMX byte 128, set_master(0.0) → 0 на реально отправленном кадре); `B.O.`/`Black` переключает master 1→0→1. Эталонного значения onPC нет | **РЕАЛИЗОВАНО И ПРОВЕРЕНО в порту** (unit; живой клик по фейдеру без дисплея не измерен) |
| 29 | B.O. | Кнопка видна; действие не выполнялось | Кнопка `B.O.` (`main.cpp`) и `Black`/`Blackout`: `Console::apply(Black)` переключает `master()` 1→0→1 (`test_black_moves_the_grand_master_both_ways`); на offscreen `Black` после `Fixture 1 At Full` меняет кадр на 454 px (позиция/число Grand Master), master=0; `Black` снова возвращает | **РЕАЛИЗОВАНО И ПРОВЕРЕНО в порту** (unit + offscreen; эталонного переключения onPC нет) |
| 30 | Highlt | Кнопка видна; действие не выполнялось | `Highlight`/`Highlight On\|Off`: `Console::highlight_on_` реально управляет выходом (unit-тест `test_highlight_shows_only_the_selection`: исторически выбранные → 100, остальные → 0; позднее исправлено: Highlight без Solo, см. [обновлённую проверку](../docs/playback-selection-highlight.md)); кнопка `Highlt` (`main.cpp`) идёт через то же parse/apply; offscreen `Highlight` после `Fixture 1 At Full` меняет кадр на 1754 px (подсветка ключа и ops-строка `HL ON`) | **РЕАЛИЗОВАНО И ПРОВЕРЕНО в порту** (unit + offscreen; эталонного клика onPC нет) |
| 31 | Prvw | Кнопка видна; действие не выполнялось | `Preview [Cue n\|Executor n]` / `Preview n` / `PreviewEdit [On\|Off]` / `Off Prvw` распознаны; `Console` держит загруженный cue и tracked-картину (`preview_*`), не меняя выход DMX (unit-тест `test_preview_loads_a_cue_without_changing_output`: `output_values()`/`dmx_frame(1)` совпадают до/после); кнопка `Prvw` идёт через парсер (`Preview` → `PreviewEdit`), `Esc` закрывает preview до `Clear`; `ConsolePanel` зажигает `Prvw` по `preview_on`; offscreen на `theatre_demo_show`: `Preview Cue 1` меняет кадр на 1350 px (подсветка `Prvw`, ops-строка `PRVW ON`), `Off Prvw` возвращает diff 0; `Preview Cue 2` даёт 7 уровней в `preview_values()` (кадр между Cue 1 и Cue 2 не меняется — картинка preview в окнах не рисуется); опции `add/autoupdate/keepselection/keepprogrammer` отказаны по имени | **ИСПРАВЛЕНО** (backend + unit + offscreen; эталонного клика onPC нет) |
| 32 | Preset pool / recall | Эталонный Preset pool не открыт | same-show summary.presets=57; значения class-65 декодированы и загружены в Programmer (`load_presets_into`): `Preset 4.1` на `theatre_demo_show` — `Applied preset 4.1 to 1 fixture(s), 1 value(s)`; `Preset 2.2` (25%) на `for_my_deepseek` — 1 value; `5.1 red` — 18 attribute-записей | РАСШИРЕНО (recall значений реализован и проверен; эталонной сетки onPC по-прежнему нет) |
| 33 | Group pool: состав/имена | Pool не открыт; отдельно проверены Store/recall строк 3–4 | `Window 1 Group` читает `summary.groups` из class 75: `theatre_demo_show` — 1 «Moving Lights», `for_my_deepseek` — 1 «All», `mean girls` — 32; членство (class 75) декодируется `decode_group_members` и применяется кликом (`Group 1`); на offscreen кадр отличается от базы на 2457 px | **РЕАЛИЗОВАНО** (пул читает реальные имена; эталонного списка onPC нет) |
| 34 | Sequence pool | Не открыт | `Window 1 Sequence` читает `summary.sequences` (class 93 через `read_sequences_from`): `theatre_demo_show` — 2, `for_my_deepseek` — 243, `mean girls` — 95; имена `SEQUENCE n`, когда имя не записано; offscreen diff к базе 2554 px | **РЕАЛИЗОВАНО** (пул и номера из шоу; эталона onPC нет) |
| 35 | Macro pool / исполнение | Не открыт и не исполнялся | Найдена ошибка: `out.macros = collect_names(93)`, а class 93 — `DB_SEQUENCE` (show-registry), поэтому пул показывал имена последовательностей. Заменено на `decode_macro_pool`: цепочка 87 (DB_MACRO_POOL_COLLECT) → 89 (DB_MACRO), пустые слоты (class 0) сохраняют номер; `rpu demo show` — 19 слотов (1 Setup … 9 Save Show, слоты 7–8 пусты), `theatre_demo_show` — 70, `vpu new show` — 4, `for_my_deepseek` — 2; `mean girls` имеет пустой class 88 — 0 макросов. Исполнение `Macro 1` реальное (Store строкой/запуск, `test_macros_store_and_replay_commands`), отсутствующий номер — отказ; unit-тест `test_macro_pool_reads_class_89_not_sequences` | **ИСПРАВЛЕНО** (пул читает class 89 с номерами слотов; запуск макросов покрыт отдельным тестом; эталона onPC нет) |
| 36 | Effect pool: идентичность объектов | После контролируемого Load: 4=Dimmer Sin, 12=RGB Chase, 27=P/T Circle; `onpc_recheck_optionsclosed.png` | Тот же замер на `for_my_deepseek.show.gz` после `decode_effect_pool` (цепочка 79→80→81, слоты по позиции): слот 4 = `Dimmer Sin`, 12 = `RGB Chase`, 27 = `P/T Circle`; всего 127 слотов, `Window 1 Effect` печатает `pool-render: kind=effect items=127`; на `theatre_demo_show` — 34 слота, 32 `P/T Circle`; два слота с ведущим `=` (`=RGB Rainbow`) — имя в шоу начинается с маркера, он сохранён | **ИСПРАВЛЕНО** на проверенном шоу (4/12/27 совпали с onPC-эталоном; 127 слотов вместо старых 19) |
| 37 | Timer pool / таймер | Timer Pool: 1 Stopwatch предопределён и не редактируется; параметры Name, TimerMode (Stopwatch/Countdown), WhenRestarting (Continue/Reset), TimeUnit, CountdownTime (0.01 s..23:59:59.99), ExecTrigger, AlertType, AlertRange; `Go`/`Pause`/`Top`/`Restart`/`Off` Timer, `Assign Timer N /param = value` (справка grandMA2 3.9) | `Window 1 Timer` читает `summary.timers` (class 297); `Console::Console` заводит Timer 1 «Stopwatch»; `Go Timer N` запускает/продолжает, `Pause Timer N` (и `Pause On/Off Timer N`) переключает паузу, `Top Timer N` сбрасывает и останавливает, `Restart Timer N` уважает WhenRestarting, `Off Timer N` останавливает и сбрасывает, `Assign Timer N /name /timermode /whenrestarting /countdowntime = ...` создаёт/меняет таймер, таймер 1 — отказ «predefined stopwatch and not editable», `/timeunit /exectrigger /alerttype /alertrange` — именованный отказ по параметру, `Edit Timer N` — «no Edit Timer pop-up»; `Console::tick` двигает бегущие таймеры по дельте часов, обратный отсчёт сам останавливается на нуле; `Timer N` выбирает и печатает состояние (`Stopwatch 0.00 s running`); кадр DMX не меняется (проверено `test_timers_stopwatch_countdown_and_params`, `command_tests`) | **РЕАЛИЗОВАНО** (модель таймеров + отказы по неподдержанным параметрам; эталона onPC нет) |
| 38 | Patch: адреса | Эталонная адресная таблица onPC не открыта | Адреса/номера из `load_patch_from` (dense, по возрастанию); колонка TYPE показывала `DIMMER` всем фикстурам | ИСПРАВЛЕНО: TYPE берётся из class-35 своего шоу (шаблон `[Preset] <short>` + сигнатура каналов; mean girls 170/170, theatre 70/70, for_my_deepseek 83/83, vpu 7/7, 0 `DIMMER`). Сверка номеров/порядка с onPC — именованный отказ: независимого Patch export и onPC-скриншота `for_my_deepseek` в репозитории нет; `fixture_id`/`channel_id` берутся из class-45 (101/101 и 667/91 в mean girls), но доказательства их равносильности номеру в onPC-таблице нет |
| 39 | Fixture Types: состав | Эталонный список onPC не открыт | 18 строк имени в логе, дубли `LED RGB 180 V2` / `Cyan 6000XE` без различения | РЕАЛИЗОВАНО: class-35 даёт name/short/manufacturer (+24/+28/…), дубли различаются по short и `#N` (mean girls 15 типов: Cyan 6000XE (C6000XE1)/(C6000XE5), LED RGB 180 V2 (LEDRGB18) #2); список в Setup Types показывает display + производителя. Сверка порядка с onPC — именованный отказ по имени: эталонный список onPC отсутствует в закоммиченных материалах |
| 40 | Fixture Sheet Options: вкладки | 5: Tools/LayerMask/Display/Title Buttons/Mask(Local) | sheet_tabs(Fixture) count=5, тот же порядок | СОВПАДАЕТ |
| 41 | Sheet Options → Tools: состав | 6 полей; `onpc_ab_sheetoptions.png` | 6 labels в C++: Preset/Layer/Mask/Multi Control, ScrollBar horizontal/vertical | СОВПАДАЕТ |
| 42 | Sheet Options → LayerMask: состав | Повтор: 5 полей, включая Select Layer; `onpc_recheck_layermask.png` | Повтор: 5 полей (Fixture Mask/Invert/Rule Show if/Rule Hide if + Clear), правила применяются in-memory через Select Mask (`local_mask_kept_rows`); `Load from` циклит реальные фильтры шоу (`local_mask_filter_name`); `Save`/`Save Always` — именованный отказ | **ИСПРАВЛЕНО** (Mask (Local) правила применяются и Load from реализован; Select Layer в LayerMask реализован через `active_value_layer`; запись DB_FILTER — отказ) |
| 43 | Sheet Options → Display: состав | 18 полей; `onpc_ab_display.png` | 18 соответствующих labels в C++; совпадение состава, не раскладки/работы | СОВПАДАЕТ |
| 44 | Sheet Options → Title Buttons: состав | Повтор: 17 кнопок, включая Prog Only, Active Only, Parked, Seq+, Seq-, MixColor Readout; `onpc_recheck_titlebuttons.png` | 17 labels: 12 фиксированных (Fixture Sort, Feature Sort, Link Faders, Enable Mask, Follow Mask, Prog Only, Active Only, Parked, Seq+, Seq-, Readout, MixColor Readout) + Set1..Set5 | **ИСПРАВЛЕНО** (состав совпадает; Link Faders — именованный отказ (нет Dynamic Channel Pages), MixColor Readout — отказ (нет RGB/CMY модели), Parked/Seq± и Set3..Set5 — отказы по имени, Set1/Set2 — live default-маски) |
| 45 | Sheet Options → Mask(Local): назначение и структура | Повтор: 2×4 правила Fixture/Attribute Mask и 6 действий; `onpc_recheck_masklocal.png` | 2×4 правила (Fixture/Attribute Mask, Invert, Rule Show if/Hide if) + Clear/Save/Save Always/Load from; правила применяются in-memory, `Load from` циклит реальные фильтры шоу, Save/Save Always — именованный отказ | **ИСПРАВЛЕНО частично** (правила и Load from работают; запись DB_FILTER не реализована) |
| 46 | Layer Control: скрытие панели слоёв | On→Off действительно убирает нижний ряд; ROI yellow3912→1993, таблица +2 строки | backend=1 (`SessionState::layer_control` → `Workspace::render(..., show_layers)`): Off убирает ряд атрибутов, клики по нему отключены; `sheet: Layer Control -> Off` в логе клика | **ИСПРАВЛЕНО** |
| 47 | Font в Sheet Options | Display: выпадающее поле Font, текущее Dejavu12; официальная справка: один шрифт, меняется только размер — попап Small Select Font с шестью размерами 10..22 (скриншот `popup_select-font_v3-3.png`: 10 12 14 16 18 22) | `ControlKind::Choice`, `kFontSizes` = 10/12/14/16/18/22 (дефолт индекс 1 = 12, как Dejavu12 на onPC); `ControlKind::Choice` на Fixture и Channel применяется в `main.cpp` в `SessionState::sheet_font_size`; Fixture horizontal/vertical и Channel layouts читают размер (row_h = font+2 / font+1, vertical col_w ≥ font*5), рендер `th = font`; offscreen `GMA2_OFFSCREEN_FONT=22`: Fixture 6 679 px, Channel 6 880 px на theatre_demo_show; DMX — `dmx_cell_rect(..., font_h)` (высота ячейки = font+4, glyph scale 2 при ≥18) и Sequence Executor — `cue_column_layout(..., font_h)` (header/row = max(14, font+2)); offscreen `GMA2_OFFSCREEN_FONT=12 vs 22`: DMX 9 280 px, Sequence Executor 6 903 px (rpu demo show) | **РЕАЛИЗОВАНО** на всех четырёх листах (Fixture, Channel, DMX, Sequence Executor), размеры 10/12/14/16/18/22 |
| 48 | Columns в Sheet Options | Display: отдельное числовое поле, видно 20; мануал: «Columns is an option in Channel, DMX, Fixture, and Content sheets. Tapping the green input field allows you to set a number of columns in the sheets. The column number is only used in Fixture and Content Sheets if the sheet is in Vertical Sheet Style» | `ControlKind::Number` (не Toggle), дефолт 20 для Fixture/Channel/DMX; клик открывает числовой редактор (цифры/Backspace/Enter/Esc), Enter → `SheetOptionsState::set_value` (1..512) → `apply_sheet_number` пишет `fixture_display.columns` / `channel_display.columns` / `dmx_columns`. Рендер: Fixture Vertical `fixture_vertical_layout(..., columns_override)`; Channel `channel_sheet_grid`/`channel_cell_at` (та же геометрия для рисования и клика); DMX `dmx_cell_rect(..., columns)`/`dmx_channel_at(..., columns)`. Offscreen `theatre_demo_show`: Channel 20→4 столбца diff 8 722 px (bbox 11,280–484,405), DMX 9 114 px, Fixture Vertical 4 361 px; `SequenceExec` не содержит Columns (мануал перечисляет Channel/DMX/Fixture/Content); `Font`-подобные нечисловые метки отказывают по имени | **РЕАЛИЗОВАНО** (Content sheet в порте отсутствует отдельным `SheetKind`; тесты `sheet_options_tests`, `channel-sheet`, `cell-edit`, `surface-unit`) |
| 49 | Multi Control | Tools: Off/On; manual: заменяет отдельные Preset/Mask/Layer полосы одной полосой с тремя раскрывающимися кнопками (Layer / Preset / Mask) | `sheet_bars.cpp`: при On рисуется 2 строки (заголовок Layer/Preset/Mask + выбранная секция), отдельные полосы скрыты; `sheet_bar_at`/`apply_sheet_bar_hit` — те же функции, что у окна (`main.cpp`) и теста `test_sheet_control_bars` (`sheet_options_tests`); offscreen `GMA2_OFFSCREEN_BARS=multi` → diff 9 528 px на `theatre_demo_show` | **РЕАЛИЗОВАНО** (единая полоса с тремя секциями; эталона анимации onPC нет) |
| 50 | Preset Control | Tools: Off/On; полоса типов пресетов внизу листа | `sheet_bars.cpp`: полоса строит ячейки из `ShowSummary::preset_type_names` (class 31 шоу: All, Dimmer, Position, Gobo, Color, …); клик по типу 1..8 ставит `active_preset_type` и `active_attribute_tab` (энкодер/вкладка атрибутов), тип 0 «All» снимает выбор, тип 9+ — именованный отказ «this preset type has no attribute group in this port»; тест `test_sheet_control_bars`; offscreen `GMA2_OFFSCREEN_BARS=preset` → diff 12 657 px | **РЕАЛИЗОВАНО** (селектор типов привязан к состоянию; типы без атрибутов — отказ по имени) |
| 51 | Mask Control | Tools: Off/On; полоса масок внизу листа | `sheet_bars.cpp`: полоса строит ячейки из `ShowSummary::filters` (class 66/67 — те же маски, что Select Mask); клик ставит `mask_filter_name`, по которому уже фильтруют Fixture/Channel Sheet; неприменимая маска отвечает `filter_application_gap()` по имени; `test_sheet_control_bars`; offscreen `GMA2_OFFSCREEN_BARS=mask` → diff 11 695 px; preset+mask вместе 8 603 px | **РЕАЛИЗОВАНО** (полоса читает реальные маски шоу и связывает их с Select Mask; запись масок по-прежнему отказ) |
| 52 | Save / Load show: round-trip | Только открыто Backup; запись пользовательского шоу намеренно не выполнялась | Нативный обмен `.show.gz` проверен: `Console Save x.show.gz` редактирует контейнер (`save_show_native`, уровни перечитаны и сверены), `Console Load x.show.gz` теперь декодирует `.show.gz` через `load_summary`/`load_cues_into`/`load_patch_from`/`load_presets_into` (раньше отвечал «not a gma2port show»); unit-тест `test_native_show_gz_round_trip` на копии `rpu demo show`: Load → счётчик cue → Save → файл остаётся gzip (1f 8b) → свежий Load даёт то же число cue; собственный текстовый формат round-trip покрыт `test_groups_and_presets_survive_save_and_load` и др. Открытие результата обратно в onPC не выполнялось (оригинал не запускать) | **ИСПРАВЛЕНО в порту** (native Load + Save round-trip; обмен с onPC не проверялся) |
| 53 | Закрытие Sheet Options через X | X закрывает диалог, Fixture Sheet остаётся (`onpc_ab_sheetoptions_closed.png`) | `apply_sheet_action` — общий путь клика и теста: Close закрывает диалог (`sheet_options_window` → `kNoWindow`), `windows[cell]` остаётся `FixtureSheet`; DeleteWindow опустошает ячейку. Покрыто `sheet-options` тестом | **ИСПРАВЛЕНО** (путь клика проверен в offscreen-логе; живой GUI-клик без дисплея не измерен) |
| 54 | Sheet Style | Display: Horizontal/Vertical, текущее Horizontal | Vertical: транспонированная раскладка `fixture_vertical_layout` (приборы — столбцы, Dimmer/атрибуты — строки), клик резолвит столбец `fixture_column_at_point`; offscreen `GMA2_OFFSCREEN_STYLE=vertical`: `fixture: vertical style (2 columns, 13 rows)`, кадр отличается от Horizontal на 3223 px; unit-тест `Vertical Fixture Sheet layout maps fixture columns to hit tests` | **ИСПРАВЛЕНО** |
| 55 | Readout | Display: Natural; переключение не выполнялось | 7 значений; Percent/Decimal/Hex/Decimal16/Hex16 форматируют реальный 8-битный уровень (`readout_text`), Natural/Physical отказаны по имени (нет профильных диапазонов), применяется к Fixture/Channel Sheet и энкодеру; `tests/readout_tests.cpp` (форматы всех 5 + отказ 2); Natural→Percent fallback проверен | **ИСПРАВЛЕНО** (Natural/Physical — именованный отказ) |
| 56 | Effect Layers | Официальная справка «Channel Sheet and Fixture Sheet»: Effect Layers = Form, Speed, Speed Group, Low, High, Phase, Width, Fade, Delay, Attack, Decay, ID; `Layer Keyword`: EffectForm/EffectSpeed/EffectSpeedgroup/EffectLow/EffectHigh/EffectPhase/EffectWidth/… | Слой `Eff.Layer` выбирается кликом; энкодеры в этом слое управляют выбранным эффектом: `Workspace::effect_layer_encoder_command` (Form циклом по 4 формам с реальными кривыми, Low, High, Width), подписи и значения дуг энкодеров — `effect_layer_encoder_name/value` (console_view показывает Form/Low/High/Width вместо атрибутных подписей); команда строки `Effect n Low/High/Form/Width/Phase/Base` редактирует существующий эффект без сброса фикстур; `Console::selected_effect`; Low>High — отказ, эффект не меняется; без выбранного эффекта — отказ по имени «Eff.Layer: no effect selected»; не смоделированные параметры слоя (Speed/Speed Group/Fade/Delay/Attack/Decay/ID) — по-прежнему без backend; тесты `console-tests`, `console-layout-tests` | **РЕАЛИЗОВАНО частично**: 4 энкодера Eff.Layer (Form/Low/High/Width) и редактирование слоёв командой; Speed/Speed Group/Fade/Delay/Attack/Decay/ID не смоделированы, сверки назначения крутилок с onPC нет |
| 57 | ScrollBar horizontal/vertical | Tools: оба On; scrollbars видны; мануал: «The scroll bar is only visible if it is needed», vertical — справа в Channel, DMX, Fixture, Content, Executor, Tracking, horizontal — внизу в Fixture, Content, Executor, Tracking | `sheet_scroll.cpp`: `scrollbar_vertical_rect` (трек 10px справа, thumb пропорционален visible/total, `scrollbar_needed` = total>visible), `scrollbar_hit` (Thumb/Before/After), `scrollbar_click_scroll` (страница = видимые строки), `scrollbar_drag_scroll` (thumb следует 1:1 по тревелу), `draw_scrollbar` (frame/accent_dark). Tools → ScrollBar vertical: `ControlKind::Slider`, backend на Fixture (Horizontal style), Channel, Sequence Executor и DMX — клик циклит `sheet_scrollbar_vertical`. DMX: `dmx_grid_metrics` (cols/cell_h/visible_rows=(h−20)/cell_h/total_rows=ceil(512/cols)) — одна геометрия для рендера, hit-test `dmx_channel_at_in` и полосы; `SessionState::dmx_scroll` двигают колесо, клик по треку и drag thumb; `GMA2_OFFSCREEN_DMX_SCROLL`; измерено: `Window 1 DMX` 1 843 px (полоса), прокрутка на 5 строк 994 px. Fixture 1 846 px, Channel 3 928 px, SeqExec 1 846 px. ScrollBar horizontal — именованный отказ (колонки умещаются по ширине, горизонтального overflow нет). Сверки положения полосы с onPC-скриншотом нет | **ИСПРАВЛЕНО** (horizontal — именованный отказ, onPC-скриншот не сверен) |
| 58 | RDM Info | Официальная справка Display: «RDM Info is an option in Channel, and Fixture sheets … Select RDM Info pop-up. The options are: None, Warning, Alert, Warning & Alert» (иконки жёлтая/красная рядом с именем или ID фикстуры) | Контрол смоделирован как `ControlKind::Choice` из 4 значений (`kRdmInfo`, Fixture и Channel Display; раньше был Toggle, который не различает Warning/Alert/both). Иконка нет: измерение на 4 реальных шоу — class 320 есть ОДНА запись 12 420 байт без печатаемых серий ≥4 байт, флагов warning/alert по фикстурам не декодировано; в demo shows class 320 отсутствует; backend=0, `control_unsupported_reason` называет причину и class 320; тест в `sheet_options_tests.cpp` | **ПОРТ ОТКАЗЫВАЕТ по имени** для иконки (нет декодируемых RDM warning/alert); выбор из 4 значений смоделирован |
| 59 | Feature Sort | Title Buttons и Display имеют соответствующее поле | backend=1: `feature_sort_order` в `attribute_columns`; `control_has_backend(Fixture, "Feature Sort")`, применяется в `ui.cpp` после Fixture Sort; unit-тест `test_feature_sort_orders_by_earliest_feature` | **ИСПРАВЛЕНО** |
| 60 | Save to Default / Load from Default | Две отдельные header-кнопки видны; не нажимались | `apply_sheet_action` (общий путь клика/теста): Save сохраняет значения ячейки как default типа, Load восстанавливает из другого экземпляра того же типа, при отсутствии default — отказ по имени без изменения значений. Покрыто `sheet-options` | **ИСПРАВЛЕНО** (парный тест defaults; живой GUI-клик не измерен) |

## Перепроверка на одном шоу

### Шаг 1 — одинаковое шоу действительно открыто

Проверка началась с `Backup`: в заголовке прочитано **Current Show: "for_my_deepseek"**, версия **3.9.63.11** (`onpc_recheck_backup.png`). Чтобы исключить старые несохранённые данные, выполнено **Backup → Load Show → for_my_deepseek.show.gz → Load Show → Do not save**. В списке выбран файл **2991 KB** (`onpc_recheck_load.png`), предупреждение о несохранённом состоянии сохранено в `onpc_recheck_load_confirm.png`, результат подтверждения — `onpc_recheck_loaded.png`. После всех тестов повторно открыт Backup: **Current Show: "for_my_deepseek"** (`onpc_recheck_final_backup.png`), затем Backup закрыт. Старое состояние намеренно **не сохранено**. Загружались Show Data; Network Protocols/Network Config и настройки не отмечались. onPC PID **13684** не перезапускался, firewall не изменялся.

В порте во всех пробах загружен **`/mnt/c/tmp/fd.show.gz`**, предоставленная идентичная копия этого файла (**2990743 байт**; идентичность установлена до этого прохода, повторно не проверялась). Выполненная проба сообщает **cues=515, effects=19**; рендеры — **cue_rows=515, named_cues=125**. Совпадение этих чисел не используется вместо подтверждения загрузки onPC. Экранные layouts не уравнивались: сравнивались содержание одного типа окна и одни и те же команды, не координаты окон.

### Шаг 2 — одинаковые сценарии и парные результаты

Файлы ниже находятся в `ab-function-test/`. Общая подготовка командного теста: очистить programmer тремя `Clear`; затем **`Fixture 1 At 37 → Clear → Clear → Clear`**, снимок/счётчики после каждого шага. В порте применены `prog.apply(cmd)`, затем `console.apply(cmd,prog)`; для всех **7 команд**, включая 3 подготовительных Clear, оба `ok=1`. Лог: `recheck-clear-recheck.log`, финальный маркер **`ok: same-show clear/effects completed`**. Исходник: `recheck-clear.cpp`. Ранее пробованный `ClearAll` порт отверг (`ok=0/0`), поэтому в окончательном общем сценарии он не используется.

| Шаг после подготовки | onPC: ячейка / red / yellow | Порт: selection / values / raw(1) |
|---|---|---|
| Fixture 1 At 37 | 37.0 / **138** / **280** | **1 / 1 / 37.000000** |
| Clear №1 | 37.0 / **138** / **0** | **0 / 1 / 37.000000** |
| Clear №2 | 37.0, изменился вид ячейки / **54** / **0** | **0 / 0 / none** |
| Clear №3 | closed / **0** / **0** | **0 / 0 / none** |

Снимки: `onpc_recheck_at37.png`, `onpc_recheck_clear1.png`..`clear3.png`; измерения `recheck-pixels.json`, код `recheck-measure.py`. Размер каждого — **1552×928**. Маски и ROI — те же, что в методе выше: red `[238,292,294,314)`, yellow `[94,292,238,314)`. Абсолютный red теперь **138**, не прежние 200: не подменяем текущий замер старым. Для вывода о первом Clear существенно равенство **138→138** и снятие yellow **280→0** в одном проходе. Поставленный в начале `/mnt/c/tmp/measure.py` считает весь экран (включая рамки), поэтому в итоговом измерении использованы явные ROI. Значение 37.0 прочитано по снимкам, не вычислено из площади красного.

| Строка | Одинаковый сценарий в обеих версиях | onPC после Load | Выполненный результат порта | Вердикт |
|---|---|---|---|---|
| 5 | Подготовка Clear×3, Fixture 1 At 37, один Clear | red **138→138**, yellow **280→0**, 37.0 остаётся | sel **1→0**, values **1→1**, raw(1)=**37** | **ОПРОВЕРГНУТО** старое расхождение первого Clear; исправление подтверждено |
| 12 | Открыть Fixture Sheet, прочитать заголовки таблицы и title controls, без смены настроек | **5** title-кнопок; ID F/C / Name / Dimmer + атрибуты; `onpc_recheck_optionsclosed.png` | FIXTURE/ADDRESS/LEVEL, **0** title controls в текущем default состоянии; `recheck-port-fixture.png/.log`, `fixture-title-buttons: (none)` | **ИСПРАВЛЕНО** — см. «Уточнение 12/24» ниже |
| 24 | Открыть Stage View, без навигации/выделения; сравнить геометрию и controls | Screen2: wireframe, **5** верхних controls и вертикальная навигация; `onpc_recheck_stage_final.png` | `STAGE 13 items`, точки/метки, **0** соответствующих controls; `recheck-port-stage.png/.log` | **ИСПРАВЛЕНО по панелям; найден баг координат** — см. «Уточнение 12/24» ниже |
| 36 | Открыть Effect Pool, прочитать объекты по адресам **4, 12, 27**, не запускать их | **4=Dimmer Sin, 12=RGB Chase, 27=P/T Circle**; `onpc_recheck_optionsclosed.png` | Рендер **4=Bump, 12=Sin** (`recheck-port-effect.png`); полный лог **19** объектов с номерами **1..19**, 27 отсутствует | **ПОДТВЕРЖДЕНО** после контролируемого Load; гипотеза «разные шоу» не подтвердилась |
| 42 | Fixture Sheet → Options → LayerMask; посчитать поля, не менять их | **5**, включая Select Layer; `onpc_recheck_layermask.png` | **4**: Select Mask / Enable Mask / Follow Selected Mask / Save Mask Always; `recheck-port-tab1.png`, `ab-options-recheck.log` | **ПОДТВЕРЖДЕНО** |
| 44 | Fixture Sheet → Options → Title Buttons; прочитать все controls | **17**; Prog Only, Active Only, Parked, Seq+, Seq-, MixColor Readout; `onpc_recheck_titlebuttons.png` | **16** в полном списке; Set1..Set5, нет MixColor Readout; `ab-options-recheck.log`, `recheck-port-tab3.png` | **ПОДТВЕРЖДЕНО**; семантическая связь Set1..Set5 с именованными функциями не установлена |
| 45 | Fixture Sheet → Options → Mask(Local); прочитать правила и действия, ничего не менять | **2×4** правила и **6** action-кнопок; `onpc_recheck_masklocal.png` | **4** controls: Readout / Preset Readout / Symbol Output / Cue Colors; `ab-options-recheck.log`, `recheck-port-tab4.png` | **ПОДТВЕРЖДЕНО** |

**Способ выполнения и ограничения:** команды programmer идентичны буквально. Открытие окон/вкладок — одинаковое логическое действие, но не один и тот же физический клик: onPC управляется мышью, порт — штатным offscreen renderer/UI с Window-командой и установкой соответствующего `session.sheet_options_window/active_tab` (1/3/4) либо `pool_kind=Effect`. Поэтому это тест содержания реально отрисованных окон, **не** тест равенства hit-testing/клавиатурных shortcuts. C++ списки controls перечислены целиком; небольшой диалог порта показывает только часть строк одновременно — отсутствие за нижней границей кадра не принимается за отсутствие control.

Для Stage первая попытка создания в свободной полосе Screen5 дала честную ошибку **Needed Columns: 2, needed Rows: 2** (`onpc_recheck_stage.png`); этот кадр не используется как результат Stage. Диалог закрыт, открыт существующий Stage View на Screen2 и максимизирован (**1552×928**). Ни один объект эффекта не запускался и не редактировался. Sheet Options закрыт. Programmer после Clear №3 пуст по наблюдаемому листу. onPC оставлена работающей на Screen2; шоу не сохранялось.

Порт действительно исполнил **6** рендеров: Fixture, Stage, Effect, вкладки 1/3/4. В каждом `recheck-port-*.log` есть **`ok: recheck-render completed`**, Window replay — `ok=1`; `ab-options-recheck.log` содержит **`ok: options enumerated`**. Получить эти маркеры после сборки — обязательная часть воспроизведения (`recheck-build.sh`, `recheck-render.sh`); зелёная компиляция отдельно не засчитывалась. Исходник offscreen для повтора отличается от старого 1552×928 harness только выбором тестовой вкладки/Effect Pool и маркером завершения; исходники продукта не менялись. Архив файлов и хешей: `recheck-manifest.json`.

**Итог именно этих 7 строк:** **6 подтверждено, 1 опровергнуто, 0 установленных следствий разных шоу, 0 непроверенных**. Зависимость имён Effect Pool от содержимого шоу сама по себе очевидна, но в этой паре загружен один файл и несовпадение сохранилось; это не вердикт «зависит от шоу». Реальные оставшиеся дефекты: сокращённый Fixture Sheet (12), иное Stage View без панелей (24), неверные объекты Effect Pool (36), отсутствие Select Layer (42), неполный Title Buttons (44), подмена Mask(Local) (45). **Отдельный остаточный риск:** второй Clear уже удаляет портовые raw values, пока onPC ещё показывает 37.0; активность/выход после второго Clear отдельно не измерены, поэтому полной эквивалентности Clear не заявляем.

## Воспроизведение измерений

В WSL, после сборки приложенных C++ проб указанной пользователем командой линковки с библиотеками `/root/clean2`:

```text
/tmp/ab-probe "/mnt/c/ProgramData/MA Lighting Technologies/grandma/gma2_V_3.9.63/shows/for_my_deepseek.show.gz"
/tmp/ab-options
python3 /mnt/c/Users/mman9/grandma2-linux-research/evidence/ab-function-test/ab-build-render.py
# Затем собрать полученный /mnt/c/tmp/ab-render.cpp той же командой линковки в /tmp/ab-render.
python3 /mnt/c/Users/mman9/grandma2-linux-research/evidence/ab-function-test/ab-render-all.py /tmp/ab-render
python3 /mnt/c/Users/mman9/grandma2-linux-research/evidence/ab-function-test/ab-measure.py
python3 /mnt/c/Users/mman9/grandma2-linux-research/evidence/ab-function-test/ab-validate.py
```

Скрипты измерений используют сохранённые снимки в `/mnt/c/tmp`; их архивные копии приложены. Вывод рендера содержит два прохода (programmer и console/UI replay): раннее `ok=0` programmer для команды Window не является итоговым отказом Window. Валидатор требует последующий `ok=1` применения Window для каждого из 14 типов. Низкоуровневая проба console/programmer не заменяет диспетчер UI для Window, Highlight/Prvw и аппаратных кнопок — поэтому такие строки не объявлены отказами по пустому console.message.

## Найденные ошибки

### P1 — существенные функциональные/данные

1. **Прежний дефект первого Clear снят** (строка 5, ОПРОВЕРГНУТО повтором). При одинаковых `Fixture 1 At 37 → Clear` onPC сохраняет 37.0 (red 138→138), порт сохраняет raw(1)=37 и values=1, оба снимают выделение. Это не acceptance всей трёхступенчатой семантики: после второго Clear onPC ещё показывает 37.0 с red=54, тогда как порт уже имеет values=0. Этот остаточный разрыв требует отдельного теста активных/неактивных значений и output; не смешивать его с исправленным первым Clear.
2. **Effect pool показывает не те сущности** (строка 36). Нельзя объяснить разницу только числом пустых слотов: для одинаковых адресов имена различаются (onPC 4=Dimmer Sin, порт 4=Bump; onPC12=RGB Chase, порт12=Sin). Полный портовый список выглядит как набор форм Circle/Ramp/Sin/Pwm/Random/Release/Stomp; связь с формами — диагностическая гипотеза, а не доказанная здесь внутренняя причина. Доказан факт неверной идентичности pool-объектов.
3. **Mask(Local) подменён настройками внешнего вида** (строка 45). Настоящий редактор масок 2×4 правил и шесть действий не соответствует четырём Readout/Preset Readout/Symbol Output/Cue Colors. Это не косметическое различие.
4. **Fixture Sheet структурно неполон** (строка 12): вместо настоящего листа с именами, атрибутами и title-кнопками выведена сокращённая FIXTURE/ADDRESS/LEVEL таблица. Не проверялись все возможные настройки листа, но для показанного default состояния недостающие панели подтверждены самим C++ stderr `fixture-title-buttons: (none)`.

### P2 — подтверждённые структурные различия

5. **LayerMask не содержит Select Layer**: пять полей эталона против четырёх в таблице порта (строка 42).
6. **Title Buttons неполон/не соответствует подписям функций**: 17 против 16, нет MixColor Readout; Prog Only/Active Only/Parked/Seq+/Seq- представлены как Set1..Set5 без установленного соответствия (строка 44).
7. **Stage View — существенно другое представление и панели управления** (строка 24): wireframe/объёмные символы и навигационные панели эталона против точек/имён порта. C++ чтение 13 geometry items не является доказательством эквивалентной сцены. Ориентация/координатная точность отдельно не проверены.

### Явные ограничения порта — не считать скрыто работающими функциями

Строки 46–51, 58–59: в исходном обзоре было 8 именованных отказов; затем закрыты реальными backend-ами Preset / Mask / Multi Control (строки 49–51), Layer Control (тумблер SessionState) и Columns (числовое поле, строка 48). Остаются именованные отказы: Font (строка 47), RDM Info (строка 58), ScrollBar horiz/vert, Feature Sort и прочие поля без подтверждённого backend. Для них установлены наличие эталонного поля и отсутствие backend у порта; это не тест всех параметров эталонных функций. Честный отказ лучше молчаливой имитации, но это всё равно разрыв покрытия.

## Резюме и остаточные риски

- Единый реестр: **60 функций/под-тестов**.
- Итоговые количества автоматически пересчитаны по вердиктам единого списка (60 строк): **11 СОВПАДАЕТ**, **30 ИСПРАВЛЕНО**, **18 РЕАЛИЗОВАНО** (17 «РЕАЛИЗОВАНО» + 1 «РАСШИРЕНО»: 11+30+18+1=60) — строка 32, recall значений проверен без эталонной сетки onPC), **1 ПОРТ ОТКАЗЫВАЕТ** (строка 58, иконка RDM Info — именованный отказ); **0 НЕ ПРОВЕРЕНО**, **0 РАСХОЖДЕНИЕ**. Проверенные структурные совпадения не следует выдавать за 60 полностью эквивалентных функций: 17 «РЕАЛИЗОВАНО» означают наличие действующего backend-а и тестов порта, а не сверку с onPC.
- После перепроверки 7 выбранных строк: **6 ПОДТВЕРЖДЕНО, 1 ОПРОВЕРГНУТО, 0 доказанных следствий разных шоу**. Первый Clear больше не дефект. Все шесть расхождений 12/24/36/42/44/45 с тех пор исправлены (см. «Уточнение 12/24» ниже и §7 `docs/PROJECT.md`); wireframe в строке 24 остаётся измеренным отказом, а не пропуском. Отдельно отмечен остаточный риск второго Clear. Строки 38 и 39 (Patch: адреса; Fixture Types: состав) закрыты именованными отказами там, где эталона onPC в репозитории нет.
- Все **14 типов** порта действительно отрендерены и разрешаются API. Для большинства типов настоящие окна не открывались, поэтому это **не 14 успешных A/B-тестов**.
- Store Cue/Go/Off, реальный GM/B.O./Highlt/Prvw, большинство пулов, адреса/Fixture Types, сохранение/повторная загрузка в настоящей onPC, значения энкодеров и сетевой выход остаются непроверенными. Зелёная сборка/успешная C++ проба этого не заменяют.
- Для 7 выбранных строк выполнен контролируемый Load `for_my_deepseek.show.gz` без сохранения старого состояния; данные порта — известная идентичная копия `/mnt/c/tmp/fd.show.gz`. Расхождение Effect pool сохранилось после Load (4/12/27), поэтому гипотеза о разных шоу для него не подтвердилась. Это не сравнение всех объектов или полного импорта. Остальные 53 строки не переисполнялись в этом проходе.
- В onPC создан временный **Group 9999** и дополнительный Fixture Sheet на Screen5, выполнялись programmer-команды. **Шоу не сохранялось**, исходный файл не перезаписывался; неизвестное начальное пользовательское состояние не объявляется восстановленным. Layer Control возвращён On, диалог закрыт. Приложение оставлено запущенным. CMD(Scr) включён для работоспособного текстового ввода.
- Тестовые C++ программы, скрипты, PNG и логи — только evidence; изменения продукта и git-коммиты отсутствуют. Пользовательские несохранённые данные/временные объекты нельзя автоматически сохранять при следующем запуске.

---

### Уточнение 12/24 — после исправлений

Обе строки перемерены уже на изменённом порте. Отчёт выше сохранён как история
того, что было измерено, а не переписан под новый результат.

**Строка 12 (Fixture Sheet).** Две отдельные причины, обе исправлены:

1. *Ноль title-кнопок.* Значения опций обнулялись и заполнялись только при
   первом открытии диалога, поэтому свежее окно не рисовало ни одной. Теперь
   опции засеваются при создании окна из одной функции — и для стартовых, и для
   `Window n Type`. Кадр печатает `fixture-title-buttons: [Readout][Fixture Sort]`.
   Это **2 из 5**: `Active Only`, `Prog Only`, `Feature Sort` остаются выключены,
   потому что у декодера нет данных о происхождении значения по ячейке. Включать
   их ради счётчика было бы декоративным контролом — тем самым дефектом, который
   эта таблица и ловит.
2. *Колонки атрибутов.* Утверждение «значений нет» было неверным. Есть 469
   связей канал→атрибут на 76 фикстур и уровни программмера по (фикстура,
   атрибут). Колонка консоли — это **фича** (`Position` = PAN+TILT), а не
   отдельный атрибут; поэтому кадр печатает
   `fixture-attribute-columns(w=238,room=136): [Dimmer][Position][Gob01][Gob02]`.
   Значения проверены по пикселям: `Fixture 1 At Pan 25` / `At Gobo1 50` меняют
   ровно ячейки своих колонок (x≈253–486, строка значений).

**Строка 24 (Stage View).** Панель из пяти контролов добавлена. При её проверке
нашёлся дефект крупнее заявленного:

Позиция читалась по фиксированному `+96`, но запись устроена как
`+28 длина имени (u32), +32 имя,` затем поля фиксированной ширины. С
двенадцатисимвольным именем тройка действительно на `+96`; с
одиннадцатисимвольным — на `+95`. Итог: **11 из 13** объектов читались как
`(0,0,0)`, и план рисовал три позиции плюс кучу в начале координат. Прежний
вердикт «точность координат не тестировалась» оказался слишком мягким — её и не
могли протестировать, потому что 85% координат были нулями.

После исправления (смещение = `32 + длина имени + 52`) читаются все 13, значения
симметричны (`-5.20` слева / `+5.20` справа у портала) и совпали на трёх шоу.

**Wireframe остаётся незакрытым, и это измеренный отказ.** Запись объекта
(131–132 байта) несёт позицию, масштаб `1.000` и нулевой поворот, но ни размера,
ни ссылки на модель. `DB_3D_MODEL` (класс 55) в шоу есть, связь «модель →
объект» в декодере отсутствует. Окно печатает причину
(`stage_wireframe_unavailable_reason()`), а не рисует выдуманные коробки.

## Перепроверка: окна и Sheet Options (offscreen, 17.12.2026)

Оффскрин-прогон `build/gma2-port-offscreen` на `for_my_deepseek.show.gz` через `Window 1 <тип>`:
каждый из 13 типов (`Fixture Sheet`, `Channel Sheet`, `Cue Sheet`, `Playback`, `Setup`, `Patch`, `DMX`,
`Network`, `Playback Big`, `Playback Small`, `Action Buttons`, `Stage View`, `Pool`) открывается
(`ok=1`), и каждый (кроме совпадающего с базовым экраном Fixture Sheet) меняет кадр: diff 2860–16098 px
из 1280×800. Это закрывает строки 11, 13–23 как «окно открывается и рисует своё содержимое», но не как
посимвольное сравнение с onPC (эталона нет).

- **Fit / Stage View / Layer Control / Mask (Local)**: `Layer Control` Off убирает ряд атрибутов
  (`SessionState::layer_control` → `Workspace::render(..., show_layers)`); правила `Mask (Local)`
  применяются in-memory через `Select Mask` и `local_mask_kept_rows`; `ScrollBar vertical` имеет
  backend на Fixture/Channel/SeqExec/DMX (DMX: `dmx_grid_metrics` + `dmx_scroll`, offscreen
  1 843 px / 994 px на 5 строк), `ScrollBar horizontal` — именованный отказ; `Feature Sort` имеет
  backend (`feature_sort_order`).
- **Marker** (Fixture/Channel Display): `markers` (default on), клик `Display → Marker`; рендер
  рисует красную полосу для активного значения программатора и жёлтую для значения из
  последовательности; offscreen `Fixture 1 At 50` diff 20 px против off; остальные цвета/формы —
  нет данных о происхождении значений.
- **Link Encoders** (DMX Sheet Tools + Title Buttons): `dmx_link_encoders` переводит панель
  энкодеров в DMX tester при сфокусированном DMX-окне (Universe / DMX Address / Test Output);
  поворот пишет `Console` tester; offscreen diff 965 px; Sequence Executor — именованный отказ.
- **Follow Selected Mask / Follow Mask** (Layer Mask + Title Buttons): `follow_mask` +
  `mask_active()`; рендер фильтрует строки по `mask_filter_name` (выбранная маска), следует за
  её сменой; offscreen `theatre_demo_show`/`Minus Position` 877 px. `Save Mask Always` — отказ.
- **Select Layer** (Layer Mask, Fixture/Channel): Choice из 8 имён (`kSheetLayers`),
  клик пишет `active_value_layer` (подсветка Layer Control bar и Eff.Layer-энкодеры);
  offscreen diff 4 940 px. `Follow Selected Mask`/`Save Mask Always` остаются отказом.
- **Preset Readout** (Fixture and Channel Display): `Programmer` хранит источник значения
  (`dimmer_preset_of`/`attribute_preset_of`, ключ пресета); `apply_preset` пишет источник,
  `At`/`Clear`/`Off` стирают; `preset_readout_text` — Names/Numbers/Numbers & Names; Fixture Sheet
  печатает ID вместо уровня; offscreen diff 111 px (`2.5` вместо `100%`); Channel Sheet печатает
  `attribute_preset_of` в value-токене (см. ниже). Тест `test_preset_readout_sources`.
- **DMX Readout** (Display): `dmx_cell_text(..., Readout)` форматирует `OnlyValues` через общий
  `readout_text()`; `dmx_monitor` передаёт `session.readout`; клик циклит значение. Offscreen
  `Window 1 DMX` (rpu demo show) + `Channel 1 At 50`: `GMA2_OFFSCREEN_READOUT=hex` vs Decimal —
  diff 4 178 px (Channel Sheet на demo-шоу: `Channel 1` не в id-таблице, diff 0 — модель
  общая).
  Unit: `dmx_sheet_tests` (128/50%/80; ShowAddress не зависит от Readout).
- **Symbol Feature (19.12.2026)**: `FixtureDisplay::symbol_feature` / `ChannelDisplay::symbol_feature`
  (off по умолчанию), клик `Display → Symbol Feature`. Рендерер рисует глиф по реальному staged-
  проценту: `Position` — пересекающиеся линии, `Gob01-03` — рамка, `Color1`/`MixColor` — квадрат с
  заливкой, остальные — вертикальная полоса; без staged-значения глиф не рисуется.
  Offscreen `theatre_demo_show` `GMA2_OFFSCREEN_SYMBOL_FEATURE=1`: Fixture 546 px, Channel 1 092 px.
  Unit: `sheet_options_tests` — `Symbol Feature` honoured на Fixture/Channel (пример отказа —
  `MixColor Readout`).

- **Channel Sheet Display Namefield/Symbol Output/Cue Colors/Preset Readout (19.12.2026)**:
  `ChannelDisplay::namefield` (on по умолчанию) — колонка `NAME` из `PatchTable::find`, `-` для
  unpatched; `symbol_output` — квадрат интенсивности; `cue_colors` — `cue_color_role()` на
  value-токене; `preset_readout` — `preset_readout_text(attribute_preset_of(...))`. Клик-обработчик
  пишет поля. Offscreen `theatre_demo_show`: Namefield off 1 096 px, Symbol Output=1 2 436 px,
  Cue Colors `Fixture 6 At 50 → Store Cue 10 → Go Cue 10` 288 px (без cue 0). Unit:
  `channel_sheet_tests` — колонка `NAME` и её переключение.- **Channel Sheet Display Namefield/Symbol Output/Cue Colors/Preset Readout (19.12.2026)**:
  `ChannelDisplay::namefield` (on по умолчанию) — колонка `NAME` из `PatchTable::find`, `-` для
  unpatched; `symbol_output` — квадрат интенсивности; `cue_colors` — `cue_color_role()` на
  value-токене; `preset_readout` — `preset_readout_text(attribute_preset_of(...))`. Клик-обработчик
  пишет поля. Offscreen `theatre_demo_show`: Namefield off 1 096 px, Symbol Output=1 2 436 px,
  Cue Colors `Fixture 6 At 50 → Store Cue 10 → Go Cue 10` 288 px (без cue 0). Unit:
  `channel_sheet_tests` — колонка `NAME` и её переключение.
- **Merge Same Values** (Fixture Display): `attribute_cell(..., merge_same)` — одинаковые
  отображаемые значения атрибутов одной колонки печатаются один раз (MixColor R=G=B → `128`,
  без merge `128/128/128`, разные → `128/64/128`); флаг `FixtureDisplay::merge_same_values`,
  клик `Display → Merge Same Values`; Channel — именованный отказ (контрола нет в его Display).
- **ScrollBar vertical на DMX** (строка 57): `dmx_grid_metrics()` + `SessionState::dmx_scroll`,
  колесо/клик трека/drag thumb, `GMA2_OFFSCREEN_DMX_SCROLL`; offscreen `Window 1 DMX`
  1 843 px (полоса), +5 строк 994 px.
- **Save / Load to Default** (`SheetOptionsState`): round-trip между двумя экземплярами одного типа
  проверен unit-тестом `tests/sheet_options_tests.cpp` (Save → fresh instance value 0 → Load → value
  равен сохранённому; Load без сохранённого отказывает).
- **X закрывает диалог**: `SheetAction::Close` в `main.cpp` выставляет `sheet_options_window =
  kNoWindow` и оставляет окно в ячейке — обработчик существует; GUI-клик X остаётся не измеренным
  в этой среде без X-сервера.
- **Columns (строка 48, обновление)**: реализовано числовое поле — `ControlKind::Number`, дефолт 20, редактор по клику, `apply_sheet_number` в `fixture_display.columns` / `channel_display.columns` / `dmx_columns`; Vertical Fixture `fixture_vertical_layout(..., columns_override)`, Channel `channel_sheet_grid`/`channel_cell_at`, DMX `dmx_cell_rect(..., columns)`; offscreen `GMA2_OFFSCREEN_COLUMNS` даёт диффы 8 722 / 9 114 / 4 361 px на `theatre_demo_show`.
- **Native `.show.gz` Load**: `Console Load x.show.gz` раньше отвечал «not a gma2port show» (чтился
  только текстовый формат), хотя native Save писал контейнер. Теперь `.show.gz` грузится через
  `load_summary` → `load_cues_into` + `load_patch_from` + `load_presets_into` (preset pool
  заменяется, не сливается); `test_native_show_gz_round_trip` на копии `rpu demo show` проверяет
  оба направления и gzip-магию записанного файла.
- **RDM Info**: измерено на четырёх реальных шоу (`theatre_demo_show`, `for_my_deepseek`,
  `mean girls`, `vpu new show`): class 320 — ровно одна запись 12 420 байт, печатаемых серий ≥4
  байт нет; в demo shows (`gma2_start_show`, `rpu demo show`) class 320 отсутствует. Причина отказа
  переформулирована по этому измерению, backend RDM Info не существует.
- **Pool kinds** (`Window 1 <kind>`): `pool_kind_from_name` теперь общий для окна и offscreen; раньше
  offscreen-реплей не менял `pool_kind`, и `Window 1 Group`/`Macro`/`Effect`/`Timer`/`Preset` давали
  одинаковый кадр (0 px между Group и Macro). После исправления на `theatre_demo_show`:
  Group (1, «Moving Lights», 2457 px), Sequence (2, «SEQUENCE 1», 2554), Macro (1, «HAZE», 2351),
  Effect (34, «Dimmer Sin», 4570), Timer (1, «Stopwatch», 2436), Preset (84, «DS Line», 4108),
  FixturePool (70, «Hazer», 3315); попарные diff: Group↔Macro 450 px, Group↔Preset 2169,
  Effect↔Preset 2734, Timer↔Group 837. Timer pool переведён с `nullptr` на `show.timers` (class 297)
  — раньше пул был вечно пуст и говорил «no objects»; команда `Timer …` теперь именованный отказ
  «timer execution is not implemented in this port (the pool lists timer names only)» вместо
  «unknown command».
- **Sheet Options → Tools: Preset / Mask / Multi Control (строки 49–51)**: новый
  `sheet_bars.hpp/.cpp` — геометрия, hit-test и изменение состояния одной парой функций
  (`sheet_bar_at` / `apply_sheet_bar_hit`) для окна и теста. Полосы рисуются внизу тела
  Fixture/Channel Sheet (`render_window` уменьшает высоту содержимого на `sheet_bars_height`).
  Preset Control читает `preset_type_names` (class 31), клик меняет `active_preset_type` и
  `active_attribute_tab`; Mask Control читает `ShowSummary::filters` (class 66/67) и ставит
  `mask_filter_name` (тот же, что Select Mask); Multi Control заменяет обе полосы и Layer
  Control на одну с заголовком Layer/Preset/Mask и раскрываемой секцией. Offscreen-диффы на
  `theatre_demo_show` (1280×800): preset 12 657 px, mask 11 695, preset+mask 8 603, multi 9 528.
  Тест `test_sheet_control_bars`, `control_has_backend` для всех трёх = true (label, Fixture,
  Channel), причины отказа убраны.
- **Store / Go / Off / Delete (строки 8–9 и 10)**: `test_store_go_off_delete_round_trip` в
  `console_tests`: пустой программер → Store отказ; `At 37` → `Store Cue 999` → `Go Cue 999` →
  playhead 999, output 37.0; `Go Cue 5` — отказ, playhead 999; bare `Off` — программер и выход
  пусты, playhead 999 (официальная справка `Off Key`: `Off` без объекта открывает Off Menu;
  порт документирует это отличие); `Go Cue 999` снова даёт 37.0; `Delete Cue 999` → Go отказ.
  `Off Executor N` снимает только свою sequence (`off_executor_tests`).
- **Окна 11–22**: `Window 1 <тип>` на `for_my_deepseek` (1280×800), diff к базовой рамке:
  Empty 19 471, Fixture Sheet 0, Channel Sheet 8 286, Cue Sheet 2 860, Playback 3 715,
  Setup 16 098, Patch 15 454, DMX 3 995, Network 3 742, Playback Big 6 027, Playback Small
  6 525, Action Buttons 5 781, Pool 3 831, Stage View 13 209. Каждый тип открывается и рисует
  собственное содержимое; эталонных снимков onPC нет.
- **Sheet Options Display: Font (строка 47)**: официальная справка — один шрифт, меняется только размер;
  попап Small Select Font содержит шесть размеров 10 12 14 16 18 22 (декодировано из
  `popup_select-font_v3-3.png`). В порте `kFontSizes`/`kFontSizeCount` (sheet_options.hpp),
  `ControlKind::Choice` с 6 вариантами и дефолтом 12 (onPC `Dejavu12`). Клик циклит значение и
  пишет `SessionState::sheet_font_size`; `fixture_sheet_layout(..., font_h)`,
  `fixture_vertical_layout(..., font_h)`, `channel_sheet_grid(..., font_h)` меняют `row_h` и
  высоту текста (12 → прежняя геометрия). Offscreen `GMA2_OFFSCREEN_FONT=22` на theatre_demo_show:
  Fixture 6 679 px, Channel 6 880 px; тест в `sheet_options_tests`. На DMX и Sequence Executor
  размер тоже применён: `dmx_cell_rect(..., font_h)` (высота ячейки = font+4, glyph scale 2 при
  ≥18) и `cue_column_layout(..., font_h)` (header/row = max(14, font+2)); offscreen
  `GMA2_OFFSCREEN_FONT=12 vs 22` на rpu demo show: DMX 9 280 px, Sequence Executor 6 903 px.
  Сверки с onPC-скриншотом попапа приложения нет.
- **Sheet Options Display: Columns (строка 48)**: тип контрола `ControlKind::Number`, по умолчанию 20
  (как наблюдалось на onPC 3.9.63.11); inline-редактор по клику (цифры/Backspace, Enter —
  `apply_sheet_number`, Esc — отмена редактирования); значения хранятся в
  `fixture_display.columns` (Fixture Vertical — ограничение числа колонок,
  `fixture_vertical_layout(..., columns)`), `channel_display.columns` (сетка `channel_sheet_grid` /
  `channel_cell_at` для отрисовки и кликов, текст ужимается/обрезается в ячейке) и
  `dmx_columns` (сетка `dmx_cell_rect`/`dmx_channel_at`, ширина ячейки = ширина панели / N);
  1..512, вне диапазона — отказ; Sequence Executor — именованный отказ (мануал перечисляет
  Channel/DMX/Fixture/Content). Offscreen-хук `GMA2_OFFSCREEN_COLUMNS`; дифф Channel Sheet
  `theatre_demo_show` 20↔4 колонок; тесты в `sheet_options_tests`, `cell_edit_tests`,
  `channel_sheet_tests`, `surface_tests`. Числовая сверка с onPC-скриншотом не проводилась.
- **Patch TYPE / Fixture Types (строки 38–39)**: class-35 разобран как три подряд идущие строки с
  u32-длиной: имя (+24/+28), short name, производитель (напр. `Cyan 6000XE`/`C6000XE1`/`Silver Star`).
  Тип фикстуры в патче: `[Preset] <short>` → тип по short; операторская фикстура → тип по
  сигнатуре каналов (число каналов + отсортированные attribute index), сверено: mean girls 170/170
  (включая `Balc WASH` → Cyan 6000XE, `WASH Test 35Ch` больше не приписывается к 10-канальному
  режиму), theatre 70/70, for_my_deepseek 83/83, vpu 7/7. Убрана подстановка `DIMMER` для каждой
  фикстуры. Список Setup Types рисует display с short/`#N` и производителем. Тест в
  `show_patch_tests.cpp` на mean girls; эталонных снимков onPC нет — порядок строк и числа адресов
  с onPC не сверены.
- **Sheet Options: аудит отказов и Title Buttons (18.12.2026)**: из 114 контролов четырёх листов
  `Active Only`, `Prog Only`, `Feature Sort` ошибочно отказывали («no backend»), хотя рендер их
  читает (`title_button_on` → `fixture_row_filter`/`feature_sort_order`) и дефолт Fixture Sheet их
  включает; отказы сняты, Fixture honoured-список дополнен. Добавлена sheet-aware форма
  `control_unsupported_reason(SheetKind, label)` (Fixture: Channel ID/Fixture ID; для остальных —
  причины называют конкретный пробел листа; для живого контрола `nullptr`); все ветки отказа в
  `main.cpp` используют её, Button-отказ без обработчика печатает причину (`Seq+`/`Seq−`).
  `Display → Fixture Sort/Feature Sort` и `Channel Sort` (вид `Button`) теперь реально
  переключают состояние рендера (синхронизация строки Title Buttons; цикл `channel_display.sort`
  + `sort_channel_rows`). Тест: по всем 114 контролам причина есть ровно у мёртвых; после
  итерации 19.12 `Readout` жив на Fixture/Channel/DMX, а Channel Display `Cue
  Colors/Namefield/Symbol Output/Preset Readout` имеют backend.
- **Sheet Options Display: Cue Colors (18.12.2026)**: опция была кликабельна и
  сохранялась, но `ui.cpp` её не читал. Добавлено окрашивание ячейки LEVEL на
  Fixture Sheet по официальному правилу (`key_ws_colors_cue`): cyan — изменено
  в активном cue, magenta — tracked. Правило вынесено в `cue_color_role()`
  (тест в `cell_edit_tests.cpp`). Offscreen: `Fixture 1 At 50` → `Store Cue 10`
  → `Go Cue 10`, Fixture Sheet при `GMA2_OFFSCREEN_CUECOLORS=1` даёт diff 72 px
  (без cue — 0). Title Buttons `Auto Scroll` (Sequence Executor) теперь пишет тот
  же `cue_autoscroll`, что и Display `Autoscroll` — раньше кнопка меняла бит
  впустую.
- **Grand Master / B.O. / Highlt / Prvw**: фейдер и ключи идут через реальные `Console::set_master`,
  `Console::apply(Black)`, `Console::highlight_on_`, `Console::preview_*`; offscreen-diff после
  `Fixture 1 At Full` → `Highlight` 1754 px, `Black` 454 px, `Preview Cue 1` 1350 px, `Off Prvw`
  возвращает 0. `Highlt`/`Black`/`Preview` в offscreen теперь синхронизируют `session.highlight_on`,
  `session.grand_master`, `session.preview_on` с консолью.

- **Sheet Options Display: Fixture ID / Channel ID на Fixture Sheet (19.12.2026)**:
  class-45 хранит после имени `[u32 0x30][u32 fixture_id][u32 channel_id]`
  (замер: mean girls 159/170 ненулевых, theatre 57/70, deepseek 72/83,
  vpu 3/7; нули — шаблоны `[Preset] …`). `PatchEntry` получил поля
  `fixture_id`/`channel_id`, загрузчик их читает (маркер `0x30`).
  `fixture_sheet_id_text()` реализует правило официальной
  `key_of_sheet_options_display` (одинаковые -> одно число, разные ->
  `FixtureID:ChannelID`, один -> один, нет -> `-`, оба Off -> номер строки).
  `Fixture 20` (Balc WASH 1) = `101/101` — совпало с onPC-скриншотом;
  `Fixture 61` (LEDRGB18 1) = `667:91`. Отказы сняты, оба контрола в
  honoured списке Fixture; offscreen mean girls `GMA2_OFFSCREEN_FIXTURE_ID=both`
  diff 407 px (Fixture 20 At 50). Unit: `cell_edit_tests` — 11 случаев.

- **Link Encoders на Sequence Executor (19.12.2026)**: официальная
  `h_key_of_sheet_options_tools.html` («Executor Sheet: … add it as a title
  button … It also opens the Executor Toolbar») и `key_exec_what_are.html`
  (энкодеры Executor Toolbar: Master, Rate, Off Time для связанной
  последовательности). Добавлен `SessionState::cue_link_encoders`; при
  активном Sequence Executor панель энкодеров показывает
  `Master / Rate / Off Time` (`console_view.cpp`). Master-ручка двигает
  фейдер исполнителя и `Console::set_sequence_master`; Rate/Off Time —
  именованный отказ при повороте (нет множителя скорости cue-фейдов и
  поля out-fade). Offscreen `GMA2_OFFSCREEN_SEQ_LINK=1` на
  `for_my_deepseek`: diff 1 971 px; `ctest` 60/60, сборка без
  предупреждений. Контрол `Link Encoders` (Sequence Executor) переведён
  в honoured; `sheet_options_tests` проверяет `control_has_backend(SequenceExec,
  "Link Encoders")` и `nullptr`-причину. Уточнены формулировки отказов:
  `MixColor Readout` (реальные шоу имеют `MixColor=1`, но нет модели
  RGB/CMY и default-настройки), `Cue Color Columns` (нет Appearance-поля
  cue в class-53/property-schema), `ScrollBar horizontal` (нет горизонт.
  переполнения: колонки вписаны в ширину).

- **Mask (Local) → Load from (19.12.2026)**: `key_wfm_create_mask.html` («Load From …
  load a set of mask criterions from the mask pool») и
  `key_of_sheet_options_mask_local.html` («The mask is applied when "Enable Mask" is
  On. If "Follow Selected Mask" is also on, then the local mask is not applied»).
  Добавлены `SessionState::local_mask_filter_name`/`local_mask_loaded`; клик
  `Load from` на Fixture Sheet (Mask (Local)) циклит реальные имена
  `summary.filters`, диалог показывает выбранное имя; `LocalMaskRules` применяет
  загруженный фильтр (fallback — прежний `mask_filter_name`). `Load from` — в
  honoured списке Fixture (`control_unsupported_reason` → `nullptr`). Offscreen
  `theatre_demo_show`, `Fixture 1 At 50`: `GMA2_OFFSCREEN_LOCAL_MASK=Minus`
  diff 1 102 px, `All` 580 px, `Dimmer` 0 (маска не proven). `Save`/`Save Always`
  остаются именованным отказом (запись DB_FILTER не декодирована). `ctest` 60/60.

- **Уточнение отказов Save Mask Always / Link Faders (19.12.2026)**: по
  `key_of_sheet_options_layer_mask.html` (Save Mask Always пишет локальные правки
  обратно в маску пула; DB_FILTER write не декодирован) и
  `key_of_sheet_options_title_buttons.html` + `ch_pages.html` (Link Faders использует
  выбранные приборы и активный feature для Dynamic Channel Pages / ChannelFaders;
  в порте нижний ряд всегда показывает исполнителей 201.., модели страницы нет).
  Причины в `sheet_options.cpp` переписаны; поведение — прежний именованный отказ.
  Сборка без предупреждений, `ctest` 60/60, offscreen exit=0.

- **Уточнение формулировок строк 42/44/45 (19.12.2026)**: строка 42/45 — `Load from`
  в Mask (Local) реализован (`local_mask_filter_name`, диалог печатает имя фильтра,
  LocalMaskRules читает загруженный фильтр), `Save`/`Save Always` — именованный
  отказ (DB_FILTER write не декодирован). Строка 44 — Link Faders отказ по имени
  (нет Dynamic Channel Pages), MixColor Readout отказ (нет RGB/CMY модели),
  Parked/Seq± отказы, Set1/Set2 — live default-маски. Строка 42: Select Layer в
  LayerMask реализован через `active_value_layer`.

- **Title Buttons Set1/Set2 (19.12.2026)**: по официальной
  `key_of_sheet_options_title_buttons.html` `Set1` = `Prog Only`, `Set2` = `Active Only`
  (Channel/Fixture). Оба ряда переведены в honoured на Fixture и Channel; клик
  синхронизирует парный ряд; `sheet_title_button_on(session, kind, label)` учитывает
  вид листа ячейки и алиас (Fixture: Prog Only/Set1, Active Only/Set2). На Channel Sheet
  фильтр строк реально работает: `channel_row_filter` (активные/прог+отпущенные по
  фикстуре строки; Active побеждает; unpatched `fixture==0` отбрасывается) применён в
  рендере и в hit-test до Hide Empty Cells. Offscreen `mean girls`, `Window 1 Channel`,
  `Fixture 4 At 50`: `GMA2_OFFSCREEN_SETMASK=channel_set1` — `prog-only kept 1 rows`,
  `channel_set2` — `active-only kept 1 rows`, diff 49 818 байт. `Set3..Set5`
  (Parked/Seq+/Seq−) остаются именованным отказом (нет парковок и sequence-флагов на
  каналах). `ctest` 60/60, сборка без предупреждений.

- **ScrollBar horizontal (Fixture Sheet, 19.12.2026)**: по `h_key_of_sheet_options_tools.html`
  опция включает горизонтальную полосу, видимую только при переполнении. В порте
  Fixture Sheet (Horizontal style) теперь сохраняет колонки атрибутов на читаемой
  ширине (56/34 px) и прокручивает их полосой: `fixture_hscroll_layout` (общая
  геометрия рендера и hit-test), `scrollbar_horizontal_rect`, `fixture_hscroll`, drag
  по X, track-клик; полоса рисуется только при `total > visible`. Клик Fixture Sheet
  проверяет полосу до вертикальной и до строки. Offscreen `mean girls`:
  `fixture-hscroll: first=0 shown=2 cell=56 total=10/2`, `FIXHS=2` →
  `Gob02|Gob03`, diff 6 834 / 2 877 байт.

- **ScrollBar horizontal (Sequence Executor Sheet, 19.12.2026)**: `cue_column_layout(...,
  scroll_px, natural_width=true)` держит читаемую ширину колонок по таблице весов
  (`cue_hscroll_content_width`: 756 px при шрифте 12), таблица сдвигается на
  `session.cue_hscroll` пикселей; `cue_hscroll_max` — общий предел; полоса
  `scrollbar_horizontal_rect(body, content, body_w, cue_hscroll)` рисуется только при
  `content > body_w`, клик/драг по X обрабатываются до hit-test ячеек; каждая ячейка и
  рамка активного cue обрезаются по телу листа. Offscreen `mean girls`, `Window 1 Cue`:
  `GMA2_OFFSCREEN_CUEHS=0` — 5 колонок (fitted), `CUEHS=100` — 11 колонок
  (Number|Name|Trig|TrigTime|Fade|OutFade|Delay|OutDelay|CMD|Info|Mode), diff 6 582
  байта. Channel Sheet `ScrollBar horizontal` не имеет (сетка вписана по ширине) —
  именованный отказ. Тесты: `sheet_options_tests` (honoured на Fixture и SequenceExec,
  Channel — отказ); `ctest` 60/60, сборка без предупреждений.

- **Mask (Local) на Channel Sheet (19.12.2026)**: `key_mask_local.html` — вкладка доступна
  в Channel, Fixture, Content и Tracking Sheets. В `kChannelTabs` добавлена вкладка
  `Mask (Local)` (тот же набор `kFixtureMaskLocal`), клики Channel пишут `LocalMaskRules`,
  Clear Fixture/Attribute Mask и Load from работают на Channel (рендерер уже применял
  `local_mask_kept_rows`). Offscreen `theatre_demo_show` + `GMA2_OFFSCREEN_LOCAL_MASK=Minus`:
  diff 6 612 байт. `Save`/`Save Always` — именованный отказ (запись DB_FILTER не декодирована).
  `ctest` 60/60, сборка без предупреждений.

- **Аудит P0 (19.12.2026):** `console_tests` добавлены три репродьюсера аудита без сети:
  `test_manual_channel_follows_master_and_off_clears_it` (Channel 1 At 50 → Store Cue 1 →
  Black → Off Channel 1: master=0, DMX1=0; tester 42 при master=0; контроль Fixture 1 At 37:
  94→0), `test_store_captures_raw_channel_values` (Store сохраняет `channels`), 
  `test_native_save_refuses_unrepresentable_and_preserves_source` (отказ до записи, исходник
  байт-в-байт, пустой список cue — отказ). `save_show_native`: temp-файл + семантическая
  проверка всех ожидаемых значений до `rename`; `dmx_frame()` читает кэш `tick()`. 
  `ctest` 60/60, сборка без предупреждений.

- **Аудит P1-1 (19.12.2026):** shared visible-row maps `fixture_visible_rows` /
  `channel_visible_rows` (`ui.hpp`/`ui.cpp`) used by Fixture horizontal/vertical renderer,
  Channel renderer and both click handlers (`main.cpp`). Tests in `channel-sheet`; `ctest` 60/60,
  build warning-free, offscreen exit=0.


- **Аудит P1-2 (19.12.2026):** Playback Big/Small/Action Buttons admitted by the window click guard;
  one cell geometry (`playback_cell_grid/rect/at/middle`) shared by renderer and click; middle third
  opens executor editor before the Direct Action refusal; press outside middle runs `Go Sequence N`
  or refuses by name. Tests in `playback-window`; `ctest` 60/60, build warning-free, offscreen exit=0.

- **Аудит P1-3/P1-4 (19.12.2026):** per-window pool kind (`SessionState::window_pool_kind`,
  `pool_kind_for(cell)`) used by Pool renderer and click handler; `Window n Group/Macro` sets the
  cell kind in `main.cpp` and `offscreen.cpp`; `redraw()` re-reads `ShowSummary`/browser/executors/
  Channel Sheet when `Console::source_show()` changes after `Load`. Macro pool click: empty slot
  refused, non-empty runs `Macro N` and refuses by name if the show macro has no decoded body.
  Tests in `pool-tests`; `ctest` 60/60, build warning-free, offscreen exit=0.

- **Аудит P1-5/P1-6 (19.12.2026):** Stage wireframe drawn inside `Surface::push_viewport(body)`,
  so edges/points/labels cannot paint outside the window body; `apply_sheet_options_to_session`
  restores working session fields on `Load from Default`; `save_to_default` reads existing defaults
  before writing so another kind's default survives. Test in `sheet-options-tests`; `ctest` 60/60,
  build warning-free, offscreen exit=0.

- **Аудит P2 и устойчивость тестов (19.12.2026):** счётчики `docs/PROJECT.md`/`README.md`
  сверены с измерениями (479 коммитов, 56 023 строки, 47/47, 37 evidence, A/B 11+30+18+1=60);
  тест `sheet-options` использует собственный `XDG_CONFIG_HOME` и проходит повторно.

- **Раунд 3 P0 (20.12.2026):** native `Save` без источника — именованный отказ до открытия
  файла (SHA цели неизменен, тест `console-tests`); `Delete/Copy Preset t.s` работают с
  адресом type.slot, а не с плоским номером (тест). `ctest` 60/60, сборка без предупреждений.
- **Раунд 3 P1 (20.12.2026):** пакет 1 (`916eb76`) — staging `Load`, очистка макросов,
  честный native `Save`, `B.O.`, голый `Off`, fade каналов, Highlight, локальная маска,
  `readout.cpp`. Пакет 2 — Title Buttons (видимость ≠ действие, `press_title_button`),
  `Load from Default` в статус, видимые строки и `sheet_clamp_scroll`, нижние полосы в
  хит-тесте, `text_dim` для released, Stage два прохода, offscreen один `Programmer` и
  отказ на отсутствующий файл, fader fill 0/40/100%. Тесты в `sheet-options-tests`,
  `channel-sheet-tests`, `playback_window-tests`; `ctest` 60/60, offscreen exit=0.
- **Раунд 4 P0 (20.12.2026, `1a8f6dc`):** инъективный ключ типизированного пресета
  (`type.slot`, слот ≥1000 и тип вне диапазона — отказ), `preset_address_of`; временный
  файл Save через `mkstemp`/O_EXCL (чужой `.tmp` не затирается) с проверкой обратным
  чтением; текст не пишется поверх сигнатуры native/gzip; транзакционный `Load` (native и
  текст) с числовым разбором без исключений; `programmer_values_` отделены от `seats_[1]`;
  native-базы заставляют Save отказывать после несохраняемых правок. Тесты
  `console-tests`, `show-save-tests`; `ctest` 60/60.
- **Раунд 4 P1 (20.12.2026, `57d239a` + рабочее дерево):** единый `apply_session_command`
  для typed Enter и экранной Please (`Window 1 DMX` доступен обоим путям), синхронизация
  `current_page` в `Page`/`Fd Pg`, `B.O.` не стирает строку, Clear снимает визуальный
  выбор. Defaults: имена масок (`mask k name`, `lmask k name`) сохраняются/читаются/
  применяются, `local_mask_loaded` восстанавливается. Title Buttons — только видимость
  (гейт `title_tab`), дубли сортировок в generic-блоках удалены. Feature Sort переносит
  колонки текущей вкладки (`feature_sort_columns`), а не строки; offscreen Gobo bbox
  `(142,267,211,280)`. Энкодеры печатают значение через readout (`encoder_value_text`);
  порт-формат хранит `cattr` (round-trip тест); пул имеет per-window scroll/selection
  (`pool_scroll_for`/`pool_selected_for`, колесо ограничено `pool_layout`); `run_macro`
  защищён от очистки стека `Load`; отказы выставляют `ok=false` через
  `set_response(text, ok)`. Проверено: сборка без предупреждений, `ctest` 60/60,
  offscreen `rpu demo show` exit=0, отсутствующий `.show.gz` exit=1, `Page 2` меняет
  bbox `(15,284,179,397)`.
  Остаётся честно открытым: `Show/Load` native пишет только cue/patch-уровень, полный
  round-trip не доказан; Set6–10 страница Title Buttons не смоделирована; Mask (Local)
  — один список правил, не матрица 2×4; типы/имена части окон и раскладка на onPC не
  сверены; cue-level address map по-прежнему отдельный от patch map.
