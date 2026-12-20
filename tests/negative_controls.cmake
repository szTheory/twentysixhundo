cmake_minimum_required(VERSION 3.21)

foreach(TWX_REQUIRED_VARIABLE IN ITEMS
    TWX_NEGATIVE_CONTROL_EXE TWX_NEGATIVE_CONTROL_IMAGE
    TWX_CHECK_SCRIPT TWX_DASM_ARCHIVE TWX_NEGATIVE_CONTROL_ROOT)
  if(NOT DEFINED ${TWX_REQUIRED_VARIABLE} OR
     "${${TWX_REQUIRED_VARIABLE}}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: ${TWX_REQUIRED_VARIABLE} is required")
  endif()
endforeach()

file(MAKE_DIRECTORY "${TWX_NEGATIVE_CONTROL_ROOT}")
function(twx_run_machine_suite OUT_RESULT OUT_OUTPUT)
  execute_process(
    COMMAND "${TWX_NEGATIVE_CONTROL_EXE}" "${TWX_NEGATIVE_CONTROL_IMAGE}"
    WORKING_DIRECTORY "${TWX_NEGATIVE_CONTROL_ROOT}"
    RESULT_VARIABLE SUITE_RESULT
    OUTPUT_VARIABLE SUITE_OUTPUT
    ERROR_VARIABLE SUITE_ERROR
    TIMEOUT 5
  )
  set(${OUT_RESULT} "${SUITE_RESULT}" PARENT_SCOPE)
  set(${OUT_OUTPUT} "${SUITE_OUTPUT}${SUITE_ERROR}" PARENT_SCOPE)
endfunction()

twx_run_machine_suite(TWX_NEGATIVE_RESULT TWX_NEGATIVE_OUTPUT)
twx_run_machine_suite(TWX_REPEAT_RESULT TWX_REPEAT_OUTPUT)
if(NOT "${TWX_NEGATIVE_RESULT}" STREQUAL "0" OR
   NOT "${TWX_REPEAT_RESULT}" STREQUAL "0" OR
   NOT "${TWX_NEGATIVE_OUTPUT}" MATCHES "1..5" OR
   "${TWX_NEGATIVE_OUTPUT}" MATCHES "not ok" OR
   NOT "${TWX_REPEAT_OUTPUT}" STREQUAL "${TWX_NEGATIVE_OUTPUT}")
  message(FATAL_ERROR
    "ORACLE_MISMATCH: repeated negative-control machine cases failed or differed: ${TWX_NEGATIVE_OUTPUT}${TWX_REPEAT_OUTPUT}")
endif()
message(STATUS "CONTROL_PASS: separate machine-control runs produced identical results")

function(twx_expect_child_control CONTROL EXPECTED_RESULT EXPECTED_REASON)
  set(COMMAND_ARGS "${TWX_NEGATIVE_CONTROL_EXE}" --control "${CONTROL}")
  if(NOT CONTROL STREQUAL "harness-nonzero" AND
     NOT CONTROL STREQUAL "crash")
    list(APPEND COMMAND_ARGS "${TWX_NEGATIVE_CONTROL_IMAGE}")
  endif()
  set(CHILD_TIMEOUT 5)
  foreach(CHILD_ATTEMPT RANGE 1 2)
    execute_process(
      COMMAND ${COMMAND_ARGS}
      WORKING_DIRECTORY "${TWX_NEGATIVE_CONTROL_ROOT}"
      RESULT_VARIABLE CHILD_RESULT
      OUTPUT_VARIABLE CHILD_OUTPUT
      ERROR_VARIABLE CHILD_ERROR
      TIMEOUT ${CHILD_TIMEOUT}
    )
    set(CHILD_OUTPUT "${CHILD_OUTPUT}${CHILD_ERROR}")
    if(CONTROL STREQUAL "crash")
      # The control prints CRASH_CONTROL and then raises SIGABRT. POSIX hosts
      # report that as a fault string; the Windows CRT turns it into a plain
      # nonzero exit (3), so accept a nonzero exit only when the marker proves
      # the deliberate abort path ran.
      if(NOT "${CHILD_OUTPUT}" MATCHES "CRASH_CONTROL:")
        message(FATAL_ERROR
          "HARNESS_FAILURE: crash control omitted its CRASH_CONTROL marker: ${CHILD_OUTPUT}")
      endif()
      if(NOT "${CHILD_RESULT}" MATCHES "[Aa]bort|[Ss]ignal|[Ee]xception|[Tt]erminat|134|137" AND
         NOT "${CHILD_RESULT}" MATCHES "^[1-9][0-9]*$")
        message(FATAL_ERROR
          "HARNESS_FAILURE: crash control returned '${CHILD_RESULT}' instead of a process fault")
      endif()
    elseif(NOT "${CHILD_RESULT}" STREQUAL "${EXPECTED_RESULT}")
      message(FATAL_ERROR
        "HARNESS_FAILURE: ${CONTROL} returned '${CHILD_RESULT}', expected '${EXPECTED_RESULT}': ${CHILD_OUTPUT}")
    endif()
    if(NOT "${EXPECTED_REASON}" STREQUAL "" AND
       NOT "${CHILD_OUTPUT}" MATCHES "${EXPECTED_REASON}")
      message(FATAL_ERROR
        "HARNESS_FAILURE: ${CONTROL} omitted ${EXPECTED_REASON}: ${CHILD_OUTPUT}")
    endif()
    if(CHILD_ATTEMPT EQUAL 1)
      set(FIRST_CHILD_RESULT "${CHILD_RESULT}")
      set(FIRST_CHILD_OUTPUT "${CHILD_OUTPUT}")
    elseif(NOT "${CHILD_RESULT}" STREQUAL "${FIRST_CHILD_RESULT}" OR
           NOT "${CHILD_OUTPUT}" STREQUAL "${FIRST_CHILD_OUTPUT}")
      message(FATAL_ERROR
        "HARNESS_FAILURE: repeated ${CONTROL} controls changed reason or output")
    endif()
  endforeach()
  message(STATUS "CONTROL_PASS: ${CONTROL} classified as ${EXPECTED_REASON}")
endfunction()

twx_expect_child_control(wrong-ram 3 ORACLE_MISMATCH)
twx_expect_child_control(wrong-raster 3 ORACLE_MISMATCH)
twx_expect_child_control(wrong-audio 3 ORACLE_MISMATCH)
twx_expect_child_control(missing-output 4 MISSING_OUTPUT)
twx_expect_child_control(malformed-content 5 MALFORMED_CONTENT)
twx_expect_child_control(unsupported-opcode 6 GUEST_UNSUPPORTED_OPCODE)
twx_expect_child_control(audio-stop-retired 7 AUDIO_STOP_RETIRED)
twx_expect_child_control(title-audio-control-12 9 TITLE_AUDIO_CONTROL_12_RETIRED)
twx_expect_child_control(no-sync 8 GUEST_BUDGET_EXHAUSTED)
twx_expect_child_control(harness-nonzero 42 HARNESS_FAILURE)
twx_expect_child_control(crash "" "")

function(twx_expect_gate_control CONTROL REQUIRED_CLASS OPTIONAL_CLASS)
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_CHECK_CONTROL=${CONTROL}"
      -DTWX_CHECK_CONTROL_DEPTH=1
      "-DTWX_CHECK_CONTROL_DIR=${TWX_NEGATIVE_CONTROL_ROOT}"
      "-DTWX_CHECK_NEGATIVE_EXE=${TWX_NEGATIVE_CONTROL_EXE}"
      "-DTWX_CHECK_DIAGNOSTIC_IMAGE=${TWX_NEGATIVE_CONTROL_IMAGE}"
      "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
      -P "${TWX_CHECK_SCRIPT}"
    WORKING_DIRECTORY "${TWX_NEGATIVE_CONTROL_ROOT}"
    RESULT_VARIABLE TWX_CONTROL_RESULT
    OUTPUT_VARIABLE TWX_CONTROL_OUTPUT
    ERROR_VARIABLE TWX_CONTROL_ERROR
    TIMEOUT 5
  )
  set(TWX_CONTROL_OUTPUT "${TWX_CONTROL_OUTPUT}${TWX_CONTROL_ERROR}")
  if("${TWX_CONTROL_RESULT}" STREQUAL "0" OR
     NOT TWX_CONTROL_OUTPUT MATCHES "${REQUIRED_CLASS}" OR
     TWX_CONTROL_OUTPUT MATCHES "CHECK PASSED")
    message(FATAL_ERROR
      "HARNESS_FAILURE: ${CONTROL} control did not reject with ${REQUIRED_CLASS}: ${TWX_CONTROL_OUTPUT}")
  endif()
  if(NOT "${OPTIONAL_CLASS}" STREQUAL "" AND
     NOT TWX_CONTROL_OUTPUT MATCHES "${OPTIONAL_CLASS}")
    message(FATAL_ERROR
      "HARNESS_FAILURE: ${CONTROL} control omitted ${OPTIONAL_CLASS}: ${TWX_CONTROL_OUTPUT}")
  endif()
  message(STATUS "CONTROL_PASS: ${CONTROL} rejected with ${REQUIRED_CLASS}")
endfunction()

twx_expect_gate_control(wrong-oracle ORACLE_MISMATCH "")
twx_expect_gate_control(missing-required INVENTORY_MISSING "")
twx_expect_gate_control(disabled-required INVENTORY_DISABLED "")
twx_expect_gate_control(skipped-required INVENTORY_SKIPPED "")
twx_expect_gate_control(filtered-required INVENTORY_NOT_RUN "")
twx_expect_gate_control(zero-result INVENTORY_NOT_RUN "")
twx_expect_gate_control(crash-failure HARNESS_CRASH "")
twx_expect_gate_control(harness-failure HARNESS_FAILURE HARNESS_TIMEOUT)
twx_expect_gate_control(inventory-count INVENTORY_COUNT_MISMATCH "")

string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef TWX_TRAVERSAL_TOKEN)
set(TWX_TRAVERSAL_ROOT
  "${TWX_NEGATIVE_CONTROL_ROOT}/traversal-${TWX_TRAVERSAL_TOKEN}")
set(TWX_TRAVERSAL_CONTROL_ROOT "${TWX_TRAVERSAL_ROOT}/controls")
set(TWX_PRESERVED_ROOT "${TWX_TRAVERSAL_ROOT}/preserve")
set(TWX_PRESERVED_SENTINEL "${TWX_PRESERVED_ROOT}/owned-sentinel.txt")
file(MAKE_DIRECTORY "${TWX_PRESERVED_ROOT}")
file(WRITE "${TWX_PRESERVED_SENTINEL}" "test-owned sentinel\n")
execute_process(
  COMMAND "${CMAKE_COMMAND}"
    -DTWX_CHECK_CONTROL=../preserve
    -DTWX_CHECK_CONTROL_DEPTH=1
    "-DTWX_CHECK_CONTROL_DIR=${TWX_TRAVERSAL_CONTROL_ROOT}"
    "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
    -P "${TWX_CHECK_SCRIPT}"
  WORKING_DIRECTORY "${TWX_NEGATIVE_CONTROL_ROOT}"
  RESULT_VARIABLE TWX_TRAVERSAL_RESULT
  OUTPUT_VARIABLE TWX_TRAVERSAL_OUTPUT
  ERROR_VARIABLE TWX_TRAVERSAL_ERROR
  TIMEOUT 5
)
set(TWX_TRAVERSAL_OUTPUT "${TWX_TRAVERSAL_OUTPUT}${TWX_TRAVERSAL_ERROR}")
if("${TWX_TRAVERSAL_RESULT}" STREQUAL "0" OR
   NOT TWX_TRAVERSAL_OUTPUT MATCHES "CONTROL_INVALID" OR
   NOT EXISTS "${TWX_PRESERVED_SENTINEL}")
  message(FATAL_ERROR
    "HARNESS_FAILURE: invalid control name was not rejected before cleanup: ${TWX_TRAVERSAL_OUTPUT}")
endif()
file(READ "${TWX_PRESERVED_SENTINEL}" TWX_PRESERVED_CONTENT)
if(NOT TWX_PRESERVED_CONTENT STREQUAL "test-owned sentinel\n")
  message(FATAL_ERROR "HARNESS_FAILURE: traversal control changed its owned sentinel")
endif()

if(EXISTS "${TWX_NEGATIVE_CONTROL_ROOT}/shell-injection-marker")
  message(FATAL_ERROR "HARNESS_FAILURE: a test path was expanded by a shell")
endif()
