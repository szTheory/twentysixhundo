if(NOT DEFINED TWX_TEST_HOST)
  message(FATAL_ERROR "HARNESS_FAILURE: host executable required")
endif()
string(ASCII 27 TWX_ANSI_ESC)
set(ENV{SDL_VIDEO_DRIVER} dummy)
set(ENV{SDL_AUDIO_DRIVER} dummy)
function(no_startup OUTPUT)
  if(NOT "${OUTPUT}" MATCHES "SDL3_ATTEMPTS: init=0 window=0[\r\n]" OR
      "${OUTPUT}" MATCHES "SDL3_DUMMY_READY|SDL3_RUNTIME|HOST_OUTPUT")
    message(FATAL_ERROR "CLI_MISMATCH: validation/help must attempt zero SDL initialization and window creation")
  endif()
endfunction()
execute_process(COMMAND "${TWX_TEST_HOST}" --help RESULT_VARIABLE code
  OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 5)
string(FIND "${out}" "${TWX_ANSI_ESC}" help_ansi_pos)
if(NOT code EQUAL 0 OR NOT out MATCHES "Controls: Arrows move; hold Space to fire" OR
    NOT out MATCHES "F6 saves state; F7 resumes saved state" OR
    NOT out MATCHES "--palette ntsc" OR NOT help_ansi_pos EQUAL -1)
  message(FATAL_ERROR "CLI_MISMATCH: --help must print approved controls and succeed before SDL initialization: ${code}")
endif()
no_startup("${out}")
function(expect_usage)
  execute_process(COMMAND "${TWX_TEST_HOST}" ${ARGN} RESULT_VARIABLE code
    OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 5)
  if(NOT code EQUAL 2 OR NOT err MATCHES "No game loaded" OR out MATCHES "SDL3_RUNTIME|HOST_OUTPUT")
    message(FATAL_ERROR "CLI_MISMATCH: invalid invocation must exit with usage before any session")
  endif()
  no_startup("${out}")
  if(err MATCHES "PRIVATE-CARTRIDGE")
    message(FATAL_ERROR "CLI_MISMATCH: private path leaked")
  endif()
endfunction()
expect_usage()
expect_usage(--rom PRIVATE-CARTRIDGE)
expect_usage(--board unbanked-2k)
expect_usage(--rom)
expect_usage(--rom --board unbanked-2k)
expect_usage(--rom PRIVATE-CARTRIDGE --board)
expect_usage(--rom PRIVATE-CARTRIDGE --board unknown)
expect_usage(--rom PRIVATE-CARTRIDGE --board unbanked-2k --board unbanked-2k)
expect_usage(--rom PRIVATE-CARTRIDGE --rom PRIVATE-CARTRIDGE --board unbanked-2k)
expect_usage(--rom PRIVATE-CARTRIDGE --board unbanked-2k --profile diagnostic)
expect_usage(--rom PRIVATE-CARTRIDGE --board unbanked-2k --hidden)
expect_usage(--rom PRIVATE-CARTRIDGE --board unbanked-2k)
expect_usage(--rom "${TWX_GAME_IMAGE}" --board unbanked-4k)
if(NOT DEFINED TWX_F8_IMAGE)
  message(FATAL_ERROR "HARNESS_FAILURE: F8 image required")
endif()
if(NOT DEFINED TWX_GAME2048_NO_MOVES_IMAGE)
  message(FATAL_ERROR "HARNESS_FAILURE: same-board no-moves image required")
endif()
expect_usage(--rom PRIVATE-CARTRIDGE --board f8-8k --board f8-8k)
expect_usage(--rom PRIVATE-CARTRIDGE --board F8-8K)
expect_usage(--rom PRIVATE-CARTRIDGE --board f8)
expect_usage(--rom PRIVATE-CARTRIDGE --board unbanked-2k --palette)
expect_usage(--rom PRIVATE-CARTRIDGE --board unbanked-2k --palette ntsc --palette ntsc)
# The palette refusal is stricter than the generic usage path: the fixed
# message must appear and the caller value must never be echoed.
function(expect_palette_refusal)
  execute_process(COMMAND "${TWX_TEST_HOST}" ${ARGN} RESULT_VARIABLE code
    OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 5)
  if(NOT code EQUAL 2 OR NOT err MATCHES "Unsupported palette; choose region, ntsc or pal\\." OR
      NOT err MATCHES "No game loaded" OR out MATCHES "SDL3_RUNTIME|HOST_OUTPUT")
    message(FATAL_ERROR "CLI_MISMATCH: palette refusal must exit 2 with the fixed message before any session")
  endif()
  no_startup("${out}")
  if(err MATCHES "PRIVATE-CARTRIDGE")
    message(FATAL_ERROR "CLI_MISMATCH: palette refusal leaked a private path")
  endif()
endfunction()
expect_palette_refusal(--rom PRIVATE-CARTRIDGE --board unbanked-2k --palette secam)
expect_palette_refusal(--rom PRIVATE-CARTRIDGE --board unbanked-2k --palette NTSC)
# The region refusal must precede any SDL initialization or window creation:
# the negative control asserts zero init/window attempts and the absence of the
# window-ready and runtime markers, and it must never echo the caller value.
function(expect_region_refusal)
  execute_process(COMMAND "${TWX_TEST_HOST}" ${ARGN} RESULT_VARIABLE code
    OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 5)
  if(NOT code EQUAL 2 OR
      NOT err MATCHES "Unsupported region; choose ntsc or pal\\. SECAM, PAL-M and automatic detection are not modeled\\." OR
      NOT err MATCHES "No game loaded" OR out MATCHES "SDL3_RUNTIME|HOST_OUTPUT")
    message(FATAL_ERROR "CLI_MISMATCH: region refusal must exit 2 with the fixed message before any session")
  endif()
  no_startup("${out}")
  if(err MATCHES "PRIVATE-REGION")
    message(FATAL_ERROR "CLI_MISMATCH: region refusal leaked the caller value")
  endif()
endfunction()
expect_region_refusal(--rom PRIVATE-CARTRIDGE --board unbanked-2k --region PRIVATE-REGION)
expect_usage(--rom PRIVATE-CARTRIDGE --board unbanked-2k --region)
expect_usage(--rom PRIVATE-CARTRIDGE --board unbanked-2k --region ntsc --region ntsc)
# A cross-region explicit palette is allowed and emits exactly one bounded
# path-free warning; a same-region or follow-region launch emits none.
function(run_palette_launch)
  execute_process(COMMAND "${TWX_TEST_HOST}" ${ARGN} RESULT_VARIABLE code
    OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 5)
  set(TWX_PALETTE_LAUNCH_CODE "${code}" PARENT_SCOPE)
  set(TWX_PALETTE_LAUNCH_ERR "${err}" PARENT_SCOPE)
endfunction()
function(expect_one_palette_warning)
  run_palette_launch(${ARGN})
  string(REGEX MATCHALL "palette does not match the selected region" hits
    "${TWX_PALETTE_LAUNCH_ERR}")
  list(LENGTH hits count)
  string(FIND "${TWX_PALETTE_LAUNCH_ERR}"
    "twentysixhundo: palette does not match the selected region; it affects presented colors only." exact)
  if(NOT TWX_PALETTE_LAUNCH_CODE EQUAL 0 OR NOT count EQUAL 1 OR exact EQUAL -1)
    message(FATAL_ERROR "CLI_MISMATCH: cross-region palette must warn exactly once with the fixed line: ${TWX_PALETTE_LAUNCH_CODE} ${TWX_PALETTE_LAUNCH_ERR}")
  endif()
endfunction()
function(expect_no_palette_warning)
  run_palette_launch(${ARGN})
  if(NOT TWX_PALETTE_LAUNCH_CODE EQUAL 0 OR
      TWX_PALETTE_LAUNCH_ERR MATCHES "palette does not match the selected region")
    message(FATAL_ERROR "CLI_MISMATCH: same-region or follow palette must not warn: ${TWX_PALETTE_LAUNCH_CODE} ${TWX_PALETTE_LAUNCH_ERR}")
  endif()
endfunction()
expect_one_palette_warning(--rom "${TWX_GAME_IMAGE}" --board unbanked-2k --region pal --palette ntsc)
expect_one_palette_warning(--rom "${TWX_GAME_IMAGE}" --board unbanked-2k --palette pal)
expect_no_palette_warning(--rom "${TWX_GAME_IMAGE}" --board unbanked-2k --region pal --palette pal)
expect_no_palette_warning(--rom "${TWX_GAME_IMAGE}" --board unbanked-2k --region pal)
expect_no_palette_warning(--rom "${TWX_GAME_IMAGE}" --board unbanked-2k --region ntsc --palette ntsc)
execute_process(COMMAND "${TWX_TEST_HOST}" --rom "${TWX_GAME_IMAGE}" --board unbanked-2k --region pal
  RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 5)
if(NOT code EQUAL 0 OR NOT out MATCHES "2600-pal-color-joystick-p0[\r\n]")
  message(FATAL_ERROR "CLI_MISMATCH: PAL launch must announce the PAL profile: ${code} ${out} ${err}")
endif()
execute_process(COMMAND "${TWX_TEST_HOST}" --rom "${TWX_GAME_IMAGE}" --board unbanked-2k --palette ntsc
  RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 5)
if(NOT code EQUAL 0 OR NOT out MATCHES "SDL3_ATTEMPTS: init=1 window=1[\r\n]" OR
    NOT out MATCHES "SDL3_DUMMY_READY: dummy video/audio hidden software renderer" OR
    NOT out MATCHES "F6 saves state; F7 resumes saved state")
  message(FATAL_ERROR "CLI_MISMATCH: valid launch must exercise both attempt spies under actual dummy/hidden/software policy")
endif()
# WR-03: TWX_PALETTE_NTSC is 0, so a selection applied before twx_host_open
# would be erased to the same value by the open memset and stay invisible. The
# tracer build accepts a test-only test-alt value, so the reported id proves the
# selection was applied after the open and survived it.
execute_process(COMMAND "${TWX_TEST_HOST}" --rom "${TWX_GAME_IMAGE}" --board unbanked-2k --palette test-alt
  RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 5)
if(NOT code EQUAL 0 OR NOT out MATCHES "SDL3_PALETTE_SELECTED: id=1[\r\n]")
  message(FATAL_ERROR "CLI_MISMATCH: the palette selection was not applied after the host open: ${code} ${out} ${err}")
endif()
execute_process(COMMAND "${TWX_TEST_HOST}" --rom "${TWX_GAME_IMAGE}" --board unbanked-4k
  RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 5)
if(NOT err MATCHES "ROM must be exactly 4096 bytes for --board unbanked-4k")
  message(FATAL_ERROR "CLI_MISMATCH: board-specific extent recovery required")
endif()
execute_process(COMMAND "${TWX_TEST_HOST}" --rom "${TWX_F8_IMAGE}" --board f8-8k
  RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 5)
if(NOT code EQUAL 0 OR NOT out MATCHES "SDL3_TRACER_PASS: complete-frame PCM events cleanup" OR
    NOT out MATCHES "SDL3_ATTEMPTS: init=1 window=1[\r\n]")
  message(FATAL_ERROR "CLI_MISMATCH: F8 launch must pass the tracer: ${code}")
endif()
function(expect_extent_refusal ROM BOARD TEXT)
  execute_process(COMMAND "${TWX_TEST_HOST}" --rom "${ROM}" --board ${BOARD}
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 5)
  if(code EQUAL 0 OR NOT err MATCHES "${TEXT}")
    message(FATAL_ERROR "CLI_MISMATCH: ${BOARD} extent refusal text required")
  endif()
  no_startup("${out}")
endfunction()
expect_extent_refusal("${TWX_F8_IMAGE}" f6-16k "ROM must be exactly 16384 bytes for --board f6-16k")
expect_extent_refusal("${TWX_GAME_IMAGE}" f4-32k "ROM must be exactly 32768 bytes for --board f4-32k")
expect_extent_refusal("${TWX_GAME_IMAGE}" f8-8k "ROM must be exactly 8192 bytes for --board f8-8k")
expect_extent_refusal("${TWX_F8_IMAGE}" unbanked-4k "ROM must be exactly 4096 bytes for --board unbanked-4k")
execute_process(COMMAND "${TWX_TEST_HOST}" --board unknown
  RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 5)
if(NOT err MATCHES "Unsupported board; choose unbanked-2k or unbanked-4k, or a banked board: f8-8k, f6-16k or f4-32k")
  message(FATAL_ERROR "CLI_MISMATCH: board recovery required")
endif()
if(DEFINED TWX_TEST_EVENTS)
  execute_process(COMMAND "${TWX_TEST_EVENTS}" "${TWX_GAME_IMAGE}" "${TWX_GAME2048_NO_MOVES_IMAGE}"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 10)
  message("${out}${err}")
  if(NOT code EQUAL 0 OR NOT out MATCHES "SDL3_EVENTS_PASS:")
    message(FATAL_ERROR "EVENT_MISMATCH: event/partial resource checks failed")
  endif()
endif()
find_program(TWX_SCRIPT_EXECUTABLE script)
if(UNIX AND TWX_SCRIPT_EXECUTABLE)
  if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    set(TWX_SCRIPT_PREFIX "${TWX_SCRIPT_EXECUTABLE}" -q /dev/null)
  else()
    set(TWX_SCRIPT_PREFIX "${TWX_SCRIPT_EXECUTABLE}" -q -c)
  endif()
  if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env --unset=NO_COLOR TERM=xterm-256color
      ${TWX_SCRIPT_PREFIX} "${TWX_TEST_HOST}" --help
      RESULT_VARIABLE color_code OUTPUT_VARIABLE color_out ERROR_VARIABLE color_err TIMEOUT 5)
  else()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env --unset=NO_COLOR TERM=xterm-256color
      ${TWX_SCRIPT_PREFIX} "\"${TWX_TEST_HOST}\" --help" /dev/null
      RESULT_VARIABLE color_code OUTPUT_VARIABLE color_out ERROR_VARIABLE color_err TIMEOUT 5)
  endif()
  string(FIND "${color_out}" "${TWX_ANSI_ESC}[97mF6${TWX_ANSI_ESC}[0m" color_f6_pos)
  string(FIND "${color_out}" "${TWX_ANSI_ESC}[97mF7${TWX_ANSI_ESC}[0m" color_f7_pos)
  if(NOT color_code EQUAL 0 OR color_f6_pos EQUAL -1 OR color_f7_pos EQUAL -1)
    message(FATAL_ERROR "CLI_COLOR_MISMATCH: color-capable TTY must accent F6 and F7: ${color_code} ${color_out} ${color_err}")
  endif()
  if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env --unset=NO_COLOR TERM=vt100
      ${TWX_SCRIPT_PREFIX} "${TWX_TEST_HOST}" --help
      RESULT_VARIABLE mono_code OUTPUT_VARIABLE mono_out ERROR_VARIABLE mono_err TIMEOUT 5)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env NO_COLOR=1 TERM=xterm-256color
      ${TWX_SCRIPT_PREFIX} "${TWX_TEST_HOST}" --help
      RESULT_VARIABLE no_color_code OUTPUT_VARIABLE no_color_out ERROR_VARIABLE no_color_err TIMEOUT 5)
  else()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env --unset=NO_COLOR TERM=vt100
      ${TWX_SCRIPT_PREFIX} "\"${TWX_TEST_HOST}\" --help" /dev/null
      RESULT_VARIABLE mono_code OUTPUT_VARIABLE mono_out ERROR_VARIABLE mono_err TIMEOUT 5)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env NO_COLOR=1 TERM=xterm-256color
      ${TWX_SCRIPT_PREFIX} "\"${TWX_TEST_HOST}\" --help" /dev/null
      RESULT_VARIABLE no_color_code OUTPUT_VARIABLE no_color_out ERROR_VARIABLE no_color_err TIMEOUT 5)
  endif()
  string(FIND "${mono_out}" "${TWX_ANSI_ESC}" mono_ansi_pos)
  string(FIND "${no_color_out}" "${TWX_ANSI_ESC}" no_color_ansi_pos)
  if(NOT mono_code EQUAL 0 OR NOT mono_ansi_pos EQUAL -1 OR
      NOT no_color_code EQUAL 0 OR NOT no_color_ansi_pos EQUAL -1)
    message(FATAL_ERROR "CLI_COLOR_MISMATCH: monochrome TERM and NO_COLOR must suppress ANSI: ${mono_code}/${no_color_code}")
  endif()
  message(STATUS "SDL3_CLI_COLOR_PASS: TTY accent; vt100, NO_COLOR and redirected output stay plain")
elseif(UNIX)
  message(STATUS "SDL3_CLI_COLOR_SKIPPED: script utility unavailable")
endif()
message(STATUS "SDL3_CLI_PASS: approved help without a session")
