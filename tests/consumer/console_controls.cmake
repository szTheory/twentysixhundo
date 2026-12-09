foreach(TWX_REQUIRED_VAR
    TWX_CONSOLE_CONTROL_CONSUMER
    TWX_DIAGNOSTIC_IMAGE
    TWX_DIAGNOSTIC_VARIANT_IMAGE)
  if(NOT DEFINED ${TWX_REQUIRED_VAR} OR "${${TWX_REQUIRED_VAR}}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: console control is missing ${TWX_REQUIRED_VAR}")
  endif()
endforeach()

function(twx_run_console_control NAME EXPECTED_TEXT)
  execute_process(
    COMMAND "${TWX_CONSOLE_CONTROL_CONSUMER}"
      "${TWX_DIAGNOSTIC_IMAGE}"
      "${TWX_DIAGNOSTIC_VARIANT_IMAGE}"
      --case console-control "${NAME}"
    RESULT_VARIABLE CONTROL_RESULT
    OUTPUT_VARIABLE CONTROL_OUTPUT
    ERROR_VARIABLE CONTROL_ERROR
    TIMEOUT 10
  )
  set(CONTROL_TEXT "${CONTROL_OUTPUT}${CONTROL_ERROR}")
  if(CONTROL_RESULT EQUAL 0 OR NOT CONTROL_TEXT MATCHES "${EXPECTED_TEXT}")
    message(FATAL_ERROR
      "CONTROL_FAILURE: ${NAME} did not produce the expected ORACLE_MISMATCH; exit=${CONTROL_RESULT}; output=${CONTROL_TEXT}")
  endif()
  message(STATUS "CONSOLE_CONTROL_PASS: ${NAME} produced its expected ORACLE_MISMATCH")
endfunction()

twx_run_console_control("wrong-switch" "ORACLE_MISMATCH: wrong-switch control")
twx_run_console_control("omitted-release" "ORACLE_MISMATCH: omitted-release control")
twx_run_console_control("host-reset" "ORACLE_MISMATCH: host-reset control")
