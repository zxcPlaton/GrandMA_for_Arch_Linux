# Контрольная точка: пользователь остановил работу из-за токенов

> Актуальное продолжение: пользователь затем подтвердил интеграционный план: «Двигайся по этому плану». Работа разрешена, Goal mode остаётся выключенным. Первый compiler ELF TLS gate реализован и проверен: `native-compiler-tls-route.md`. Последний runtime log — `native-compiler-tls-first-runtime.log`: прежняя остановка970 пройдена; новая — initializer1038, TlsAlloc. Приватная генерация `generated-12-tls`; ROOT/show ещё отсутствуют. Ниже сохранена ИСТОРИЧЕСКАЯ точка паузы и её старые состояния; не принимать их за актуальный запрет или текущий код.

## Обязательная пауза
Пользователь сначала написал «стоп», затем «Сохранимся. У нас токены кончились».
Не возобновлять исследования, сборки, runtime-пробники или агентов без явного нового разрешения человека. Автоматическое /goal continuation не считать таким разрешением. Не назначать таймер возобновления.
Последний известный goal_id: `3b77f10e-32d4-4459-a994-39e29c414144`; после возобновления проверить актуальный контракт, не переиспользовать старый ID вслепую.

## Цель не завершена
Полноценная native x86-64 grandMA2 onPC 3.9.63.11 для нескольких Arch Linux ПК, без Wine, со всеми исходными функциями и поддерживаемыми устройствами. Программатор → эффекты → Store → сохранение/загрузка — первый сквозной сценарий, а не сокращённая цель. Рабочего приложения, UI, ROOT, загруженного шоу и доказанной совместимости устройств нет. Не объявлять завершение по тестам компонентов или количеству инициализаторов.

## Последний фактически выполненный пробник
`evidence/native-core-eleventh-run.log`: приватный Linux ELF запускает ограниченный путь исходных C++-инициализаторов. Остановка SIGSEGV (exit79), RIP `0x1402cf43a`, адрес `0x58`, stage1, индекс970 (`0x3ca`). ROOT-конструктор ещё не вызывался.
`evidence/native-core-tls-instructions.txt` и `native-core-tls-boundary.txt` подтверждают `MOV RAX,GS:[0x58]`, получение TLS поля +4 и signed epoch-проверку для thread-safe static. Это не очередной отсутствующий импорт, а новая граница compiler TLS ABI.
Все предшествующие журналы сохранены, включая неуспешную сборку `native-core-fifth-run.log` и исправленную `native-core-fifth-run-corrected.log`.

## Код и приватные материалы
- `tools/generate-native-core-probe.cjs`: version-pinned BUILD-TIME материализация исходных секций/подготовленной ctext в ELF, привязки только выбранных нативных функций; неизвестные импорты немедленно останавливают выполнение. Не универсальный PE loader и не готовый порт.
- `experiments/native-core/{probe.c,sync.c,heap.c,format.c,values.c,math.c,build-and-probe.sh}`.
- Приватная последняя генерация: `C:/Users/mman9/AppData/Local/GrandMA2Reference/native-core/generated-11`.
- Приватный ELF: WSL `GrandMA-Arch-Research`, `/root/grandma2-native-core-probe/native-core-probe`.
- Исходные vendor bytes, декодированные секции и ELF не публиковать. Генерации01–11 остаются локально; не удалять автоматически.
- `evidence/native-core-materialization.json` описывает последнюю генерацию. `build-and-probe.sh` принимает private generated dir и НОВЫЙ log file, отказывается перезаписывать существующий журнал, проверяет SHA исходника и ctext.
- Исходный EXE SHA256: `06cd8332f58494bde0e56e2b097993a4ca3cdf02edc0e7acb9607d5cce648924`.
- Подготовленная ctext SHA256: `d8ba0d10fff171f540d53aa9d7ba904f84cbf781991623814bb2bb3a6a18f751`.

## Проверено в последнем цикле — только соответствующий объём
- Native GCC C11, `-O1 -Wall -Wextra -Wpedantic -Wconversion -Werror`, pthread, ms_abi bridges, libm.
- Native pthread critical-section selftest: recursion, foreign-thread contention/try/ownership/destruction. Только собственный тестовый поток, до seccomp; vendor code не запускается, поток joined.
- ABI selftests: callbacks table рост/хранение/LIFO; strchr; aligned malloc/realloc сохранение данных/выравнивание/освобождение; узкий narrow integer/string variadic formatting; IPv4 scalar parsing без sockets; sin/cos/sinf/cosf мосты (НЕ численный oracle оригинала).
- 9 syscall-denial тестов и 5-секундный blocked-wait deadline перед vendor-запуском. Vendor path single-threaded, запрещены clone, реальные сеть/USB/DMX и файловые операции; разрешены только stdout/stderr writes и минимальные allocator/time syscalls.
- Native Linux entry; нет запуска оригинального WinMain, Windows DLL, runtime PE loader, PE headers/TEB/process environment. Один проверенный compiler-host initializer `140b58720` (Windows fault filter + malloc new_mode0) явно заменён native fault guards/malloc policy; НЕ пропускать другие app initializers по ошибкам.
- Windows CRT exception/unwind/teardown эквивалентность НЕ доказана; probe заканчивается через immediate exit.
- `format.c` поддерживает только установленный subset: options1, null locale, narrow integer/string formats без truncation. Неизвестные условия fail-fast. Не выдавать за полную UCRT реализацию.

## Новое статическое исследование перед остановкой
- `evidence/native-root-call-abi.txt`: ограниченный статический disassembly ROOT `140129450` и caller `140a521e0`; часть ROOT ограничена 500 инструкциями. Не считать полной ABI/liveness проверкой.
- `evidence/native-language-startup-contracts.txt`: C initializers `140b58654`, `140b58710`, `140b58d14`, guard header `140b58eec`, footer `140b58e8c`.
  - C pre-init настраивает CRT app/file/argv/locale/environment/onexit/math policies.
  - C initializer `140b58d14` создаёт Windows synchronization для static guards через CriticalSection/GetModuleHandle/GetProcAddress/ConditionVariable либо Event; в текущем native-пробнике не выполнялся.
  - Header: guard0→-1, ожидание guard-1, иначе перенос global epoch в thread epoch.
  - Footer: под lock увеличивает global epoch `14138a044`, записывает guard и TLS+4, unlock/notify.
  - Abort helper, необходимые startup эффекты и полная семантика ещё не закрыты.
- `evidence/native-tls-initial-state.json` позднее прочитан: TLS `0000000000000080`, thread epoch+4 и global epoch = INT32_MIN, guard=0, tlsIndex=0. Детали и новые abort/startup доказательства — `native-language-gate-progress.md`.
- `evidence/native-winsock-ordinal11.json`: статически установлено, что ordinal11 системной WS2_32 = inet_addr; DLL не загружалась/не выполнялась.

## Планировщик завершён, незавершённых агентов нет по последним уведомлениям
Read-only Astra run `942c3c6c-1974-4e68-a95d-a5e613e0927e`, mission `4f288d70-11df-4307-a969-f5348a2a0e34`, завершился.
План: `C:/Users/mman9/.pi/agent/sessions/--C--Users-mman9--/subagent-artifacts/outputs/942c3c6c-1974-4e68-a95d-a5e613e0927e/plans/native-elf-tls-gate.md` (прочитан полностью).
Условная рекомендация: один узкий gate статического переноса compiler TLS на настоящий ELF TLS допустим только ПОСЛЕ доказательства initial values, startup effects, header/footer/abort semantics и безопасного машинного преобразования. Реализация пока НЕ одобрена фактами и НЕ начата.
Нельзя строить Windows TLS-vector/TEB, менять FS base, угадывать register liveness, универсально патчить GS или пропускать проверки. Нужны exact-byte/hash gates, ELF TPOFF relocation, корректность register/flags/unwind/branch-entry, native multithread publication/abort/retry tests и тест самого сгенерированного машинного фрагмента. Неизвестная форма — остановка.

## После явного разрешения продолжить
1. Прочитать `AGENTS.md`, эту точку, текущие исходники и последний runtime log; подтвердить актуальный goal contract.
2. Прочитать ещё не проверенный `native-tls-initial-state.json`; завершить узкие доказательства guard/startup ABI по плану. Не повторять общую инвентаризацию/планирование.
3. Только при закрытых предпосылках реализовать один bounded ELF TLS gate. Иначе пересмотреть маршрут, не расширять молча Win32 runtime и не имитировать успешную инициализацию.
4. Сохранить ограничения и проверки изоляции. Затем требовать реального initialized ROOT/loaded demo state; оно пока отсутствует.
5. Не ремонтировать VM/host UI oracle автоматически, не трогать оригинальную установку/шоу, не включать hardware/network outputs и не обходить licensing.

Todo8 остаётся in_progress, todo9 pending. Общая цель не завершена; пауза по прямому распоряжению пользователя, а не техническое goal_blocked.
