if(NOT DEFINED TWX_CPU_2048_EXECUTABLE OR
   NOT EXISTS "${TWX_CPU_2048_EXECUTABLE}")
  message(FATAL_ERROR "CPU control executable is missing")
endif()

foreach(control IN ITEMS wrong-result wrong-cycle wrong-access)
  if(control STREQUAL "wrong-result")
    set(expected_dimension result)
  elseif(control STREQUAL "wrong-cycle")
    set(expected_dimension cycle)
  else()
    set(expected_dimension access)
  endif()

  execute_process(
    COMMAND "${TWX_CPU_2048_EXECUTABLE}" "--control=${control}"
    RESULT_VARIABLE control_result
    OUTPUT_VARIABLE control_output
    ERROR_VARIABLE control_error
    TIMEOUT 10
  )
  if(NOT "${control_result}" STREQUAL "0")
    message(FATAL_ERROR
      "CPU ${control} control failed as a harness: result=${control_result}\n"
      "${control_output}${control_error}")
  endif()

  set(expected_diagnostic
    "ORACLE_MISMATCH: ADC immediate binary overflow dimension=${expected_dimension}")
  string(FIND "${control_output}" "${expected_diagnostic}" diagnostic_position)
  if(diagnostic_position EQUAL -1)
    message(FATAL_ERROR
      "CPU ${control} control did not reject the intended dimension\n"
      "${control_output}${control_error}")
  endif()
  set(expected_pass "PASS: ${control} oracle rejects its mutated expectation")
  string(FIND "${control_output}" "${expected_pass}" pass_position)
  if(pass_position EQUAL -1)
    message(FATAL_ERROR
      "CPU ${control} control lacks its positive harness confirmation\n"
      "${control_output}${control_error}")
  endif()
endforeach()

message(STATUS "CPU result, cycle, and access mutations were rejected independently")
