cmake_minimum_required(VERSION 3.21)

function(twx_model_control_matches OUT_MATCH CHILD_RESULT CHILD_OUTPUT
         CHILD_ERROR EXPECTED_DIAGNOSTIC)
  set(TWX_MATCH FALSE)
  if("${CHILD_RESULT}" STREQUAL "0")
    set(TWX_COMBINED_OUTPUT "${CHILD_OUTPUT}${CHILD_ERROR}")
    string(REPLACE "\r\n" "\n" TWX_COMBINED_OUTPUT
      "${TWX_COMBINED_OUTPUT}")
    string(REGEX REPLACE "\n$" "" TWX_COMBINED_OUTPUT
      "${TWX_COMBINED_OUTPUT}")
    if(NOT TWX_COMBINED_OUTPUT MATCHES "\n" AND
       "${TWX_COMBINED_OUTPUT}" MATCHES
         "^${EXPECTED_DIAGNOSTIC} expected=[^ ]+ actual=[^ ]+$")
      set(TWX_MATCH TRUE)
    endif()
  endif()
  set(${OUT_MATCH} "${TWX_MATCH}" PARENT_SCOPE)
endfunction()

set(TWX_BEACON_EXPECTED_DIAGNOSTIC
  "ORACLE_MISMATCH: ${TWX_BEACON_MODEL_EXPECTED_DIAGNOSTIC}")

# Keep the wrapper contract fail-closed even if a child prints the expected
# message before returning failure, aborting, timing out, or emitting extra text.
set(TWX_BEACON_CONTROL_DIAGNOSTIC
  "${TWX_BEACON_EXPECTED_DIAGNOSTIC} expected=0 actual=0")
twx_model_control_matches(TWX_BEACON_SELF_MATCH "0" ""
  "${TWX_BEACON_CONTROL_DIAGNOSTIC}\n" "${TWX_BEACON_EXPECTED_DIAGNOSTIC}")
if(NOT TWX_BEACON_SELF_MATCH)
  message(FATAL_ERROR "BEACON_MODEL_CONTROL_FAILURE: exact expected exit was rejected")
endif()
foreach(TWX_BEACON_BAD_RESULT IN ITEMS
    "1" "2" "8" "Subprocess aborted" "timeout")
  twx_model_control_matches(TWX_BEACON_SELF_MATCH "${TWX_BEACON_BAD_RESULT}" ""
    "${TWX_BEACON_CONTROL_DIAGNOSTIC}\n"
    "${TWX_BEACON_EXPECTED_DIAGNOSTIC}")
  if(TWX_BEACON_SELF_MATCH)
    message(FATAL_ERROR
      "BEACON_MODEL_CONTROL_FAILURE: invalid child result '${TWX_BEACON_BAD_RESULT}' was accepted")
  endif()
endforeach()
twx_model_control_matches(TWX_BEACON_SELF_MATCH "0" ""
  "BEACON_MODEL_FAIL: unrelated child error\n"
  "${TWX_BEACON_EXPECTED_DIAGNOSTIC}")
if(TWX_BEACON_SELF_MATCH)
  message(FATAL_ERROR "BEACON_MODEL_CONTROL_FAILURE: unrelated output was accepted")
endif()

foreach(TWX_BEACON_REQUIRED IN ITEMS
    TWX_BEACON_MODEL_EXECUTABLE TWX_BEACON_MODEL_CONTROL
    TWX_BEACON_MODEL_EXPECTED_DIAGNOSTIC)
  if(NOT DEFINED ${TWX_BEACON_REQUIRED} OR
     "${${TWX_BEACON_REQUIRED}}" STREQUAL "")
    message(FATAL_ERROR
      "BEACON_MODEL_CONTROL_FAILURE: ${TWX_BEACON_REQUIRED} is required")
  endif()
endforeach()

if(NOT TWX_BEACON_MODEL_CONTROL MATCHES "^(state|raster|pcm)$")
  message(FATAL_ERROR
    "BEACON_MODEL_CONTROL_FAILURE: unsupported negative-control identity")
endif()
if(NOT EXISTS "${TWX_BEACON_MODEL_EXECUTABLE}" OR
   IS_DIRECTORY "${TWX_BEACON_MODEL_EXECUTABLE}" OR
   IS_SYMLINK "${TWX_BEACON_MODEL_EXECUTABLE}")
  message(FATAL_ERROR
    "BEACON_MODEL_CONTROL_FAILURE: executable is not a regular file")
endif()

execute_process(
  COMMAND "${TWX_BEACON_MODEL_EXECUTABLE}"
    "--wrong-${TWX_BEACON_MODEL_CONTROL}"
  TIMEOUT 5
  RESULT_VARIABLE TWX_BEACON_CHILD_RESULT
  OUTPUT_VARIABLE TWX_BEACON_CHILD_OUTPUT
  ERROR_VARIABLE TWX_BEACON_CHILD_ERROR)
twx_model_control_matches(TWX_BEACON_CHILD_MATCH
  "${TWX_BEACON_CHILD_RESULT}" "${TWX_BEACON_CHILD_OUTPUT}"
  "${TWX_BEACON_CHILD_ERROR}" "${TWX_BEACON_EXPECTED_DIAGNOSTIC}")
if(NOT TWX_BEACON_CHILD_MATCH)
  message(FATAL_ERROR
    "BEACON_MODEL_CONTROL_FAILURE: ${TWX_BEACON_MODEL_CONTROL} child did not return exit 0 with its exact oracle diagnostic (result='${TWX_BEACON_CHILD_RESULT}')")
endif()
message(STATUS "${TWX_BEACON_EXPECTED_DIAGNOSTIC}")
