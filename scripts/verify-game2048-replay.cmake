cmake_minimum_required(VERSION 3.21)

if(NOT DEFINED TWX_DASM_ARCHIVE OR "${TWX_DASM_ARCHIVE}" STREQUAL "")
  message(FATAL_ERROR "HARNESS_FAILURE: TWX_DASM_ARCHIVE must name the pinned local DASM archive")
endif()

get_filename_component(TWX_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
get_filename_component(TWX_ARCHIVE "${TWX_DASM_ARCHIVE}" ABSOLUTE BASE_DIR "${TWX_ROOT}")
if(NOT EXISTS "${TWX_ARCHIVE}" OR IS_DIRECTORY "${TWX_ARCHIVE}" OR IS_SYMLINK "${TWX_ARCHIVE}")
  message(FATAL_ERROR "HARNESS_FAILURE: explicit DASM archive is missing or not a regular file")
endif()

set(TWX_SOURCE_DIR "${TWX_ROOT}/tests/fixtures/game2048")
set(TWX_ADMISSION "${TWX_SOURCE_DIR}/admission.cmake")
set(TWX_EXPECTATIONS "${TWX_ROOT}/tests/fixtures/game2048_play_expectations.h")
set(TWX_REPLAY_DOC "${TWX_ROOT}/docs/game2048-replay.md")
foreach(TWX_INPUT IN ITEMS "${TWX_ADMISSION}" "${TWX_EXPECTATIONS}" "${TWX_REPLAY_DOC}")
  if(NOT EXISTS "${TWX_INPUT}" OR IS_DIRECTORY "${TWX_INPUT}")
    message(FATAL_ERROR "REPLAY_SOURCE_IDENTITY: required replay input is absent: ${TWX_INPUT}")
  endif()
endforeach()

file(SHA256 "${TWX_ARCHIVE}" TWX_ARCHIVE_SHA256)
file(SHA256 "${TWX_SOURCE_DIR}/2048.asm" TWX_ASM_SHA256)
file(SHA256 "${TWX_SOURCE_DIR}/graphics.asm" TWX_GRAPHICS_SHA256)
file(SHA256 "${TWX_ADMISSION}" TWX_ADMISSION_SHA256)
if(NOT TWX_ARCHIVE_SHA256 STREQUAL "7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1" OR
   NOT TWX_ASM_SHA256 STREQUAL "38c1653b7569c05e842d6394b2321aa26b1aa3724aa99d18a451620798524119" OR
   NOT TWX_GRAPHICS_SHA256 STREQUAL "bc9ee05f4313f90fdf6060069ac95d53f21e96338f59d328a75fafe6a710a8db" OR
   NOT TWX_ADMISSION_SHA256 STREQUAL "80695e951d12a60f0be9d7639606bba713f3b8463d0af3110b17042ec56ac324")
  message(FATAL_ERROR "REPLAY_SOURCE_IDENTITY: archive/source/graphics/admission differs from the reviewed baseline")
endif()

# These generated files are data, even though their serialization resembles
# CMake. Bound the read and accept only the complete, ordered producer schema.
# Never evaluate imported text or assign it to the pinned expectation variables.
function(twx_replay_read_data PATH KIND PREFIX)
  file(SIZE "${PATH}" TWX_SIZE)
  if(TWX_SIZE GREATER 8192 OR TWX_SIZE EQUAL 0)
    message(FATAL_ERROR "REPLAY_METADATA_SCHEMA: ${KIND} data exceeds its finite extent")
  endif()
  file(READ "${PATH}" TWX_TEXT LIMIT 8193)
  if(TWX_TEXT MATCHES "[;\r]" OR NOT TWX_TEXT MATCHES "\n$")
    message(FATAL_ERROR "REPLAY_METADATA_SCHEMA: ${KIND} data has invalid delimiters")
  endif()
  # file(STRINGS) silently drops NUL/non-text bytes; split the exact bytes instead.
  string(HEX "${TWX_TEXT}" TWX_HEX)
  if(TWX_HEX MATCHES "^(..)*00")
    message(FATAL_ERROR "REPLAY_METADATA_SCHEMA: ${KIND} data contains a NUL byte")
  endif()
  string(REPLACE "\n" ";" TWX_LINES "${TWX_TEXT}")
  list(POP_BACK TWX_LINES)
  if(KIND STREQUAL "admission")
    set(TWX_FIELDS CONTENT_ADMITTED TWX_GAME2048_IMAGE TWX_GAME2048_LISTING
      TWX_GAME2048_SYMBOLS TWX_GAME2048_IMAGE_SHA256 TWX_GAME2048_LISTING_SHA256
      TWX_GAME2048_SYMBOL_SHA256 LISTING_COVERAGE_OK TWX_LISTING_INSTRUCTION_COUNT
      TWX_LISTING_PAIR_COUNT)
  else()
    set(TWX_FIELDS TWX_DASM_VERSION TWX_DASM_SOURCE_REVISION
      TWX_DASM_ARCHIVE_SHA256 TWX_DASM_EXECUTABLE_SHA256 TWX_DASM_PLATFORM
      TWX_DASM_BUILD_COMMAND)
  endif()
  list(LENGTH TWX_LINES TWX_COUNT)
  list(LENGTH TWX_FIELDS TWX_EXPECTED_COUNT)
  if(NOT TWX_COUNT EQUAL TWX_EXPECTED_COUNT)
    message(FATAL_ERROR "REPLAY_METADATA_SCHEMA: ${KIND} data has missing or duplicate fields")
  endif()
  foreach(TWX_FIELD IN LISTS TWX_FIELDS)
    list(POP_FRONT TWX_LINES TWX_LINE)
    if(KIND STREQUAL "provenance")
      set(TWX_PATTERN "^set\\(${TWX_FIELD} \"([^\"]+)\"\\)$")
    elseif(TWX_FIELD MATCHES "^(CONTENT_ADMITTED|LISTING_COVERAGE_OK|TWX_LISTING_.*COUNT)$")
      set(TWX_PATTERN "^set\\(${TWX_FIELD} ([A-Z0-9]+)\\)$")
    else()
      set(TWX_PATTERN "^set\\(${TWX_FIELD} \\[==\\[(.+)\\]==\\]\\)$")
    endif()
    if(NOT TWX_LINE MATCHES "${TWX_PATTERN}")
      message(FATAL_ERROR "REPLAY_METADATA_SCHEMA: ${KIND} data has an unexpected or malformed field")
    endif()
    set(${PREFIX}_${TWX_FIELD} "${CMAKE_MATCH_1}" PARENT_SCOPE)
  endforeach()
endfunction()

if(DEFINED TWX_GAME2048_ADMISSION_REPORT OR DEFINED TWX_GAME2048_LISTING OR
   DEFINED TWX_DASM_EXECUTABLE OR DEFINED TWX_DASM_PROVENANCE)
  foreach(TWX_CANONICAL_INPUT IN ITEMS
      "${TWX_GAME2048_ADMISSION_REPORT}" "${TWX_GAME2048_LISTING}"
      "${TWX_DASM_EXECUTABLE}" "${TWX_DASM_PROVENANCE}")
    if(NOT EXISTS "${TWX_CANONICAL_INPUT}" OR
       IS_DIRECTORY "${TWX_CANONICAL_INPUT}" OR IS_SYMLINK "${TWX_CANONICAL_INPUT}")
      message(FATAL_ERROR
        "HARNESS_FAILURE: canonical replay input is absent or unsafe: ${TWX_CANONICAL_INPUT}")
    endif()
  endforeach()
  get_filename_component(TWX_REQUESTED_LISTING "${TWX_GAME2048_LISTING}"
    REALPATH BASE_DIR "${TWX_ROOT}")
  include("${TWX_ADMISSION}")
  set(TWX_EXPECTED_IMAGE_SHA256 "${TWX_GAME2048_IMAGE_SHA256}")
  set(TWX_EXPECTED_LISTING_SHA256 "${TWX_GAME2048_LISTING_SHA256}")
  set(TWX_EXPECTED_SYMBOL_SHA256 "${TWX_GAME2048_SYMBOL_SHA256}")
  twx_replay_read_data("${TWX_GAME2048_ADMISSION_REPORT}" admission TWX_REPORT)
  file(REAL_PATH "${TWX_REPORT_TWX_GAME2048_LISTING}" TWX_REPORT_LISTING_REAL)
  if(NOT TWX_REPORT_LISTING_REAL STREQUAL TWX_REQUESTED_LISTING OR
     NOT TWX_REPORT_CONTENT_ADMITTED STREQUAL "TRUE" OR
     NOT TWX_REPORT_LISTING_COVERAGE_OK STREQUAL "TRUE" OR
     NOT TWX_REPORT_TWX_LISTING_INSTRUCTION_COUNT STREQUAL "691" OR
     NOT TWX_REPORT_TWX_LISTING_PAIR_COUNT STREQUAL "57" OR
     NOT TWX_REPORT_TWX_GAME2048_IMAGE_SHA256 STREQUAL TWX_EXPECTED_IMAGE_SHA256 OR
     NOT TWX_REPORT_TWX_GAME2048_LISTING_SHA256 STREQUAL TWX_EXPECTED_LISTING_SHA256 OR
     NOT TWX_REPORT_TWX_GAME2048_SYMBOL_SHA256 STREQUAL TWX_EXPECTED_SYMBOL_SHA256)
    message(FATAL_ERROR
      "REPLAY_LISTING_IDENTITY: canonical admission report differs from the pinned source identity")
  endif()
  foreach(TWX_ARTIFACT IN ITEMS IMAGE LISTING SYMBOLS)
    set(TWX_PATH "${TWX_REPORT_TWX_GAME2048_${TWX_ARTIFACT}}")
    if(NOT IS_ABSOLUTE "${TWX_PATH}" OR NOT EXISTS "${TWX_PATH}" OR
       IS_DIRECTORY "${TWX_PATH}" OR IS_SYMLINK "${TWX_PATH}")
      message(FATAL_ERROR "REPLAY_LISTING_IDENTITY: reported artifact is absent or unsafe")
    endif()
    # Listing and symbol digests are CR-stripped text digests so the pinned LF
    # values hold on Windows; the image stays a raw byte digest.
    if(TWX_ARTIFACT STREQUAL "IMAGE")
      file(SHA256 "${TWX_PATH}" TWX_ACTUAL_HASH)
    else()
      file(READ "${TWX_PATH}" TWX_ARTIFACT_TEXT)
      string(REPLACE "\r" "" TWX_ARTIFACT_TEXT "${TWX_ARTIFACT_TEXT}")
      string(SHA256 TWX_ACTUAL_HASH "${TWX_ARTIFACT_TEXT}")
    endif()
    if(TWX_ARTIFACT STREQUAL "SYMBOLS")
      set(TWX_EXPECTED_HASH "${TWX_EXPECTED_SYMBOL_SHA256}")
    else()
      set(TWX_EXPECTED_HASH "${TWX_EXPECTED_${TWX_ARTIFACT}_SHA256}")
    endif()
    if(NOT TWX_ACTUAL_HASH STREQUAL TWX_EXPECTED_HASH)
      message(FATAL_ERROR "REPLAY_LISTING_IDENTITY: reported artifact differs from the admitted hash")
    endif()
  endforeach()
  file(SIZE "${TWX_REPORT_TWX_GAME2048_IMAGE}" TWX_REPORT_IMAGE_SIZE)
  if(NOT TWX_REPORT_IMAGE_SIZE EQUAL 2048)
    message(FATAL_ERROR "REPLAY_LISTING_IDENTITY: reported image differs from the admitted extent")
  endif()
  twx_replay_read_data("${TWX_DASM_PROVENANCE}" provenance TWX_TOOL)
  file(SHA256 "${TWX_DASM_EXECUTABLE}" TWX_ACTUAL_DASM_EXECUTABLE_SHA256)
  if(NOT TWX_TOOL_TWX_DASM_VERSION STREQUAL "2.20.18" OR
     NOT TWX_TOOL_TWX_DASM_SOURCE_REVISION STREQUAL "e629d260b92dd8d2b5c2ff11cbbc6265ebb46946" OR
     NOT TWX_TOOL_TWX_DASM_ARCHIVE_SHA256 STREQUAL TWX_ARCHIVE_SHA256 OR
     NOT TWX_TOOL_TWX_DASM_PLATFORM MATCHES "^[A-Za-z0-9._-]+$" OR
     NOT TWX_TOOL_TWX_DASM_BUILD_COMMAND STREQUAL "make -j1" OR
     NOT TWX_ACTUAL_DASM_EXECUTABLE_SHA256 STREQUAL TWX_TOOL_TWX_DASM_EXECUTABLE_SHA256)
    message(FATAL_ERROR
      "REPLAY_LISTING_IDENTITY: canonical DASM provenance differs from the pinned archive")
  endif()
  set(TWX_LISTING "${TWX_GAME2048_LISTING}")
  file(READ "${TWX_LISTING}" TWX_LISTING_TEXT)
  string(REPLACE "\r" "" TWX_LISTING_TEXT "${TWX_LISTING_TEXT}")
  string(SHA256 TWX_LISTING_SHA256 "${TWX_LISTING_TEXT}")
  if(NOT TWX_LISTING_SHA256 STREQUAL TWX_EXPECTED_LISTING_SHA256)
    message(FATAL_ERROR "REPLAY_LISTING_IDENTITY: canonical DASM listing differs from the admitted hash")
  endif()
  message(STATUS
    "REPLAY_STATIC_INPUT: reusing the canonical admitted listing and pinned tool report; no second provisioning or assembly")
else()
  string(RANDOM LENGTH 20 ALPHABET 0123456789abcdef TWX_RUN_ID)
  set(TWX_DASM_PREFIX "${TWX_ROOT}/build/tools/game2048-replay-${TWX_RUN_ID}")
  set(TWX_WORK_DIR "${TWX_ROOT}/build/game2048-replay-${TWX_RUN_ID}")
  if(EXISTS "${TWX_DASM_PREFIX}" OR IS_SYMLINK "${TWX_DASM_PREFIX}" OR
     EXISTS "${TWX_WORK_DIR}" OR IS_SYMLINK "${TWX_WORK_DIR}")
    message(FATAL_ERROR "HARNESS_FAILURE: generated replay tool/build paths are not unique")
  endif()

  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_DASM_ARCHIVE=${TWX_ARCHIVE}"
      "-DTWX_DASM_PREFIX=${TWX_DASM_PREFIX}"
      -P "${TWX_ROOT}/scripts/provision-dasm.cmake"
    TIMEOUT 180
    RESULT_VARIABLE TWX_PROVISION_RESULT
    OUTPUT_VARIABLE TWX_PROVISION_OUTPUT
    ERROR_VARIABLE TWX_PROVISION_ERROR
  )
  if(NOT "${TWX_PROVISION_RESULT}" STREQUAL "0")
    message(FATAL_ERROR "HARNESS_FAILURE: pinned offline DASM provisioning failed\n${TWX_PROVISION_OUTPUT}\n${TWX_PROVISION_ERROR}")
  endif()
  # The provisioner installs dasm.exe on Windows; match its platform name.
  if(WIN32)
    set(TWX_DASM_EXECUTABLE "${TWX_DASM_PREFIX}/bin/dasm.exe")
  else()
    set(TWX_DASM_EXECUTABLE "${TWX_DASM_PREFIX}/bin/dasm")
  endif()

  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_GAME2048_ROOT=${TWX_ROOT}"
      "-DTWX_GAME2048_WORK_DIR=${TWX_WORK_DIR}"
      "-DTWX_DASM_EXECUTABLE=${TWX_DASM_EXECUTABLE}"
      "-DTWX_DASM_PROVENANCE=${TWX_DASM_PREFIX}/dasm-provenance.cmake"
      -P "${TWX_ROOT}/scripts/build-game2048.cmake"
    TIMEOUT 180
    RESULT_VARIABLE TWX_BUILD_RESULT
    OUTPUT_VARIABLE TWX_BUILD_OUTPUT
    ERROR_VARIABLE TWX_BUILD_ERROR
  )
  if(NOT "${TWX_BUILD_RESULT}" STREQUAL "0")
    message(FATAL_ERROR "HARNESS_FAILURE: admitted source/listing rebuild failed\n${TWX_BUILD_OUTPUT}\n${TWX_BUILD_ERROR}")
  endif()

  set(TWX_LISTING "${TWX_WORK_DIR}/game2048.lst")
  file(READ "${TWX_LISTING}" TWX_LISTING_TEXT)
  string(REPLACE "\r" "" TWX_LISTING_TEXT "${TWX_LISTING_TEXT}")
  string(SHA256 TWX_LISTING_SHA256 "${TWX_LISTING_TEXT}")
  if(NOT TWX_LISTING_SHA256 STREQUAL "a4613d14507a3aab54adacc432bd2f3c426186a42b83044cf033012282e2a8f6")
    message(FATAL_ERROR "REPLAY_LISTING_IDENTITY: DASM listing differs from the admitted hash")
  endif()
endif()
file(READ "${TWX_LISTING}" TWX_LISTING_TEXT)
# DASM writes CRLF on Windows; strip the carriage returns before row parsing so
# the anchored row regex does not capture a trailing CR into the operand.
string(REPLACE "\r" "" TWX_LISTING_TEXT "${TWX_LISTING_TEXT}")
# Cycle costs come from the emitted opcode/addressing mode, not source comments.
# This is a finite static path accountant: no registers, memory, CPU execution,
# timer simulation, or emulator linkage. Loops are expanded algebraically below.
set(TWX_C2 a9 a2 a0 29 c9 c0 e0 69 49 0a 4a 18 38 78 d8 f8 ea
    ca 88 e8 c8 aa a8 8a 9a ba)
set(TWX_C3 a5 a6 a4 85 86 84 65 c5 e4 25 e5 05 24 4c)
set(TWX_C4 ad ae ac 8d 8e 8c bd b9 b5 b6 b4 95 94 d5 2c)
set(TWX_C5 99 9d b1 e6 c6)
set(TWX_BRANCH 10 30 90 b0 d0 f0)
string(REPLACE "\n" ";" TWX_ROWS "${TWX_LISTING_TEXT}")
foreach(TWX_ROW IN LISTS TWX_ROWS)
  if(TWX_ROW MATCHES "^[ \t]*[0-9]+[ \t]+([0-9a-f][0-9a-f][0-9a-f][0-9a-f])[ \t]+([0-9a-f][0-9a-f])([ \t]+[0-9a-f][0-9a-f])?([ \t]+[0-9a-f][0-9a-f])?[ \t]+([a-z]+)[ \t]*(.*)$")
    set(TWX_ADDR "${CMAKE_MATCH_1}")
    set(TWX_OP "${CMAKE_MATCH_2}")
    set(TWX_BYTE2 "${CMAKE_MATCH_3}")
    set(TWX_BYTE3 "${CMAKE_MATCH_4}")
    string(STRIP "${TWX_BYTE2}" TWX_BYTE2)
    string(STRIP "${TWX_BYTE3}" TWX_BYTE3)
    if(TWX_OP IN_LIST TWX_BRANCH)
      set(TWX_COST 2)
      math(EXPR TWX_DEST "0x${TWX_ADDR} + 2 + 0x${TWX_BYTE2}")
      if(TWX_BYTE2 STRGREATER_EQUAL "80")
        math(EXPR TWX_DEST "${TWX_DEST} - 256")
      endif()
      set(TWX_TARGET_${TWX_ADDR} "${TWX_DEST}")
    elseif(TWX_OP IN_LIST TWX_C2)
      set(TWX_COST 2)
    elseif(TWX_OP IN_LIST TWX_C3)
      set(TWX_COST 3)
    elseif(TWX_OP IN_LIST TWX_C4)
      set(TWX_COST 4)
    elseif(TWX_OP IN_LIST TWX_C5)
      set(TWX_COST 5)
    else()
      continue()
    endif()
    set(TWX_COST_${TWX_ADDR} "${TWX_COST}")
    set(TWX_OP_${TWX_ADDR} "${TWX_OP}")
    if(NOT TWX_BYTE3 STREQUAL "")
      set(TWX_LEN_${TWX_ADDR} 3)
    elseif(NOT TWX_BYTE2 STREQUAL "")
      set(TWX_LEN_${TWX_ADDR} 2)
    else()
      set(TWX_LEN_${TWX_ADDR} 1)
    endif()
  endif()
endforeach()

# Count an inclusive straight-line range. Listed taken branches contribute the
# real page penalty; forward branches skip bytes, backward branches are counted
# once (their repetition is an explicit multiplier at the call site).
function(twx_span OUT FIRST LAST)
  math(EXPR TWX_PC "0x${FIRST}")
  math(EXPR TWX_LAST "0x${LAST}")
  set(TWX_TOTAL 0)
  while(TWX_PC LESS_EQUAL TWX_LAST)
    math(EXPR TWX_HEX "${TWX_PC}" OUTPUT_FORMAT HEXADECIMAL)
    string(SUBSTRING "${TWX_HEX}" 2 -1 TWX_KEY)
    if(NOT DEFINED TWX_COST_${TWX_KEY})
      message(FATAL_ERROR "REPLAY_PATH_FAILURE: unknown opcode at ${TWX_KEY}")
    endif()
    math(EXPR TWX_NEXT "${TWX_PC} + ${TWX_LEN_${TWX_KEY}}")
    math(EXPR TWX_TOTAL "${TWX_TOTAL} + ${TWX_COST_${TWX_KEY}}")
    if(TWX_KEY IN_LIST ARGN)
      if(NOT DEFINED TWX_TARGET_${TWX_KEY})
        message(FATAL_ERROR "REPLAY_PATH_FAILURE: ${TWX_KEY} is not a branch")
      endif()
      math(EXPR TWX_PAGE "${TWX_NEXT} / 256")
      math(EXPR TWX_TARGET_PAGE "${TWX_TARGET_${TWX_KEY}} / 256")
      math(EXPR TWX_TOTAL "${TWX_TOTAL} + 1")
      if(NOT TWX_PAGE EQUAL TWX_TARGET_PAGE)
        math(EXPR TWX_TOTAL "${TWX_TOTAL} + 1")
      endif()
      if(TWX_TARGET_${TWX_KEY} GREATER TWX_PC)
        set(TWX_NEXT "${TWX_TARGET_${TWX_KEY}}")
      endif()
    endif()
    set(TWX_PC "${TWX_NEXT}")
  endwhile()
  set(${OUT} "${TWX_TOTAL}" PARENT_SCOPE)
endfunction()

twx_span(TWX_SETUP f9ac f9b9 f9b3)
twx_span(TWX_FIRE_PRE f9bc fa16 f9c4 fa07)
twx_span(TWX_FIRE_POST fa18 fa24 fa18 fa24)
twx_span(TWX_RESTART_STORE fa2a fa2c)
twx_span(TWX_SCORE_PTR_TAKEN fbfe fc25 fc25)
twx_span(TWX_SCORE_PTR_LAST fbfe fc25)
twx_span(TWX_SCORE_P0_PREFIX fbd2 fbfd fbd8 fbe3)
twx_span(TWX_SCORE_P1_PREFIX fbd2 fbfd fbd8 fbf1)
twx_span(TWX_TILE fcb4 fcde fcbc)
twx_span(TWX_DRAW_BODY fc3d fc5b fc5b)
twx_span(TWX_DRAW_HEAD fc35 fc3b)
twx_span(TWX_DRAW_CLEANUP fc5d fc67)
twx_span(TWX_COLOR fd2a fd39 fd31 fd39)
twx_span(TWX_ROW_HEAD fd3d fd51 fd43)
twx_span(TWX_ROW_BODY fd53 fd73 fd73)
twx_span(TWX_NEW_SETUP f96a f970)
twx_span(TWX_NEW_INNER f974 f978 f978)
twx_span(TWX_NEW_OUTER f97a f97d f97d)
twx_span(TWX_NEW_SCORE_SELECT f97f f989)
twx_span(TWX_NEW_SCORE_LOOP f98b f98e f98e)
twx_span(TWX_NEW_TAIL f990 f99a)
math(EXPR TWX_NEW_GAME "${TWX_NEW_SETUP} + 4 * (2 + 4 * ${TWX_NEW_INNER} - 1) + 4 * ${TWX_NEW_OUTER} - 1 + ${TWX_NEW_SCORE_SELECT} + 3 * ${TWX_NEW_SCORE_LOOP} - 1 + ${TWX_NEW_TAIL}")

function(twx_timer_write OUT ENTRY)
  # ENTRY is the preceding instruction's completed-clock boundary. The first
  # WSYNC writes after 8 cycles; after its release the next fetch is at h=0.
  math(EXPR TWX_ALIGNED "((${ENTRY} + 8 * 3) / 228 + 1 + 3) * 228")
  math(EXPR TWX_WRITE "${TWX_ALIGNED} + (${TWX_SETUP} - 1) * 3")
  set(${OUT} "${TWX_WRITE}" PARENT_SCOPE)
endfunction()

function(twx_timer_resume OUT TIMER VALUE)
  # First decrement next tick; zero lasts 64 ticks before underflow. LDA abs
  # plus taken BNE polls every 7 ticks, so first zero read is within 0..6 ticks.
  math(EXPR TWX_ZERO "${TIMER} + ((${VALUE} - 1) * 64 + 1) * 3")
  math(EXPR TWX_FIRST "(${TWX_ZERO} + 5 * 3) / 228 + 1")
  math(EXPR TWX_LAST "(${TWX_ZERO} + (6 + 5) * 3) / 228 + 1")
  if(NOT TWX_FIRST EQUAL TWX_LAST)
    message(FATAL_ERROR "REPLAY_WINDOW_MISMATCH: zero-read phases do not prove one WSYNC release")
  endif()
  math(EXPR TWX_RESUME "${TWX_FIRST} * 228")
  set(${OUT} "${TWX_RESUME}" PARENT_SCOPE)
endfunction()

# WSYNC counts are not scanline counts. Round the actual between-write cycles.
math(EXPR TWX_PTR_P0 "(${TWX_SCORE_P0_PREFIX} + 2 * ${TWX_SCORE_PTR_TAKEN} + ${TWX_SCORE_PTR_LAST} + 3 + 75) / 76")
math(EXPR TWX_PTR_P1 "(${TWX_SCORE_P1_PREFIX} + 2 * ${TWX_SCORE_PTR_TAKEN} + ${TWX_SCORE_PTR_LAST} + 3 + 75) / 76")
math(EXPR TWX_CLEANUP_LINES "(${TWX_DRAW_BODY} - 1 + ${TWX_DRAW_CLEANUP} + 75) / 76")
if(NOT TWX_PTR_P0 EQUAL 4 OR NOT TWX_PTR_P1 EQUAL 4 OR
   NOT TWX_CLEANUP_LINES EQUAL 2 OR
   NOT TWX_NEW_GAME EQUAL 273 OR
   NOT TWX_SETUP EQUAL 19 OR NOT TWX_FIRE_PRE EQUAL 47)
  message(FATAL_ERROR "REPLAY_PATH_FAILURE: reviewed listing path changed")
endif()
# Tile preparation (including merged case), row loop and score loop must fit
# each single-line segment. Colors take two lines, even for four empty cells.
# Inter-row JMP3 + LDA2 + LDY2 is the limiting pointer prefix.
math(EXPR TWX_TILE_MAX "7 + ${TWX_TILE} + 4")
math(EXPR TWX_DRAW_REPEAT "${TWX_DRAW_BODY} + ${TWX_DRAW_HEAD}")
math(EXPR TWX_ROW_FIRST "${TWX_ROW_HEAD} + (9 * 5 - 1) - 5")
math(EXPR TWX_ROW_REPEAT "${TWX_ROW_BODY} + 12")
math(EXPR TWX_COLOR_MIN "18 + 4 * ${TWX_COLOR} - 1 + 3")
math(EXPR TWX_COLOR_MAX "${TWX_COLOR_MIN} + 4")
if(TWX_TILE_MAX GREATER 76 OR TWX_DRAW_REPEAT GREATER 76 OR
   TWX_ROW_FIRST GREATER 76 OR TWX_ROW_REPEAT GREATER 76 OR
   TWX_COLOR_MIN LESS_EQUAL 76 OR TWX_COLOR_MAX GREATER 152)
  message(FATAL_ERROR "REPLAY_PATH_FAILURE: kernel segment crosses unaccounted scanline")
endif()
math(EXPR TWX_SCORE_LINES "3 + ${TWX_PTR_P0} + 5 + ${TWX_CLEANUP_LINES}")
math(EXPR TWX_GRID_LINES "4 + 4 * (4 + 2 + 11 + 1) + 3 * 3 + 5")
math(EXPR TWX_VISIBLE_LINES "37 + 2 * ${TWX_SCORE_LINES} + ${TWX_GRID_LINES} + 36")
twx_span(TWX_POLL_TAIL fda4 fdbb fdb2)
math(EXPR TWX_POLL_PHASE "(${TWX_POLL_TAIL} - 1) * 3")

# Source-bounded deadline proof for this sparse replay (at most two tiles,
# one merge). Deliberately count alternatives together where this overcounts.
# VBlank: clear/spawn <=80; switches/fire <=50; animation/score prefix <=50;
# 19 score iterations <=22 each plus <=80 for the sole merge; remaining
# party/gameover/config blocks <=100. All addresses remain in pinned source.
math(EXPR TWX_VBLANK_WORK_MAX "80 + 50 + 50 + 19 * 22 + 80 + 100")
# Overscan: joy <=60; shift setup <=50; 19 outer checks/advances <=40;
# each of <=2 tiles: setup<=10, <=4 probes at29, <=3 transfers at37,
# <=1 merge at19. Noise <=30. No RIOT zero window can be missed.
math(EXPR TWX_OVERSCAN_WORK_MAX "60 + 50 + 19 * 40 + 2 * (10 + 4 * 29 + 3 * 37 + 19) + 30")
if(TWX_VBLANK_WORK_MAX GREATER_EQUAL 2753 OR TWX_OVERSCAN_WORK_MAX GREATER_EQUAL 2177)
  message(FATAL_ERROR "REPLAY_DEADLINE_MISMATCH: work may miss timer zero interval")
endif()
message(STATUS "REPLAY_PATH_COSTS: newGame=${TWX_NEW_GAME}; firstFirePath=${TWX_FIRE_PRE}; score=${TWX_SCORE_LINES} lines; grid=${TWX_GRID_LINES} lines; visible=${TWX_VISIBLE_LINES} lines; work<=${TWX_VBLANK_WORK_MAX}/${TWX_OVERSCAN_WORK_MAX} CPU cycles")
foreach(TWX_ANCHOR IN ITEMS
    "f99c.*StartFrame" "fa16.*lda.*INPT4" "fdbb.*lda.*SWCHA"
    "f96a.*StartNewGame" "fa2c.*jmp.*StartNewGame")
  if(NOT TWX_LISTING_TEXT MATCHES "${TWX_ANCHOR}")
    message(FATAL_ERROR "REPLAY_LISTING_ANCHOR: missing pinned source/listing anchor ${TWX_ANCHOR}")
  endif()
endforeach()

file(READ "${TWX_EXPECTATIONS}" TWX_EXPECTATION_TEXT)
function(twx_expect_macro NAME EXPECTED DIAGNOSTIC)
  if(NOT TWX_EXPECTATION_TEXT MATCHES "#define ${NAME} UINT(8|32|64)_C\\(${EXPECTED}\\)")
    if(TWX_CONTROL_ACTIVE)
      set(TWX_VALIDATION_ERROR "${DIAGNOSTIC}" PARENT_SCOPE)
    else()
      message(FATAL_ERROR "${DIAGNOSTIC}: ${NAME} does not equal ${EXPECTED}")
    endif()
  else()
    set(TWX_VALIDATION_ERROR "" PARENT_SCOPE)
  endif()
endfunction()

twx_timer_write(TWX_INITIAL_TIMER 5439)
math(EXPR TWX_FIRE "${TWX_INITIAL_TIMER} + ${TWX_FIRE_PRE} * 3")
math(EXPR TWX_NESTED "${TWX_FIRE} + (${TWX_FIRE_POST} + ${TWX_RESTART_STORE} + ${TWX_NEW_GAME}) * 3")
math(EXPR TWX_NESTED_PHASE "${TWX_NESTED} % 228")
twx_timer_write(TWX_TIMER "${TWX_NESTED}")
math(EXPR TWX_NESTED_OFFSET "${TWX_TIMER} - ${TWX_NESTED}")
twx_timer_resume(TWX_VISIBLE "${TWX_TIMER}" 44)
math(EXPR TWX_G0 "${TWX_VISIBLE} + ${TWX_VISIBLE_LINES} * 228 + ${TWX_POLL_PHASE}")

set(TWX_PREVIOUS_POLL 0)
foreach(TWX_INDEX RANGE 0 26)
  twx_timer_resume(TWX_VISIBLE "${TWX_TIMER}" 44)
  math(EXPR TWX_POLL "${TWX_VISIBLE} + ${TWX_VISIBLE_LINES} * 228 + ${TWX_POLL_PHASE}")
  math(EXPR TWX_OS_TIMER "${TWX_POLL} - 4 * 3")
  twx_timer_resume(TWX_NEXT_FETCH "${TWX_OS_TIMER}" 35)
  # JMP's opcode fetch is on the releasing h=0 clock, completed at h=6.
  math(EXPR TWX_NEXT_ENTRY "${TWX_NEXT_FETCH} + (3 - 1) * 3")
  twx_timer_write(TWX_NEXT_TIMER "${TWX_NEXT_ENTRY}")
  if(TWX_INDEX LESS 10)
    set(TWX_PADDED "0${TWX_INDEX}")
  else()
    set(TWX_PADDED "${TWX_INDEX}")
  endif()
  set(TWX_POLL_${TWX_INDEX} "${TWX_POLL}")
  foreach(TWX_EDGE IN ITEMS START END)
    twx_expect_macro("TWX_GAME2048_G${TWX_PADDED}_SWCHA_${TWX_EDGE}_CC" "${TWX_POLL}" REPLAY_WINDOW_MISMATCH)
  endforeach()
  if(TWX_INDEX GREATER 0)
    math(EXPR TWX_DELTA "${TWX_POLL} - ${TWX_PREVIOUS_POLL}")
    if(NOT TWX_DELTA EQUAL 59736)
      message(FATAL_ERROR "REPLAY_WINDOW_MISMATCH: source phase recurrence changed")
    endif()
  endif()
  if(TWX_INDEX EQUAL 0)
    math(EXPR TWX_NORMAL_OFFSET "${TWX_NEXT_TIMER} - ${TWX_NEXT_ENTRY}")
    math(EXPR TWX_FRAME_START_DELTA "${TWX_NEXT_ENTRY} - ${TWX_POLL}")
    set(TWX_FIRST_REGULAR_ENTRY "${TWX_NEXT_ENTRY}")
  elseif(TWX_INDEX EQUAL 1)
    math(EXPR TWX_NORMAL_POLL_OFFSET "${TWX_POLL} - ${TWX_FIRST_REGULAR_ENTRY}")
  endif()
  set(TWX_PREVIOUS_POLL "${TWX_POLL}")
  set(TWX_TIMER "${TWX_NEXT_TIMER}")
endforeach()

foreach(TWX_PAIR IN ITEMS
    "PREFIX_START_CC|5439" "PREFIX_PHASE_CC|195"
    "FIRE_POLL_START_CC|${TWX_FIRE}" "FIRE_POLL_END_CC|${TWX_FIRE}"
    "FIRE_PRESS_START_CC|6200" "FIRE_RELEASE_CC|6400"
    "NESTED_START_CC|${TWX_NESTED}" "NESTED_START_PHASE_CC|${TWX_NESTED_PHASE}"
    "VBLANK_TIMER_CC|8448" "OVERSCAN_TIMER_CC|6720" "SCANLINE_CC|228"
    "NORMAL_TIMER_WRITE_OFFSET_CC|${TWX_NORMAL_OFFSET}"
    "NESTED_TIMER_WRITE_OFFSET_CC|${TWX_NESTED_OFFSET}"
    "FRAME_START_DELTA_MIN_CC|${TWX_FRAME_START_DELTA}"
    "FRAME_START_DELTA_MAX_CC|${TWX_FRAME_START_DELTA}"
    "NORMAL_POLL_START_OFFSET_CC|${TWX_NORMAL_POLL_OFFSET}"
    "NORMAL_POLL_END_OFFSET_CC|${TWX_NORMAL_POLL_OFFSET}"
    "NESTED_G0_POLL_START_CC|${TWX_G0}" "NESTED_G0_POLL_END_CC|${TWX_G0}")
  string(REPLACE "|" ";" TWX_PARTS "${TWX_PAIR}")
  list(GET TWX_PARTS 0 TWX_NAME)
  list(GET TWX_PARTS 1 TWX_VALUE)
  twx_expect_macro("TWX_GAME2048_${TWX_NAME}" "${TWX_VALUE}" REPLAY_WINDOW_MISMATCH)
endforeach()
math(EXPR TWX_CHECKPOINT_DELAY "${TWX_OVERSCAN_WORK_MAX} * 3")
twx_expect_macro(TWX_GAME2048_CHECKPOINT_DELAY_CC "${TWX_CHECKPOINT_DELAY}" REPLAY_WINDOW_MISMATCH)

foreach(TWX_PAIR IN ITEMS "RIGHT_PRESS_START|0" "RIGHT_RELEASE|1" "UP_PRESS_START|13" "UP_RELEASE|14")
  string(REPLACE "|" ";" TWX_PARTS "${TWX_PAIR}")
  list(GET TWX_PARTS 0 TWX_NAME)
  list(GET TWX_PARTS 1 TWX_INDEX)
  math(EXPR TWX_NEXT "${TWX_INDEX} + 1")
  math(EXPR TWX_EDGE "(${TWX_POLL_${TWX_INDEX}} + ${TWX_POLL_${TWX_NEXT}}) / 2")
  twx_expect_macro("TWX_GAME2048_${TWX_NAME}_CC" "${TWX_EDGE}" REPLAY_WINDOW_MISMATCH)
endforeach()
if(TWX_FIRE LESS_EQUAL 6200 OR TWX_FIRE GREATER_EQUAL 6400 OR TWX_NESTED LESS_EQUAL 6400)
  message(FATAL_ERROR "REPLAY_WINDOW_MISMATCH: Fire edge does not bracket only the first early check")
endif()

foreach(TWX_INDEX IN ITEMS 13 26)
  math(EXPR TWX_COUNTER "1 + ${TWX_INDEX}")
  math(EXPR TWX_AFTER "${TWX_COUNTER} + 1")
  twx_expect_macro("TWX_GAME2048_G${TWX_INDEX}_RANDOM_BEFORE" "${TWX_COUNTER}" REPLAY_COUNTER_MISMATCH)
  twx_expect_macro("TWX_GAME2048_G${TWX_INDEX}_RANDOM_AFTER" "${TWX_AFTER}" REPLAY_COUNTER_MISMATCH)
endforeach()
math(EXPR TWX_SPAWN "(1 + 13) % 16")
if(TWX_SPAWN EQUAL 14)
  set(TWX_SPAWN 18)
endif()
math(EXPR TWX_OFFSET "5 + ${TWX_SPAWN}")
twx_expect_macro(TWX_GAME2048_G13_SPAWN_RELATIVE_INDEX "${TWX_SPAWN}" REPLAY_COUNTER_MISMATCH)
twx_expect_macro(TWX_GAME2048_G13_SPAWN_OFFSET "${TWX_OFFSET}" REPLAY_COUNTER_MISMATCH)

# Mutate the real in-memory header and re-use the same acceptance validator.
# This avoids rebuilding the identical tool/image for each finite control.
set(TWX_ORIGINAL_EXPECTATIONS "${TWX_EXPECTATION_TEXT}")
set(TWX_CONTROL_ACTIVE true)
math(EXPR TWX_WRONG "${TWX_G0} + 1")
string(REPLACE "#define TWX_GAME2048_G00_SWCHA_START_CC UINT64_C(${TWX_G0})"
  "#define TWX_GAME2048_G00_SWCHA_START_CC UINT64_C(${TWX_WRONG})"
  TWX_EXPECTATION_TEXT "${TWX_ORIGINAL_EXPECTATIONS}")
twx_expect_macro(TWX_GAME2048_G00_SWCHA_START_CC "${TWX_G0}" REPLAY_WINDOW_MISMATCH)
if(NOT TWX_VALIDATION_ERROR STREQUAL "REPLAY_WINDOW_MISMATCH")
  message(FATAL_ERROR "REPLAY_CONTROL_FAILURE: wrong-window was accepted or misclassified")
endif()
string(REPLACE "#define TWX_GAME2048_G13_RANDOM_BEFORE UINT8_C(14)"
  "#define TWX_GAME2048_G13_RANDOM_BEFORE UINT8_C(15)"
  TWX_EXPECTATION_TEXT "${TWX_ORIGINAL_EXPECTATIONS}")
twx_expect_macro(TWX_GAME2048_G13_RANDOM_BEFORE 14 REPLAY_COUNTER_MISMATCH)
if(NOT TWX_VALIDATION_ERROR STREQUAL "REPLAY_COUNTER_MISMATCH")
  message(FATAL_ERROR "REPLAY_CONTROL_FAILURE: wrong-counter was accepted or misclassified")
endif()
message(STATUS "REPLAY_STATIC_PASS: pinned listing cycle paths, timer deadlines/zero phases, absolute G0..G26 inputs and negative controls verified; Fire=${TWX_FIRE}, nested=${TWX_NESTED}, G0=${TWX_G0}, period=${TWX_DELTA}")
