cmake_minimum_required(VERSION 3.21)

if(NOT DEFINED TWX_ENABLE_SDL3_HOST)
  set(TWX_ENABLE_SDL3_HOST OFF)
elseif(NOT "${TWX_ENABLE_SDL3_HOST}" MATCHES "^(ON|OFF)$")
  message(FATAL_ERROR "HOST_SELECTOR_INVALID: TWX_ENABLE_SDL3_HOST must be ON or OFF")
endif()
foreach(SELECTOR TWX_FULL_HOST TWX_HOST_FOCUSED_LANE TWX_CHECK_CONTROL
    TWX_CHECK_DOCUMENTATION_ONLY TWX_PERF_HANDOFF TWX_ENABLE_SANITIZERS)
  if(DEFINED ${SELECTOR})
    message(FATAL_ERROR "HOST_SELECTOR_INVALID: paired qualification owns mode and cannot use ${SELECTOR}")
  endif()
endforeach()

get_filename_component(TWX_PROJECT_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." REALPATH)
if(NOT DEFINED TWX_DASM_ARCHIVE OR "${TWX_DASM_ARCHIVE}" STREQUAL "")
  message(FATAL_ERROR
    "CONTENT_DASM_ARCHIVE_REQUIRED: regular and sanitizer qualification require the explicit verified local archive. Run: cmake -DTWX_DASM_ARCHIVE=<verified-local-dasm-2.20.18-archive> -P scripts/qualify.cmake")
endif()
get_filename_component(TWX_DASM_ARCHIVE "${TWX_DASM_ARCHIVE}" ABSOLUTE
  BASE_DIR "${TWX_PROJECT_ROOT}")
if(NOT EXISTS "${TWX_DASM_ARCHIVE}" OR
   IS_DIRECTORY "${TWX_DASM_ARCHIVE}" OR IS_SYMLINK "${TWX_DASM_ARCHIVE}")
  message(FATAL_ERROR
    "CONTENT_DASM_ARCHIVE_MISSING: provide the verified local archive using -DTWX_DASM_ARCHIVE=<path>; qualification never downloads it")
endif()
file(SHA256 "${TWX_DASM_ARCHIVE}" TWX_ACTUAL_DASM_ARCHIVE_SHA256)
if(NOT TWX_ACTUAL_DASM_ARCHIVE_SHA256 STREQUAL
    "7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1")
  message(FATAL_ERROR
    "CONTENT_DASM_ARCHIVE_HASH: qualification requires archive SHA-256 7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1")
endif()
set(TWX_PROJECT_BUILD_ROOT "${TWX_PROJECT_ROOT}/build")
if(IS_SYMLINK "${TWX_PROJECT_BUILD_ROOT}")
  message(FATAL_ERROR "HARNESS_FAILURE: project build directory is a symlink")
endif()
file(MAKE_DIRECTORY "${TWX_PROJECT_BUILD_ROOT}")
file(REAL_PATH "${TWX_PROJECT_BUILD_ROOT}" TWX_PROJECT_BUILD_ROOT_REAL)
if(NOT TWX_PROJECT_BUILD_ROOT_REAL STREQUAL "${TWX_PROJECT_ROOT}/build")
  message(FATAL_ERROR "HARNESS_FAILURE: project build directory resolved unexpectedly")
endif()

string(RANDOM LENGTH 24 ALPHABET 0123456789abcdef TWX_QUALIFY_TOKEN)
set(TWX_QUALIFY_ROOT
  "${TWX_PROJECT_BUILD_ROOT_REAL}/qualification-${TWX_QUALIFY_TOKEN}")
if(EXISTS "${TWX_QUALIFY_ROOT}" OR IS_SYMLINK "${TWX_QUALIFY_ROOT}")
  message(FATAL_ERROR "HARNESS_FAILURE: unique qualification directory already exists")
endif()
file(MAKE_DIRECTORY "${TWX_QUALIFY_ROOT}")
file(REAL_PATH "${TWX_QUALIFY_ROOT}" TWX_QUALIFY_ROOT_REAL)
set(TWX_BUILD_PARENT_PATH "${TWX_PROJECT_BUILD_ROOT_REAL}")
cmake_path(IS_PREFIX TWX_BUILD_PARENT_PATH
  "${TWX_QUALIFY_ROOT_REAL}" NORMALIZE TWX_QUALIFY_WITHIN_BUILD)
if(NOT TWX_QUALIFY_WITHIN_BUILD OR
   TWX_QUALIFY_ROOT_REAL STREQUAL TWX_PROJECT_BUILD_ROOT_REAL)
  message(FATAL_ERROR "HARNESS_FAILURE: qualification directory escaped the build root")
endif()
set(TWX_QUALIFY_OWNER_MARKER "${TWX_QUALIFY_ROOT_REAL}/.twx-qualification-owner")
file(WRITE "${TWX_QUALIFY_OWNER_MARKER}" "${TWX_QUALIFY_TOKEN}\n")

set(TWX_REGULAR_TIMEOUT 180)
set(TWX_SANITIZED_TIMEOUT 240)
function(twx_run_qualification LABEL SANITIZERS)
  if(LABEL STREQUAL "regular")
    set(TWX_MODE_TIMEOUT "${TWX_REGULAR_TIMEOUT}")
  elseif(LABEL STREQUAL "asan-ubsan")
    set(TWX_MODE_TIMEOUT "${TWX_SANITIZED_TIMEOUT}")
  else()
    message(FATAL_ERROR "HARNESS_FAILURE: unknown qualification mode ${LABEL}")
  endif()
  set(TWX_BUILD_PARENT "${TWX_QUALIFY_ROOT_REAL}/${LABEL}-builds")
  set(TWX_LOG "${TWX_QUALIFY_ROOT_REAL}/${LABEL}.log")
  message(STATUS "QUALIFICATION_BOUND: ${LABEL}=${TWX_MODE_TIMEOUT} seconds")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E time
      "${CMAKE_COMMAND}"
      "-DTWX_CHECK_BUILD_PARENT=${TWX_BUILD_PARENT}"
      "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
      "-DTWX_ENABLE_SANITIZERS=${SANITIZERS}"
      "-DTWX_ENABLE_SDL3_HOST=${TWX_ENABLE_SDL3_HOST}"
      -P "${TWX_PROJECT_ROOT}/scripts/check.cmake"
    RESULT_VARIABLE TWX_RESULT
    OUTPUT_VARIABLE TWX_OUTPUT
    ERROR_VARIABLE TWX_ERROR
    TIMEOUT ${TWX_MODE_TIMEOUT}
  )
  file(WRITE "${TWX_LOG}" "${TWX_OUTPUT}${TWX_ERROR}")
  message(STATUS "QUALIFICATION ${LABEL} log: build/qualification-${TWX_QUALIFY_TOKEN}/${LABEL}.log")
  message(STATUS "${TWX_OUTPUT}${TWX_ERROR}")
  if(NOT "${TWX_RESULT}" STREQUAL "0")
    message(FATAL_ERROR
      "QUALIFICATION_FAILED: ${LABEL} returned ${TWX_RESULT}; captured output is retained in ${TWX_LOG}")
  endif()
  if(TWX_ENABLE_SDL3_HOST)
    set(REQUIRED_MARKER "FULL_HOST_CHECK_PASSED")
  else()
    set(REQUIRED_MARKER "CHECK PASSED")
  endif()
  if(NOT "${TWX_OUTPUT}${TWX_ERROR}" MATCHES "-- ${REQUIRED_MARKER}[\r\n]")
    message(FATAL_ERROR "QUALIFICATION_MARKER_MISSING: ${LABEL} omitted ${REQUIRED_MARKER}")
  endif()
  message(STATUS "QUALIFICATION_PASSED: ${LABEL}")
endfunction()

function(twx_read_identity LABEL HEAD)
  file(READ "${TWX_QUALIFY_ROOT_REAL}/${LABEL}.log" TRANSCRIPT)
  string(REPLACE "\r\n" "\n" TRANSCRIPT "${TRANSCRIPT}")
  string(REPLACE ";" "\\;" TRANSCRIPT "${TRANSCRIPT}")
  string(REPLACE "\n" ";" LINES "${TRANSCRIPT}")
  set(BASE_COUNT 0)
  set(DIGEST_COUNT 0)
  set(FILE_COUNT 0)
  set(MANIFEST "")
  set(PREVIOUS "")
  foreach(LINE IN LISTS LINES)
    if(LINE MATCHES "SOURCE_BASE")
      if(NOT LINE MATCHES "^-- SOURCE_BASE: ([0-9a-f]+)$")
        message(FATAL_ERROR "QUALIFICATION_IDENTITY_INVALID: ${LABEL} malformed SOURCE_BASE")
      endif()
      set(BASE "${CMAKE_MATCH_1}")
      math(EXPR BASE_COUNT "${BASE_COUNT}+1")
    elseif(LINE MATCHES "SOURCE_FILE")
      if(NOT LINE MATCHES "^-- SOURCE_FILE: ([^;:]+) sha256=([0-9a-f]+)$")
        message(FATAL_ERROR "QUALIFICATION_IDENTITY_INVALID: ${LABEL} malformed SOURCE_FILE")
      endif()
      set(PATH_NAME "${CMAKE_MATCH_1}")
      set(FILE_HASH "${CMAKE_MATCH_2}")
      string(LENGTH "${FILE_HASH}" HASH_LENGTH)
      if(NOT HASH_LENGTH EQUAL 64 OR PATH_NAME MATCHES "(^/|(^|/)\\.\\.?(/|$)|\\\\)" OR
          (FILE_COUNT GREATER 0 AND NOT PREVIOUS STRLESS PATH_NAME))
        message(FATAL_ERROR "QUALIFICATION_IDENTITY_INVALID: ${LABEL} invalid hash, path or manifest order")
      endif()
      set(PREVIOUS "${PATH_NAME}")
      string(APPEND MANIFEST "${PATH_NAME}:${FILE_HASH}\n")
      math(EXPR FILE_COUNT "${FILE_COUNT}+1")
    elseif(LINE MATCHES "SOURCE_TREE_SHA256")
      if(NOT LINE MATCHES "^-- SOURCE_TREE_SHA256: ([0-9a-f]+)$")
        message(FATAL_ERROR "QUALIFICATION_IDENTITY_INVALID: ${LABEL} malformed SOURCE_TREE_SHA256")
      endif()
      set(DIGEST "${CMAKE_MATCH_1}")
      math(EXPR DIGEST_COUNT "${DIGEST_COUNT}+1")
    endif()
  endforeach()
  if(NOT BASE_COUNT EQUAL 1 OR NOT DIGEST_COUNT EQUAL 1 OR FILE_COUNT EQUAL 0)
    message(FATAL_ERROR "QUALIFICATION_IDENTITY_INVALID: ${LABEL} missing or repeated identity records")
  endif()
  if(NOT BASE STREQUAL HEAD)
    message(FATAL_ERROR "QUALIFICATION_IDENTITY_INVALID: ${LABEL} SOURCE_BASE does not match HEAD")
  endif()
  string(LENGTH "${DIGEST}" DIGEST_LENGTH)
  string(SHA256 CALCULATED "${MANIFEST}")
  if(NOT DIGEST_LENGTH EQUAL 64 OR NOT DIGEST STREQUAL CALCULATED)
    message(FATAL_ERROR "QUALIFICATION_IDENTITY_INVALID: ${LABEL} SOURCE_TREE_SHA256 mismatch")
  endif()
  set("${LABEL}_BASE" "${BASE}" PARENT_SCOPE)
  set("${LABEL}_MANIFEST" "${MANIFEST}" PARENT_SCOPE)
  set("${LABEL}_DIGEST" "${DIGEST}" PARENT_SCOPE)
  set("${LABEL}_COUNT" "${FILE_COUNT}" PARENT_SCOPE)
endfunction()

message(STATUS
  "QUALIFICATION_RUN: token=${TWX_QUALIFY_TOKEN}; regular=${TWX_REGULAR_TIMEOUT} asan-ubsan=${TWX_SANITIZED_TIMEOUT} seconds; regular then ASan+UBSan")
twx_run_qualification(regular OFF)
twx_run_qualification(asan-ubsan ON)
execute_process(COMMAND git -C "${TWX_PROJECT_ROOT}" rev-parse HEAD
  RESULT_VARIABLE TWX_HEAD_RESULT OUTPUT_VARIABLE TWX_HEAD
  ERROR_VARIABLE TWX_HEAD_ERROR OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT TWX_HEAD_RESULT STREQUAL "0" OR TWX_HEAD STREQUAL "")
  message(FATAL_ERROR "QUALIFICATION_IDENTITY_INVALID: cannot resolve HEAD: ${TWX_HEAD_ERROR}")
endif()
twx_read_identity(regular "${TWX_HEAD}")
twx_read_identity(asan-ubsan "${TWX_HEAD}")
if(NOT regular_BASE STREQUAL asan-ubsan_BASE OR
   NOT regular_MANIFEST STREQUAL asan-ubsan_MANIFEST OR
   NOT regular_DIGEST STREQUAL asan-ubsan_DIGEST)
  message(FATAL_ERROR "QUALIFICATION_IDENTITY_MISMATCH: mode source identities differ")
endif()
file(WRITE "${TWX_QUALIFY_ROOT_REAL}/accepted-regular-manifest.txt" "${regular_MANIFEST}")
message(STATUS "QUALIFICATION_IDENTITY_PASS: sha256=${regular_DIGEST} count=${regular_COUNT}; accepted manifest: build/qualification-${TWX_QUALIFY_TOKEN}/accepted-regular-manifest.txt")
message(STATUS
  "QUALIFICATION_PASSED: regular and ASan+UBSan canonical runs; transcripts retained in build/qualification-${TWX_QUALIFY_TOKEN}/")
