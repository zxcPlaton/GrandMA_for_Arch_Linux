# Native multiwindow: текущая локальная итерация (26 декабря 2026)

## Критерий

Пользователь подтвердил, что Screen 2/3/4 и Extern 1/2 должны открывать реальные
отдельные окна, а не только переключать экран одного клиента. Измерения получены
на изображениях оригинала grandMA2 onPC 3.9.63.11, предоставленных самим
пользователем. Эти изображения используются приватно для сравнения и **не
публикуются**. Исходный checkpoint `ae03f583510095406e0b94d042b4dedc7519965f`
(ELF `7136205…`) сохранён; данный этап не заменяет и не теряет его историю.

## Реализация

- Один реальный X11 Display и один Console/Programmer/Patch/ExecutorBank.
  Command + отдельные native X11 окна Screen 2..6 могут одновременно быть
  открытыми. Настоящие XID, независимые GC/image/viewport, focus/resize; WM
  close дочернего окна сохраняет его arrangement/geometry и не закрывает desk.
  Кнопка существующего screen переключает его видимость, CMD поднимает Command.
- Рабочие области и текущие нормализованные frames изолированы по screen;
  пассивные окна рисуются из той же актуальной модели (DMX, programmer, cue).
  Неактивные модальные редакторы не переносятся при клике в другое окно.
  Нажатие/удержание Flash/Clear/drag привязано к XID-источнику; при потере
  фокуса временное состояние безопасно завершается. Двойной клик и выбор
  ячейки не продолжаются между экранами. Повторный drag использует новую
  точку отсчёта; внешний Configure не масштабирует соседние клиенты.
- Extern 5/6: полноразмерная сетка 15×10 (14×9 маркеров), View rail 1.31..50,
  отдельные полноценные bank presentation для Fader 1..15/16..30, Button
  101..115/116..130. Вертикальная track геометрия связана с настоящим
  выбранным физическим executor. Неизвестные soft-key функции явно
  отклоняются. Переключение обратно не уничтожает рабочую раскладку.
- По реальным PNG уточнены Screen2–4 dots, rail, nav, grouped faders/headers,
  master/time footer; оригинальные шрифты или vendor bitmap не копировались.
- Scale Create Basic Window с measured target 699×373; Setup Home и Backup
  Menu в Command panel вместо прежнего глобального перекрытия. Real
  New/Load/Save/SaveAs, confirmation и Setup↔Backup сохранены; неизвестные
  действия не притворяются доступными и не меняют show. Подтверждена только
  геометрия Home/Menu, вложенные рабочие панели сохраняют предшествующий UI.

## Границы

Pixel-identical parity не утверждается; typography, OS chrome, точные
Command Overlay/Master Section прозрачные панели, Tools/Login/At Filter/Keyboard,
полные vendor XFade/Time, непроверенные soft keys и оборудование требуют
дальнейшей реконструкции. Никакой реальный DMX output не включён.

## Проверки

Проверено на одном точном Release ELF SHA-256:
`39dcb987040c917accd2c0af9627782eeb007ed8bd198339affef440671b6330`.
`gma2-show`: `4ec993500b1634c11c9b70c23023c0f8988b5f27e260e40abae42f679c2668fb`.
Полная сборка 103 targets завершилась; **86/86 CTest** PASS и отдельные
focused Debug Setup/Backup/Surface 4/4 PASS. На stock Arch Linux 2026.12.01
с authenticated Xvfb (не Wine, не включались световые output flags):

- **19/19 GUI regression**: 17/17 прежних сценариев непрерывной серией,
  отдельный numbered chrome, canonical `live_multiwindow_acceptance.py`
  целиком без пропуска шагов. 13 независимых XID inventory checkpoints,
  шесть simultaneous mapped named X11 clients в одном root 4096×1840;
  физический Move handle, resize одного клиента без изменения соседей,
  закрытие и повторное открытие того же дочернего, оба наружных банка и
  возврат grid без утраты, actual pending Command→Please на Screen2,
  Fixture select→inactive Channel/DMX/Cue, Store/Go, cross-window held Flash
  возвращается к нулю до отпускания, saved 201 on=0. Вложенный Backup SavePath
  отменён при WM close без записи файла; Command продолжил работать, View
  Store/Clear/Recall независим, обычный рестарт сохраняет working layout,
  own Load восстанавливает DMX, закрытие Command убирает все XID. 0 output frames.
- `live_factory_acceptance.py` — PASS на четырёх измеренных client sizes,
  реальные mode buttons/open & resize, New Keep/Reset, no fake assignment,
  отдельная текущая раскладка/own scope и restart.
- `live_release_view_acceptance.py` — PASS Stage 3D/Plan, mouse View Store,
  two independent screens, Clear/Recall/restart, фактическое соответствие
  RGB565 превью, double Assign/rename, 0 window creation commands.
- `live_native_view_import_acceptance.py` — PASS на независимых synthetic
  records: empty/missing/malformed/Skip, failed Load rollback, current native
  working displays, profile picker/direct slot2, sparse View identity,
  unsupported inert rectangle, unassigned View Pool, Stage/Plan,
  native→own Save As→Load. Все synthetic входы unchanged.
- `live_factory_executor_acceptance.py` — PASS реальные 1/101/201/220,
  Store/Go/GoBack/master, внешний vertical fader и explicit unsupported
  Empty отказ. Доказанное назначение действительно сохранено в .show.
- Два настоящих разрешённых native show, read-only копии: actual Backup
  Load, rail/views, Group order, Stage, Effect refusal, pixel-stable Recall и
  unchanged sibling PASS, исходные bytes/manifests unchanged. Имена, show
  bytes и original/vendor captures не входят в опубликованные файлы.

## A/B оригинальных PNG

Нормализованы client areas; OS title, desktop, cursor и voice badge исключены.
Показатель max-channel MAE по шкале RGB 0–255 (0 = exact):

| Screen | MAE | Доля пикселей с max-channel difference >32 |
|---|---:|---:|
| 2 | 6.55 | 6.02% |
| 3 | 4.17 | 3.27% |
| 4 | 4.03 | 3.35% |
| 5 | 1.72 | 1.81% |
| 6 | 1.77 | 1.82% |
| Extern bank 1-15 | 8.08 | 9.47% |
| Extern bank 16-30 | 8.12 | 9.48% |

Рабочая пустая сетка 0.09–0.12 MAE. Это измеримое сходство, не декларация
идентичности; отличия в glyphs, навигации и отрисовке границ заметны. Оригинальные
PNG не включены, визуальным доказательством служат самостоятельные синтетические
кадры (в том числе два реальных однокадровых снимка всего Xvfb с шестью окнами,
до и после synthetic fixture programming).

## Проверенный приватный архив-кандидат

`gma2port-v1.41.0-candidate-linux-x86_64.tar.gz`, 1 886 721 байт,
SHA-256 `9a25c977203a369972dd743704a28f42b2e46598522544e16d912462a222f1d3`.
В архиве ровно два release ELF и четыре текста (INSTALL, LICENSE, fixtures/README,
shows/README). Хеши обоих извлечённых ELF совпадают с приведёнными выше. Отдельный
полный `live_release_view_acceptance.py` из этого **распакованного архива** на
чистом Arch/Xvfb пройден (реальные мышь, Stage/Plan, Screen 2 Store/Clear/Recall,
Screen 3 и Command unchanged, accuracy thumbnail, Double Assign rename, restart).
Ввод из original/native show и реальные output flags не использовались;
makepkg, полный desktop session и физический сетевой выход не проверялись.
Публичная публикация этим документом не подразумевается.
