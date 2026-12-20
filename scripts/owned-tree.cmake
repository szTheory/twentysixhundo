# Phase 45 SWEEP-03 owned-tree cleanup.
#
# This is the same containment discipline scripts/check.cmake uses: the target
# must be a real directory (never a symlink), its resolved path must be a
# strict descendant of the expected parent, the owner marker must be the
# canonical `.twx-check-owner` inside the target, and the marker token must
# match the token the caller wrote. Only then is the tree removed recursively.
#
# Every failure is a fixed literal: no path is interpolated into a diagnostic.

function(twx_remove_owned_tree TARGET_DIR EXPECTED_PARENT OWNER_MARKER EXPECTED_TOKEN)
  if(NOT IS_DIRECTORY "${TARGET_DIR}" OR IS_SYMLINK "${TARGET_DIR}")
    message(FATAL_ERROR "HARNESS_FAILURE: owned cleanup target is missing or is a symlink")
  endif()
  if(NOT EXISTS "${OWNER_MARKER}" OR IS_SYMLINK "${OWNER_MARKER}")
    message(FATAL_ERROR "HARNESS_FAILURE: owned cleanup marker is missing or is a symlink")
  endif()

  file(REAL_PATH "${TARGET_DIR}" TWX_CLEANUP_TARGET_REAL)
  file(REAL_PATH "${EXPECTED_PARENT}" TWX_CLEANUP_PARENT_REAL)
  file(REAL_PATH "${OWNER_MARKER}" TWX_CLEANUP_MARKER_REAL)
  set(TWX_CLEANUP_PARENT_PATH "${TWX_CLEANUP_PARENT_REAL}")
  cmake_path(IS_PREFIX TWX_CLEANUP_PARENT_PATH
    "${TWX_CLEANUP_TARGET_REAL}" NORMALIZE TWX_CLEANUP_TARGET_IS_CHILD)
  if(NOT TWX_CLEANUP_TARGET_IS_CHILD OR
     TWX_CLEANUP_TARGET_REAL STREQUAL TWX_CLEANUP_PARENT_REAL OR
     NOT TWX_CLEANUP_MARKER_REAL STREQUAL
       "${TWX_CLEANUP_TARGET_REAL}/.twx-check-owner")
    message(FATAL_ERROR "HARNESS_FAILURE: cleanup target escaped its marked task root")
  endif()

  file(READ "${TWX_CLEANUP_MARKER_REAL}" TWX_CLEANUP_OWNER)
  string(STRIP "${TWX_CLEANUP_OWNER}" TWX_CLEANUP_OWNER)
  if(NOT "${TWX_CLEANUP_OWNER}" STREQUAL "${EXPECTED_TOKEN}")
    message(FATAL_ERROR "HARNESS_FAILURE: cleanup ownership token does not match")
  endif()
  file(REMOVE_RECURSE "${TWX_CLEANUP_TARGET_REAL}")
endfunction()
