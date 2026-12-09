foreach(TWX_REQUIRED_VAR TWX_GAME2048_CONTROL_CONSUMER TWX_GAME2048_IMAGE)
  if(NOT DEFINED ${TWX_REQUIRED_VAR} OR
     NOT EXISTS "${${TWX_REQUIRED_VAR}}")
    message(FATAL_ERROR
      "HARNESS_FAILURE: game 2048 controls are missing ${TWX_REQUIRED_VAR}")
  endif()
endforeach()

function(twx_run_game2048_control NAME EXPECTED_DIAGNOSTIC EXPECTED_EXIT)
  execute_process(
    COMMAND "${TWX_GAME2048_CONTROL_CONSUMER}"
      "${TWX_GAME2048_IMAGE}" --control "${NAME}"
    RESULT_VARIABLE CONTROL_RESULT
    OUTPUT_VARIABLE CONTROL_OUTPUT
    ERROR_VARIABLE CONTROL_ERROR
    TIMEOUT 10
  )
  set(CONTROL_REPORT "${CONTROL_OUTPUT}${CONTROL_ERROR}")
  if(NOT "${CONTROL_RESULT}" MATCHES "^[0-9]+$")
    message(FATAL_ERROR
      "HARNESS_FAILURE: ${NAME} timed out, crashed, or failed to launch: ${CONTROL_RESULT}; ${CONTROL_REPORT}")
  endif()
  if(NOT "${CONTROL_RESULT}" STREQUAL "${EXPECTED_EXIT}" OR
     NOT CONTROL_REPORT MATCHES "${EXPECTED_DIAGNOSTIC}")
    message(FATAL_ERROR
      "CONTROL_FAILURE: ${NAME} expected exit ${EXPECTED_EXIT} and '${EXPECTED_DIAGNOSTIC}', got exit ${CONTROL_RESULT}; ${CONTROL_REPORT}")
  endif()
  if(CONTROL_REPORT MATCHES "GAME2048_PREFIX_PASS")
    message(FATAL_ERROR
      "ORACLE_CONTROL_ACCEPTED: ${NAME} printed a positive acceptance result")
  endif()
  message(STATUS "GAME2048_CONTROL_PASS: ${NAME} -> ${EXPECTED_DIAGNOSTIC}")
endfunction()

twx_run_game2048_control("wrong-marker" "ORACLE_MISMATCH: wrong-marker" 1)
twx_run_game2048_control("no-progress" "NO_PROGRESS:" 1)
twx_run_game2048_control("missing-output" "MISSING_OUTPUT:" 1)
twx_run_game2048_control("harness-failure"
  "HARNESS_FAILURE: deliberate harness-failure control" 2)
