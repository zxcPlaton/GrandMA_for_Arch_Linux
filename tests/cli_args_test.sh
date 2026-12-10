#!/usr/bin/env bash
# Argument-parsing regression test. Runs the real binary, because the defects it guards
# were in main()'s own loop: a unit test of a helper would have passed while the shipped
# program still rejected what the desktop entry sends.
set -uo pipefail
if [[ $# -ne 2 ]]; then
  echo "usage: $0 <gma2-port binary> <show.gz>" >&2
  exit 64
fi
BIN="$1"
SHOW="$2"
fail=0
expect_contains() {
  local what="$1" needle="$2"; shift 2
  local out
  out="$("$@" 2>&1 || true)"
  if [[ "$out" != *"$needle"* ]]; then
    echo "FAIL: $what (expected '$needle' in output)"
    echo "  got: ${out//$'\n'/ | }"
    fail=1
  else
    echo "ok:   $what"
  fi
}
expect_rc() {
  local what="$1" want="$2"; shift 2
  "$@" >/dev/null 2>&1
  local got=$?
  if [[ "$got" != "$want" ]]; then
    echo "FAIL: $what (rc=$got, wanted $want)"
    fail=1
  else
    echo "ok:   $what"
  fi
}

# An unknown option must be named as an option, not treated as a show file.
expect_contains "unknown option is named" "unknown option '--atnet'" "$BIN" --atnet "$SHOW"
expect_rc "unknown option exits non-zero" 2 "$BIN" --atnet "$SHOW"

# A flag with no value must not silently become the path.
expect_contains "--artnet without value refuses" "--artnet needs host" "$BIN" --artnet
expect_contains "--open without value refuses" "--open needs a show path" "$BIN" --open

# Two paths is a mistake; opening the last one silently opens a show nobody named.
expect_contains "two paths are refused" "two show paths given" "$BIN" "$SHOW" "$SHOW"

# The form the desktop entry sends must work. This is the one that mattered:
# Exec=gma2-port %f passed a bare path, and a bare path was the only form accepted,
# so the launcher looked fine while --open did not exist yet.
expect_rc "--open accepts the desktop form" 0 "$BIN" --open "$SHOW" --check
expect_contains "--open loads the show" "version:" "$BIN" --open "$SHOW" --check
# And the bare path keeps working, since it is what every existing script uses.
expect_rc "bare path still works" 0 "$BIN" "$SHOW" --check

if [[ $fail -ne 0 ]]; then
  echo "argument parsing: FAILED"
  exit 1
fi
echo "argument parsing: all cases pass"
