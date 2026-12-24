# Textual guard for profile/board orthogonality (Phase 57).
#
#   cmake -DTWX_SRC_DIR=<project>/src \
#         [-DTWX_PROFILE_SOURCE=<project>/src/profile.c] \
#         [-DTWX_PROFILE_BOARD_CONTROL=cartridge-profile|profile-board|all] \
#         [-DTWX_PROFILE_BOARD_WORK_DIR=<scratch directory>] \
#         -P tests/profile_board_orthogonality.cmake
#
# The profile axis and the cartridge-board axis are independent: a profile
# identity must never appear in a `src/cartridge_*.c` source, and a cartridge
# board identity must never appear in the profile module. The scan matches
# identifier prefixes (`TWX_PROFILE_`/`twx_profile_` and `TWX_CART_`/
# `twx_cartridge_`), not the bare English words, so a prose comment such as
# "cartridge board is selected separately by load_cartridge" cannot trip it.
#
# `TWX_PROFILE_SOURCE` defaults to `${TWX_SRC_DIR}/profile.c`; it is never a
# cwd-relative path. The guard fails closed on a missing source or an empty
# cartridge glob. Each failure is `CODE: detail` with the code first and no
# private path. The control variable substitutes a violating input in scratch
# space and requires this guard's own scan to reject it; a control that still
# passes is reported as vacuous.
cmake_minimum_required(VERSION 3.21)

set(BOARD_PROFILE_TOKENS "TWX_PROFILE_" "twx_profile_")
set(BOARD_CARTRIDGE_TOKENS "TWX_CART_" "twx_cartridge_")

function(board_fail CODE DETAIL)
  message(FATAL_ERROR "${CODE}: ${DETAIL}")
endfunction()

# Return the token families present in TEXT as a `;`-joined list (empty when
# none). The scan is identifier-prefix based.
function(board_scan_tokens TEXT TOKENS OUT_HITS)
  set(_hits "")
  foreach(_token IN LISTS TOKENS)
    string(FIND "${TEXT}" "${_token}" _at)
    if(NOT _at EQUAL -1)
      list(APPEND _hits "${_token}")
    endif()
  endforeach()
  set(${OUT_HITS} "${_hits}" PARENT_SCOPE)
endfunction()

# Scan every `cartridge_*.c` under SRC_DIR for profile tokens. Sets the joined
# hit list and the number of cartridge files scanned.
function(board_scan_cartridges SRC_DIR OUT_HITS OUT_COUNT)
  file(GLOB _cartridges "${SRC_DIR}/cartridge_*.c")
  list(LENGTH _cartridges _count)
  set(_hits "")
  foreach(_path IN LISTS _cartridges)
    get_filename_component(_basename "${_path}" NAME)
    file(READ "${_path}" _text)
    board_scan_tokens("${_text}" "${BOARD_PROFILE_TOKENS}" _found)
    foreach(_token IN LISTS _found)
      list(APPEND _hits "${_basename}:${_token}")
    endforeach()
  endforeach()
  set(${OUT_HITS} "${_hits}" PARENT_SCOPE)
  set(${OUT_COUNT} "${_count}" PARENT_SCOPE)
endfunction()

# Scan the profile source for cartridge-board tokens.
function(board_scan_profile PROFILE_PATH OUT_HITS)
  file(READ "${PROFILE_PATH}" _text)
  board_scan_tokens("${_text}" "${BOARD_CARTRIDGE_TOKENS}" _found)
  get_filename_component(_basename "${PROFILE_PATH}" NAME)
  set(_hits "")
  foreach(_token IN LISTS _found)
    list(APPEND _hits "${_basename}:${_token}")
  endforeach()
  set(${OUT_HITS} "${_hits}" PARENT_SCOPE)
endfunction()

if(NOT DEFINED TWX_SRC_DIR OR "${TWX_SRC_DIR}" STREQUAL "")
  board_fail(PROFILE_BOARD_ORTHOGONALITY_INPUT "TWX_SRC_DIR is required")
endif()
if(NOT EXISTS "${TWX_SRC_DIR}")
  board_fail(PROFILE_BOARD_ORTHOGONALITY_INPUT "TWX_SRC_DIR does not exist")
endif()
if(DEFINED TWX_PROFILE_SOURCE AND NOT "${TWX_PROFILE_SOURCE}" STREQUAL "")
  set(BOARD_PROFILE_SOURCE "${TWX_PROFILE_SOURCE}")
else()
  set(BOARD_PROFILE_SOURCE "${TWX_SRC_DIR}/profile.c")
endif()
if(NOT EXISTS "${BOARD_PROFILE_SOURCE}")
  board_fail(PROFILE_BOARD_ORTHOGONALITY_INPUT "the profile source does not exist")
endif()

# Scratch space for the control files. A given directory wins; otherwise the
# build directory is used, except in `cmake -P` mode from the source tree,
# where the build directory would be the source tree and a system temporary
# directory is used instead. This lane never writes inside the source tree.
set(BOARD_WORK_DIR_CREATED FALSE)
if(DEFINED TWX_PROFILE_BOARD_WORK_DIR AND
   NOT "${TWX_PROFILE_BOARD_WORK_DIR}" STREQUAL "")
  set(BOARD_WORK_DIR "${TWX_PROFILE_BOARD_WORK_DIR}")
elseif(NOT "${CMAKE_BINARY_DIR}" STREQUAL "${CMAKE_CURRENT_SOURCE_DIR}")
  set(BOARD_WORK_DIR "${CMAKE_BINARY_DIR}")
else()
  if(DEFINED ENV{TMPDIR} AND NOT "$ENV{TMPDIR}" STREQUAL "")
    set(_tmp_base "$ENV{TMPDIR}")
  else()
    set(_tmp_base "/tmp/")
  endif()
  string(RANDOM LENGTH 8 _suffix)
  set(BOARD_WORK_DIR "${_tmp_base}twx-profile-board-${_suffix}")
endif()

if(DEFINED TWX_PROFILE_BOARD_CONTROL AND
   NOT "${TWX_PROFILE_BOARD_CONTROL}" STREQUAL "")
  if("${TWX_PROFILE_BOARD_CONTROL}" STREQUAL "all")
    set(_modes cartridge-profile profile-board)
  elseif("${TWX_PROFILE_BOARD_CONTROL}" STREQUAL "cartridge-profile" OR
         "${TWX_PROFILE_BOARD_CONTROL}" STREQUAL "profile-board")
    set(_modes "${TWX_PROFILE_BOARD_CONTROL}")
  else()
    board_fail(PROFILE_BOARD_ORTHOGONALITY_INPUT
      "unknown TWX_PROFILE_BOARD_CONTROL ${TWX_PROFILE_BOARD_CONTROL}")
  endif()

  if(NOT EXISTS "${BOARD_WORK_DIR}")
    file(MAKE_DIRECTORY "${BOARD_WORK_DIR}")
    set(BOARD_WORK_DIR_CREATED TRUE)
  endif()

  foreach(_mode IN LISTS _modes)
    if("${_mode}" STREQUAL "cartridge-profile")
      # A profile identity token planted in a synthetic cartridge source must
      # be rejected by the guard's own cartridge scan.
      set(_case_dir "${BOARD_WORK_DIR}/control-cartridge-profile")
      file(MAKE_DIRECTORY "${_case_dir}")
      file(WRITE "${_case_dir}/cartridge_planted.c"
        "static unsigned planted_profile(void)\n{\n    return TWX_PROFILE_NTSC_COLOR;\n}\n")
      board_scan_cartridges("${_case_dir}" _hits _count)
      if(_count EQUAL 0)
        board_fail(PROFILE_BOARD_ORTHOGONALITY_CONTROL_VACUOUS
          "the synthetic cartridge source was not scanned")
      endif()
      if(_hits STREQUAL "")
        board_fail(PROFILE_BOARD_ORTHOGONALITY_CONTROL_VACUOUS
          "the planted profile token in a cartridge source was not detected")
      endif()
    elseif("${_mode}" STREQUAL "profile-board")
      # A cartridge-board token planted in a synthetic profile source must be
      # rejected by the guard's own profile scan.
      set(_case_dir "${BOARD_WORK_DIR}/control-profile-board")
      file(MAKE_DIRECTORY "${_case_dir}")
      file(WRITE "${_case_dir}/profile.c"
        "static const void *planted_board(void)\n{\n    return (const void *)twx_cartridge_board_find;\n}\n")
      board_scan_profile("${_case_dir}/profile.c" _hits)
      if(_hits STREQUAL "")
        board_fail(PROFILE_BOARD_ORTHOGONALITY_CONTROL_VACUOUS
          "the planted board token in the profile source was not detected")
      endif()
    endif()
  endforeach()

  if(BOARD_WORK_DIR_CREATED)
    file(REMOVE_RECURSE "${BOARD_WORK_DIR}")
  endif()
  message(STATUS "PROFILE_BOARD_ORTHOGONALITY_CONTROLS_PASS: modes=2")
  return()
endif()

board_scan_cartridges("${TWX_SRC_DIR}" BOARD_CARTRIDGE_HITS BOARD_CARTRIDGE_COUNT)
if(BOARD_CARTRIDGE_COUNT EQUAL 0)
  board_fail(PROFILE_BOARD_ORTHOGONALITY_INPUT
    "no src/cartridge_*.c file under the scan root")
endif()
if(NOT BOARD_CARTRIDGE_HITS STREQUAL "")
  string(REPLACE ";" ", " _hits_text "${BOARD_CARTRIDGE_HITS}")
  board_fail(PROFILE_BOARD_ORTHOGONALITY_PROFILE_IN_CARTRIDGE
    "a profile token appears in a cartridge source: ${_hits_text}")
endif()

board_scan_profile("${BOARD_PROFILE_SOURCE}" BOARD_PROFILE_HITS)
if(NOT BOARD_PROFILE_HITS STREQUAL "")
  string(REPLACE ";" ", " _hits_text "${BOARD_PROFILE_HITS}")
  board_fail(PROFILE_BOARD_ORTHOGONALITY_BOARD_IN_PROFILE
    "a cartridge-board token appears in the profile source: ${_hits_text}")
endif()

message(STATUS
  "PROFILE_BOARD_ORTHOGONALITY_PASS: cartridge_files=${BOARD_CARTRIDGE_COUNT} profile_files=1")
