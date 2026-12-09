function(beacon_success_route_result_matches OUT_MATCH CHILD_RESULT
    CHILD_OUTPUT CHILD_ERROR EXPECTED_OUTPUT)
  set(MATCHES_EXPECTATION FALSE)
  if("${CHILD_RESULT}" STREQUAL "0" AND
     "${CHILD_OUTPUT}" STREQUAL "${EXPECTED_OUTPUT}" AND
     "${CHILD_ERROR}" STREQUAL "")
    set(MATCHES_EXPECTATION TRUE)
  endif()
  set(${OUT_MATCH} "${MATCHES_EXPECTATION}" PARENT_SCOPE)
endfunction()

if(TWX_BEACON_ROUTE_CLASSIFIER_SELF_TEST)
  set(EXPECTED_OUTPUT
    "SDL3_DUMMY_READY: dummy video/audio hidden software renderer\nSDL3_BEACON_F6_PASS: board=f6-16k stages=4 frames=49 picture_checks=6 submitted_pcm_samples=5 boundary_controls=pass synthetic input software picture submitted PCM cleanup=complete\n")
  set(ACCEPTED_RESULTS 0)

  function(beacon_expect_success_route_result LABEL SHOULD_MATCH RESULT
      OUTPUT ERROR)
    beacon_success_route_result_matches(ACTUAL_MATCH "${RESULT}"
      "${OUTPUT}" "${ERROR}" "${EXPECTED_OUTPUT}")
    if(SHOULD_MATCH)
      if(NOT ACTUAL_MATCH)
        message(FATAL_ERROR
          "BEACON_ROUTE_SUCCESS_CLASSIFIER_FAILURE: ${LABEL} should have matched")
      endif()
      math(EXPR ACCEPTED_RESULTS "${ACCEPTED_RESULTS} + 1")
      set(ACCEPTED_RESULTS "${ACCEPTED_RESULTS}" PARENT_SCOPE)
    elseif(ACTUAL_MATCH)
      message(FATAL_ERROR
        "BEACON_ROUTE_SUCCESS_CLASSIFIER_FAILURE: ${LABEL} was incorrectly accepted")
    endif()
  endfunction()

  beacon_expect_success_route_result(exact-exit-and-receipt TRUE 0
    "${EXPECTED_OUTPUT}" "")
  beacon_expect_success_route_result(nonzero-with-matching-receipt FALSE 7
    "${EXPECTED_OUTPUT}" "")
  beacon_expect_success_route_result(abnormal-exit FALSE
    "Process terminated due to signal 11" "${EXPECTED_OUTPUT}" "")
  beacon_expect_success_route_result(timeout-result FALSE
    "Process terminated due to timeout" "${EXPECTED_OUTPUT}" "")
  beacon_expect_success_route_result(wrong-receipt FALSE 0
    "SDL3_BEACON_F6_PASS: board=f4-32k\n" "")
  beacon_expect_success_route_result(unexpected-stderr FALSE 0
    "${EXPECTED_OUTPUT}" "unexpected stderr\n")
  if(NOT ACCEPTED_RESULTS EQUAL 1)
    message(FATAL_ERROR
      "BEACON_ROUTE_SUCCESS_CLASSIFIER_FAILURE: accepted ${ACCEPTED_RESULTS} results, expected exactly one")
  endif()
  message(STATUS
    "BEACON_ROUTE_SUCCESS_CLASSIFIER_PASS: exact exit-0 receipt required; nonzero matching receipt rejected")
  return()
endif()

if(NOT DEFINED TWX_BEACON_ROUTE_KIND OR "${TWX_BEACON_ROUTE_KIND}" STREQUAL "")
  set(TWX_BEACON_ROUTE_KIND native)
endif()

if(TWX_BEACON_ROUTE_KIND STREQUAL "native")
  foreach(REQUIRED
      TWX_BEACON_RELAY_CONSUMER
      TWX_BEACON_BOARD
      TWX_BEACON_IMAGE
      TWX_BEACON_EXPECTED_STAGES
      TWX_BEACON_EXPECTED_CHECKPOINTS
      TWX_BEACON_EXPECTED_ROUTE_FRAMES)
    if(NOT DEFINED ${REQUIRED} OR "${${REQUIRED}}" STREQUAL "")
      message(FATAL_ERROR "HARNESS_FAILURE: ${REQUIRED} is required")
    endif()
  endforeach()
  if(TWX_BEACON_BOARD STREQUAL "f6-16k")
    set(EXPECTED_BOARD_COUNTS "4;4;49")
  elseif(TWX_BEACON_BOARD STREQUAL "f4-32k")
    set(EXPECTED_BOARD_COUNTS "8;8;75")
  else()
    message(FATAL_ERROR
      "HARNESS_FAILURE: unsupported explicit Beacon board ${TWX_BEACON_BOARD}")
  endif()
  set(ACTUAL_BOARD_COUNTS
    "${TWX_BEACON_EXPECTED_STAGES};${TWX_BEACON_EXPECTED_CHECKPOINTS};${TWX_BEACON_EXPECTED_ROUTE_FRAMES}")
  if(NOT "${ACTUAL_BOARD_COUNTS}" STREQUAL "${EXPECTED_BOARD_COUNTS}")
    message(FATAL_ERROR
      "HARNESS_FAILURE: expected count arguments do not match ${TWX_BEACON_BOARD}")
  endif()

  set(EXPECTED_RECEIPT
    "BEACON_NATIVE_ROUTE_PASS: board=${TWX_BEACON_BOARD} stages=${TWX_BEACON_EXPECTED_STAGES} checkpoints=${TWX_BEACON_EXPECTED_CHECKPOINTS} route_frames=${TWX_BEACON_EXPECTED_ROUTE_FRAMES}")
  set(EXPECTED_OUTPUT "${EXPECTED_RECEIPT}\n")
  set(ROUTE_ARGUMENTS "${TWX_BEACON_BOARD}" "${TWX_BEACON_IMAGE}")
  set(ROUTE_TIMEOUT 10)
  set(FAILURE_LABEL "BEACON_NATIVE_ROUTE_FAILURE")
elseif(TWX_BEACON_ROUTE_KIND STREQUAL "sdl3")
  foreach(REQUIRED TWX_BEACON_RELAY_CONSUMER TWX_BEACON_BOARD TWX_BEACON_IMAGE)
    if(NOT DEFINED ${REQUIRED} OR "${${REQUIRED}}" STREQUAL "")
      message(FATAL_ERROR "HARNESS_FAILURE: ${REQUIRED} is required")
    endif()
  endforeach()
  if(TWX_BEACON_BOARD STREQUAL "f6-16k")
    set(EXPECTED_RECEIPT
      "SDL3_BEACON_F6_PASS: board=f6-16k stages=4 frames=49 picture_checks=6 submitted_pcm_samples=5 boundary_controls=pass synthetic input software picture submitted PCM cleanup=complete")
  elseif(TWX_BEACON_BOARD STREQUAL "f4-32k")
    set(EXPECTED_RECEIPT
      "SDL3_BEACON_F4_PASS: board=f4-32k stages=8 frames=75 picture_checks=10 submitted_pcm_samples=5 boundary_controls=pass synthetic input software picture submitted PCM cleanup=complete")
  else()
    message(FATAL_ERROR
      "HARNESS_FAILURE: unsupported explicit Beacon board ${TWX_BEACON_BOARD}")
  endif()
  set(EXPECTED_OUTPUT
    "SDL3_DUMMY_READY: dummy video/audio hidden software renderer\n${EXPECTED_RECEIPT}\n")
  set(ROUTE_ARGUMENTS --rom "${TWX_BEACON_IMAGE}" --board "${TWX_BEACON_BOARD}")
  set(ROUTE_TIMEOUT 45)
  set(FAILURE_LABEL "SDL3_BEACON_ROUTE_FAILURE")
else()
  message(FATAL_ERROR
    "HARNESS_FAILURE: unsupported Beacon route kind ${TWX_BEACON_ROUTE_KIND}")
endif()

if(NOT EXISTS "${TWX_BEACON_RELAY_CONSUMER}" OR
   IS_DIRECTORY "${TWX_BEACON_RELAY_CONSUMER}")
  message(FATAL_ERROR "HARNESS_FAILURE: installed Beacon route executable is missing")
endif()
if(NOT EXISTS "${TWX_BEACON_IMAGE}" OR IS_DIRECTORY "${TWX_BEACON_IMAGE}")
  message(FATAL_ERROR "CONTENT_INPUT_FAILURE: admitted Beacon image is missing")
endif()

execute_process(
  COMMAND "${TWX_BEACON_RELAY_CONSUMER}" ${ROUTE_ARGUMENTS}
  RESULT_VARIABLE CHILD_RESULT
  OUTPUT_VARIABLE CHILD_OUTPUT
  ERROR_VARIABLE CHILD_ERROR
  TIMEOUT ${ROUTE_TIMEOUT}
)
beacon_success_route_result_matches(ROUTE_MATCH "${CHILD_RESULT}"
  "${CHILD_OUTPUT}" "${CHILD_ERROR}" "${EXPECTED_OUTPUT}")
if(NOT ROUTE_MATCH)
  message(FATAL_ERROR
    "${FAILURE_LABEL}: ${TWX_BEACON_BOARD} child result '${CHILD_RESULT}' did not match exit 0, exact stdout, and empty stderr\nexpected stdout:\n${EXPECTED_OUTPUT}\nactual stdout:\n${CHILD_OUTPUT}\nstderr:\n${CHILD_ERROR}")
endif()
message(STATUS "${EXPECTED_RECEIPT}")
