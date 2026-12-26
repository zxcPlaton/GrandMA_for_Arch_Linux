# Проверенный локальный checkpoint: чистый профиль (26 декабря 2026)

**Не опубликован; это не финальная multiwindow версия.** Исходная задача на
этом этапе — воспроизвести измеренную заводскую пустую раскладку grandMA2
onPC 3.9.63.11 и не потерять предыдущую поддержку native show. Впоследствии
пользователь предоставил подробные PNG и отдельно уточнил требование настоящих
одновременных OS-окон; это самостоятельный следующий этап.

## Реализовано

- Чистый профиль: шесть независимых пустых рабочих областей, ни одного
  фиктивного Sheet/Sequence, физический 1 выбран без назначения; 1, 101, 201
  отдельные адреса. Store в выбранный пустой слот создаёт новую sequence
  только при успешном Store. Старый independent `.show` сохраняет legacy
  адресацию; native 201–220 не подменяют другие домены; новый .show маркирует
  `physical-v1` или `native-buttons-v1`.
- Измеренный client chrome для Command/Screen2/3/4: 10×4/16×8 grid, teal
  command bar, mode row до patch, 20 Command button slots, 15+15 numbered
  executor rows, отдельный Screen2 encoder/status footer; responsive geometry.
- Текущие нормализованные окна/frames, фокус, pool grid, Stage mode/camera
  сохраняются отдельно от ViewStore в отдельном scoped working sidecar. New Keep
  сохраняет, Check All очищает новый scope. Native supplied/explicit-empty/
  absent display различены. Native Source остаётся authority; Save As own
  сохраняет рабочий layout и Views. Ошибочная загрузка show не заменяет сессию.

## Verification

Release CMake: **86/86 CTest**, в том числе реальный independent CLI и loader,
geometry zones для 5 viewport sizes и всех 20+30+30 физических слотов.
Дополнительный отдельный Debug model harness: **6/6 CTest**.

Тот же точный ELF был выполнен в изолированном Arch Linux 2026.12.01 с
аутентифицированным stock Arch Xvfb (не Wine, не включались output flags):

- **18/18** прежних GUI сценариев, включая отдельный numbered chrome;
  прежние проверки сохранены, необходимые окна создаются мышью.
- `live_factory_acceptance.py`: no-args clean HOME, размеры client
  1920×1111, 1920×1111, 1692×1001, 1350×791; 27/105 маркеров и их позиции,
  фон #1A1A1A, olive mode strip и реальные clicks, зелёный header пустого
  выбранного 1 без утечек в другие домены; New Keep/Reset, restart и own isolation.
- `live_factory_executor_acceptance.py`: реальные Select 1/101/201/220,
  зелёные headers, Store/Please двух cue, Go/GoBack и Master, единственное
  реальное assignment 1→1; неподдержанное Time явно отказано.
- `live_release_view_acceptance.py`: Store/Clear/Recall и Plan/3D на двух
  независимых экранах, реальная RGB565 thumbnail, двойной Assign/rename,
  restart текущего layout и named Views; ни одной команды для создания окон.
- `live_native_view_import_acceptance.py`: independent synthetic profile
  picker, explicit empty/missing/malformed/Skip, failed Load rollback,
  direct profile slot, sparse buttons, unassigned View Pool, Stage/Plan,
  native→own Save As→Load; исходные fixture bytes не изменились.
- Два независимых настоящих native show, read-only копии: реальные GUI Load,
  rail, Group recall/order, Stage geometry, Effect refusal, два одинаковых
  Recall и незатронутый соседний экран; оригиналы и манифесты не изменились.
  Приватные файлы, названия, исходные captures и материалы пользователя
  не включены в Git или архив.

SHA-256 ELF `gma2-port`:
`7136205aea8bc2cfeafa4e0b8f90e6cec710e4349da72352273772fe983be246`.
`gma2-show`: `4ec993500b1634c11c9b70c23023c0f8988b5f27e260e40abae42f679c2668fb`.

## Границы

Совпадение пикселей с vendor UI не утверждается. Этот checkpoint реализует
single-window navigation с независимым состоянием, а не одновременные
X11 окна. Original font, ОС chrome, точное расположение каждого hardware
key, Extern5/6 полноэкранный executor mode, прозрачные overlays и все встроенные
диалоги ещё не восстановлены. Реальный output/USB/network hardware, MA3D
поведение, Time/XFade, полный support всей MA2 остаются за пределами этой
проверки. Следующий этап: настоящие отдельные окна, A/B новых эталонов,
проверка существовавших действий без регрессий.
