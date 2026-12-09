cmake_minimum_required(VERSION 3.21)

# Prepare the unmodified v0.2 core tree for before/after performance runs.
#
#   cmake -P scripts/perf-baseline.cmake
#
# The tree is extracted with `git archive` from the local object database into
# a new directory under the ignored build directory. No network is used.
# Inputs (all optional):
#   TWX_BASELINE_COMMIT   7..40 lowercase hex digits (default: pinned v0.2 commit)
#   TWX_BASELINE_BLOB     expected blob id of src/cpu6507.c at that commit
#   TWX_BASELINE_DEST     new directory under the build directory
#   TWX_BASELINE_EXPECT_PREBANKED  ON (default) requires a tree without the
#                                  F8 board enumerator
# Every refusal prints a PERF_BASELINE_* diagnostic and removes nothing it
# does not own.

get_filename_component(TWX_BASELINE_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." REALPATH)

if(NOT DEFINED TWX_BASELINE_COMMIT)
  set(TWX_BASELINE_COMMIT "92e06c2ca03fb5bfc500b5386a64f22996fb0f79")
endif()
if(NOT DEFINED TWX_BASELINE_BLOB)
  set(TWX_BASELINE_BLOB "ff8d8922a91a19ecad4cc53259a8919626097572")
endif()
if(NOT DEFINED TWX_BASELINE_EXPECT_PREBANKED)
  set(TWX_BASELINE_EXPECT_PREBANKED ON)
endif()

# 1. Input validation (no git, no filesystem writes).
string(LENGTH "${TWX_BASELINE_COMMIT}" _commit_len)
if(NOT TWX_BASELINE_COMMIT MATCHES "^[0-9a-f]+$" OR
   _commit_len GREATER 40 OR _commit_len LESS 7)
  message(FATAL_ERROR
    "PERF_BASELINE_COMMIT_INVALID: commit must be 7 to 40 lowercase hex digits")
endif()
string(LENGTH "${TWX_BASELINE_BLOB}" _blob_len)
if(NOT TWX_BASELINE_BLOB MATCHES "^[0-9a-f]+$" OR NOT _blob_len EQUAL 40)
  message(FATAL_ERROR
    "PERF_BASELINE_BLOB_INVALID: blob must be exactly 40 lowercase hex digits")
endif()

# 2. Destination containment (no git).
set(_build "${TWX_BASELINE_ROOT}/build")
if(IS_SYMLINK "${_build}" OR NOT IS_DIRECTORY "${_build}")
  message(FATAL_ERROR "PERF_BASELINE_DEST_UNSAFE: build directory missing or a symlink")
endif()
file(REAL_PATH "${_build}" _build_real)

string(RANDOM LENGTH 24 ALPHABET 0123456789abcdef _token)
if(NOT DEFINED TWX_BASELINE_DEST OR TWX_BASELINE_DEST STREQUAL "")
  set(TWX_BASELINE_DEST "${_build_real}/perf-baseline/${_token}")
endif()
if(NOT IS_ABSOLUTE "${TWX_BASELINE_DEST}" OR
   TWX_BASELINE_DEST MATCHES "(^|/)\\.\\.(/|$)")
  message(FATAL_ERROR "PERF_BASELINE_DEST_UNSAFE: destination must be absolute without ..")
endif()
if(IS_SYMLINK "${TWX_BASELINE_DEST}")
  message(FATAL_ERROR "PERF_BASELINE_DEST_UNSAFE: destination is a symlink")
endif()
cmake_path(NORMAL_PATH TWX_BASELINE_DEST OUTPUT_VARIABLE _dest)
string(REGEX REPLACE "/+$" "" _dest "${_dest}")
# Component-wise containment, not a regex: a path is data, not a pattern.
cmake_path(IS_PREFIX _build_real "${_dest}" NORMALIZE _dest_inside)
if(NOT _dest_inside OR _dest STREQUAL _build_real)
  message(FATAL_ERROR
    "PERF_BASELINE_DEST_UNSAFE: destination must be a new descendant of the build directory")
endif()
# No symlink among the existing ancestors below the build directory.
set(_probe "${_dest}")
while(TRUE)
  get_filename_component(_probe "${_probe}" DIRECTORY)
  if(_probe STREQUAL _build_real OR _probe STREQUAL "" OR _probe STREQUAL "/")
    break()
  endif()
  if(IS_SYMLINK "${_probe}")
    message(FATAL_ERROR "PERF_BASELINE_DEST_UNSAFE: symlink among destination ancestors")
  endif()
endwhile()
if(EXISTS "${_dest}")
  message(FATAL_ERROR "PERF_BASELINE_DEST_EXISTS: destination already exists")
endif()
# The nearest existing ancestor must really resolve inside the build directory.
set(_anc "${_dest}")
while(NOT EXISTS "${_anc}")
  get_filename_component(_anc "${_anc}" DIRECTORY)
endwhile()
file(REAL_PATH "${_anc}" _anc_real)
cmake_path(IS_PREFIX _build_real "${_anc_real}" NORMALIZE _anc_inside)
if(NOT _anc_inside)
  message(FATAL_ERROR "PERF_BASELINE_DEST_UNSAFE: ancestor resolves outside the build directory")
endif()

# 3. Everything below needs git.
find_program(TWX_GIT git)
if(NOT TWX_GIT)
  message(FATAL_ERROR "PERF_BASELINE_GIT_MISSING: git not found")
endif()

function(twx_baseline_git OUTVAR)
  execute_process(COMMAND "${TWX_GIT}" -C "${TWX_BASELINE_ROOT}" ${ARGN}
    RESULT_VARIABLE _r OUTPUT_VARIABLE _o ERROR_VARIABLE _e TIMEOUT 60)
  string(STRIP "${_o}" _o)
  set(${OUTVAR} "${_o}" PARENT_SCOPE)
  set(${OUTVAR}_RESULT "${_r}" PARENT_SCOPE)
endfunction()

twx_baseline_git(_full rev-parse --verify "${TWX_BASELINE_COMMIT}^{commit}")
if(NOT _full_RESULT STREQUAL "0" OR NOT _full MATCHES "^[0-9a-f]+$")
  message(FATAL_ERROR "PERF_BASELINE_COMMIT_UNKNOWN: commit not found in local history")
endif()
if(_commit_len EQUAL 40)
  if(NOT _full STREQUAL TWX_BASELINE_COMMIT)
    message(FATAL_ERROR "PERF_BASELINE_COMMIT_UNKNOWN: resolved id differs from input")
  endif()
else()
  string(SUBSTRING "${_full}" 0 ${_commit_len} _prefix)
  if(NOT _prefix STREQUAL TWX_BASELINE_COMMIT)
    message(FATAL_ERROR "PERF_BASELINE_COMMIT_UNKNOWN: resolved id does not match abbreviation")
  endif()
endif()

twx_baseline_git(_blob rev-parse "${_full}:src/cpu6507.c")
if(NOT _blob_RESULT STREQUAL "0" OR NOT _blob STREQUAL TWX_BASELINE_BLOB)
  message(FATAL_ERROR
    "PERF_BASELINE_BLOB_MISMATCH: src/cpu6507.c is ${_blob}, expected ${TWX_BASELINE_BLOB}")
endif()
twx_baseline_git(_src_tree rev-parse "${_full}:src")
twx_baseline_git(_inc_tree rev-parse "${_full}:include")

# 4. Create, mark and extract. Cleanup only through the matching marker.
function(twx_baseline_cleanup)
  set(_marker "${_dest}/.twx-baseline-owner")
  if(EXISTS "${_marker}" AND NOT IS_SYMLINK "${_marker}")
    file(READ "${_marker}" _owner)
    file(REAL_PATH "${_dest}" _dest_real)
    cmake_path(IS_PREFIX _build_real "${_dest_real}" NORMALIZE _inside)
    if(_owner STREQUAL "${_token}\n" AND _inside AND NOT _dest_real STREQUAL _build_real)
      file(REMOVE_RECURSE "${_dest}")
    endif()
  endif()
endfunction()

function(twx_baseline_fail CODE TEXT)
  twx_baseline_cleanup()
  message(FATAL_ERROR "${CODE}: ${TEXT}")
endfunction()

file(MAKE_DIRECTORY "${_dest}")
file(WRITE "${_dest}/.twx-baseline-owner" "${_token}\n")

execute_process(
  COMMAND "${TWX_GIT}" -C "${TWX_BASELINE_ROOT}" archive --format=tar
    "--output=${_dest}/baseline.tar" "${_full}"
  RESULT_VARIABLE _r ERROR_VARIABLE _e TIMEOUT 60)
if(NOT _r STREQUAL "0")
  twx_baseline_fail(PERF_BASELINE_ARCHIVE_FAILED "git archive failed: ${_e}")
endif()
file(MAKE_DIRECTORY "${_dest}/tree")
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E tar xf "${_dest}/baseline.tar"
  WORKING_DIRECTORY "${_dest}/tree"
  RESULT_VARIABLE _r ERROR_VARIABLE _e TIMEOUT 60)
if(NOT _r STREQUAL "0")
  twx_baseline_fail(PERF_BASELINE_ARCHIVE_FAILED "extraction failed: ${_e}")
endif()

# 5. Verify the extraction.
execute_process(
  COMMAND "${TWX_GIT}" hash-object "${_dest}/tree/src/cpu6507.c"
  RESULT_VARIABLE _r OUTPUT_VARIABLE _hash TIMEOUT 60)
string(STRIP "${_hash}" _hash)
if(NOT _r STREQUAL "0" OR NOT _hash STREQUAL TWX_BASELINE_BLOB)
  twx_baseline_fail(PERF_BASELINE_TREE_MISMATCH
    "extracted src/cpu6507.c hashes to ${_hash}")
endif()
if(EXISTS "${_dest}/tree/.git")
  twx_baseline_fail(PERF_BASELINE_TREE_MISMATCH "extraction contains .git")
endif()
file(GLOB_RECURSE _all LIST_DIRECTORIES true "${_dest}/tree/*")
foreach(_entry IN LISTS _all)
  if(IS_SYMLINK "${_entry}")
    twx_baseline_fail(PERF_BASELINE_TREE_MISMATCH "extraction contains a symlink")
  endif()
endforeach()
set(_header "${_dest}/tree/include/twentysixhundo/twentysixhundo.h")
if(NOT EXISTS "${_header}")
  twx_baseline_fail(PERF_BASELINE_TREE_MISMATCH "public header missing")
endif()
file(READ "${_header}" _header_text)
if(TWX_BASELINE_EXPECT_PREBANKED AND
   _header_text MATCHES "TWX_CART_BANKED_F8_8K")
  twx_baseline_fail(PERF_BASELINE_TREE_MISMATCH
    "tree already contains the banked board enumerator")
endif()

file(WRITE "${_dest}/baseline-identity.cmake"
  "set(TWX_BASELINE_COMMIT \"${_full}\")\n"
  "set(TWX_BASELINE_BLOB \"${_blob}\")\n"
  "set(TWX_BASELINE_SRC_TREE \"${_src_tree}\")\n"
  "set(TWX_BASELINE_INCLUDE_TREE \"${_inc_tree}\")\n"
  "set(TWX_BASELINE_TREE \"${_dest}/tree\")\n")
message(STATUS "PERF_BASELINE_IDENTITY: commit=${_full} blob=${_blob} src=${_src_tree} include=${_inc_tree}")
message(STATUS "PERF_BASELINE_READY: ${_dest}/tree")
