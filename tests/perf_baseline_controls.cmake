cmake_minimum_required(VERSION 3.21)

# Refusal controls for scripts/perf-baseline.cmake.
#
# Default mode runs only cases the preparer refuses before it looks for git, so
# the canonical check never depends on repository history. History mode
# (TWX_PERF_BASELINE_HISTORY=ON) needs a repository with history and adds the
# unknown-commit, blob-mismatch and tree-mismatch refusals plus one positive
# extraction.

foreach(_v TWX_PROJECT_ROOT TWX_PERF_BASELINE_SCRIPT TWX_PERF_BASELINE_CONTROL_ROOT)
  if(NOT DEFINED ${_v} OR "${${_v}}" STREQUAL "")
    message(FATAL_ERROR "PERF_BASELINE_CONTROL_ARGUMENT: ${_v} is required")
  endif()
endforeach()

file(REAL_PATH "${TWX_PROJECT_ROOT}/build" BUILD_REAL)
if(EXISTS "${TWX_PERF_BASELINE_CONTROL_ROOT}")
  message(FATAL_ERROR "PERF_BASELINE_CONTROL_ARGUMENT: control root must be new")
endif()
file(MAKE_DIRECTORY "${TWX_PERF_BASELINE_CONTROL_ROOT}")
file(REAL_PATH "${TWX_PERF_BASELINE_CONTROL_ROOT}" ROOT)
cmake_path(IS_PREFIX BUILD_REAL "${ROOT}" NORMALIZE ROOT_INSIDE)
if(NOT ROOT_INSIDE OR ROOT STREQUAL BUILD_REAL)
  message(FATAL_ERROR "PERF_BASELINE_CONTROL_ARGUMENT: control root must be inside build")
endif()

set(CASES 0)

# Run the preparer in a child process and require a refusal with CODE.
function(twx_case NAME CODE)
  cmake_parse_arguments(A "" "DEST" "ARGS" ${ARGN})
  set(_cmd "${CMAKE_COMMAND}" ${A_ARGS})
  if(DEFINED A_DEST)
    list(APPEND _cmd "-DTWX_BASELINE_DEST=${A_DEST}")
  endif()
  list(APPEND _cmd "-DTWX_PROJECT_ROOT=${TWX_PROJECT_ROOT}"
    -P "${TWX_PERF_BASELINE_SCRIPT}")
  execute_process(COMMAND ${_cmd}
    RESULT_VARIABLE _r OUTPUT_VARIABLE _o ERROR_VARIABLE _e TIMEOUT 60)
  if(_r STREQUAL "0")
    message(FATAL_ERROR "PERF_BASELINE_CONTROL_FAIL: ${NAME} was accepted")
  endif()
  if(NOT "${_o}${_e}" MATCHES "${CODE}")
    message(FATAL_ERROR
      "PERF_BASELINE_CONTROL_FAIL: ${NAME} did not report ${CODE}: ${_o}${_e}")
  endif()
  math(EXPR _n "${CASES} + 1")
  set(CASES ${_n} PARENT_SCOPE)
endfunction()

# 1-2. Malformed inputs.
twx_case(commit-not-hex PERF_BASELINE_COMMIT_INVALID
  ARGS "-DTWX_BASELINE_COMMIT=not-a-commit" DEST "${ROOT}/never-1")
twx_case(commit-too-short PERF_BASELINE_COMMIT_INVALID
  ARGS "-DTWX_BASELINE_COMMIT=abc12" DEST "${ROOT}/never-1b")
twx_case(blob-wrong-length PERF_BASELINE_BLOB_INVALID
  ARGS "-DTWX_BASELINE_BLOB=abc123" DEST "${ROOT}/never-2")
foreach(_n never-1 never-1b never-2)
  if(EXISTS "${ROOT}/${_n}")
    message(FATAL_ERROR "PERF_BASELINE_CONTROL_FAIL: ${_n} was created")
  endif()
endforeach()

# 3. Existing destination keeps its canary.
file(MAKE_DIRECTORY "${ROOT}/existing")
file(WRITE "${ROOT}/existing/canary" "keep\n")
twx_case(dest-exists PERF_BASELINE_DEST_EXISTS DEST "${ROOT}/existing")
file(READ "${ROOT}/existing/canary" _canary)
if(NOT _canary STREQUAL "keep\n" OR NOT EXISTS "${ROOT}/existing")
  message(FATAL_ERROR "PERF_BASELINE_CONTROL_FAIL: existing destination was modified")
endif()
file(GLOB _entries "${ROOT}/existing/*")
list(LENGTH _entries _entry_count)
if(NOT _entry_count EQUAL 1)
  message(FATAL_ERROR "PERF_BASELINE_CONTROL_FAIL: existing destination gained entries")
endif()

# 4. Symlink destination into the build directory.
file(MAKE_DIRECTORY "${ROOT}/link-target")
file(CREATE_LINK "${ROOT}/link-target" "${ROOT}/link-dest" SYMBOLIC)
twx_case(dest-symlink PERF_BASELINE_DEST_UNSAFE DEST "${ROOT}/link-dest")
file(GLOB _linked "${ROOT}/link-target/*")
if(_linked)
  message(FATAL_ERROR "PERF_BASELINE_CONTROL_FAIL: symlink target was written")
endif()

# 4b. Symlink among the ancestors.
file(CREATE_LINK "${ROOT}/link-target" "${ROOT}/link-parent" SYMBOLIC)
twx_case(ancestor-symlink PERF_BASELINE_DEST_UNSAFE
  DEST "${ROOT}/link-parent/child")
if(_linked OR EXISTS "${ROOT}/link-target/child")
  message(FATAL_ERROR "PERF_BASELINE_CONTROL_FAIL: ancestor symlink target was written")
endif()

# 5. Destination outside the build directory.
get_filename_component(OUTSIDE_PARENT "${TWX_PROJECT_ROOT}" DIRECTORY)
set(OUTSIDE "${OUTSIDE_PARENT}/twx-baseline-outside-never-created")
twx_case(dest-outside PERF_BASELINE_DEST_UNSAFE DEST "${OUTSIDE}")
if(EXISTS "${OUTSIDE}")
  message(FATAL_ERROR "PERF_BASELINE_CONTROL_FAIL: outside destination was created")
endif()

# 6. The build directory itself, and a dot-dot escape.
twx_case(dest-is-build PERF_BASELINE_DEST_UNSAFE DEST "${BUILD_REAL}")
twx_case(dest-dotdot PERF_BASELINE_DEST_UNSAFE
  DEST "${ROOT}/../../outside-dotdot")

if(NOT TWX_PERF_BASELINE_HISTORY)
  message(STATUS "PERF_BASELINE_CONTROLS_PASS cases=${CASES} mode=default")
  file(REMOVE_RECURSE "${ROOT}")
  return()
endif()

# History mode: requires a repository with the pinned commit.
find_program(GIT git)
if(NOT GIT)
  message(FATAL_ERROR "PERF_BASELINE_HISTORY_UNAVAILABLE: git not found")
endif()
set(PIN_COMMIT "92e06c2ca03fb5bfc500b5386a64f22996fb0f79")
set(PIN_BLOB "ff8d8922a91a19ecad4cc53259a8919626097572")
execute_process(COMMAND "${GIT}" -C "${TWX_PROJECT_ROOT}" cat-file -e "${PIN_COMMIT}^{commit}"
  RESULT_VARIABLE _have TIMEOUT 60 ERROR_QUIET OUTPUT_QUIET)
if(NOT _have STREQUAL "0")
  message(FATAL_ERROR
    "PERF_BASELINE_HISTORY_UNAVAILABLE: repository history lacks the pinned commit")
endif()
execute_process(COMMAND "${GIT}" -C "${TWX_PROJECT_ROOT}" rev-parse HEAD
  RESULT_VARIABLE _hr OUTPUT_VARIABLE HEAD_ID TIMEOUT 60)
string(STRIP "${HEAD_ID}" HEAD_ID)
execute_process(COMMAND "${GIT}" -C "${TWX_PROJECT_ROOT}" rev-parse "HEAD:src/cpu6507.c"
  OUTPUT_VARIABLE HEAD_BLOB TIMEOUT 60)
string(STRIP "${HEAD_BLOB}" HEAD_BLOB)

twx_case(commit-unknown PERF_BASELINE_COMMIT_UNKNOWN
  ARGS "-DTWX_BASELINE_COMMIT=0000000000000000000000000000000000000000"
  DEST "${ROOT}/h-unknown")
twx_case(blob-mismatch PERF_BASELINE_BLOB_MISMATCH
  ARGS "-DTWX_BASELINE_COMMIT=${PIN_COMMIT}"
       "-DTWX_BASELINE_BLOB=0000000000000000000000000000000000000000"
  DEST "${ROOT}/h-blob")
# Current tree's commit with its own blob, but the pre-banked expectation left ON.
twx_case(tree-mismatch PERF_BASELINE_TREE_MISMATCH
  ARGS "-DTWX_BASELINE_COMMIT=${HEAD_ID}" "-DTWX_BASELINE_BLOB=${HEAD_BLOB}"
  DEST "${ROOT}/h-tree")
foreach(_n h-unknown h-blob h-tree)
  if(EXISTS "${ROOT}/${_n}")
    message(FATAL_ERROR "PERF_BASELINE_CONTROL_FAIL: ${_n} left a destination behind")
  endif()
endforeach()

# Positive extraction.
set(POS "${ROOT}/h-positive")
execute_process(COMMAND "${CMAKE_COMMAND}" "-DTWX_BASELINE_DEST=${POS}"
  "-DTWX_PROJECT_ROOT=${TWX_PROJECT_ROOT}" -P "${TWX_PERF_BASELINE_SCRIPT}"
  RESULT_VARIABLE _r OUTPUT_VARIABLE _o ERROR_VARIABLE _e TIMEOUT 120)
if(NOT _r STREQUAL "0" OR NOT "${_o}${_e}" MATCHES "PERF_BASELINE_READY: ${POS}/tree")
  message(FATAL_ERROR "PERF_BASELINE_CONTROL_FAIL: positive extraction failed: ${_o}${_e}")
endif()
execute_process(COMMAND "${GIT}" hash-object "${POS}/tree/src/cpu6507.c"
  OUTPUT_VARIABLE _hash TIMEOUT 60)
string(STRIP "${_hash}" _hash)
if(NOT _hash STREQUAL PIN_BLOB)
  message(FATAL_ERROR "PERF_BASELINE_CONTROL_FAIL: extracted blob ${_hash}")
endif()
include("${POS}/baseline-identity.cmake")
if(NOT TWX_BASELINE_COMMIT STREQUAL PIN_COMMIT OR NOT TWX_BASELINE_BLOB STREQUAL PIN_BLOB)
  message(FATAL_ERROR "PERF_BASELINE_CONTROL_FAIL: identity file differs from pin")
endif()
math(EXPR CASES "${CASES} + 1")
file(REMOVE_RECURSE "${ROOT}")
message(STATUS "PERF_BASELINE_CONTROLS_PASS cases=${CASES} mode=history")
