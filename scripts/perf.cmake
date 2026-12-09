cmake_minimum_required(VERSION 3.21)

get_filename_component(TWX_PROJECT_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." REALPATH)
set(TWX_BUILD_ROOT "${TWX_PROJECT_ROOT}/build")
set(TWX_ARCHIVE_ROOT "${TWX_BUILD_ROOT}/performance-runs")
if(IS_SYMLINK "${TWX_BUILD_ROOT}" OR IS_SYMLINK "${TWX_ARCHIVE_ROOT}")
  message(FATAL_ERROR "HARNESS_FAILURE: performance build path is a symlink")
endif()
file(MAKE_DIRECTORY "${TWX_ARCHIVE_ROOT}")
file(REAL_PATH "${TWX_BUILD_ROOT}" TWX_BUILD_ROOT_REAL)
file(REAL_PATH "${TWX_ARCHIVE_ROOT}" TWX_ARCHIVE_ROOT_REAL)
if(NOT TWX_BUILD_ROOT_REAL STREQUAL "${TWX_PROJECT_ROOT}/build" OR
   NOT TWX_ARCHIVE_ROOT_REAL STREQUAL "${TWX_BUILD_ROOT_REAL}/performance-runs")
  message(FATAL_ERROR "HARNESS_FAILURE: performance archive resolved unexpectedly")
endif()

string(RANDOM LENGTH 24 ALPHABET 0123456789abcdef TWX_PERF_TOKEN)
set(TWX_RUN_ROOT "${TWX_ARCHIVE_ROOT_REAL}/${TWX_PERF_TOKEN}")
if(EXISTS "${TWX_RUN_ROOT}" OR IS_SYMLINK "${TWX_RUN_ROOT}")
  message(FATAL_ERROR "HARNESS_FAILURE: unique performance run path already exists")
endif()
file(MAKE_DIRECTORY "${TWX_RUN_ROOT}")
file(REAL_PATH "${TWX_RUN_ROOT}" TWX_RUN_ROOT_REAL)
set(TWX_ARCHIVE_PATH "${TWX_ARCHIVE_ROOT_REAL}")
cmake_path(IS_PREFIX TWX_ARCHIVE_PATH "${TWX_RUN_ROOT_REAL}" NORMALIZE
  TWX_RUN_WITHIN_ARCHIVE)
if(NOT TWX_RUN_WITHIN_ARCHIVE OR
   TWX_RUN_ROOT_REAL STREQUAL TWX_ARCHIVE_ROOT_REAL)
  message(FATAL_ERROR "HARNESS_FAILURE: performance run escaped archive root")
endif()

set(TWX_WORK_ROOT "${TWX_RUN_ROOT_REAL}/work")
set(TWX_FIXTURE_ROOT "${TWX_WORK_ROOT}/fixtures")
set(TWX_BUILD_DIR "${TWX_WORK_ROOT}/build")
set(TWX_LOG "${TWX_RUN_ROOT_REAL}/performance.log")
set(TWX_OWNER_MARKER "${TWX_RUN_ROOT_REAL}/.twx-perf-owner")
file(WRITE "${TWX_OWNER_MARKER}" "${TWX_PERF_TOKEN}\n")
file(MAKE_DIRECTORY "${TWX_WORK_ROOT}")
file(WRITE "${TWX_WORK_ROOT}/.twx-perf-work" "${TWX_PERF_TOKEN}\n")
file(MAKE_DIRECTORY "${TWX_FIXTURE_ROOT}")
file(WRITE "${TWX_LOG}"
  "PERF_COMMAND: cmake -P scripts/perf.cmake\n"
  "PERF_RUN: token=${TWX_PERF_TOKEN}; bound=90 seconds per launched stage\n")

function(twx_perf_append TEXT)
  file(APPEND "${TWX_LOG}" "${TEXT}")
  message(STATUS "${TEXT}")
endfunction()

function(twx_perf_require_result LABEL RESULT OUTPUT ERROR)
  file(APPEND "${TWX_LOG}" "\n--- ${LABEL} ---\n${OUTPUT}${ERROR}\n")
  if(NOT "${RESULT}" STREQUAL "0")
    message(FATAL_ERROR
      "HARNESS_FAILURE: ${LABEL} returned ${RESULT}; transcript retained at ${TWX_LOG}")
  endif()
endfunction()

set(TWX_TIMEOUT_SECONDS 90)
set(TWX_EXECUTABLE_SUFFIX "")
if(WIN32)
  set(TWX_EXECUTABLE_SUFFIX ".exe")
endif()
set(TWX_RECIPE_EXE "${TWX_BUILD_DIR}/bin/diagnostic_recipe${TWX_EXECUTABLE_SUFFIX}")
set(TWX_PERF_EXE "${TWX_BUILD_DIR}/perf-bin/diagnostic_perf${TWX_EXECUTABLE_SUFFIX}")

execute_process(
  COMMAND "${CMAKE_COMMAND}" -S "${TWX_PROJECT_ROOT}" -B "${TWX_BUILD_DIR}"
    -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
  RESULT_VARIABLE TWX_CONFIGURE_RESULT
  OUTPUT_VARIABLE TWX_CONFIGURE_OUTPUT
  ERROR_VARIABLE TWX_CONFIGURE_ERROR
  TIMEOUT ${TWX_TIMEOUT_SECONDS}
)
twx_perf_require_result("clean Release configure" "${TWX_CONFIGURE_RESULT}"
  "${TWX_CONFIGURE_OUTPUT}" "${TWX_CONFIGURE_ERROR}")

execute_process(
  COMMAND "${CMAKE_COMMAND}" --build "${TWX_BUILD_DIR}" --config Release
    --target diagnostic_recipe diagnostic_perf --parallel 2
  RESULT_VARIABLE TWX_BUILD_RESULT
  OUTPUT_VARIABLE TWX_BUILD_OUTPUT
  ERROR_VARIABLE TWX_BUILD_ERROR
  TIMEOUT ${TWX_TIMEOUT_SECONDS}
)
twx_perf_require_result("diagnostic target build" "${TWX_BUILD_RESULT}"
  "${TWX_BUILD_OUTPUT}" "${TWX_BUILD_ERROR}")

if(NOT EXISTS "${TWX_RECIPE_EXE}" OR IS_SYMLINK "${TWX_RECIPE_EXE}" OR
   NOT EXISTS "${TWX_PERF_EXE}" OR IS_SYMLINK "${TWX_PERF_EXE}")
  message(FATAL_ERROR "HARNESS_FAILURE: expected built diagnostic executables are missing")
endif()

set(TWX_VARIANTS boot boot-variant input input-variant audio audio-variant)
file(READ "${TWX_PROJECT_ROOT}/tests/fixtures/PROVENANCE.md" TWX_PROVENANCE)
file(SHA256 "${TWX_PROJECT_ROOT}/tests/fixtures/diagnostic_recipe.c"
  TWX_RECIPE_SOURCE_SHA256)
file(SHA256 "${TWX_PROJECT_ROOT}/tests/fixtures/diagnostic_expectations.h"
  TWX_EXPECTATIONS_SOURCE_SHA256)
file(SHA256 "${TWX_PROJECT_ROOT}/tests/perf/diagnostic_perf.c"
  TWX_RUNNER_SOURCE_SHA256)
file(SHA256 "${TWX_PROJECT_ROOT}/scripts/perf.cmake"
  TWX_PERF_DRIVER_SHA256)
file(SHA256 "${TWX_PROJECT_ROOT}/tests/CMakeLists.txt"
  TWX_TEST_CMAKE_SHA256)

string(FIND "${TWX_PROVENANCE}"
  "Current recipe source SHA-256: `${TWX_RECIPE_SOURCE_SHA256}`"
  TWX_RECIPE_PROVENANCE_POSITION)
string(FIND "${TWX_PROVENANCE}"
  "Current expectation source SHA-256: `${TWX_EXPECTATIONS_SOURCE_SHA256}`"
  TWX_EXPECTATION_PROVENANCE_POSITION)
if(TWX_RECIPE_PROVENANCE_POSITION EQUAL -1 OR
   TWX_EXPECTATION_PROVENANCE_POSITION EQUAL -1)
  message(FATAL_ERROR
    "HARNESS_FAILURE: live recipe/expectation source hashes differ from fixture provenance")
endif()

file(APPEND "${TWX_LOG}"
  "METADATA profile=NTSC_DIAGNOSTIC build=Release c_standard=C17 extensions=OFF\n"
  "SOURCE_SHA256 recipe=${TWX_RECIPE_SOURCE_SHA256} "
  "expectations=${TWX_EXPECTATIONS_SOURCE_SHA256} runner=${TWX_RUNNER_SOURCE_SHA256} "
  "perf_driver=${TWX_PERF_DRIVER_SHA256} test_cmake=${TWX_TEST_CMAKE_SHA256}\n")

foreach(TWX_VARIANT IN LISTS TWX_VARIANTS)
  set(TWX_FIXTURE_PATH "${TWX_FIXTURE_ROOT}/${TWX_VARIANT}.bin")
  execute_process(
    COMMAND "${TWX_RECIPE_EXE}" "${TWX_FIXTURE_PATH}" "${TWX_VARIANT}"
    RESULT_VARIABLE TWX_FIXTURE_RESULT
    OUTPUT_VARIABLE TWX_FIXTURE_OUTPUT
    ERROR_VARIABLE TWX_FIXTURE_ERROR
    TIMEOUT 10
  )
  twx_perf_require_result("fixture generation ${TWX_VARIANT}"
    "${TWX_FIXTURE_RESULT}" "${TWX_FIXTURE_OUTPUT}" "${TWX_FIXTURE_ERROR}")
  if(NOT EXISTS "${TWX_FIXTURE_PATH}" OR IS_SYMLINK "${TWX_FIXTURE_PATH}")
    message(FATAL_ERROR "HARNESS_FAILURE: generated ${TWX_VARIANT} fixture is missing")
  endif()
  file(SIZE "${TWX_FIXTURE_PATH}" TWX_FIXTURE_SIZE)
  if(NOT TWX_FIXTURE_SIZE EQUAL 4096)
    message(FATAL_ERROR "HARNESS_FAILURE: ${TWX_VARIANT} fixture is not exactly 4096 bytes")
  endif()
  file(SHA256 "${TWX_FIXTURE_PATH}" TWX_FIXTURE_SHA256)
  file(STRINGS "${TWX_PROJECT_ROOT}/tests/fixtures/PROVENANCE.md"
    TWX_PROVENANCE_ROW REGEX "^\\| ${TWX_VARIANT} \\|")
  string(REPLACE "|" ";" TWX_PROVENANCE_COLUMNS "${TWX_PROVENANCE_ROW}")
  list(LENGTH TWX_PROVENANCE_COLUMNS TWX_PROVENANCE_COLUMN_COUNT)
  if(NOT TWX_PROVENANCE_COLUMN_COUNT EQUAL 5)
    message(FATAL_ERROR "HARNESS_FAILURE: ${TWX_VARIANT} provenance row is malformed")
  endif()
  list(GET TWX_PROVENANCE_COLUMNS 3 TWX_EXPECTED_FIXTURE_SHA256)
  string(STRIP "${TWX_EXPECTED_FIXTURE_SHA256}" TWX_EXPECTED_FIXTURE_SHA256)
  string(LENGTH "${TWX_EXPECTED_FIXTURE_SHA256}" TWX_EXPECTED_HASH_LENGTH)
  if(NOT TWX_EXPECTED_FIXTURE_SHA256 MATCHES "^[0-9a-f]+$" OR
     NOT TWX_EXPECTED_HASH_LENGTH EQUAL 64)
    message(FATAL_ERROR "HARNESS_FAILURE: ${TWX_VARIANT} provenance hash is malformed")
  endif()
  if(NOT TWX_FIXTURE_SHA256 STREQUAL TWX_EXPECTED_FIXTURE_SHA256)
    message(FATAL_ERROR
      "HARNESS_FAILURE: generated ${TWX_VARIANT} bytes differ from their provenance identity")
  endif()
  file(APPEND "${TWX_LOG}"
    "FIXTURE name=${TWX_VARIANT} bytes=${TWX_FIXTURE_SIZE} sha256=${TWX_FIXTURE_SHA256}\n")
endforeach()

execute_process(
  COMMAND "${TWX_PERF_EXE}" --wrong-expectation "${TWX_FIXTURE_ROOT}"
  RESULT_VARIABLE TWX_CONTROL_RESULT
  OUTPUT_VARIABLE TWX_CONTROL_OUTPUT
  ERROR_VARIABLE TWX_CONTROL_ERROR
  TIMEOUT 10
)
file(APPEND "${TWX_LOG}"
  "\n--- wrong-expectation negative control ---\n"
  "${TWX_CONTROL_OUTPUT}${TWX_CONTROL_ERROR}\n")
string(FIND "${TWX_CONTROL_OUTPUT}${TWX_CONTROL_ERROR}" "ORACLE_MISMATCH"
  TWX_CONTROL_MISMATCH_POSITION)
string(FIND "${TWX_CONTROL_OUTPUT}${TWX_CONTROL_ERROR}" "PERF_REPORT"
  TWX_CONTROL_REPORT_POSITION)
if(NOT "${TWX_CONTROL_RESULT}" STREQUAL "3" OR
   TWX_CONTROL_MISMATCH_POSITION EQUAL -1 OR
   NOT TWX_CONTROL_REPORT_POSITION EQUAL -1)
  message(FATAL_ERROR
    "HARNESS_FAILURE: wrong expectation did not refuse a report before measurement")
endif()

execute_process(
  COMMAND "${TWX_PERF_EXE}" --run "${TWX_FIXTURE_ROOT}"
  RESULT_VARIABLE TWX_RUN_RESULT
  OUTPUT_VARIABLE TWX_RUN_OUTPUT
  ERROR_VARIABLE TWX_RUN_ERROR
  TIMEOUT ${TWX_TIMEOUT_SECONDS}
)
file(APPEND "${TWX_LOG}"
  "\n--- performance observations ---\n${TWX_RUN_OUTPUT}${TWX_RUN_ERROR}\n")
string(FIND "${TWX_RUN_OUTPUT}" "PERF_REPORT status=PASS" TWX_REPORT_POSITION)
if(NOT "${TWX_RUN_RESULT}" STREQUAL "0" OR TWX_REPORT_POSITION EQUAL -1)
  message(FATAL_ERROR
    "HARNESS_FAILURE: bounded semantic performance run failed; transcript retained at ${TWX_LOG}")
endif()

file(REAL_PATH "${TWX_WORK_ROOT}" TWX_WORK_ROOT_REAL)
set(TWX_RUN_PATH "${TWX_RUN_ROOT_REAL}")
cmake_path(IS_PREFIX TWX_RUN_PATH "${TWX_WORK_ROOT_REAL}" NORMALIZE
  TWX_WORK_WITHIN_RUN)
if(NOT TWX_WORK_WITHIN_RUN OR TWX_WORK_ROOT_REAL STREQUAL TWX_RUN_ROOT_REAL OR
   IS_SYMLINK "${TWX_WORK_ROOT}" OR IS_SYMLINK "${TWX_WORK_ROOT}/.twx-perf-work")
  message(FATAL_ERROR "HARNESS_FAILURE: performance cleanup target escaped marked run")
endif()
file(REAL_PATH "${TWX_WORK_ROOT}/.twx-perf-work" TWX_WORK_MARKER_REAL)
if(NOT TWX_WORK_MARKER_REAL STREQUAL "${TWX_WORK_ROOT_REAL}/.twx-perf-work")
  message(FATAL_ERROR "HARNESS_FAILURE: performance cleanup marker resolved unexpectedly")
endif()
file(READ "${TWX_WORK_MARKER_REAL}" TWX_WORK_OWNER)
string(STRIP "${TWX_WORK_OWNER}" TWX_WORK_OWNER)
if(NOT TWX_WORK_OWNER STREQUAL TWX_PERF_TOKEN)
  message(FATAL_ERROR "HARNESS_FAILURE: performance cleanup marker does not match run")
endif()
file(REMOVE_RECURSE "${TWX_WORK_ROOT_REAL}")

twx_perf_append("PERF_PASSED: report and raw transcript retained in build/performance-runs/${TWX_PERF_TOKEN}/performance.log")
