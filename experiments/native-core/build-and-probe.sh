#!/usr/bin/env bash
# Private native engine-boundary experiment; NOT an application build.
set -euo pipefail
if [[ $# != 2 && $# != 3 ]]; then echo 'Usage: build-and-probe.sh <private-generated-dir> <new-log-file> [--selftests-only]' >&2; exit 64; fi
if [[ $# == 3 && $3 != --selftests-only ]]; then exit 64; fi
p=$(realpath "$1")
log=$2
[[ ! -e "$log" ]] || { echo 'Refusing to overwrite an existing receipt' >&2; exit 64; }
exec > "$log" 2>&1
s=$(cd -- "$(dirname -- "$0")" && pwd)
b=/root/grandma2-native-core-probe
mkdir -p "$b"
sources=("$s/probe.c" "$s/sync.c" "$s/format.c" "$s/values.c" "$s/math.c" "$s/heap.c" "$s/threadlocal.c" "$s/utility.c")
tls=0
if grep -q "^#define PROBE_COMPILER_TLS_GATE 1" "$p/metadata.h"; then sources+=("$s/language.c"); tls=1; fi
sha256sum "$p/original-bytes.bin" "$p/prepared-ctext.bin" "${sources[@]}" "$0"
[[ $(sha256sum "$p/original-bytes.bin" | cut -d' ' -f1) == 06cd8332f58494bde0e56e2b097993a4ca3cdf02edc0e7acb9607d5cce648924 ]]
[[ $(sha256sum "$p/prepared-ctext.bin" | cut -d' ' -f1) == d8ba0d10fff171f540d53aa9d7ba904f84cbf781991623814bb2bb3a6a18f751 ]]
gcc -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Wconversion -Werror -pthread \
  -maccumulate-outgoing-args -fno-pie -no-pie -I"$p" \
  "${sources[@]}" "$p/image.S" -Wl,-T,"$p/image.ld" -o "$b/native-core-probe" -lm
sha256sum "$b/native-core-probe"
"$b/native-core-probe" --mutex-selftest
"$b/native-core-probe" --timing-selftest
"$b/native-core-probe" --utility-selftest
if [[ $tls == 1 ]]; then "$b/native-core-probe" --language-selftest; fi
"$b/native-core-probe" --abi-selftest
for g in socket file device exec thread read other-fd exec-memory exec-protect; do
  set +e
  "$b/native-core-probe" --guard-"$g" > "$b/guard-$g.log" 2>&1
  r=$?
  set -e
  [[ $r == 79 ]]
  grep -q 'signal=0x000000000000001f' "$b/guard-$g.log"
  grep -q 'stage=0x0000000000000003' "$b/guard-$g.log"
  printf 'GUARD %s PASSED\n' "$g"
done
set +e
"$b/native-core-probe" --guard-blocked-wait > "$b/guard-blocked-wait.log" 2>&1
r=$?
set -e
[[ $r == 79 ]]
grep -q 'signal=0x000000000000000e' "$b/guard-blocked-wait.log"
grep -q 'stage=0x0000000000000003' "$b/guard-blocked-wait.log"
echo 'Blocked wait terminated by native 5-second deadline'
if [[ ${3-} == --selftests-only ]]; then echo 'Native-only preflight complete; vendor code NOT executed'; exit 0; fi
set +e
"$b/native-core-probe" --root
r=$?
set -e
printf 'NATIVE_CORE_PROBE_EXIT=%s\n' "$r"
exit "$r"
