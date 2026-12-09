# Первый ELF TLS gate: выполнен, не равен готовому ядру

## Проверяемая цель этапа
Пройти конкретную остановку initializer970 / RIP0x1402cf43a, сохранив исходную бизнес-логику и не создавая Windows TEB/process environment/TLS-vector. Не цель этапа: полноценный C++ runtime, ROOT, шоу или UI.

## Статическое основание и пределы
`native-compiler-tls-gate.txt` получен новым Ghidra script `CompilerTlsGateReport.java` с `-noanalysis -readOnly` и заканчивается REPORT COMPLETE. У Java LSP нет javac; действительное выполнение Ghidra script подтверждено.
- В проверенном 20-байтовом блоке нет зарегистрированных внутренних входящих ссылок.
- Исходные байты: `65488b042558000000ba04000000488b088b040a`.
- В cached .text обнаружены64 GS инструкции. Это НЕ полный reachable-code proof, остальные обращения не переписывались.
- Три compiler helper имеют87 header,87 footer и32 abort прямых вызова. Их прочие обнаруженные ссылки — только три известные записи .pdata. Функции helper не перезаписываются: перенаправлены206 конкретных CALL/JMP инструкций длиной5 с проверкой исходных bytes и rel32 target.

## Что изменено
- `tools/compiler-tls-retarget.cjs` формирует строгий план замен; неизвестные helper refs, изменённые bytes/counts, внутренний вход или неизвестная форма выбранного блока прекращают генерацию.
- `generate-native-core-probe.cjs --compiler-tls` включает адаптацию явно, не по умолчанию. Исходный EXE остаётся полностью SHA-pinned. Новый manifest содержит207 замен:206 call sites и1 TLS block.
- Выбранный блок загружает signed epoch через реальный ELF TLS symbol/TPOFF relocation (FS), сохраняет EDX=4, flags и длину20. После MOV EAX upper32 очищены как в оригинале. RCX отличается, но для ЭТОЙ функции не используется до перезаписи: на JG-пути заменяется guard address перед header; на fallthrough-пути заменяется RAX перед string call. Следующие CMP/JG и адреса инструкций не сдвигаются. Stack/prologue не меняются.
- `language.c`: native `_Thread_local` epoch=INT32_MIN; pthread mutex/condition реализуют установленные header/footer/abort переходы. Global epoch использует исходное поле0x14138a044. Нет установки FS/GS base или Windows TLS-vector.
- Прямые вызовы идут через nearby RX jump bridges к настоящим ms_abi C functions. Windows C++ exception/unwind delivery остаётся неподдержанным: нельзя объявлять полную EH эквивалентность или готовность всего runtime. Recursive static initialization не проверена этим gate. Неисполненные catch/abort-пути не объявлять проверенными по прямому тесту abort.

## Проверки до vendor execution
`native-compiler-tls-retarget-tests.log`:7/7 Node tests — допустимый план и отказы на incomplete report, interior entry, unknown helper ref, call mismatch, missing call и unknown выбранный TLS pattern.
`native-compiler-tls-preflight.log`: strict GCC build и native-only selftests прошли. Проверены:
- фактическая сгенерированная FS/TPOFF последовательность для трёх epoch values, EDX и status flags;
- отдельный начальный TLS каждого из4 потоков;
- first/repeated/multiple guards, abort/retry;
- единственный initializer, публикация данных, принудительное ожидание трёх конкурентов и пробуждение;
- предыдущие ABI/mutex/heap/format/value/libm tests;
-9 syscall-denial tests и5-second blocked-wait deadline.
`--selftests-only` закончил работу до какого-либо vendor-кода.

`verify-native-core-elf.cjs` сравнил ВСЕ11 исходных секций с frozen source/prepared ctext и только разрешёнными IAT/code заменами. Проверил626 IAT pointers по linked symbols, каждый rel32 target и точное совпадение TLS payload с реально испытанной assembly fixture, zero-fill секции, наличие PT_TLS и отсутствие RWX LOAD.
`native-compiler-tls-elf-verification.json`: verified=true; вне заявленных замен отличий нет. ELF SHA256 `7fe4d33983cb2eb44d848c4b60442677d30249c50a512f9f5e95a54b13c2a22d`.

## Изолированный runtime — результат
После проверки этого же SHA выполнен ровно один vendor startup probe, с прежней syscall confinement и deadline.
`native-compiler-tls-first-runtime.log`: прежняя остановка970 пройдена. Новая остановка — initializer1038 (`0x40e`), `KERNEL32.dll!TlsAlloc`, caller `0x14007292a`, exit78. Нет fake-success fallback. ROOT ещё не вызван, шоу не загружено.
Системная проверка после запуска: NO_RUNNING_NATIVE_PROBE.
Active LSP checks5 изменённых путей дали0 подтверждённых clean,5 inconclusive; не трактовать это как clean. Положительные доказательства: реальный strict build, native tests, Node tests, byte audit и scoped runtime.

## Новая граница — не автоматическое расширение адаптера
`native-dynamic-tls-boundary.txt`: application/platform initializer0x140072920 делает:
1. TlsAlloc → global0x1413997fc;
2. timeGetDevCaps(buffer,8);
3. сохраняет minimum timer period в0x1417dcdb8;
4. timeBeginPeriod(minimum);
5. регистрирует destructor0x140c02760.
Это отдельные dynamic TLS и timer-service контракты, не тот же compiler-static-TLS механизм. Их native backend нужно установить отдельно по actual callers/lifetimes; не возвращать фиктивный успех и не строить TEB. Следующий смысловой результат по-прежнему настоящий ROOT+loaded demo, затем команда и сквозной сценарий. Общая цель полного приложения/оборудования не выполнена.

## Артефакты и границы
Private generation: `C:/Users/mman9/AppData/Local/GrandMA2Reference/native-core/generated-12-tls`; private ELF в `/root/grandma2-native-core-probe` WSL GrandMA-Arch-Research. Не публиковать vendor-derived artifacts. Оригинальная установка, пользовательские шоу, licensing, Windows DLLs/WinMain и реальные network/USB/DMX outputs не затрагивались.
