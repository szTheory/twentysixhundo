cmake_minimum_required(VERSION 3.21)

# Phase 41 out-of-band private title replay driver.
#
# Private mode runs the owner-supplied title through the adapter-shape harness
# and requires a path-free receipt. Synthetic mode proves the whole driver path
# from authored images, so the contract is verified with no private content.
#
# Every failure is a fixed literal: the fixture directory, an image digest and
# a cartridge byte are never interpolated into a diagnostic.

if(DEFINED TWX_TITLE_SYNTHETIC AND TWX_TITLE_SYNTHETIC)
  if(NOT DEFINED TWX_TITLE_REPLAY_EXE OR "${TWX_TITLE_REPLAY_EXE}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: TWX_TITLE_REPLAY_EXE is required")
  endif()
  if(NOT DEFINED TWX_DIAGNOSTIC_RECIPE OR "${TWX_DIAGNOSTIC_RECIPE}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: TWX_DIAGNOSTIC_RECIPE is required")
  endif()
  if(NOT DEFINED TWX_TITLE_SYNTHETIC_DIR OR "${TWX_TITLE_SYNTHETIC_DIR}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: TWX_TITLE_SYNTHETIC_DIR is required")
  endif()

  get_filename_component(TWX_EXE "${TWX_TITLE_REPLAY_EXE}" ABSOLUTE)
  get_filename_component(TWX_RECIPE "${TWX_DIAGNOSTIC_RECIPE}" ABSOLUTE)
  get_filename_component(TWX_SYNTHETIC "${TWX_TITLE_SYNTHETIC_DIR}" ABSOLUTE)
  foreach(TWX_TOOL IN ITEMS "${TWX_EXE}" "${TWX_RECIPE}")
    if(NOT EXISTS "${TWX_TOOL}" OR IS_DIRECTORY "${TWX_TOOL}" OR IS_SYMLINK "${TWX_TOOL}")
      message(FATAL_ERROR "HARNESS_FAILURE: an explicit harness executable is missing or unsafe")
    endif()
  endforeach()

  # The synthetic work directory is a scratch path this script owns under the
  # project build tree. A caller-supplied path is validated with the same
  # discipline as scripts/perf.cmake before any recursive delete: symlinks are
  # refused, the resolved path must be a strict descendant of build/, and a
  # pre-existing non-empty directory must carry this script's marker. Without
  # this, `-DTWX_TITLE_SYNTHETIC_DIR=.` would delete the source tree.
  get_filename_component(TWX_PROJECT_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." REALPATH)
  set(TWX_BUILD_ROOT "${TWX_PROJECT_ROOT}/build")
  if(IS_SYMLINK "${TWX_BUILD_ROOT}")
    message(FATAL_ERROR "HARNESS_FAILURE: the build root is a symlink")
  endif()
  file(MAKE_DIRECTORY "${TWX_BUILD_ROOT}")
  file(REAL_PATH "${TWX_BUILD_ROOT}" TWX_BUILD_ROOT_REAL)
  if(IS_SYMLINK "${TWX_SYNTHETIC}")
    message(FATAL_ERROR "HARNESS_FAILURE: the synthetic directory is a symlink")
  endif()
  file(MAKE_DIRECTORY "${TWX_SYNTHETIC}")
  file(REAL_PATH "${TWX_SYNTHETIC}" TWX_SYNTHETIC_REAL)
  set(TWX_BUILD_ROOT_PATH "${TWX_BUILD_ROOT_REAL}")
  cmake_path(IS_PREFIX TWX_BUILD_ROOT_PATH "${TWX_SYNTHETIC_REAL}" NORMALIZE
    TWX_SYNTHETIC_WITHIN_BUILD)
  if(NOT TWX_SYNTHETIC_WITHIN_BUILD OR
     TWX_SYNTHETIC_REAL STREQUAL TWX_BUILD_ROOT_REAL)
    message(FATAL_ERROR
      "HARNESS_FAILURE: the synthetic directory is not a build-tree scratch path")
  endif()
  set(TWX_SYNTHETIC_MARKER "${TWX_SYNTHETIC_REAL}/.twx-title-synthetic")
  file(GLOB TWX_SYNTHETIC_ENTRIES
    "${TWX_SYNTHETIC_REAL}/*" "${TWX_SYNTHETIC_REAL}/.*")
  list(FILTER TWX_SYNTHETIC_ENTRIES EXCLUDE REGEX "/\\.\\.?$")
  if(TWX_SYNTHETIC_ENTRIES AND NOT EXISTS "${TWX_SYNTHETIC_MARKER}")
    message(FATAL_ERROR
      "HARNESS_FAILURE: the synthetic directory is not owned by this script")
  endif()
  set(TWX_SYNTHETIC "${TWX_SYNTHETIC_REAL}")
  file(REMOVE_RECURSE "${TWX_SYNTHETIC_REAL}")
  file(MAKE_DIRECTORY "${TWX_SYNTHETIC_REAL}")
  file(WRITE "${TWX_SYNTHETIC_MARKER}" "twx-title-synthetic\n")

  foreach(TWX_GUEST IN ITEMS frame-probe frame-stall)
    execute_process(
      COMMAND "${TWX_RECIPE}" "${TWX_SYNTHETIC}/${TWX_GUEST}.a26" "${TWX_GUEST}"
      TIMEOUT 60
      RESULT_VARIABLE TWX_RECIPE_RESULT
      OUTPUT_VARIABLE TWX_RECIPE_OUTPUT
      ERROR_VARIABLE TWX_RECIPE_ERROR
    )
    if(NOT "${TWX_RECIPE_RESULT}" STREQUAL "0")
      message(FATAL_ERROR "HARNESS_FAILURE: a synthetic guest image could not be authored")
    endif()
  endforeach()

  function(twx_title_write_synthetic_manifest GUEST)
    file(SHA256 "${TWX_SYNTHETIC}/${GUEST}.a26" TWX_GUEST_SHA256)
    file(SIZE "${TWX_SYNTHETIC}/${GUEST}.a26" TWX_GUEST_SIZE)
    file(WRITE "${TWX_SYNTHETIC}/${GUEST}.manifest"
      "title=${GUEST}\n"
      "mapper=unbanked-4k\n"
      "image=${GUEST}.a26\n"
      "extent=${TWX_GUEST_SIZE}\n"
      "sha256=${TWX_GUEST_SHA256}\n"
      "chunk=228\n"
      "call_cap=400\n"
    )
  endfunction()

  function(twx_title_expect_synthetic_receipt GUEST STOP CLASSIFICATION)
    execute_process(
      COMMAND "${TWX_EXE}" --fixture-dir "${TWX_SYNTHETIC}" --title "${GUEST}"
              --receipt "${TWX_SYNTHETIC}/${GUEST}.receipt"
      TIMEOUT 120
      RESULT_VARIABLE TWX_REPLAY_RESULT
      OUTPUT_VARIABLE TWX_REPLAY_OUTPUT
      ERROR_VARIABLE TWX_REPLAY_ERROR
    )
    if(NOT "${TWX_REPLAY_RESULT}" STREQUAL "0")
      message(FATAL_ERROR "HARNESS_FAILURE: the synthetic title replay refused")
    endif()
    if(NOT TWX_REPLAY_OUTPUT MATCHES "TITLE_REPLAY_RECEIPT:")
      message(FATAL_ERROR "HARNESS_FAILURE: the synthetic title replay wrote no receipt")
    endif()
    file(READ "${TWX_SYNTHETIC}/${GUEST}.receipt" TWX_RECEIPT_TEXT)
    if(NOT TWX_RECEIPT_TEXT MATCHES "stop=${STOP}")
      message(FATAL_ERROR "HARNESS_FAILURE: the synthetic replay stop differs")
    endif()
    if(NOT TWX_RECEIPT_TEXT MATCHES "classification=${CLASSIFICATION}")
      message(FATAL_ERROR "HARNESS_FAILURE: the synthetic replay classification differs")
    endif()
  endfunction()

  twx_title_write_synthetic_manifest(frame-probe)
  twx_title_write_synthetic_manifest(frame-stall)

  # frame-probe syncs every frame, so its call ends at a boundary and the run
  # reaches the call cap with no silent-loop classification. frame-stall never
  # writes VSYNC, so the real presentation refuses it and the retained PC tail
  # is a hardware wait.
  twx_title_expect_synthetic_receipt(frame-probe "call_cap" "n/a")
  twx_title_expect_synthetic_receipt(frame-stall "presentation_refused" "wait")

  message(STATUS "TITLE_REPLAY_SYNTHETIC_PASS")
else()
  if(NOT DEFINED TWX_TITLE_REPLAY_EXE OR "${TWX_TITLE_REPLAY_EXE}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: TWX_TITLE_REPLAY_EXE is required")
  endif()
  if(NOT DEFINED TWX_TITLE_FIXTURE_DIR OR "${TWX_TITLE_FIXTURE_DIR}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: TWX_TITLE_FIXTURE_DIR is required")
  endif()
  if(NOT DEFINED TWX_TITLE OR "${TWX_TITLE}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: TWX_TITLE is required")
  endif()
  if(NOT DEFINED TWX_TITLE_RECEIPT OR "${TWX_TITLE_RECEIPT}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: TWX_TITLE_RECEIPT is required")
  endif()

  get_filename_component(TWX_EXE "${TWX_TITLE_REPLAY_EXE}" ABSOLUTE)
  get_filename_component(TWX_FIXTURES "${TWX_TITLE_FIXTURE_DIR}" ABSOLUTE)
  get_filename_component(TWX_RECEIPT "${TWX_TITLE_RECEIPT}" ABSOLUTE)
  if(NOT EXISTS "${TWX_EXE}" OR IS_DIRECTORY "${TWX_EXE}" OR IS_SYMLINK "${TWX_EXE}")
    message(FATAL_ERROR "HARNESS_FAILURE: TWX_TITLE_REPLAY_EXE is missing or unsafe")
  endif()
  if(NOT IS_DIRECTORY "${TWX_FIXTURES}" OR IS_SYMLINK "${TWX_FIXTURES}")
    message(FATAL_ERROR "HARNESS_FAILURE: TWX_TITLE_FIXTURE_DIR is missing or a symlink")
  endif()

  # The hold discriminator is optional: when TWX_TITLE_HOLD is unset the
  # manifest schedule is used unchanged.
  set(TWX_REPLAY_ARGS --fixture-dir "${TWX_FIXTURES}" --title "${TWX_TITLE}"
      --receipt "${TWX_RECEIPT}")
  if(DEFINED TWX_TITLE_HOLD AND NOT "${TWX_TITLE_HOLD}" STREQUAL "")
    list(APPEND TWX_REPLAY_ARGS --hold "${TWX_TITLE_HOLD}")
  endif()

  execute_process(
    COMMAND "${TWX_EXE}" ${TWX_REPLAY_ARGS}
    TIMEOUT 600
    RESULT_VARIABLE TWX_REPLAY_RESULT
    OUTPUT_VARIABLE TWX_REPLAY_OUTPUT
    ERROR_VARIABLE TWX_REPLAY_ERROR
  )
  if(NOT "${TWX_REPLAY_RESULT}" STREQUAL "0")
    message(FATAL_ERROR "HARNESS_FAILURE: the private title replay refused")
  endif()
  if(NOT TWX_REPLAY_OUTPUT MATCHES "TITLE_REPLAY_RECEIPT:")
    message(FATAL_ERROR "HARNESS_FAILURE: the private title replay wrote no receipt")
  endif()
  message(STATUS "TITLE_REPLAY_PASS: title=${TWX_TITLE}")
endif()
