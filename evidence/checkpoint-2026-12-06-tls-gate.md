# Контрольная точка 2026-12-06: после первого ELF TLS gate

## Как вернуться сюда
1. Репозиторий: `C:/Users/mman9/grandma2-linux-research`, git-инициализирован, чекпоинт-коммит `87ac737`.
   `git log --oneline` → `87ac737 Checkpoint: native ELF TLS gate passed, stop at TlsAlloc/timer init`.
2. `AGENTS.md` (bounded work, no generic Windows runtime), затем `evidence/native-compiler-tls-route.md`, затем этот файл.
3. WSL `GrandMA-Arch-Research`; приватная генерация `C:/Users/mman9/AppData/Local/GrandMA2Reference/native-core/generated-12-tls`; приватный ELF `/root/grandma2-native-core-probe/native-core-probe`.
4. Ничего не удалять из `generated-01…12`; vendor-байты и ELF не публиковать.

## Точное состояние
- Цель: полнофункциональный native grandMA2 onPC 3.9.63.11 на Arch Linux x86-64 без Wine. **Не достигнута.**
- Goal mode выключен; goal_id `3b77f10e-32d4-4459-a994-39e29c414144` неактуален, не вызывать goal_complete/blocked.
- Пройдено: PE-инвентарь, контейнер шоу (1.2/3.0), эффект-кривые, `.ctext` HC-128, startup/ROOT ABI, приватный ELF-пробник с исходными секциями, seccomp+deadline, 9 guard-тестов, C-compiler TLS → настоящий ELF TLS (206 call sites + 1 20-байтовый блок), 7 Node-тестов плана замен, побайтовый аудит 11 секций/626 IAT.
- Последний runtime: `evidence/native-compiler-tls-first-runtime.log`.
  Прошёл прежнюю остановку initializer970. **Новая остановка: initializer1038 (`0x40e`), `KERNEL32.dll!TlsAlloc`, caller `0x14007292a`, exit 78.**
- ROOT (`0x140129450`) ещё не вызывался. Шоу не загружено. UI/сеть/устройства/Store отсутствуют.

## Следующая граница (факты, не догадки)
`evidence/native-dynamic-tls-boundary.txt`, функция `0x140072920`:
```
DAT_1413997fc = TlsAlloc();
timeGetDevCaps(buf,8);
DAT_1417dcdb8 = buf[0];
timeBeginPeriod(buf[0]);
FUN_140b58b4c(FUN_140c02760);   // регистрация destructor
```
Это отдельные контракты dynamic TLS и таймеров; не compiler static TLS и не повод строить TEB.
Нужно статически установить всех потребителей `TlsAlloc/TlsGetValue/TlsSetValue/TlsFree`, lifetime индексов и destructor-семантику, затем реализовать минимальный native backend с fail-fast и тестами. Таймеры: `timeGetDevCaps/timeBeginPeriod` — отдельно, без фиктивного успеха.

## Жёсткие ограничения
- Нет Wine, PE-лоадера, Windows DLL, TEB/process environment, оригинального WinMain, обхода лицензий, success-заглушек, реальных network/USB/DMX/file-output.
- Оригинальную установку, пользовательские шоу и настройки не перезаписывать.
- Неизвестная зависимость → явная остановка, не «пусть работает».
- Не объявлять готовность по компонентным тестам. Критерий прогресса — реальный ROOT + загруженное demo-шоу, затем команда и save/reload.

## Проверки, которые надо повторить после любых правок
```
node --test tests/compiler_tls_retarget_tests.cjs
node tools/generate-native-core-probe.cjs "<original exe>" <new-dir> --compiler-tls
wsl -d GrandMA-Arch-Research --exec /bin/bash experiments/native-core/build-and-probe.sh <new-dir> <new-log> --selftests-only
node tools/verify-native-core-elf.cjs <new-dir> <elf>
```
Ожидаемые SHA256: EXE `06cd8332…`, ctext `d8ba0d10…`, ELF `7fe4d339…` (для generated-12-tls).
