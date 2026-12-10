# Ограниченный этап после разрешения поработать с малым остатком токенов

Goal mode выключен последним явным контрактом. Пользователь разрешил короткую работу: «поработай пока у нас есть немного токенов». Полная цель native grandMA2 не достигнута. Новых агентов, переноса TLS, WinMain/Windows DLL/runtime PE loader и аппаратных/сетевых выходов в этом этапе нет.

## Подтверждённое исходное состояние
Прочитан `native-tls-initial-state.json`, созданный до паузы из version-pinned исходника:
- восемь байтов TLS: `0000000000000080`;
- signed int32 thread epoch по смещению +4: `-2147483648`;
- global epoch `0x14138a044`: `-2147483648`;
- guard `0x141ae6db0`: `0`;
- TLS index: `0`.
Это факты исходного образа, не результат работающего native TLS. ELF TLS retargeting ещё не реализован.

## Недостающая часть guard-протокола
По `.pdata` установлен точный диапазон abort helper: `[0x140b58e5c,0x140b58e8c)`.
`native-language-abort-and-stdio.txt` и `native-language-abort-instructions.txt` подтверждают:
1. захват общего critical section `0x141660c10`;
2. сброс guard в 0;
3. освобождение lock;
4. переход в общий notify helper `0x140b58f54`.
Вместе с ранее установленными header/footer это описывает основные переходы guard. Доставка C++ исключений/Windows unwind, рекурсия, wait/notify детали и безопасная замена машинных обращений остаются непроверенными. Нельзя объявлять полную семантику закрытой либо заменять эти пути фиктивным успехом.

## Найденное и исправленное расхождение startup
C initializer `0x140b58710` вызывает `0x140b59540`. Проверенные leaf getters:
- `0x140114e50` возвращает `0x141ad9360` (printf options);
- `0x14019a910` возвращает `0x141ad9388` (scanf options).
Helper делает OR с масками 4 и 2 соответственно; Windows API, TLS и среды процесса в нём нет.
Ранее probe не выполнял этот C initializer, поэтому фактические runtime printf options оказывались 1, а не 5 после OR1 в wrapper. Это не было эквивалентным полным CRT startup.

Теперь `probe.c` выполняет именно этот проверенный независимый от ОС C initializer ПОСЛЕ seccomp и ДО C++ таблицы. Проверяет полученное состояние printf=4 / scanf=2 и останавливается при несовпадении. Другие Windows C initializers НЕ запускаются.
`format.c` допускает options1 и options5 для существующего narrow integer/string subset. Широкие/float форматы, locale, truncation и остальные неизвестные контракты по-прежнему явно останавливают probe. Оба значения options проходят одни и те же реальные MS-ABI variadic tests.

## Проверка
`native-core-stdio-startup-run.log`:
- strict native GCC build прошёл;
- native mutex contention/recursion, форматирование для обеих options, aligned allocation/realloc, callbacks/LIFO, IPv4 scalar и libm bridge selftests прошли;
- 9 syscall-denial проверок прошли;
- зависшее ожидание прервано native 5-second deadline;
- восстановленный pure C initializer дал ожидаемые значения;
- vendor путь вновь остановился на прежнем TLS обращении: RIP `0x1402cf43a`, адрес `0x58`, stage1, index970, exit79.
Это корректно зафиксированный НЕУСПЕХ engine startup, не успешный тест приложения. ROOT и demo show не созданы/не загружены.
Active LSP probe двух изменённых C файлов не завершился в 1500ms: оба inconclusive, не clean. Реальный strict GCC build — положительное свидетельство компиляции.

## Следующая граница
Продолжать с уже сохранённым планом `native-elf-tls-gate.md`, без нового общего планирования. Нужны bounded анализ машинных TLS форм, входящих переходов/liveness/unwind, native guard/TLS tests и доказанный ELF TLS relocation. Не строить TEB/Windows TLS-vector, не менять FS base и не патчить неизвестные GS обращения. Все предыдущие ограничения на оригинальные файлы, licensing и реальные выходы сохраняются.
