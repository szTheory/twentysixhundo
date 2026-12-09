cmake_minimum_required(VERSION 3.21)

function(beacon_route_result_matches OUT_MATCH CHILD_RESULT CHILD_OUTPUT
         CHILD_ERROR EXPECTED_DIAGNOSTIC)
  if(ARGC GREATER 5)
    set(EXPECTED_OUTPUT "${ARGV5}")
  else()
    set(EXPECTED_OUTPUT "")
  endif()
  set(MATCHES_EXPECTATION FALSE)
  if("${CHILD_RESULT}" STREQUAL "1" AND
     "${CHILD_OUTPUT}" STREQUAL "${EXPECTED_OUTPUT}")
    string(REPLACE "\r\n" "\n" NORMALIZED_ERROR "${CHILD_ERROR}")
    string(REGEX REPLACE "\n$" "" DIAGNOSTIC "${NORMALIZED_ERROR}")
    if(NOT "${DIAGNOSTIC}" MATCHES "\n" AND
       "${DIAGNOSTIC}" MATCHES "${EXPECTED_DIAGNOSTIC}")
      set(MATCHES_EXPECTATION TRUE)
    endif()
  endif()
  set(${OUT_MATCH} "${MATCHES_EXPECTATION}" PARENT_SCOPE)
endfunction()

if(TWX_BEACON_CONTROL_CLASSIFIER_SELF_TEST)
  set(EXPECTED_DIAGNOSTIC
    "^TARGET_MISMATCH: board=f6-16k frame=[0-9]+ cell=3 expected=0x03 actual=0x04$")
  set(MATCHING_DIAGNOSTIC
    "TARGET_MISMATCH: board=f6-16k frame=2 cell=3 expected=0x03 actual=0x04\n")
  set(ACCEPTED_VERDICTS 0)

  function(beacon_expect_classifier_result LABEL SHOULD_MATCH RESULT OUTPUT ERROR)
    beacon_route_result_matches(ACTUAL_MATCH "${RESULT}" "${OUTPUT}"
      "${ERROR}" "${EXPECTED_DIAGNOSTIC}")
    if(SHOULD_MATCH)
      if(NOT ACTUAL_MATCH)
        message(FATAL_ERROR
          "BEACON_CONTROL_CLASSIFIER_FAILURE: ${LABEL} should have matched")
      endif()
      math(EXPR ACCEPTED_VERDICTS "${ACCEPTED_VERDICTS} + 1")
      set(ACCEPTED_VERDICTS "${ACCEPTED_VERDICTS}" PARENT_SCOPE)
    elseif(ACTUAL_MATCH)
      message(FATAL_ERROR
        "BEACON_CONTROL_CLASSIFIER_FAILURE: ${LABEL} was incorrectly accepted")
    endif()
  endfunction()

  beacon_expect_classifier_result(exact-exit-and-diagnostic TRUE 1 ""
    "${MATCHING_DIAGNOSTIC}")
  beacon_expect_classifier_result(zero-exit FALSE 0 "" "${MATCHING_DIAGNOSTIC}")
  beacon_expect_classifier_result(abnormal-exit FALSE
    "Process terminated due to signal 11" "" "${MATCHING_DIAGNOSTIC}")
  beacon_expect_classifier_result(timeout-result FALSE
    "Process terminated due to timeout" "" "${MATCHING_DIAGNOSTIC}")
  beacon_expect_classifier_result(cleanup-failure-distinct-exit FALSE 2 ""
    "${MATCHING_DIAGNOSTIC}")
  beacon_expect_classifier_result(empty-diagnostic FALSE 1 "" "")
  beacon_expect_classifier_result(wrong-kind FALSE 1 ""
    "BANK_MISMATCH: board=f6-16k frame=2 cell=4 expected=0x61 actual=0x62\n")
  beacon_expect_classifier_result(wrong-board FALSE 1 ""
    "TARGET_MISMATCH: board=f4-32k frame=2 cell=3 expected=0x03 actual=0x04\n")
  beacon_expect_classifier_result(wrong-values FALSE 1 ""
    "TARGET_MISMATCH: board=f6-16k frame=2 cell=3 expected=0x03 actual=0x05\n")
  beacon_expect_classifier_result(duplicate-diagnostic FALSE 1 ""
    "${MATCHING_DIAGNOSTIC}${MATCHING_DIAGNOSTIC}")
  beacon_expect_classifier_result(extra-error-line FALSE 1 ""
    "${MATCHING_DIAGNOSTIC}runtime error: extra output\n")
  beacon_expect_classifier_result(success-receipt-on-stdout FALSE 1
    "BEACON_NATIVE_ROUTE_PASS: board=f6-16k\n" "${MATCHING_DIAGNOSTIC}")
  if(NOT ACCEPTED_VERDICTS EQUAL 1)
    message(FATAL_ERROR
      "BEACON_CONTROL_CLASSIFIER_FAILURE: accepted ${ACCEPTED_VERDICTS} verdicts, expected exactly one")
  endif()
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      -DTWX_BEACON_ROUTE_CLASSIFIER_SELF_TEST=ON
      -P "${CMAKE_CURRENT_LIST_DIR}/beacon_relay_run.cmake"
    RESULT_VARIABLE ROUTE_CLASSIFIER_RESULT
    OUTPUT_VARIABLE ROUTE_CLASSIFIER_OUTPUT
    ERROR_VARIABLE ROUTE_CLASSIFIER_ERROR
    TIMEOUT 5
  )
  set(EXPECTED_ROUTE_CLASSIFIER_OUTPUT
    "-- BEACON_ROUTE_SUCCESS_CLASSIFIER_PASS: exact exit-0 receipt required; nonzero matching receipt rejected\n")
  if(NOT "${ROUTE_CLASSIFIER_RESULT}" STREQUAL "0" OR
     NOT "${ROUTE_CLASSIFIER_OUTPUT}" STREQUAL
       "${EXPECTED_ROUTE_CLASSIFIER_OUTPUT}" OR
     NOT "${ROUTE_CLASSIFIER_ERROR}" STREQUAL "")
    message(FATAL_ERROR
      "BEACON_CONTROL_CLASSIFIER_FAILURE: positive route classifier self-test returned '${ROUTE_CLASSIFIER_RESULT}' with stdout='${ROUTE_CLASSIFIER_OUTPUT}' stderr='${ROUTE_CLASSIFIER_ERROR}'")
  endif()
  message(STATUS
    "BEACON_CONTROL_CLASSIFIER_PASS: exact exit-1 diagnostic and exit-0 receipt accepted; invalid verdicts rejected")
  return()
endif()

foreach(REQUIRED IN ITEMS
    TWX_BEACON_RELAY_CONSUMER TWX_BEACON_CONTROL_KIND TWX_BEACON_BOARD
    TWX_BEACON_IMAGE TWX_BEACON_CONTROL_CASE TWX_BEACON_CONTROL_LANE
    TWX_BEACON_SCRATCH_PARENT)
  if(NOT DEFINED ${REQUIRED} OR "${${REQUIRED}}" STREQUAL "")
    message(FATAL_ERROR "BEACON_CONTROL_FAILURE: ${REQUIRED} is required")
  endif()
endforeach()

if(NOT TWX_BEACON_CONTROL_KIND STREQUAL "native" AND
   NOT TWX_BEACON_CONTROL_KIND STREQUAL "sdl3")
  message(FATAL_ERROR "BEACON_CONTROL_FAILURE: control kind must be native or sdl3")
endif()
if(TWX_BEACON_BOARD STREQUAL "f6-16k")
  set(BEACON_BOARD_PREFIX f6)
  set(BEACON_BANK_COUNT 4)
  set(BEACON_IMAGE_EXTENT 16384)
  set(BEACON_TARGETS 03 01 09 0e)
  set(BEACON_MUTATED_TARGETS 04 02 0a 0f)
  set(BEACON_MARKERS 60 61 62 63)
elseif(TWX_BEACON_BOARD STREQUAL "f4-32k")
  set(BEACON_BOARD_PREFIX f4)
  set(BEACON_BANK_COUNT 8)
  set(BEACON_IMAGE_EXTENT 32768)
  set(BEACON_TARGETS 02 01 06 04 0b 08 0d 07)
  set(BEACON_MUTATED_TARGETS 03 02 07 05 0c 09 0e 08)
  set(BEACON_MARKERS 40 41 42 43 44 45 46 47)
else()
  message(FATAL_ERROR "BEACON_CONTROL_FAILURE: explicit board selector is unsupported")
endif()

set(BEACON_PREPARE_ARGUMENTS)
set(BEACON_EXPECTED_OUTPUT "")
if(TWX_BEACON_CONTROL_KIND STREQUAL "native" AND
   TWX_BEACON_CONTROL_CASE MATCHES "^target-bank([0-9])$")
  set(BEACON_BANK_INDEX "${CMAKE_MATCH_1}")
  if(BEACON_BANK_INDEX GREATER_EQUAL BEACON_BANK_COUNT)
    message(FATAL_ERROR "BEACON_CONTROL_FAILURE: target bank ordinal is out of range")
  endif()
  list(GET BEACON_TARGETS "${BEACON_BANK_INDEX}" EXPECTED_TARGET)
  list(GET BEACON_MUTATED_TARGETS "${BEACON_BANK_INDEX}" BEACON_MUTATED_TARGET)
  set(BEACON_EXPECTED_LANE
    "installed_beacon_native_${BEACON_BOARD_PREFIX}_target_bank${BEACON_BANK_INDEX}")
  set(BEACON_EXPECTED_DIAGNOSTIC
    "^TARGET_MISMATCH: board=${TWX_BEACON_BOARD} frame=[0-9]+ cell=3 expected=0x${EXPECTED_TARGET} actual=0x${BEACON_MUTATED_TARGET}$")
  set(BEACON_PREPARE_ARGUMENTS --prepare-target "${TWX_BEACON_BOARD}"
    "${BEACON_BANK_INDEX}")
  set(EXPECTED_PREPARE_RECEIPT
    "BEACON_PREPARE_PASS: board=${TWX_BEACON_BOARD} bank=${BEACON_BANK_INDEX} expected=0x${EXPECTED_TARGET} actual=0x${BEACON_MUTATED_TARGET} extent=${BEACON_IMAGE_EXTENT}\n")
elseif(TWX_BEACON_CONTROL_KIND STREQUAL "native" AND
       (TWX_BEACON_CONTROL_CASE STREQUAL "transition-redirect" OR
        TWX_BEACON_CONTROL_CASE STREQUAL "transition-missing"))
  if(TWX_BEACON_CONTROL_CASE STREQUAL "transition-redirect")
    set(BEACON_EXPECTED_LANE
      "installed_beacon_native_${BEACON_BOARD_PREFIX}_transition_redirect")
    set(BEACON_TRANSITION_OPERATION redirect)
    list(GET BEACON_MARKERS 1 EXPECTED_MARKER)
    list(GET BEACON_MARKERS 2 OBSERVED_MARKER)
    set(EXPECTED_BANKS "0,2")
    set(DIAGNOSTIC_WORD BANK_MISMATCH)
  else()
    set(BEACON_EXPECTED_LANE
      "installed_beacon_native_${BEACON_BOARD_PREFIX}_transition_missing")
    set(BEACON_TRANSITION_OPERATION missing)
    list(GET BEACON_MARKERS 1 EXPECTED_MARKER)
    list(GET BEACON_MARKERS 0 OBSERVED_MARKER)
    set(EXPECTED_BANKS "0")
    set(DIAGNOSTIC_WORD BANK_MISMATCH)
  endif()
  set(BEACON_EXPECTED_DIAGNOSTIC
    "^${DIAGNOSTIC_WORD}: board=${TWX_BEACON_BOARD} frame=[0-9]+ cell=4 expected=0x${EXPECTED_MARKER} actual=0x${OBSERVED_MARKER}$")
  set(BEACON_PREPARE_ARGUMENTS --prepare-transition
    "${BEACON_TRANSITION_OPERATION}" "${TWX_BEACON_BOARD}")
  set(EXPECTED_PREPARE_RECEIPT
    "BEACON_PREPARE_PASS: board=${TWX_BEACON_BOARD} operation=${TWX_BEACON_CONTROL_CASE} banks=${EXPECTED_BANKS} extent=${BEACON_IMAGE_EXTENT}\n")
elseif(TWX_BEACON_CONTROL_KIND STREQUAL "sdl3")
  set(BEACON_EXPECTED_OUTPUT
    "SDL3_DUMMY_READY: dummy video/audio hidden software renderer\n")
  if(TWX_BEACON_BOARD STREQUAL "f6-16k")
    if(TWX_BEACON_CONTROL_CASE STREQUAL "stalled-progress")
      set(BEACON_EXPECTED_LANE installed_sdl3_beacon_stalled_progress)
      set(BEACON_EXPECTED_DIAGNOSTIC
        "^NO_PROGRESS: board=f6-16k checkpoint=title idle inverse rational host clock did not drain exactly the requested chunk$")
    elseif(TWX_BEACON_CONTROL_CASE STREQUAL "wrong-state")
      set(BEACON_EXPECTED_LANE installed_sdl3_beacon_wrong_state)
      set(BEACON_EXPECTED_DIAGNOSTIC
        "^STATE_MISMATCH: board=f6-16k checkpoint=fresh title start frame=[0-9]+ cell=1 expected=0x01 actual=0x00$")
    elseif(TWX_BEACON_CONTROL_CASE STREQUAL "wrong-picture")
      set(BEACON_EXPECTED_LANE installed_sdl3_beacon_wrong_picture)
      set(BEACON_EXPECTED_DIAGNOSTIC
        "^PICTURE_MISMATCH: board=f6-16k checkpoint=active stage 1 fresh full-crop readback differs at source pixel [(]74,35[)]$")
    elseif(TWX_BEACON_CONTROL_CASE STREQUAL "wrong-audio")
      set(BEACON_EXPECTED_LANE installed_sdl3_beacon_wrong_audio)
      set(BEACON_EXPECTED_DIAGNOSTIC
        "^PCM_MISMATCH: board=f6-16k checkpoint=fourth-frame cue submitted sample index=[0-9]+ differs from independent interval/filter model$")
    else()
      message(FATAL_ERROR
        "BEACON_CONTROL_FAILURE: unsupported F6 SDL control case '${TWX_BEACON_CONTROL_CASE}'")
    endif()
  elseif(TWX_BEACON_BOARD STREQUAL "f4-32k")
    if(TWX_BEACON_CONTROL_CASE STREQUAL "missing-picture")
      set(BEACON_EXPECTED_LANE installed_sdl3_beacon_missing_picture)
      set(BEACON_EXPECTED_DIAGNOSTIC
        "^MISSING_OUTPUT: board=f4-32k checkpoint=active stage 1 checkpoint did not perform one fresh readback and real present$")
    elseif(TWX_BEACON_CONTROL_CASE STREQUAL "missing-audio")
      set(BEACON_EXPECTED_LANE installed_sdl3_beacon_missing_audio)
      set(BEACON_EXPECTED_DIAGNOSTIC
        "^MISSING_OUTPUT: board=f4-32k checkpoint=collection cue bounded cue PCM was not captured contiguously before SDL submission$")
    else()
      message(FATAL_ERROR
        "BEACON_CONTROL_FAILURE: unsupported F4 SDL control case '${TWX_BEACON_CONTROL_CASE}'")
    endif()
  else()
    message(FATAL_ERROR
      "BEACON_CONTROL_FAILURE: Phase 18 SDL controls require an explicit F6 or F4 board")
  endif()
else()
  message(FATAL_ERROR "BEACON_CONTROL_FAILURE: unsupported literal control case")
endif()
if(NOT TWX_BEACON_CONTROL_LANE STREQUAL BEACON_EXPECTED_LANE)
  message(FATAL_ERROR
    "BEACON_CONTROL_FAILURE: lane identity '${TWX_BEACON_CONTROL_LANE}' does not match '${BEACON_EXPECTED_LANE}'")
endif()

if(NOT EXISTS "${TWX_BEACON_RELAY_CONSUMER}" OR
   IS_DIRECTORY "${TWX_BEACON_RELAY_CONSUMER}" OR
   IS_SYMLINK "${TWX_BEACON_RELAY_CONSUMER}")
  message(FATAL_ERROR "BEACON_CONTROL_FAILURE: route executable is missing")
endif()
if(NOT EXISTS "${TWX_BEACON_IMAGE}" OR
   IS_DIRECTORY "${TWX_BEACON_IMAGE}" OR IS_SYMLINK "${TWX_BEACON_IMAGE}")
  message(FATAL_ERROR "BEACON_CONTROL_FAILURE: admitted image is missing")
endif()
if(NOT IS_ABSOLUTE "${TWX_BEACON_SCRATCH_PARENT}" OR
   NOT IS_DIRECTORY "${TWX_BEACON_SCRATCH_PARENT}" OR
   IS_SYMLINK "${TWX_BEACON_SCRATCH_PARENT}")
  message(FATAL_ERROR
    "BEACON_CONTROL_FAILURE: scratch parent must be an existing absolute build directory")
endif()

file(REAL_PATH "${TWX_BEACON_SCRATCH_PARENT}" BEACON_SCRATCH_PARENT_REAL)
file(REAL_PATH "${TWX_BEACON_IMAGE}" BEACON_IMAGE_REAL)
file(SIZE "${BEACON_IMAGE_REAL}" BEACON_SOURCE_SIZE)
file(SHA256 "${BEACON_IMAGE_REAL}" BEACON_SOURCE_SHA256_BEFORE)
if(NOT BEACON_SOURCE_SIZE EQUAL BEACON_IMAGE_EXTENT)
  message(FATAL_ERROR
    "BEACON_CONTROL_FAILURE: ${TWX_BEACON_BOARD} admitted image has ${BEACON_SOURCE_SIZE} bytes, expected ${BEACON_IMAGE_EXTENT}")
endif()

string(RANDOM LENGTH 24 ALPHABET 0123456789abcdef BEACON_CONTROL_TOKEN)
set(BEACON_CONTROL_DIR
  "${BEACON_SCRATCH_PARENT_REAL}/beacon-relay-${BEACON_CONTROL_TOKEN}")
if(EXISTS "${BEACON_CONTROL_DIR}" OR IS_SYMLINK "${BEACON_CONTROL_DIR}")
  message(FATAL_ERROR "BEACON_CONTROL_FAILURE: unique lane directory already exists")
endif()
file(MAKE_DIRECTORY "${BEACON_CONTROL_DIR}")
file(REAL_PATH "${BEACON_CONTROL_DIR}" BEACON_CONTROL_DIR_REAL)
set(BEACON_CONTROL_PARENT_PATH "${BEACON_SCRATCH_PARENT_REAL}")
cmake_path(IS_PREFIX BEACON_CONTROL_PARENT_PATH
  "${BEACON_CONTROL_DIR_REAL}" NORMALIZE BEACON_CONTROL_IS_CHILD)
if(NOT BEACON_CONTROL_IS_CHILD OR
   BEACON_CONTROL_DIR_REAL STREQUAL BEACON_SCRATCH_PARENT_REAL)
  file(REMOVE_RECURSE "${BEACON_CONTROL_DIR}")
  message(FATAL_ERROR "BEACON_CONTROL_FAILURE: lane directory escaped its scratch parent")
endif()
set(BEACON_CONTROL_MARKER "${BEACON_CONTROL_DIR_REAL}/.beacon-control-owner")
file(WRITE "${BEACON_CONTROL_MARKER}" "${BEACON_CONTROL_TOKEN}\n")

function(beacon_control_cleanup)
  if(NOT IS_DIRECTORY "${BEACON_CONTROL_DIR_REAL}" OR
     IS_SYMLINK "${BEACON_CONTROL_DIR_REAL}" OR
     NOT EXISTS "${BEACON_CONTROL_MARKER}" OR
     IS_SYMLINK "${BEACON_CONTROL_MARKER}")
    message(FATAL_ERROR
      "BEACON_CONTROL_FAILURE: owned lane directory or marker changed before cleanup")
  endif()
  file(REAL_PATH "${BEACON_CONTROL_DIR_REAL}" CLEANUP_DIR_REAL)
  file(REAL_PATH "${BEACON_CONTROL_MARKER}" CLEANUP_MARKER_REAL)
  if(NOT CLEANUP_DIR_REAL STREQUAL BEACON_CONTROL_DIR_REAL OR
     NOT CLEANUP_MARKER_REAL STREQUAL
       "${CLEANUP_DIR_REAL}/.beacon-control-owner")
    message(FATAL_ERROR "BEACON_CONTROL_FAILURE: cleanup ownership path changed")
  endif()
  file(READ "${CLEANUP_MARKER_REAL}" CLEANUP_TOKEN)
  string(STRIP "${CLEANUP_TOKEN}" CLEANUP_TOKEN)
  if(NOT CLEANUP_TOKEN STREQUAL BEACON_CONTROL_TOKEN)
    message(FATAL_ERROR "BEACON_CONTROL_FAILURE: cleanup ownership token changed")
  endif()
  file(REMOVE_RECURSE "${CLEANUP_DIR_REAL}")
  if(EXISTS "${CLEANUP_DIR_REAL}" OR IS_SYMLINK "${CLEANUP_DIR_REAL}")
    message(FATAL_ERROR "BEACON_CONTROL_FAILURE: owned lane cleanup did not complete")
  endif()
endfunction()

function(beacon_control_fail DETAIL)
  beacon_control_cleanup()
  message(FATAL_ERROR "BEACON_CONTROL_FAILURE: ${TWX_BEACON_CONTROL_LANE}: ${DETAIL}")
endfunction()

set(BEACON_MUTATED_IMAGE "${BEACON_CONTROL_DIR_REAL}/mutated.bin")
set(BEACON_ROUTE_IMAGE "${BEACON_IMAGE_REAL}")
if(TWX_BEACON_CONTROL_KIND STREQUAL "native")
  execute_process(
    COMMAND "${TWX_BEACON_RELAY_CONSUMER}" ${BEACON_PREPARE_ARGUMENTS}
      "${BEACON_IMAGE_REAL}" "${BEACON_MUTATED_IMAGE}"
    RESULT_VARIABLE PREPARE_RESULT
    OUTPUT_VARIABLE PREPARE_OUTPUT
    ERROR_VARIABLE PREPARE_ERROR
    TIMEOUT 3
  )
  if(NOT "${PREPARE_RESULT}" STREQUAL "0" OR
     NOT "${PREPARE_OUTPUT}" STREQUAL "${EXPECTED_PREPARE_RECEIPT}" OR
     NOT "${PREPARE_ERROR}" STREQUAL "")
    beacon_control_fail(
      "preparation child result '${PREPARE_RESULT}' or receipt differed; stdout='${PREPARE_OUTPUT}' stderr='${PREPARE_ERROR}'")
  endif()
  if(NOT EXISTS "${BEACON_MUTATED_IMAGE}" OR
     IS_DIRECTORY "${BEACON_MUTATED_IMAGE}" OR IS_SYMLINK "${BEACON_MUTATED_IMAGE}")
    beacon_control_fail("preparation child did not create its isolated image")
  endif()
  file(SIZE "${BEACON_MUTATED_IMAGE}" BEACON_MUTATED_SIZE)
  file(SHA256 "${BEACON_MUTATED_IMAGE}" BEACON_MUTATED_SHA256)
  if(NOT BEACON_MUTATED_SIZE EQUAL BEACON_SOURCE_SIZE OR
     BEACON_MUTATED_SHA256 STREQUAL BEACON_SOURCE_SHA256_BEFORE)
    beacon_control_fail("mutated image extent or digest did not differ from the admitted input")
  endif()
  set(BEACON_ROUTE_IMAGE "${BEACON_MUTATED_IMAGE}")
endif()

if(TWX_BEACON_CONTROL_KIND STREQUAL "native")
  set(BEACON_ROUTE_ARGUMENTS "${TWX_BEACON_BOARD}" "${BEACON_ROUTE_IMAGE}")
  set(BEACON_ROUTE_TIMEOUT 10)
else()
  set(BEACON_ROUTE_ARGUMENTS --fault "${TWX_BEACON_CONTROL_CASE}"
    --rom "${BEACON_ROUTE_IMAGE}" --board "${TWX_BEACON_BOARD}")
  set(BEACON_ROUTE_TIMEOUT 45)
endif()
execute_process(
  COMMAND "${TWX_BEACON_RELAY_CONSUMER}" ${BEACON_ROUTE_ARGUMENTS}
  RESULT_VARIABLE ROUTE_RESULT
  OUTPUT_VARIABLE ROUTE_OUTPUT
  ERROR_VARIABLE ROUTE_ERROR
  TIMEOUT ${BEACON_ROUTE_TIMEOUT}
)
beacon_route_result_matches(ROUTE_MATCH "${ROUTE_RESULT}" "${ROUTE_OUTPUT}"
  "${ROUTE_ERROR}" "${BEACON_EXPECTED_DIAGNOSTIC}"
  "${BEACON_EXPECTED_OUTPUT}")
string(REPLACE "\r\n" "\n" ROUTE_ERROR_NORMALIZED "${ROUTE_ERROR}")
string(REGEX REPLACE "\n$" "" ROUTE_DIAGNOSTIC "${ROUTE_ERROR_NORMALIZED}")
if(NOT ROUTE_MATCH)
  beacon_control_fail(
    "route child returned '${ROUTE_RESULT}' with off-contract stdout='${ROUTE_OUTPUT}' stderr='${ROUTE_ERROR_NORMALIZED}'")
endif()

file(SIZE "${BEACON_IMAGE_REAL}" BEACON_SOURCE_SIZE_AFTER)
file(SHA256 "${BEACON_IMAGE_REAL}" BEACON_SOURCE_SHA256_AFTER)
if(NOT BEACON_SOURCE_SIZE_AFTER EQUAL BEACON_SOURCE_SIZE OR
   NOT BEACON_SOURCE_SHA256_AFTER STREQUAL BEACON_SOURCE_SHA256_BEFORE)
  beacon_control_fail("admitted source image identity changed during the control")
endif()
beacon_control_cleanup()
string(TOUPPER "${TWX_BEACON_CONTROL_LANE}" BEACON_CONTROL_RECEIPT)
string(REPLACE "-" "_" BEACON_CONTROL_RECEIPT "${BEACON_CONTROL_RECEIPT}")
message(STATUS "${BEACON_CONTROL_RECEIPT}_PASS: ${ROUTE_DIAGNOSTIC}")
