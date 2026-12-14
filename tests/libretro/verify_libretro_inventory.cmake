cmake_minimum_required(VERSION 3.21)

# Fail-closed Linux-only libretro lane inventory (CORE-03 / T-30-15).
#
# The observed set is every registered test name matching ^libretro_ minus an
# explicit exclusion list. The exclusion list names the platform-independent
# include-guard lanes (registered on both platforms and owned by
# TWX_REQUIRED_TESTS) and the inventory lane itself, so the Linux build's
# registered libretro_* set minus this list can equal the required 14-name set.
#
# The required set is TWX_REQUIRED_LIBRETRO_TESTS. Every required lane must be
# registered exactly once, enabled, unskipped and not inverted, and the observed
# set must equal the required set. Every excluded name must itself be registered
# so an exclusion cannot hide a missing lane.
#
# Self-test mode (-DTWX_INVENTORY_SELFTEST=ON) feeds the pure JSON classifier a
# synthetic registered set and proves it rejects the four bypass shapes. The
# real inventory invocation is wired into the Linux lane in Plan 05.

if(NOT DEFINED TWX_REQUIRED_TESTS_FILE OR
   "${TWX_REQUIRED_TESTS_FILE}" STREQUAL "")
  message(FATAL_ERROR
    "INVENTORY_LIBRETRO_INVALID: TWX_REQUIRED_TESTS_FILE is required")
endif()
if(NOT EXISTS "${TWX_REQUIRED_TESTS_FILE}")
  message(FATAL_ERROR
    "INVENTORY_LIBRETRO_MISSING: required-test manifest is absent")
endif()
include("${TWX_REQUIRED_TESTS_FILE}")

if(NOT DEFINED TWX_REQUIRED_LIBRETRO_TESTS OR
   "${TWX_REQUIRED_LIBRETRO_TESTS}" STREQUAL "")
  message(FATAL_ERROR
    "INVENTORY_LIBRETRO_MISSING: TWX_REQUIRED_LIBRETRO_TESTS is missing or empty")
endif()
if(NOT DEFINED TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS OR
   "${TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS}" STREQUAL "")
  message(FATAL_ERROR
    "INVENTORY_LIBRETRO_INVALID: TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS is missing or empty")
endif()

# Pure data seam shared by real CTest discovery and finite synthetic controls.
# REQUIRED_NAMES and EXCLUDED_NAMES are semicolon lists; LIST_JSON is a CTest
# --show-only=json-v1 document (or a synthetic equivalent).
function(twx_libretro_classify_json LIST_JSON REQUIRED_NAMES EXCLUDED_NAMES
    OUT_CLASS OUT_DETAIL OUT_COUNT)
  set(REQUIRED ${REQUIRED_NAMES})
  set(EXCLUDED ${EXCLUDED_NAMES})

  list(LENGTH REQUIRED REQUIRED_COUNT)
  if(REQUIRED_COUNT EQUAL 0)
    set(${OUT_CLASS} "INVENTORY_LIBRETRO_MISSING" PARENT_SCOPE)
    set(${OUT_DETAIL} "required libretro inventory is empty" PARENT_SCOPE)
    set(${OUT_COUNT} 0 PARENT_SCOPE)
    return()
  endif()
  set(UNIQUE_REQUIRED ${REQUIRED})
  list(REMOVE_DUPLICATES UNIQUE_REQUIRED)
  list(LENGTH UNIQUE_REQUIRED UNIQUE_REQUIRED_COUNT)
  if(NOT UNIQUE_REQUIRED_COUNT EQUAL REQUIRED_COUNT)
    set(${OUT_CLASS} "INVENTORY_LIBRETRO_INVALID" PARENT_SCOPE)
    set(${OUT_DETAIL} "required libretro inventory contains duplicates"
      PARENT_SCOPE)
    set(${OUT_COUNT} 0 PARENT_SCOPE)
    return()
  endif()

  list(LENGTH EXCLUDED EXCLUDED_COUNT)
  if(EXCLUDED_COUNT EQUAL 0)
    set(${OUT_CLASS} "INVENTORY_LIBRETRO_INVALID" PARENT_SCOPE)
    set(${OUT_DETAIL} "libretro exclusion list is empty" PARENT_SCOPE)
    set(${OUT_COUNT} 0 PARENT_SCOPE)
    return()
  endif()
  set(UNIQUE_EXCLUDED ${EXCLUDED})
  list(REMOVE_DUPLICATES UNIQUE_EXCLUDED)
  list(LENGTH UNIQUE_EXCLUDED UNIQUE_EXCLUDED_COUNT)
  if(NOT UNIQUE_EXCLUDED_COUNT EQUAL EXCLUDED_COUNT)
    set(${OUT_CLASS} "INVENTORY_LIBRETRO_INVALID" PARENT_SCOPE)
    set(${OUT_DETAIL} "libretro exclusion list contains duplicates"
      PARENT_SCOPE)
    set(${OUT_COUNT} 0 PARENT_SCOPE)
    return()
  endif()

  string(JSON REGISTERED_COUNT ERROR_VARIABLE JSON_ERROR LENGTH
    "${LIST_JSON}" tests)
  if(NOT JSON_ERROR STREQUAL "NOTFOUND")
    set(${OUT_CLASS} "INVENTORY_LIBRETRO_INVALID" PARENT_SCOPE)
    set(${OUT_DETAIL} "CTest listing is not valid JSON: ${JSON_ERROR}"
      PARENT_SCOPE)
    set(${OUT_COUNT} 0 PARENT_SCOPE)
    return()
  endif()
  if(REGISTERED_COUNT EQUAL 0)
    set(${OUT_CLASS} "INVENTORY_LIBRETRO_MISSING" PARENT_SCOPE)
    set(${OUT_DETAIL} "CTest listing has zero registered tests" PARENT_SCOPE)
    set(${OUT_COUNT} 0 PARENT_SCOPE)
    return()
  endif()

  set(REGISTERED_NAMES "")
  set(DISABLED_NAMES "")
  set(SKIPPED_NAMES "")
  set(INVERTED_NAMES "")
  math(EXPR LAST_TEST "${REGISTERED_COUNT} - 1")
  foreach(TEST_INDEX RANGE 0 ${LAST_TEST})
    string(JSON REGISTERED_NAME GET "${LIST_JSON}" tests ${TEST_INDEX} name)
    if(REGISTERED_NAME IN_LIST REGISTERED_NAMES)
      set(${OUT_CLASS} "INVENTORY_LIBRETRO_INVALID" PARENT_SCOPE)
      set(${OUT_DETAIL}
        "CTest listing registers duplicate test ${REGISTERED_NAME}"
        PARENT_SCOPE)
      set(${OUT_COUNT} 0 PARENT_SCOPE)
      return()
    endif()
    list(APPEND REGISTERED_NAMES "${REGISTERED_NAME}")

    string(JSON PROPERTY_COUNT ERROR_VARIABLE PROPERTY_ERROR LENGTH
      "${LIST_JSON}" tests ${TEST_INDEX} properties)
    if(NOT PROPERTY_ERROR STREQUAL "NOTFOUND")
      set(PROPERTY_COUNT 0)
    endif()
    if(PROPERTY_COUNT GREATER 0)
      math(EXPR LAST_PROPERTY "${PROPERTY_COUNT} - 1")
      foreach(PROPERTY_INDEX RANGE 0 ${LAST_PROPERTY})
        string(JSON PROPERTY_NAME GET "${LIST_JSON}" tests ${TEST_INDEX}
          properties ${PROPERTY_INDEX} name)
        string(JSON PROPERTY_VALUE GET "${LIST_JSON}" tests ${TEST_INDEX}
          properties ${PROPERTY_INDEX} value)
        if(PROPERTY_NAME STREQUAL "DISABLED" AND PROPERTY_VALUE)
          list(APPEND DISABLED_NAMES "${REGISTERED_NAME}")
        elseif(PROPERTY_NAME STREQUAL "WILL_FAIL" AND PROPERTY_VALUE)
          list(APPEND INVERTED_NAMES "${REGISTERED_NAME}")
        elseif(PROPERTY_NAME STREQUAL "SKIP_RETURN_CODE" OR
               PROPERTY_NAME STREQUAL "SKIP_REGULAR_EXPRESSION")
          list(APPEND SKIPPED_NAMES "${REGISTERED_NAME}")
        endif()
      endforeach()
    endif()
  endforeach()

  foreach(EXCLUDED_NAME IN LISTS EXCLUDED)
    if(NOT EXCLUDED_NAME IN_LIST REGISTERED_NAMES)
      set(${OUT_CLASS} "INVENTORY_LIBRETRO_INVALID" PARENT_SCOPE)
      set(${OUT_DETAIL}
        "excluded lane ${EXCLUDED_NAME} is not registered" PARENT_SCOPE)
      set(${OUT_COUNT} 0 PARENT_SCOPE)
      return()
    endif()
  endforeach()

  set(OBSERVED_NAMES "")
  foreach(REGISTERED_NAME IN LISTS REGISTERED_NAMES)
    if(REGISTERED_NAME MATCHES "^libretro_")
      if(NOT REGISTERED_NAME IN_LIST EXCLUDED)
        list(APPEND OBSERVED_NAMES "${REGISTERED_NAME}")
      endif()
    endif()
  endforeach()

  foreach(REQUIRED_NAME IN LISTS REQUIRED)
    if(NOT REQUIRED_NAME IN_LIST REGISTERED_NAMES)
      set(${OUT_CLASS} "INVENTORY_LIBRETRO_MISSING" PARENT_SCOPE)
      set(${OUT_DETAIL}
        "required lane ${REQUIRED_NAME} is not registered" PARENT_SCOPE)
      set(${OUT_COUNT} 0 PARENT_SCOPE)
      return()
    endif()
    if(REQUIRED_NAME IN_LIST DISABLED_NAMES)
      set(${OUT_CLASS} "INVENTORY_LIBRETRO_DISABLED" PARENT_SCOPE)
      set(${OUT_DETAIL} "required lane ${REQUIRED_NAME} is disabled"
        PARENT_SCOPE)
      set(${OUT_COUNT} 0 PARENT_SCOPE)
      return()
    endif()
    if(REQUIRED_NAME IN_LIST SKIPPED_NAMES)
      set(${OUT_CLASS} "INVENTORY_LIBRETRO_SKIPPED" PARENT_SCOPE)
      set(${OUT_DETAIL} "required lane ${REQUIRED_NAME} has skip behavior"
        PARENT_SCOPE)
      set(${OUT_COUNT} 0 PARENT_SCOPE)
      return()
    endif()
    if(REQUIRED_NAME IN_LIST INVERTED_NAMES)
      set(${OUT_CLASS} "INVENTORY_LIBRETRO_INVALID" PARENT_SCOPE)
      set(${OUT_DETAIL}
        "required lane ${REQUIRED_NAME} inverts its exit status with WILL_FAIL"
        PARENT_SCOPE)
      set(${OUT_COUNT} 0 PARENT_SCOPE)
      return()
    endif()
  endforeach()

  foreach(OBSERVED_NAME IN LISTS OBSERVED_NAMES)
    if(NOT OBSERVED_NAME IN_LIST REQUIRED)
      set(${OUT_CLASS} "INVENTORY_LIBRETRO_EXTRA" PARENT_SCOPE)
      set(${OUT_DETAIL} "observed lane ${OBSERVED_NAME} is not required"
        PARENT_SCOPE)
      set(${OUT_COUNT} 0 PARENT_SCOPE)
      return()
    endif()
  endforeach()
  foreach(REQUIRED_NAME IN LISTS REQUIRED)
    if(NOT REQUIRED_NAME IN_LIST OBSERVED_NAMES)
      set(${OUT_CLASS} "INVENTORY_LIBRETRO_MISSING" PARENT_SCOPE)
      set(${OUT_DETAIL}
        "required lane ${REQUIRED_NAME} is excluded from the observed set"
        PARENT_SCOPE)
      set(${OUT_COUNT} 0 PARENT_SCOPE)
      return()
    endif()
  endforeach()

  list(LENGTH OBSERVED_NAMES OBSERVED_COUNT)
  set(${OUT_CLASS} "OK" PARENT_SCOPE)
  set(${OUT_DETAIL} "observed libretro lanes match the required set"
    PARENT_SCOPE)
  set(${OUT_COUNT} "${OBSERVED_COUNT}" PARENT_SCOPE)
endfunction()

# Build a minimal CTest JSON document from a name list plus per-test property
# names, so the pure classifier can be exercised without a build directory.
function(twx_libretro_build_json OUT_VAR NAMES DISABLED_NAMES SKIPPED_NAMES)
  set(JSON "{\"tests\":[")
  set(SEPARATOR "")
  foreach(TEST_NAME IN LISTS NAMES)
    set(PROPERTIES "")
    set(PROPERTY_SEPARATOR "")
    if(TEST_NAME IN_LIST DISABLED_NAMES)
      string(APPEND PROPERTIES
        "${PROPERTY_SEPARATOR}{\"name\":\"DISABLED\",\"value\":true}")
      set(PROPERTY_SEPARATOR ",")
    endif()
    if(TEST_NAME IN_LIST SKIPPED_NAMES)
      string(APPEND PROPERTIES
        "${PROPERTY_SEPARATOR}{\"name\":\"SKIP_REGULAR_EXPRESSION\",\"value\":\"skip\"}")
      set(PROPERTY_SEPARATOR ",")
    endif()
    string(APPEND JSON
      "${SEPARATOR}{\"name\":\"${TEST_NAME}\",\"properties\":[${PROPERTIES}]}")
    set(SEPARATOR ",")
  endforeach()
  string(APPEND JSON "]}")
  set(${OUT_VAR} "${JSON}" PARENT_SCOPE)
endfunction()

if(DEFINED TWX_INVENTORY_SELFTEST AND TWX_INVENTORY_SELFTEST)
  # The base synthetic set mirrors the real Linux build: the 14 required lanes
  # plus the 5 excluded names. It must classify OK before any mutation.
  set(BASE_NAMES ${TWX_REQUIRED_LIBRETRO_TESTS})
  list(APPEND BASE_NAMES ${TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS})
  twx_libretro_build_json(BASE_JSON "${BASE_NAMES}" "" "")
  twx_libretro_classify_json("${BASE_JSON}"
    "${TWX_REQUIRED_LIBRETRO_TESTS}"
    "${TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS}"
    BASE_CLASS BASE_DETAIL BASE_COUNT)
  if(NOT BASE_CLASS STREQUAL "OK")
    message(FATAL_ERROR
      "INVENTORY_LIBRETRO_INVALID: base synthetic inventory did not classify OK: ${BASE_CLASS}: ${BASE_DETAIL}")
  endif()

  list(GET TWX_REQUIRED_LIBRETRO_TESTS 0 MUTATION_LANE)
  set(SELFTEST_OK TRUE)

  # missing-lane: omit one required lane from the registered set.
  set(MUTATED_NAMES ${BASE_NAMES})
  list(REMOVE_ITEM MUTATED_NAMES "${MUTATION_LANE}")
  twx_libretro_build_json(MUTATED_JSON "${MUTATED_NAMES}" "" "")
  twx_libretro_classify_json("${MUTATED_JSON}"
    "${TWX_REQUIRED_LIBRETRO_TESTS}"
    "${TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS}"
    CASE_CLASS CASE_DETAIL CASE_COUNT)
  if(CASE_CLASS STREQUAL "INVENTORY_LIBRETRO_MISSING")
    message(STATUS "LIBRETRO_INVENTORY_CONTROL_MISSING_LANE_PASS")
  else()
    set(SELFTEST_OK FALSE)
    message(STATUS
      "LIBRETRO_INVENTORY_CONTROL_MISSING_LANE_FAIL: ${CASE_CLASS}: ${CASE_DETAIL}")
  endif()

  # extra-lane: add an unregistered lane outside the exclusion list.
  set(MUTATED_NAMES ${BASE_NAMES})
  list(APPEND MUTATED_NAMES "libretro_bogus")
  twx_libretro_build_json(MUTATED_JSON "${MUTATED_NAMES}" "" "")
  twx_libretro_classify_json("${MUTATED_JSON}"
    "${TWX_REQUIRED_LIBRETRO_TESTS}"
    "${TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS}"
    CASE_CLASS CASE_DETAIL CASE_COUNT)
  if(CASE_CLASS STREQUAL "INVENTORY_LIBRETRO_EXTRA")
    message(STATUS "LIBRETRO_INVENTORY_CONTROL_EXTRA_LANE_PASS")
  else()
    set(SELFTEST_OK FALSE)
    message(STATUS
      "LIBRETRO_INVENTORY_CONTROL_EXTRA_LANE_FAIL: ${CASE_CLASS}: ${CASE_DETAIL}")
  endif()

  # disabled-lane: mark one required lane DISABLED.
  set(MUTATED_NAMES ${BASE_NAMES})
  twx_libretro_build_json(MUTATED_JSON "${MUTATED_NAMES}"
    "${MUTATION_LANE}" "")
  twx_libretro_classify_json("${MUTATED_JSON}"
    "${TWX_REQUIRED_LIBRETRO_TESTS}"
    "${TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS}"
    CASE_CLASS CASE_DETAIL CASE_COUNT)
  if(CASE_CLASS STREQUAL "INVENTORY_LIBRETRO_DISABLED")
    message(STATUS "LIBRETRO_INVENTORY_CONTROL_DISABLED_LANE_PASS")
  else()
    set(SELFTEST_OK FALSE)
    message(STATUS
      "LIBRETRO_INVENTORY_CONTROL_DISABLED_LANE_FAIL: ${CASE_CLASS}: ${CASE_DETAIL}")
  endif()

  # skipped-lane: mark one required lane with SKIP_REGULAR_EXPRESSION.
  set(MUTATED_NAMES ${BASE_NAMES})
  twx_libretro_build_json(MUTATED_JSON "${MUTATED_NAMES}" ""
    "${MUTATION_LANE}")
  twx_libretro_classify_json("${MUTATED_JSON}"
    "${TWX_REQUIRED_LIBRETRO_TESTS}"
    "${TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS}"
    CASE_CLASS CASE_DETAIL CASE_COUNT)
  if(CASE_CLASS STREQUAL "INVENTORY_LIBRETRO_SKIPPED")
    message(STATUS "LIBRETRO_INVENTORY_CONTROL_SKIPPED_LANE_PASS")
  else()
    set(SELFTEST_OK FALSE)
    message(STATUS
      "LIBRETRO_INVENTORY_CONTROL_SKIPPED_LANE_FAIL: ${CASE_CLASS}: ${CASE_DETAIL}")
  endif()

  # excluded-unregistered: an excluded lane absent from the registered set must
  # be rejected, so an exclusion cannot hide a missing lane.
  set(MUTATED_NAMES ${BASE_NAMES})
  list(GET TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS 0 EXCLUDED_MUTATION)
  list(REMOVE_ITEM MUTATED_NAMES "${EXCLUDED_MUTATION}")
  twx_libretro_build_json(MUTATED_JSON "${MUTATED_NAMES}" "" "")
  twx_libretro_classify_json("${MUTATED_JSON}"
    "${TWX_REQUIRED_LIBRETRO_TESTS}"
    "${TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS}"
    CASE_CLASS CASE_DETAIL CASE_COUNT)
  if(CASE_CLASS STREQUAL "INVENTORY_LIBRETRO_INVALID")
    message(STATUS "LIBRETRO_INVENTORY_CONTROL_EXCLUDED_UNREGISTERED_PASS")
  else()
    set(SELFTEST_OK FALSE)
    message(STATUS
      "LIBRETRO_INVENTORY_CONTROL_EXCLUDED_UNREGISTERED_FAIL: ${CASE_CLASS}: ${CASE_DETAIL}")
  endif()

  if(NOT SELFTEST_OK)
    message(FATAL_ERROR
      "INVENTORY_LIBRETRO_INVALID: selftest control was accepted instead of rejected")
  endif()
  message(STATUS "LIBRETRO_INVENTORY_SELFTEST_PASS")
else()
  if(NOT DEFINED TWX_INVENTORY_BUILD_DIR OR
     "${TWX_INVENTORY_BUILD_DIR}" STREQUAL "")
    message(FATAL_ERROR
      "INVENTORY_LIBRETRO_INVALID: TWX_INVENTORY_BUILD_DIR is required")
  endif()
  if(NOT DEFINED TWX_CTEST_EXECUTABLE OR
     "${TWX_CTEST_EXECUTABLE}" STREQUAL "")
    message(FATAL_ERROR
      "INVENTORY_LIBRETRO_INVALID: TWX_CTEST_EXECUTABLE is required")
  endif()

  execute_process(
    COMMAND "${TWX_CTEST_EXECUTABLE}" --test-dir "${TWX_INVENTORY_BUILD_DIR}"
      --show-only=json-v1
    RESULT_VARIABLE LIST_RESULT
    OUTPUT_VARIABLE LIST_JSON
    ERROR_VARIABLE LIST_ERROR)
  if(NOT LIST_RESULT EQUAL 0)
    message(FATAL_ERROR
      "INVENTORY_LIBRETRO_INVALID: CTest listing failed: ${LIST_ERROR}")
  endif()

  twx_libretro_classify_json("${LIST_JSON}"
    "${TWX_REQUIRED_LIBRETRO_TESTS}"
    "${TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS}"
    CLASS DETAIL COUNT)
  if(NOT CLASS STREQUAL "OK")
    message(FATAL_ERROR "${CLASS}: ${DETAIL}")
  endif()
  message(STATUS "LIBRETRO_INVENTORY_PASS: lanes=${COUNT}")
endif()
