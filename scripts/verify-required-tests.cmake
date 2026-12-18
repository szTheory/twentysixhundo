cmake_minimum_required(VERSION 3.21)

include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/../tests/required-tests.cmake")

function(twx_load_required_manifest MANIFEST_PATH OUT_CORE OUT_CONSUMER)
  if(NOT EXISTS "${MANIFEST_PATH}")
    message(FATAL_ERROR "INVENTORY_MISSING: required-test manifest is absent")
  endif()
  unset(TWX_REQUIRED_TESTS)
  include("${MANIFEST_PATH}")
  if(NOT TWX_REQUIRED_TESTS)
    message(FATAL_ERROR "INVENTORY_MISSING: required-test manifest is empty")
  endif()

  set(REQUIRED_CORE "")
  set(REQUIRED_CONSUMER "")
  set(REQUIRED_NAMES "")
  foreach(REQUIRED_ENTRY IN LISTS TWX_REQUIRED_TESTS)
    string(REPLACE "|" ";" REQUIRED_FIELDS "${REQUIRED_ENTRY}")
    list(LENGTH REQUIRED_FIELDS REQUIRED_FIELD_COUNT)
    if(NOT REQUIRED_FIELD_COUNT EQUAL 2)
      message(FATAL_ERROR
        "INVENTORY_INVALID: malformed manifest entry ${REQUIRED_ENTRY}")
    endif()
    list(GET REQUIRED_FIELDS 0 REQUIRED_NAME)
    list(GET REQUIRED_FIELDS 1 REQUIRED_ORIGIN)
    if(NOT REQUIRED_NAME MATCHES "^[A-Za-z0-9_]+$" OR
       REQUIRED_ENTRY IN_LIST REQUIRED_NAMES)
      message(FATAL_ERROR
        "INVENTORY_INVALID: empty or duplicate required name ${REQUIRED_NAME}")
    endif()
    list(APPEND REQUIRED_NAMES "${REQUIRED_ENTRY}")
    if(REQUIRED_ORIGIN STREQUAL "core")
      list(APPEND REQUIRED_CORE "${REQUIRED_NAME}")
    elseif(REQUIRED_ORIGIN STREQUAL "consumer")
      list(APPEND REQUIRED_CONSUMER "${REQUIRED_NAME}")
    else()
      message(FATAL_ERROR
        "INVENTORY_INVALID: unknown origin ${REQUIRED_ORIGIN} for ${REQUIRED_NAME}")
    endif()
  endforeach()
  set(${OUT_CORE} "${REQUIRED_CORE}" PARENT_SCOPE)
  set(${OUT_CONSUMER} "${REQUIRED_CONSUMER}" PARENT_SCOPE)
endfunction()

function(twx_classify_ctest_inventory BUILD_DIR LABEL OUT_CLASS OUT_DETAIL OUT_COUNT)
  set(REQUIRED_NAMES ${ARGN})
  execute_process(
    COMMAND "${TWX_CTEST_EXECUTABLE}" --test-dir "${BUILD_DIR}" --show-only=json-v1
    RESULT_VARIABLE LIST_RESULT
    OUTPUT_VARIABLE LIST_JSON
    ERROR_VARIABLE LIST_ERROR
  )
  if(NOT LIST_RESULT EQUAL 0)
    set(${OUT_CLASS} "HARNESS_FAILURE" PARENT_SCOPE)
    set(${OUT_DETAIL} "${LABEL} test listing failed: ${LIST_ERROR}" PARENT_SCOPE)
    set(${OUT_COUNT} 0 PARENT_SCOPE)
    return()
  endif()
  twx_classify_ctest_json("${LIST_JSON}" "${LABEL}" CLASS DETAIL COUNT ${REQUIRED_NAMES})
  set(${OUT_CLASS} "${CLASS}" PARENT_SCOPE)
  set(${OUT_DETAIL} "${DETAIL}" PARENT_SCOPE)
  set(${OUT_COUNT} "${COUNT}" PARENT_SCOPE)
endfunction()

# Pure data seam shared by real CTest discovery and finite synthetic controls.
function(twx_classify_ctest_json LIST_JSON LABEL OUT_CLASS OUT_DETAIL OUT_COUNT)
  set(REQUIRED_NAMES ${ARGN})
  set(UNIQUE_NAMES ${REQUIRED_NAMES})
  list(REMOVE_DUPLICATES UNIQUE_NAMES)
  list(LENGTH UNIQUE_NAMES UNIQUE_COUNT)
  list(LENGTH REQUIRED_NAMES REQUIRED_COUNT)
  if(NOT UNIQUE_COUNT EQUAL REQUIRED_COUNT)
    set(${OUT_CLASS} "INVENTORY_INVALID" PARENT_SCOPE)
    set(${OUT_DETAIL} "${LABEL} required suite/name inventory contains duplicates" PARENT_SCOPE)
    set(${OUT_COUNT} 0 PARENT_SCOPE)
    return()
  endif()
  string(JSON REGISTERED_COUNT ERROR_VARIABLE JSON_ERROR LENGTH "${LIST_JSON}" tests)
  if(NOT JSON_ERROR STREQUAL "NOTFOUND")
    set(${OUT_CLASS} "HARNESS_FAILURE" PARENT_SCOPE)
    set(${OUT_DETAIL} "${LABEL} returned invalid CTest JSON: ${JSON_ERROR}" PARENT_SCOPE)
    set(${OUT_COUNT} 0 PARENT_SCOPE)
    return()
  endif()
  if(REGISTERED_COUNT EQUAL 0)
    set(${OUT_CLASS} "INVENTORY_MISSING" PARENT_SCOPE)
    set(${OUT_DETAIL} "${LABEL} has zero registered tests" PARENT_SCOPE)
    set(${OUT_COUNT} 0 PARENT_SCOPE)
    return()
  endif()
  if(NOT REQUIRED_NAMES)
    set(${OUT_CLASS} "INVENTORY_MISSING" PARENT_SCOPE)
    set(${OUT_DETAIL} "${LABEL} has no required-test inventory entries" PARENT_SCOPE)
    set(${OUT_COUNT} "${REGISTERED_COUNT}" PARENT_SCOPE)
    return()
  endif()

  set(REGISTERED_NAMES "")
  math(EXPR LAST_TEST "${REGISTERED_COUNT} - 1")
  foreach(TEST_INDEX RANGE 0 ${LAST_TEST})
    string(JSON TEST_NAME GET "${LIST_JSON}" tests ${TEST_INDEX} name)
    if(TEST_NAME IN_LIST REGISTERED_NAMES)
      set(${OUT_CLASS} "INVENTORY_INVALID" PARENT_SCOPE)
      set(${OUT_DETAIL} "${LABEL} registers duplicate test ${TEST_NAME}" PARENT_SCOPE)
      set(${OUT_COUNT} "${REGISTERED_COUNT}" PARENT_SCOPE)
      return()
    endif()
    list(APPEND REGISTERED_NAMES "${TEST_NAME}")
    string(JSON PROPERTY_COUNT LENGTH "${LIST_JSON}" tests ${TEST_INDEX} properties)
    if(PROPERTY_COUNT GREATER 0)
      math(EXPR LAST_PROPERTY "${PROPERTY_COUNT} - 1")
      foreach(PROPERTY_INDEX RANGE 0 ${LAST_PROPERTY})
        string(JSON PROPERTY_NAME GET "${LIST_JSON}" tests ${TEST_INDEX}
          properties ${PROPERTY_INDEX} name)
        string(JSON PROPERTY_VALUE GET "${LIST_JSON}" tests ${TEST_INDEX}
          properties ${PROPERTY_INDEX} value)
        if(PROPERTY_NAME STREQUAL "DISABLED" AND PROPERTY_VALUE)
          set(${OUT_CLASS} "INVENTORY_DISABLED" PARENT_SCOPE)
          set(${OUT_DETAIL} "${LABEL} test ${TEST_NAME} is disabled" PARENT_SCOPE)
          set(${OUT_COUNT} "${REGISTERED_COUNT}" PARENT_SCOPE)
          return()
        elseif(PROPERTY_NAME STREQUAL "WILL_FAIL" AND PROPERTY_VALUE)
          set(${OUT_CLASS} "INVENTORY_INVALID" PARENT_SCOPE)
          set(${OUT_DETAIL}
            "${LABEL} test ${TEST_NAME} inverts its exit status with WILL_FAIL"
            PARENT_SCOPE)
          set(${OUT_COUNT} "${REGISTERED_COUNT}" PARENT_SCOPE)
          return()
        elseif(PROPERTY_NAME STREQUAL "SKIP_RETURN_CODE" OR
               PROPERTY_NAME STREQUAL "SKIP_REGULAR_EXPRESSION")
          set(${OUT_CLASS} "INVENTORY_SKIPPED" PARENT_SCOPE)
          set(${OUT_DETAIL}
            "${LABEL} test ${TEST_NAME} has ${PROPERTY_NAME} skip behavior"
            PARENT_SCOPE)
          set(${OUT_COUNT} "${REGISTERED_COUNT}" PARENT_SCOPE)
          return()
        endif()
      endforeach()
    endif()
  endforeach()

  foreach(REQUIRED_NAME IN LISTS REQUIRED_NAMES)
    if(NOT REQUIRED_NAME IN_LIST REGISTERED_NAMES)
      set(${OUT_CLASS} "INVENTORY_MISSING" PARENT_SCOPE)
      set(${OUT_DETAIL} "${LABEL} is missing required test ${REQUIRED_NAME}" PARENT_SCOPE)
      set(${OUT_COUNT} "${REGISTERED_COUNT}" PARENT_SCOPE)
      return()
    endif()
  endforeach()
  list(LENGTH REQUIRED_NAMES REQUIRED_COUNT)
  if(NOT REGISTERED_COUNT EQUAL REQUIRED_COUNT)
    set(${OUT_CLASS} "INVENTORY_UNEXPECTED" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "${LABEL} has ${REGISTERED_COUNT} registered names but its origin manifest lists ${REQUIRED_COUNT}"
      PARENT_SCOPE)
    set(${OUT_COUNT} "${REGISTERED_COUNT}" PARENT_SCOPE)
    return()
  endif()
  set(${OUT_CLASS} "OK" PARENT_SCOPE)
  set(${OUT_DETAIL} "${LABEL} registration names and required properties match" PARENT_SCOPE)
  set(${OUT_COUNT} "${REGISTERED_COUNT}" PARENT_SCOPE)
endfunction()

function(twx_classify_ctest_results RUN_RESULT RUN_OUTPUT LABEL REGISTERED_COUNT
    OUT_CLASS OUT_DETAIL OUT_PASS_COUNT)
  if(NOT "${RUN_RESULT}" STREQUAL "0")
    string(FIND "${RUN_OUTPUT}" "***Timeout" TIMEOUT_POSITION)
    string(FIND "${RUN_OUTPUT}" "Timeout occurred" TIMEOUT_OCCURRED_POSITION)
    string(FIND "${RUN_OUTPUT}" "timed out" TIMEOUT_TEXT_POSITION)
    string(FIND "${RUN_RESULT}${RUN_OUTPUT}" "Subprocess aborted" CRASH_POSITION)
    if("${RUN_RESULT}" MATCHES "[Tt]imeout" OR
       NOT TIMEOUT_POSITION EQUAL -1 OR
       NOT TIMEOUT_OCCURRED_POSITION EQUAL -1 OR
       NOT TIMEOUT_TEXT_POSITION EQUAL -1)
      set(${OUT_CLASS} "HARNESS_TIMEOUT" PARENT_SCOPE)
      set(${OUT_DETAIL} "${LABEL} test process timed out" PARENT_SCOPE)
    elseif(NOT CRASH_POSITION EQUAL -1 OR
       "${RUN_RESULT}${RUN_OUTPUT}" MATCHES
         "[Ss]ignal|[Ss]egmentation fault|[Aa]bort|0[xX]C0000005|3221225477|-1073741819|[Ee]xception|CRASH_CONTROL")
      set(${OUT_CLASS} "HARNESS_CRASH" PARENT_SCOPE)
      set(${OUT_DETAIL} "${LABEL} contains a crashed test process" PARENT_SCOPE)
    elseif("${RUN_OUTPUT}" MATCHES
       "ORACLE_MISMATCH|PIXEL_MISMATCH|AUDIO_MISMATCH|SEMANTIC_MISMATCH")
      set(${OUT_CLASS} "SEMANTIC_MISMATCH" PARENT_SCOPE)
      set(${OUT_DETAIL} "${LABEL} rejected an expected semantic result" PARENT_SCOPE)
    else()
      set(${OUT_CLASS} "HARNESS_NONZERO" PARENT_SCOPE)
      set(${OUT_DETAIL} "${LABEL} returned nonzero status ${RUN_RESULT}" PARENT_SCOPE)
    endif()
    set(${OUT_PASS_COUNT} 0 PARENT_SCOPE)
    return()
  endif()

  set(REQUIRED_NAMES ${ARGN})
  set(UNIQUE_REQUIRED ${REQUIRED_NAMES})
  list(REMOVE_DUPLICATES UNIQUE_REQUIRED)
  list(LENGTH UNIQUE_REQUIRED UNIQUE_COUNT)
  list(LENGTH REQUIRED_NAMES REQUIRED_COUNT)
  if(REQUIRED_COUNT EQUAL 0 OR NOT UNIQUE_COUNT EQUAL REQUIRED_COUNT)
    set(${OUT_CLASS} "INVENTORY_INVALID" PARENT_SCOPE)
    set(${OUT_DETAIL} "${LABEL} required suite/name inventory is empty or duplicated" PARENT_SCOPE)
    set(${OUT_PASS_COUNT} 0 PARENT_SCOPE)
    return()
  endif()
  set(PASSED_NAMES "")
  set(PASSED_IDS "")
  string(REPLACE "\r\n" "\n" RUN_OUTPUT "${RUN_OUTPUT}")
  # Extract only newline-started CTest summary rows. Keeping diagnostic output
  # out of a CMake list avoids literal semicolons (or other list syntax) from
  # truncating result collection on large verbose runs.
  if(RUN_OUTPUT MATCHES "(^|\n)[ \t]*[0-9]+/[0-9]+[ \t]+Test[ \t]+#[0-9]+:[^\r\n]*(Skipped|Not Run|Disabled)")
    set(${OUT_CLASS} "INVENTORY_SKIPPED" PARENT_SCOPE)
    set(${OUT_DETAIL} "${LABEL} contains a skipped result" PARENT_SCOPE)
    set(${OUT_PASS_COUNT} 0 PARENT_SCOPE)
    return()
  endif()
  string(REGEX MATCHALL "(^|\n)[ \t]*[0-9]+/[0-9]+[ \t]+Test[ \t]+#([0-9]+):[ \t]+([A-Za-z0-9_]+)[ \t]+[.]+[ \t]+Passed[ \t]+[0-9.]+ sec" PASSED_ROWS "${RUN_OUTPUT}")
  foreach(PASSED_ROW IN LISTS PASSED_ROWS)
    string(REGEX MATCH "#[0-9]+:[ \t]+[A-Za-z0-9_]+" _ "${PASSED_ROW}")
    string(REGEX REPLACE "^#[ \t]*([0-9]+):[ \t]+([A-Za-z0-9_]+)$" "\\1|\\2" IDENTITY_FIELDS "${_}")
    string(REPLACE "|" ";" IDENTITY_PARTS "${IDENTITY_FIELDS}")
    list(GET IDENTITY_PARTS 0 TEST_ID)
    list(GET IDENTITY_PARTS 1 TEST_NAME)
    set(IDENTITY "${LABEL}|${TEST_NAME}")
    if(IDENTITY IN_LIST PASSED_NAMES OR TEST_ID IN_LIST PASSED_IDS)
      set(${OUT_CLASS} "INVENTORY_INVALID" PARENT_SCOPE)
      set(${OUT_DETAIL} "${LABEL} duplicate suite/name or result id: ${IDENTITY}" PARENT_SCOPE)
      set(${OUT_PASS_COUNT} 0 PARENT_SCOPE)
      return()
    endif()
    if(NOT TEST_NAME IN_LIST REQUIRED_NAMES)
      set(${OUT_CLASS} "INVENTORY_UNEXPECTED" PARENT_SCOPE)
      set(${OUT_DETAIL} "${LABEL} unexpected passing identity ${IDENTITY}" PARENT_SCOPE)
      set(${OUT_PASS_COUNT} 0 PARENT_SCOPE)
      return()
    endif()
    if(TEST_NAME MATCHES "^installed_sdl3_")
      set(EXPECTED_MARKER "")
      foreach(ENTRY IN LISTS TWX_REQUIRED_HOST_MARKERS)
        string(REPLACE "|" ";" FIELDS "${ENTRY}")
        list(GET FIELDS 0 MARKER_NAME)
        list(GET FIELDS 1 MARKER_TEXT)
        if(TEST_NAME STREQUAL MARKER_NAME AND LABEL STREQUAL "consumer")
          set(EXPECTED_MARKER "${MARKER_TEXT}")
        endif()
      endforeach()
      if(EXPECTED_MARKER STREQUAL "" OR NOT RUN_OUTPUT MATCHES "(^|\n)${TEST_ID}: [^\r\n]*${EXPECTED_MARKER}:")
        set(${OUT_CLASS} "REQUIRED_MARKER_MISSING" PARENT_SCOPE)
        set(${OUT_DETAIL} "${IDENTITY} lacks its own numbered output marker" PARENT_SCOPE)
        set(${OUT_PASS_COUNT} 0 PARENT_SCOPE)
        return()
      endif()
    endif()
    list(APPEND PASSED_NAMES "${IDENTITY}")
    list(APPEND PASSED_IDS "${TEST_ID}")
  endforeach()
  list(LENGTH PASSED_NAMES PASSED_COUNT)
  set(${OUT_PASS_COUNT} "${PASSED_COUNT}" PARENT_SCOPE)
  if(NOT PASSED_COUNT EQUAL REGISTERED_COUNT OR NOT PASSED_COUNT EQUAL REQUIRED_COUNT)
    set(${OUT_CLASS} "INVENTORY_NOT_RUN" PARENT_SCOPE)
    set(${OUT_DETAIL} "${LABEL} exact results ${PASSED_COUNT}, registered ${REGISTERED_COUNT}, required ${REQUIRED_COUNT}" PARENT_SCOPE)
    return()
  endif()
  set(${OUT_CLASS} "OK" PARENT_SCOPE)
  set(${OUT_DETAIL} "${LABEL} executed every unique required suite/name" PARENT_SCOPE)
endfunction()

function(twx_classify_required_marker RUN_RESULT RUN_OUTPUT LABEL
    REQUIRED_MARKER OUT_CLASS OUT_DETAIL)
  if(NOT "${RUN_RESULT}" STREQUAL "0")
    set(${OUT_CLASS} "HARNESS_NONZERO" PARENT_SCOPE)
    set(${OUT_DETAIL} "${LABEL} returned nonzero status ${RUN_RESULT}" PARENT_SCOPE)
  elseif("${RUN_OUTPUT}" STREQUAL "")
    set(${OUT_CLASS} "REQUIRED_OUTPUT_MISSING" PARENT_SCOPE)
    set(${OUT_DETAIL} "${LABEL} emitted no output" PARENT_SCOPE)
  elseif(NOT "${RUN_OUTPUT}" MATCHES "${REQUIRED_MARKER}")
    set(${OUT_CLASS} "REQUIRED_MARKER_MISSING" PARENT_SCOPE)
    set(${OUT_DETAIL} "${LABEL} omitted required marker ${REQUIRED_MARKER}" PARENT_SCOPE)
  else()
    set(${OUT_CLASS} "OK" PARENT_SCOPE)
    set(${OUT_DETAIL} "${LABEL} emitted ${REQUIRED_MARKER}" PARENT_SCOPE)
  endif()
endfunction()

function(twx_check_ctest_inventory BUILD_DIR LABEL)
  set(REQUIRED_NAMES ${ARGN})
  twx_classify_ctest_inventory("${BUILD_DIR}" "${LABEL}"
    INVENTORY_CLASS INVENTORY_DETAIL REGISTERED_COUNT ${REQUIRED_NAMES})
  if(NOT INVENTORY_CLASS STREQUAL "OK")
    message(FATAL_ERROR "${INVENTORY_CLASS}: ${INVENTORY_DETAIL}")
  endif()

  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E time "${TWX_CTEST_EXECUTABLE}"
      --test-dir "${BUILD_DIR}"
      --output-on-failure --verbose
    RESULT_VARIABLE RUN_RESULT
    OUTPUT_VARIABLE RUN_OUTPUT
    ERROR_VARIABLE RUN_ERROR
  )
  set(FULL_RUN_OUTPUT "${RUN_OUTPUT}${RUN_ERROR}")
  message(STATUS "STAGE ${LABEL} CTest lanes:\n${FULL_RUN_OUTPUT}")
  twx_classify_ctest_results("${RUN_RESULT}" "${FULL_RUN_OUTPUT}" "${LABEL}"
    "${REGISTERED_COUNT}" RUN_CLASS RUN_DETAIL PASS_COUNT ${REQUIRED_NAMES})
  if(NOT RUN_CLASS STREQUAL "OK")
    message("${FULL_RUN_OUTPUT}")
    message(FATAL_ERROR "${RUN_CLASS}: ${RUN_DETAIL}")
  endif()
endfunction()

function(twx_inventory_write_tests BUILD_DIR TEST_TEXT)
  file(MAKE_DIRECTORY "${BUILD_DIR}")
  file(WRITE "${BUILD_DIR}/CTestTestfile.cmake" "${TEST_TEXT}")
endfunction()

function(twx_inventory_remove_owned_tree TARGET_DIR PARENT_DIR MARKER TOKEN)
  if(NOT IS_DIRECTORY "${TARGET_DIR}" OR IS_SYMLINK "${TARGET_DIR}" OR
     NOT EXISTS "${MARKER}" OR IS_SYMLINK "${MARKER}")
    message(FATAL_ERROR "HARNESS_FAILURE: required-inventory cleanup target is invalid")
  endif()
  file(REAL_PATH "${TARGET_DIR}" TARGET_REAL)
  file(REAL_PATH "${PARENT_DIR}" PARENT_REAL)
  file(REAL_PATH "${MARKER}" MARKER_REAL)
  set(PARENT_PATH "${PARENT_REAL}")
  cmake_path(IS_PREFIX PARENT_PATH "${TARGET_REAL}" NORMALIZE TARGET_WITHIN_PARENT)
  if(NOT TARGET_WITHIN_PARENT OR TARGET_REAL STREQUAL PARENT_REAL OR
     NOT MARKER_REAL STREQUAL "${TARGET_REAL}/.twx-inventory-owner")
    message(FATAL_ERROR "HARNESS_FAILURE: required-inventory cleanup escaped its owner root")
  endif()
  file(READ "${MARKER_REAL}" OWNER_TOKEN)
  string(STRIP "${OWNER_TOKEN}" OWNER_TOKEN)
  if(NOT OWNER_TOKEN STREQUAL TOKEN)
    message(FATAL_ERROR "HARNESS_FAILURE: required-inventory cleanup token mismatch")
  endif()
  file(REMOVE_RECURSE "${TARGET_REAL}")
endfunction()

function(twx_run_required_inventory_controls)
  foreach(REQUIRED_VARIABLE IN ITEMS
      TWX_INVENTORY_BUILD_DIR TWX_REQUIRED_TESTS_FILE
      TWX_INVENTORY_CONTROL_ROOT TWX_CTEST_EXECUTABLE
      TWX_INVENTORY_CRASH_EXE)
    if(NOT DEFINED ${REQUIRED_VARIABLE} OR "${${REQUIRED_VARIABLE}}" STREQUAL "")
      message(FATAL_ERROR "HARNESS_FAILURE: ${REQUIRED_VARIABLE} is required")
    endif()
  endforeach()
  twx_load_required_manifest("${TWX_REQUIRED_TESTS_FILE}"
    INVENTORY_CORE_REQUIRED INVENTORY_CONSUMER_REQUIRED)
  twx_classify_ctest_inventory("${TWX_INVENTORY_BUILD_DIR}" core
    CORE_CLASS CORE_DETAIL CORE_COUNT ${INVENTORY_CORE_REQUIRED})
  if(NOT CORE_CLASS STREQUAL "OK")
    message(FATAL_ERROR "${CORE_CLASS}: current core inventory failed: ${CORE_DETAIL}")
  endif()

  file(MAKE_DIRECTORY "${TWX_INVENTORY_CONTROL_ROOT}")
  file(REAL_PATH "${TWX_INVENTORY_CONTROL_ROOT}" CONTROL_PARENT_REAL)
  string(RANDOM LENGTH 24 ALPHABET 0123456789abcdef CONTROL_TOKEN)
  set(CONTROL_ROOT "${CONTROL_PARENT_REAL}/twx-inventory-${CONTROL_TOKEN}")
  if(EXISTS "${CONTROL_ROOT}" OR IS_SYMLINK "${CONTROL_ROOT}")
    message(FATAL_ERROR "HARNESS_FAILURE: required-inventory root already exists")
  endif()
  file(MAKE_DIRECTORY "${CONTROL_ROOT}")
  set(CONTROL_MARKER "${CONTROL_ROOT}/.twx-inventory-owner")
  file(WRITE "${CONTROL_MARKER}" "${CONTROL_TOKEN}\n")

  set(CONTROL_TEST "add_test([=[control_required]=] [=[${CMAKE_COMMAND}]=] [=[-E]=] [=[true]=])\n")
  set(CONTROL_OPTIONAL_TEST "add_test([=[control_optional]=] [=[${CMAKE_COMMAND}]=] [=[-E]=] [=[true]=])\n")

  set(RASTER_MISSING_TEXT "")
  foreach(REQUIRED_NAME IN LISTS INVENTORY_CORE_REQUIRED)
    if(NOT REQUIRED_NAME STREQUAL "tia_compositor")
      string(APPEND RASTER_MISSING_TEXT
        "add_test([=[${REQUIRED_NAME}]=] [=[${CMAKE_COMMAND}]=] [=[-E]=] [=[true]=])\n")
    endif()
  endforeach()
  twx_inventory_write_tests("${CONTROL_ROOT}/missing-raster" "${RASTER_MISSING_TEXT}")
  twx_classify_ctest_inventory("${CONTROL_ROOT}/missing-raster" core
    RASTER_CLASS RASTER_DETAIL RASTER_COUNT ${INVENTORY_CORE_REQUIRED})
  if(NOT RASTER_CLASS STREQUAL "INVENTORY_MISSING" OR
     NOT RASTER_DETAIL STREQUAL "core is missing required test tia_compositor")
    message(FATAL_ERROR
      "HARNESS_FAILURE: removed raster lane yielded ${RASTER_CLASS}: ${RASTER_DETAIL}")
  endif()

  twx_inventory_write_tests("${CONTROL_ROOT}/missing"
    "add_test([=[control_other]=] [=[${CMAKE_COMMAND}]=] [=[-E]=] [=[true]=])\n")
  twx_classify_ctest_inventory("${CONTROL_ROOT}/missing" missing
    MISSING_CLASS MISSING_DETAIL MISSING_COUNT control_required)
  if(NOT MISSING_CLASS STREQUAL "INVENTORY_MISSING")
    message(FATAL_ERROR "HARNESS_FAILURE: missing mutation yielded ${MISSING_CLASS}: ${MISSING_DETAIL}")
  endif()

  twx_inventory_write_tests("${CONTROL_ROOT}/disabled"
    "${CONTROL_TEST}set_tests_properties([=[control_required]=] PROPERTIES DISABLED TRUE)\n")
  twx_classify_ctest_inventory("${CONTROL_ROOT}/disabled" disabled
    DISABLED_CLASS DISABLED_DETAIL DISABLED_COUNT control_required)
  if(NOT DISABLED_CLASS STREQUAL "INVENTORY_DISABLED")
    message(FATAL_ERROR "HARNESS_FAILURE: disabled mutation yielded ${DISABLED_CLASS}: ${DISABLED_DETAIL}")
  endif()

  twx_inventory_write_tests("${CONTROL_ROOT}/skipped"
    "${CONTROL_TEST}set_tests_properties([=[control_required]=] PROPERTIES SKIP_RETURN_CODE 77)\n")
  twx_classify_ctest_inventory("${CONTROL_ROOT}/skipped" skipped
    SKIPPED_CLASS SKIPPED_DETAIL SKIPPED_COUNT control_required)
  if(NOT SKIPPED_CLASS STREQUAL "INVENTORY_SKIPPED")
    message(FATAL_ERROR "HARNESS_FAILURE: skipped mutation yielded ${SKIPPED_CLASS}: ${SKIPPED_DETAIL}")
  endif()

  twx_inventory_write_tests("${CONTROL_ROOT}/inverted"
    "add_test([=[control_required]=] [=[${CMAKE_COMMAND}]=] [=[-E]=] [=[false]=])\nset_tests_properties([=[control_required]=] PROPERTIES WILL_FAIL TRUE)\n")
  twx_classify_ctest_inventory("${CONTROL_ROOT}/inverted" inverted
    INVERTED_CLASS INVERTED_DETAIL INVERTED_COUNT control_required)
  if(NOT INVERTED_CLASS STREQUAL "INVENTORY_INVALID")
    message(FATAL_ERROR "HARNESS_FAILURE: inverted mutation yielded ${INVERTED_CLASS}: ${INVERTED_DETAIL}")
  endif()

  set(FILTERED_TEST_DIR "${CONTROL_ROOT}/filtered")
  twx_inventory_write_tests("${FILTERED_TEST_DIR}"
    "${CONTROL_TEST}${CONTROL_OPTIONAL_TEST}")
  execute_process(
    COMMAND "${TWX_CTEST_EXECUTABLE}" --test-dir "${FILTERED_TEST_DIR}"
      --output-on-failure --verbose -R "^control_required$"
    RESULT_VARIABLE FILTER_RESULT
    OUTPUT_VARIABLE FILTER_OUTPUT
    ERROR_VARIABLE FILTER_ERROR
  )
  twx_classify_ctest_results("${FILTER_RESULT}"
    "${FILTER_OUTPUT}${FILTER_ERROR}" filtered 2
    FILTER_CLASS FILTER_DETAIL FILTER_PASS_COUNT control_required control_optional)
  if(NOT FILTER_CLASS STREQUAL "INVENTORY_NOT_RUN")
    message(FATAL_ERROR "HARNESS_FAILURE: filtered mutation yielded ${FILTER_CLASS}: ${FILTER_DETAIL}")
  endif()

  execute_process(
    COMMAND "${TWX_CTEST_EXECUTABLE}" --test-dir "${FILTERED_TEST_DIR}"
      --output-on-failure --verbose -R "^absent_lane$"
    RESULT_VARIABLE ZERO_RESULT
    OUTPUT_VARIABLE ZERO_OUTPUT
    ERROR_VARIABLE ZERO_ERROR
  )
  twx_classify_ctest_results("${ZERO_RESULT}"
    "${ZERO_OUTPUT}${ZERO_ERROR}" zero-result 2
    ZERO_CLASS ZERO_DETAIL ZERO_PASS_COUNT control_required control_optional)
  if(NOT ZERO_CLASS STREQUAL "INVENTORY_NOT_RUN")
    message(FATAL_ERROR "HARNESS_FAILURE: zero-result mutation yielded ${ZERO_CLASS}: ${ZERO_DETAIL}")
  endif()

  twx_inventory_write_tests("${CONTROL_ROOT}/crash"
    "add_test([=[control_crash]=] [=[${TWX_INVENTORY_CRASH_EXE}]=] [=[--control]=] [=[crash]=])\n")
  execute_process(
    COMMAND "${TWX_CTEST_EXECUTABLE}" --test-dir "${CONTROL_ROOT}/crash"
      --output-on-failure --verbose
    RESULT_VARIABLE CRASH_RESULT
    OUTPUT_VARIABLE CRASH_OUTPUT
    ERROR_VARIABLE CRASH_ERROR
  )
  twx_classify_ctest_results("${CRASH_RESULT}" "${CRASH_OUTPUT}${CRASH_ERROR}"
    crash 1 CRASH_CLASS CRASH_DETAIL CRASH_PASS_COUNT control_crash)
  if(NOT CRASH_CLASS STREQUAL "HARNESS_CRASH")
    message(FATAL_ERROR
      "HARNESS_FAILURE: crash mutation yielded ${CRASH_CLASS}: ${CRASH_DETAIL}; output=${CRASH_OUTPUT}${CRASH_ERROR}")
  endif()

  twx_classify_ctest_results("timeout" "" timeout 1
    TIMEOUT_CLASS TIMEOUT_DETAIL TIMEOUT_PASS_COUNT control_timeout)
  twx_classify_ctest_results("9" "" nonzero 1
    NONZERO_CLASS NONZERO_DETAIL NONZERO_PASS_COUNT control_nonzero)
  twx_classify_ctest_results("1" "ORACLE_MISMATCH: wrong pixel" semantic 1
    SEMANTIC_CLASS SEMANTIC_DETAIL SEMANTIC_PASS_COUNT control_semantic)
  twx_classify_required_marker("0" "" missing-output "EXPECTED_OUTPUT"
    OUTPUT_CLASS OUTPUT_DETAIL)
  twx_classify_required_marker("0" "visible output without proof" missing-marker
    "EXPECTED_OUTPUT" MARKER_CLASS MARKER_DETAIL)
  twx_classify_required_marker("0" "EXPECTED_OUTPUT: exact success" marker
    "EXPECTED_OUTPUT" MARKER_OK_CLASS MARKER_OK_DETAIL)
  set(LONG_OUTPUT_REQUIRED_NAMES "")
  set(LONG_SEMICOLON_TEST_OUTPUT "")
  foreach(TEST_INDEX RANGE 1 148)
    list(APPEND LONG_OUTPUT_REQUIRED_NAMES "control_${TEST_INDEX}")
    string(APPEND LONG_SEMICOLON_TEST_OUTPUT
      "  ${TEST_INDEX}/148 Test #${TEST_INDEX}: control_${TEST_INDEX} .... Passed 0.00 sec\n")
    if(TEST_INDEX EQUAL 6 OR TEST_INDEX EQUAL 64)
      string(APPEND LONG_SEMICOLON_TEST_OUTPUT "# diagnostic; text with list syntax\n")
    endif()
  endforeach()
  twx_classify_ctest_results("0" "${LONG_SEMICOLON_TEST_OUTPUT}" long-semicolon 148
    LONG_SEMICOLON_CLASS LONG_SEMICOLON_DETAIL LONG_SEMICOLON_PASS_COUNT
    ${LONG_OUTPUT_REQUIRED_NAMES})
  if(NOT LONG_SEMICOLON_CLASS STREQUAL "OK" OR
     NOT LONG_SEMICOLON_PASS_COUNT EQUAL 148)
    message(FATAL_ERROR
      "HARNESS_FAILURE: large semicolon output split valid CTest results: ${LONG_SEMICOLON_CLASS}: ${LONG_SEMICOLON_DETAIL}")
  endif()
  message(STATUS "CONTROL_PASS: 148 CTest result rows survive semicolon output")

  if(NOT TIMEOUT_CLASS STREQUAL "HARNESS_TIMEOUT" OR
     NOT NONZERO_CLASS STREQUAL "HARNESS_NONZERO" OR
     NOT SEMANTIC_CLASS STREQUAL "SEMANTIC_MISMATCH" OR
     NOT OUTPUT_CLASS STREQUAL "REQUIRED_OUTPUT_MISSING" OR
     NOT MARKER_CLASS STREQUAL "REQUIRED_MARKER_MISSING" OR
     NOT MARKER_OK_CLASS STREQUAL "OK")
    message(FATAL_ERROR
      "HARNESS_FAILURE: timeout/nonzero/semantic/output/marker controls were not distinct: ${TIMEOUT_CLASS}, ${NONZERO_CLASS}, ${SEMANTIC_CLASS}, ${OUTPUT_CLASS}, ${MARKER_CLASS}, ${MARKER_OK_CLASS}")
  endif()

  twx_inventory_remove_owned_tree("${CONTROL_ROOT}" "${CONTROL_PARENT_REAL}"
    "${CONTROL_MARKER}" "${CONTROL_TOKEN}")
  message(STATUS
    "INVENTORY_CONTROL_PASS: long semicolon output, removed raster, missing output/marker, semantic mismatch, timeout, nonzero, crash, disabled/skipped/inverted/filtered and zero-result outcomes are distinct")
endfunction()

if(DEFINED TWX_INVENTORY_CONTROL_ONLY AND TWX_INVENTORY_CONTROL_ONLY)
  twx_run_required_inventory_controls()
endif()
