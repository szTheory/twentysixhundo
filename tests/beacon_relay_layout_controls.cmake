cmake_minimum_required(VERSION 3.21)

# Valid/negative controls for the independent Beacon Relay board-layout check.
# All mutations are made in memory and written as ASCII hex below the caller's
# unique TWX_BEACON_CONTROL_ROOT. Input artifacts are only read and hashed.

function(beacon_control_fail DETAIL)
  message(FATAL_ERROR "BEACON_LAYOUT_CONTROLS_FAILURE: ${DETAIL}")
endfunction()

function(beacon_control_regular PATH LABEL)
  if(NOT EXISTS "${PATH}" OR IS_DIRECTORY "${PATH}" OR IS_SYMLINK "${PATH}")
    beacon_control_fail("${LABEL} must be an existing regular non-symlink file")
  endif()
endfunction()

foreach(REQUIRED IN ITEMS TWX_BEACON_CONTROL_ROOT TWX_BEACON_F6_IMAGE
    TWX_BEACON_F6_SYMBOLS TWX_BEACON_F4_IMAGE TWX_BEACON_F4_SYMBOLS)
  if(NOT DEFINED ${REQUIRED} OR "${${REQUIRED}}" STREQUAL "")
    beacon_control_fail("${REQUIRED} is required")
  endif()
endforeach()
if(NOT IS_ABSOLUTE "${TWX_BEACON_CONTROL_ROOT}" OR
   "${TWX_BEACON_CONTROL_ROOT}" MATCHES "[;\r\n]" OR
   "${TWX_BEACON_CONTROL_ROOT}" MATCHES "(^|/)[.][.](/|$)")
  beacon_control_fail("control root must be an absolute safe path")
endif()
if(EXISTS "${TWX_BEACON_CONTROL_ROOT}" OR IS_SYMLINK "${TWX_BEACON_CONTROL_ROOT}")
  beacon_control_fail("control root must be new and uniquely owned")
endif()

beacon_control_regular("${TWX_BEACON_F6_IMAGE}" "F6 reference image")
beacon_control_regular("${TWX_BEACON_F6_SYMBOLS}" "F6 reference symbols")
beacon_control_regular("${TWX_BEACON_F4_IMAGE}" "F4 reference image")
beacon_control_regular("${TWX_BEACON_F4_SYMBOLS}" "F4 reference symbols")
file(SIZE "${TWX_BEACON_F6_IMAGE}" F6_IMAGE_SIZE)
file(SIZE "${TWX_BEACON_F4_IMAGE}" F4_IMAGE_SIZE)
file(SIZE "${TWX_BEACON_F6_SYMBOLS}" F6_SYMBOL_SIZE)
file(SIZE "${TWX_BEACON_F4_SYMBOLS}" F4_SYMBOL_SIZE)
if(NOT F6_IMAGE_SIZE EQUAL 16384 OR NOT F4_IMAGE_SIZE EQUAL 32768 OR
   F6_SYMBOL_SIZE GREATER 262144 OR F4_SYMBOL_SIZE GREATER 262144)
  beacon_control_fail("reference image extents or bounded symbol sizes are invalid")
endif()

file(SHA256 "${TWX_BEACON_F6_IMAGE}" F6_IMAGE_SHA_BEFORE)
file(SHA256 "${TWX_BEACON_F4_IMAGE}" F4_IMAGE_SHA_BEFORE)
file(SHA256 "${TWX_BEACON_F6_SYMBOLS}" F6_SYMBOL_SHA_BEFORE)
file(SHA256 "${TWX_BEACON_F4_SYMBOLS}" F4_SYMBOL_SHA_BEFORE)
file(SHA256 "${CMAKE_CURRENT_LIST_DIR}/../scripts/verify-beacon-relay-layout.cmake" VERIFIER_SHA_BEFORE)
file(READ "${TWX_BEACON_F6_IMAGE}" F6_HEX HEX)
file(READ "${TWX_BEACON_F4_IMAGE}" F4_HEX HEX)
string(TOLOWER "${F6_HEX}" F6_HEX)
string(TOLOWER "${F4_HEX}" F4_HEX)
file(READ "${TWX_BEACON_F6_SYMBOLS}" F6_SYMBOL_TEXT)
file(READ "${TWX_BEACON_F4_SYMBOLS}" F4_SYMBOL_TEXT)

file(MAKE_DIRECTORY "${TWX_BEACON_CONTROL_ROOT}")
set(BEACON_CASE_COUNT 0)
set(BEACON_VERIFIER "${CMAKE_CURRENT_LIST_DIR}/../scripts/verify-beacon-relay-layout.cmake")

function(beacon_run_case NAME BOARD INPUT_TEXT INPUT_KIND SYMBOL_TEXT EXPECTED_KIND)
  set(CASE_ROOT "${TWX_BEACON_CONTROL_ROOT}/${NAME}")
  file(MAKE_DIRECTORY "${CASE_ROOT}")
  if(INPUT_KIND STREQUAL "hex")
    set(IMAGE_PATH "${CASE_ROOT}/image.hex")
    file(WRITE "${IMAGE_PATH}" "${INPUT_TEXT}")
    set(IMAGE_ARGUMENT "-DTWX_BEACON_IMAGE_HEX=${IMAGE_PATH}")
  else()
    set(IMAGE_ARGUMENT "-DTWX_BEACON_IMAGE=${INPUT_TEXT}")
  endif()
  set(SYMBOL_PATH "${CASE_ROOT}/fixture.sym")
  file(WRITE "${SYMBOL_PATH}" "${SYMBOL_TEXT}")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" "-DTWX_BEACON_BOARD=${BOARD}"
      "${IMAGE_ARGUMENT}" "-DTWX_BEACON_SYMBOLS=${SYMBOL_PATH}"
      -P "${BEACON_VERIFIER}"
    TIMEOUT 15
    RESULT_VARIABLE CASE_RESULT
    OUTPUT_VARIABLE CASE_OUTPUT
    ERROR_VARIABLE CASE_ERROR)
  set(CASE_LOG "${CASE_OUTPUT}${CASE_ERROR}")
  if(EXPECTED_KIND STREQUAL "")
    if(NOT "${CASE_RESULT}" STREQUAL "0" OR
       NOT CASE_LOG MATCHES "BEACON_LAYOUT_OK: ${BOARD}")
      beacon_control_fail("${NAME} should pass; result=${CASE_RESULT}; output=${CASE_LOG}")
    endif()
  else()
    if("${CASE_RESULT}" STREQUAL "0")
      beacon_control_fail("${NAME} was accepted; expected ${EXPECTED_KIND} rejection")
    endif()
    if(NOT "${CASE_RESULT}" MATCHES "^-?[0-9]+$" OR
       NOT CASE_LOG MATCHES "BEACON_LAYOUT: ${EXPECTED_KIND}:")
      beacon_control_fail("${NAME} failed by timeout/crash or wrong diagnostic; result=${CASE_RESULT}; output=${CASE_LOG}")
    endif()
    if(CASE_LOG MATCHES "BEACON_LAYOUT: (board|size|vector|bank|symbol|hotspot):")
      set(ACTUAL_KIND "${CMAKE_MATCH_1}")
      if(NOT ACTUAL_KIND STREQUAL EXPECTED_KIND)
        beacon_control_fail("${NAME} reported ${ACTUAL_KIND}, expected ${EXPECTED_KIND}; output=${CASE_LOG}")
      endif()
    else()
      beacon_control_fail("${NAME} did not report a named layout diagnostic; output=${CASE_LOG}")
    endif()
  endif()
  math(EXPR BEACON_CASE_COUNT "${BEACON_CASE_COUNT} + 1")
  set(BEACON_CASE_COUNT "${BEACON_CASE_COUNT}" PARENT_SCOPE)
endfunction()

function(beacon_replace_byte HEX_TEXT OFFSET EXPECTED REPLACEMENT OUT)
  math(EXPR BYTE_AT "${OFFSET} * 2")
  math(EXPR BYTE_AFTER "${BYTE_AT} + 2")
  string(LENGTH "${HEX_TEXT}" HEX_LENGTH)
  if(BYTE_AFTER GREATER HEX_LENGTH)
    beacon_control_fail("mutation offset ${OFFSET} lies outside its image")
  endif()
  string(SUBSTRING "${HEX_TEXT}" "${BYTE_AT}" 2 ORIGINAL_BYTE)
  if(NOT ORIGINAL_BYTE STREQUAL EXPECTED OR ORIGINAL_BYTE STREQUAL REPLACEMENT)
    beacon_control_fail("mutation offset ${OFFSET} is ${ORIGINAL_BYTE}, expected ${EXPECTED} and a distinct replacement")
  endif()
  string(SUBSTRING "${HEX_TEXT}" 0 "${BYTE_AT}" HEX_PREFIX)
  string(SUBSTRING "${HEX_TEXT}" "${BYTE_AFTER}" -1 HEX_SUFFIX)
  set(${OUT} "${HEX_PREFIX}${REPLACEMENT}${HEX_SUFFIX}" PARENT_SCOPE)
endfunction()

function(beacon_replace_hex HEX_TEXT NEEDLE REPLACEMENT OUT)
  string(REGEX MATCHALL "${NEEDLE}" NEEDLE_MATCHES "${HEX_TEXT}")
  list(LENGTH NEEDLE_MATCHES NEEDLE_COUNT)
  if(NOT NEEDLE_COUNT EQUAL 4 AND NOT NEEDLE_COUNT EQUAL 8)
    beacon_control_fail("expected a common-code pattern ${NEEDLE} in four or eight banks, found ${NEEDLE_COUNT}")
  endif()
  string(REPLACE "${NEEDLE}" "${REPLACEMENT}" MUTATED_HEX "${HEX_TEXT}")
  set(${OUT} "${MUTATED_HEX}" PARENT_SCOPE)
endfunction()

# Pristine acceptance on both explicit boards.
beacon_run_case(accept-f6 f6-16k "${TWX_BEACON_F6_IMAGE}" file "${F6_SYMBOL_TEXT}" "")
beacon_run_case(accept-f4 f4-32k "${TWX_BEACON_F4_IMAGE}" file "${F4_SYMBOL_TEXT}" "")

# Truncation and explicit-board mismatch are both reported before offsets parse.
string(LENGTH "${F6_HEX}" F6_HEX_LENGTH)
math(EXPR F6_TRUNCATED_LENGTH "${F6_HEX_LENGTH} - 2")
string(SUBSTRING "${F6_HEX}" 0 "${F6_TRUNCATED_LENGTH}" F6_TRUNCATED_HEX)
beacon_run_case(truncated-f6 f6-16k "${F6_TRUNCATED_HEX}" hex "${F6_SYMBOL_TEXT}" size)
beacon_run_case(wrong-board-extent f6-16k "${TWX_BEACON_F4_IMAGE}" file "${F4_SYMBOL_TEXT}" size)

# Every reset pair is checked; exercise the last bank as well as the first.
beacon_replace_byte("${F6_HEX}" 4092 00 01 F6_WRONG_RESET)
beacon_run_case(wrong-f6-reset f6-16k "${F6_WRONG_RESET}" hex "${F6_SYMBOL_TEXT}" vector)
math(EXPR F4_LAST_RESET_OFFSET "7 * 4096 + 4092")
beacon_replace_byte("${F4_HEX}" "${F4_LAST_RESET_OFFSET}" 00 01 F4_WRONG_RESET)
beacon_run_case(wrong-last-f4-reset f4-32k "${F4_WRONG_RESET}" hex "${F4_SYMBOL_TEXT}" vector)

# Bank-local target and marker ownership are checked independently.
math(EXPR F4_BANK4_TARGET_OFFSET "4 * 4096 + 0xf01")
beacon_replace_byte("${F4_HEX}" "${F4_BANK4_TARGET_OFFSET}" 0b 0c F4_WRONG_TARGET)
beacon_run_case(wrong-bank-target f4-32k "${F4_WRONG_TARGET}" hex "${F4_SYMBOL_TEXT}" bank)
beacon_replace_byte("${F6_HEX}" 3840 60 61 F6_WRONG_MARKER)
beacon_run_case(wrong-bank-marker f6-16k "${F6_WRONG_MARKER}" hex "${F6_SYMBOL_TEXT}" bank)

# DASM symbol placement is an independent input to the code/data range check.
string(REGEX MATCH "HotspotRead[^\r\n]*" F6_HOTSPOT_SYMBOL_LINE "${F6_SYMBOL_TEXT}")
if(F6_HOTSPOT_SYMBOL_LINE STREQUAL "")
  beacon_control_fail("F6 symbols omit HotspotRead, so the symbol mutation cannot run")
endif()
string(REPLACE "${F6_HOTSPOT_SYMBOL_LINE}" "HotspotRead f0a3 (R )"
  F6_WRONG_SYMBOLS "${F6_SYMBOL_TEXT}")
beacon_run_case(wrong-symbol f6-16k "${TWX_BEACON_F6_IMAGE}" file "${F6_WRONG_SYMBOLS}" symbol)

# An indexed mirror alias and a direct absolute hotspot alias must both fail.
beacon_replace_hex("${F6_HEX}" bd00f8 bdf6ff F6_INDEXED_ALIAS)
beacon_run_case(indexed-hotspot-alias f6-16k "${F6_INDEXED_ALIAS}" hex "${F6_SYMBOL_TEXT}" hotspot)
beacon_replace_hex("${F4_HEX}" ad00ff adf4ff F4_ABSOLUTE_ALIAS)
beacon_run_case(absolute-hotspot-alias f4-32k "${F4_ABSOLUTE_ALIAS}" hex "${F4_SYMBOL_TEXT}" hotspot)

# F4's would-be NMI pair belongs to the hotspot window and must remain filler.
math(EXPR F4_NMI_HOTSPOT_OFFSET "0 * 4096 + 0xffa")
beacon_replace_byte("${F4_HEX}" "${F4_NMI_HOTSPOT_OFFSET}" ea ff F4_BAD_HOTSPOT_FILLER)
beacon_run_case(f4-nmi-hotspot-filler f4-32k "${F4_BAD_HOTSPOT_FILLER}" hex "${F4_SYMBOL_TEXT}" hotspot)

# No control may edit any reference input or the verifier it exercises.
file(SHA256 "${TWX_BEACON_F6_IMAGE}" F6_IMAGE_SHA_AFTER)
file(SHA256 "${TWX_BEACON_F4_IMAGE}" F4_IMAGE_SHA_AFTER)
file(SHA256 "${TWX_BEACON_F6_SYMBOLS}" F6_SYMBOL_SHA_AFTER)
file(SHA256 "${TWX_BEACON_F4_SYMBOLS}" F4_SYMBOL_SHA_AFTER)
file(SHA256 "${BEACON_VERIFIER}" VERIFIER_SHA_AFTER)
if(NOT F6_IMAGE_SHA_BEFORE STREQUAL F6_IMAGE_SHA_AFTER OR
   NOT F4_IMAGE_SHA_BEFORE STREQUAL F4_IMAGE_SHA_AFTER OR
   NOT F6_SYMBOL_SHA_BEFORE STREQUAL F6_SYMBOL_SHA_AFTER OR
   NOT F4_SYMBOL_SHA_BEFORE STREQUAL F4_SYMBOL_SHA_AFTER OR
   NOT VERIFIER_SHA_BEFORE STREQUAL VERIFIER_SHA_AFTER)
  beacon_control_fail("a reference image, symbol file, or verifier changed during isolated controls")
endif()

message(STATUS "BEACON_LAYOUT_CONTROLS_PASS: ${BEACON_CASE_COUNT} explicit-board acceptance and mutation cases")
