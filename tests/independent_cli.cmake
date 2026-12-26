# Entry-point acceptance test. Real app --check + shared software renderer, no X11 or network.
# Each invocation uses a fresh directory, so no false pass from a previous output.
if(NOT DEFINED PORT OR NOT DEFINED OFFSCREEN OR NOT DEFINED QA_ROOT)
  message(FATAL_ERROR "Pass PORT, OFFSCREEN and QA_ROOT")
endif()
string(RANDOM LENGTH 12 ALPHABET abcdef0123456789 nonce)
set(dir "${QA_ROOT}/independent-cli-${nonce}")
file(MAKE_DIRECTORY "${dir}")
set(show "${dir}/created.show")
set(reopened "${dir}/reopened.show")

execute_process(COMMAND "${PORT}" --new --check
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc EQUAL 0 OR NOT out MATCHES "cues: +0" OR NOT out MATCHES "sequences: +0")
  message(FATAL_ERROR "new show failed: ${rc}\n${out}\n${err}")
endif()

set(commands
  "Window 1 Channel"
  "Patch Fixture 1 At Universe 1 Address 11 Type RGBW"
  "Fixture 1 At 37"
  "Fixture 1 At Red 80"
  "Channel 10 At 50"
  "Store Cue 999"
  "Assign Executor 202 Sequence 7"
  "Assign Executor 201 Sequence 1"
  "Assign Flash Executor 201"
  "Assign Pause Executor 202"
  "Effect 2 Period 2 Base 50 Width 40 Fixture 1"
  "Effect 2 Form Ramp"
  "Macro 19 \"Fixture 1 At 25\""
  "Assign Timer 4 /timermode = Countdown /countdowntime = 20 /name = Tea /whenrestarting = Reset"
  "Save \"${show}\"")
execute_process(COMMAND "${OFFSCREEN}" "${dir}/created.png" --new "" ${commands}
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc EQUAL 0 OR out MATCHES "ok=0" OR NOT EXISTS "${show}" OR NOT EXISTS "${dir}/created.png"
   OR NOT err MATCHES "channel-sheet: U1 5 actual address")
  message(FATAL_ERROR "create/save failed: ${rc}\n${out}\n${err}")
endif()
execute_process(COMMAND "${PORT}" --check "${show}"
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc EQUAL 0 OR NOT out MATCHES "1\\.999" OR NOT out MATCHES "gma2port-show 2")
  message(FATAL_ERROR "opening own show failed: ${rc}\n${out}\n${err}")
endif()
execute_process(COMMAND "${OFFSCREEN}" "${dir}/reopened.png" "${show}" ""
  "Window 1 Channel" "Go Cue 999" "Pause On Sequence 1" "Pause Off Sequence 1" "Macro 19" "Save \"${reopened}\""
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc EQUAL 0 OR out MATCHES "ok=0" OR NOT out MATCHES "Macro 19 ran 1 command" OR NOT EXISTS "${reopened}"
   OR NOT err MATCHES "channel-sheet: U1 5 actual address")
  message(FATAL_ERROR "reopen/play/save failed: ${rc}\n${out}\n${err}")
endif()
file(READ "${show}" saved_text)
if(NOT saved_text MATCHES "button=Flash" OR NOT saved_text MATCHES "button=Pause")
  message(FATAL_ERROR "assigned modes missing from the saved show")
endif()
file(SHA256 "${show}" hash_before)
file(SHA256 "${reopened}" hash_after)
if(NOT hash_before STREQUAL hash_after)
  message(FATAL_ERROR "the authored show changed after reopening and playing it")
endif()
file(READ "${dir}/reopened.png" magic LIMIT 8 HEX)
if(NOT magic STREQUAL "89504e470d0a1a0a")
  message(FATAL_ERROR "shared renderer did not produce PNG")
endif()
message(STATUS "Independent show entry points: create, Store, Save, fresh open, Go, Macro and exact SHA: ${hash_after}")
