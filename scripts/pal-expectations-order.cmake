cmake_minimum_required(VERSION 3.21)

# Commit-order guard for the frozen PAL diagnostic expectations.
#   -DTWX_PAL_DIAG_ROOT=<repository root>            (defaults to the script's parent)
#   -DTWX_PAL_DIAG_FIXTURE_DIR=<fixture directory>   (defaults to root/tests/fixtures/pal_diagnostic)
#
# Requirement PAL-GATE-05 says the expectations are frozen before the guest. A
# commit and a digest are the only mechanical form of that claim. The guard:
#
#   1. verifies the live expectations header against the pinned digest before
#      any history query, so a snapshot clone cannot skip the digest check;
#   2. refuses an empty or equal commit pair as non-evidence;
#   3. reports PAL_DIAGNOSTIC_ORDER_HISTORY_UNAVAILABLE, naming the missing
#      fact, when the work tree or either commit is absent, and still verifies
#      the pinned digests; it never passes silently;
#   4. re-derives each add-commit from git and refuses a lock value that does
#      not match, so a hand-written sha cannot satisfy the guard; and
#   5. requires the expectations add-commit to be an ancestor of the guest
#      add-commit.
#
# Success marker: PAL_DIAGNOSTIC_ORDER_OK. Failure codes: _INPUT, _DIGEST,
# _VIOLATION. Control modes (reversed, equal, missing, violation) run against a
# synthetic repository and each prove the guard refuses a substituted or
# misordered pair; a control that reports success is _CONTROL_VACUOUS.

if(NOT DEFINED TWX_PAL_DIAG_ROOT OR "${TWX_PAL_DIAG_ROOT}" STREQUAL "")
  get_filename_component(TWX_PAL_DIAG_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
endif()
get_filename_component(TWX_PAL_DIAG_ROOT "${TWX_PAL_DIAG_ROOT}" ABSOLUTE)
if(NOT DEFINED TWX_PAL_DIAG_FIXTURE_DIR OR "${TWX_PAL_DIAG_FIXTURE_DIR}" STREQUAL "")
  set(TWX_PAL_DIAG_FIXTURE_DIR "${TWX_PAL_DIAG_ROOT}/tests/fixtures/pal_diagnostic")
endif()
get_filename_component(TWX_PAL_DIAG_FIXTURE_DIR "${TWX_PAL_DIAG_FIXTURE_DIR}" ABSOLUTE)

set(TWX_PAL_ORDER_MANIFEST "${TWX_PAL_DIAG_FIXTURE_DIR}/admission.cmake")
set(TWX_PAL_ORDER_LOCK "${TWX_PAL_DIAG_FIXTURE_DIR}/pal_diagnostic_order.lock.cmake")
set(TWX_PAL_ORDER_EXPECTATIONS "${TWX_PAL_DIAG_FIXTURE_DIR}/pal_diagnostic_expectations.h")
foreach(TWX_PAL_ORDER_REQUIRED IN ITEMS
    "${TWX_PAL_ORDER_MANIFEST}" "${TWX_PAL_ORDER_LOCK}" "${TWX_PAL_ORDER_EXPECTATIONS}")
  if(NOT EXISTS "${TWX_PAL_ORDER_REQUIRED}" OR IS_DIRECTORY "${TWX_PAL_ORDER_REQUIRED}" OR
     IS_SYMLINK "${TWX_PAL_ORDER_REQUIRED}")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: ${TWX_PAL_ORDER_REQUIRED} is not a regular file")
  endif()
endforeach()
include("${TWX_PAL_ORDER_MANIFEST}")
include("${TWX_PAL_ORDER_LOCK}")
if(NOT DEFINED TWX_PAL_DIAG_EXPECTATIONS_SHA256 OR
   "${TWX_PAL_DIAG_EXPECTATIONS_SHA256}" STREQUAL "")
  message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: TWX_PAL_DIAG_EXPECTATIONS_SHA256 is not pinned")
endif()

# The digest check runs before any history query and cannot be skipped.
file(SHA256 "${TWX_PAL_ORDER_EXPECTATIONS}" TWX_PAL_ORDER_ACTUAL_DIGEST)
if(NOT TWX_PAL_ORDER_ACTUAL_DIGEST STREQUAL TWX_PAL_DIAG_EXPECTATIONS_SHA256)
  message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_DIGEST: the live expectations header ${TWX_PAL_ORDER_ACTUAL_DIGEST} differs from the pinned ${TWX_PAL_DIAG_EXPECTATIONS_SHA256}")
endif()

# The add-commit paths are canonical and independent of a fixture-dir override,
# so a substituted lock is still compared against the real history.
set(TWX_PAL_ORDER_EXPECT_PATH "tests/fixtures/pal_diagnostic/pal_diagnostic_expectations.h")
set(TWX_PAL_ORDER_GUEST_PATH "tests/fixtures/pal_diagnostic/pal_diagnostic.asm")

# Returns one of: ok, input, unavailable, violation, with a detail message.
function(twx_pal_order_ancestry EXPECT GUEST OUT_RESULT OUT_DETAIL)
  if("${EXPECT}" STREQUAL "" OR "${GUEST}" STREQUAL "")
    set(${OUT_RESULT} "input" PARENT_SCOPE)
    set(${OUT_DETAIL} "the expectations and guest commits are both required" PARENT_SCOPE)
    return()
  endif()
  # An equal pair is not evidence of order.
  if("${EXPECT}" STREQUAL "${GUEST}")
    set(${OUT_RESULT} "input" PARENT_SCOPE)
    set(${OUT_DETAIL} "the expectations and guest commits are equal (${EXPECT})" PARENT_SCOPE)
    return()
  endif()

  execute_process(
    COMMAND git rev-parse --is-inside-work-tree
    WORKING_DIRECTORY "${TWX_PAL_DIAG_ROOT}"
    RESULT_VARIABLE TWX_PAL_GIT_RESULT
    OUTPUT_VARIABLE TWX_PAL_GIT_OUTPUT
    ERROR_QUIET)
  string(STRIP "${TWX_PAL_GIT_OUTPUT}" TWX_PAL_GIT_OUTPUT)
  if(NOT TWX_PAL_GIT_RESULT EQUAL 0 OR NOT TWX_PAL_GIT_OUTPUT STREQUAL "true")
    set(${OUT_RESULT} "unavailable" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "PAL_DIAGNOSTIC_ORDER_HISTORY_UNAVAILABLE: ${TWX_PAL_DIAG_ROOT} is not a git work tree; pinned digests verified"
      PARENT_SCOPE)
    return()
  endif()

  foreach(TWX_PAL_SHA IN ITEMS "${EXPECT}" "${GUEST}")
    execute_process(
      COMMAND git cat-file -e "${TWX_PAL_SHA}^{commit}"
      WORKING_DIRECTORY "${TWX_PAL_DIAG_ROOT}"
      RESULT_VARIABLE TWX_PAL_CAT_RESULT
      ERROR_QUIET)
    if(NOT TWX_PAL_CAT_RESULT EQUAL 0)
      set(${OUT_RESULT} "unavailable" PARENT_SCOPE)
      set(${OUT_DETAIL}
        "PAL_DIAGNOSTIC_ORDER_HISTORY_UNAVAILABLE: commit ${TWX_PAL_SHA} is not in this clone; pinned digests verified"
        PARENT_SCOPE)
      return()
    endif()
  endforeach()

  # Re-derive both add-commits; a hand-written sha cannot match.
  execute_process(
    COMMAND git log --diff-filter=A --format=%H -- "${TWX_PAL_ORDER_EXPECT_PATH}"
    WORKING_DIRECTORY "${TWX_PAL_DIAG_ROOT}"
    RESULT_VARIABLE TWX_PAL_EXPECT_RESULT
    OUTPUT_VARIABLE TWX_PAL_EXPECT_OUTPUT
    ERROR_QUIET
    OUTPUT_STRIP_TRAILING_WHITESPACE)
  string(STRIP "${TWX_PAL_EXPECT_OUTPUT}" TWX_PAL_EXPECT_DERIVED)
  execute_process(
    COMMAND git log --diff-filter=A --format=%H -- "${TWX_PAL_ORDER_GUEST_PATH}"
    WORKING_DIRECTORY "${TWX_PAL_DIAG_ROOT}"
    RESULT_VARIABLE TWX_PAL_GUEST_RESULT
    OUTPUT_VARIABLE TWX_PAL_GUEST_OUTPUT
    ERROR_QUIET
    OUTPUT_STRIP_TRAILING_WHITESPACE)
  string(STRIP "${TWX_PAL_GUEST_OUTPUT}" TWX_PAL_GUEST_DERIVED)
  if(NOT TWX_PAL_EXPECT_RESULT EQUAL 0 OR NOT TWX_PAL_EXPECT_DERIVED STREQUAL "${EXPECT}")
    set(${OUT_RESULT} "input" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "the recorded expectations commit '${EXPECT}' is not the add-commit '${TWX_PAL_EXPECT_DERIVED}' of ${TWX_PAL_ORDER_EXPECT_PATH}"
      PARENT_SCOPE)
    return()
  endif()
  if(NOT TWX_PAL_GUEST_RESULT EQUAL 0 OR NOT TWX_PAL_GUEST_DERIVED STREQUAL "${GUEST}")
    set(${OUT_RESULT} "input" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "the recorded guest commit '${GUEST}' is not the add-commit '${TWX_PAL_GUEST_DERIVED}' of ${TWX_PAL_ORDER_GUEST_PATH}"
      PARENT_SCOPE)
    return()
  endif()

  execute_process(
    COMMAND git merge-base --is-ancestor "${EXPECT}" "${GUEST}"
    WORKING_DIRECTORY "${TWX_PAL_DIAG_ROOT}"
    RESULT_VARIABLE TWX_PAL_ANCESTRY_RESULT
    ERROR_QUIET)
  if(NOT TWX_PAL_ANCESTRY_RESULT EQUAL 0)
    set(${OUT_RESULT} "violation" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "the expectations add-commit ${EXPECT} is not an ancestor of the guest add-commit ${GUEST}"
      PARENT_SCOPE)
    return()
  endif()
  set(${OUT_RESULT} "ok" PARENT_SCOPE)
  set(${OUT_DETAIL} "" PARENT_SCOPE)
endfunction()

# Control modes run against a synthetic repository so they do not depend on the
# clone's history. The guest is committed first and the expectations header
# second, so both add-commits are real and re-derivable but misordered; that is
# the only way to reach the ancestry-violation branch, because the guard refuses
# a supplied sha that is not the path's real add-commit.
if(DEFINED TWX_PAL_DIAG_ORDER_CONTROL AND NOT "${TWX_PAL_DIAG_ORDER_CONTROL}" STREQUAL "")
  if(NOT TWX_PAL_DIAG_ORDER_CONTROL STREQUAL "all")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: unknown TWX_PAL_DIAG_ORDER_CONTROL=${TWX_PAL_DIAG_ORDER_CONTROL}")
  endif()
  if(NOT DEFINED TWX_PAL_DIAG_ORDER_WORK_DIR OR "${TWX_PAL_DIAG_ORDER_WORK_DIR}" STREQUAL "")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: TWX_PAL_DIAG_ORDER_WORK_DIR is required for the control suite")
  endif()
  if(EXISTS "${TWX_PAL_DIAG_ORDER_WORK_DIR}" OR IS_SYMLINK "${TWX_PAL_DIAG_ORDER_WORK_DIR}")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: the control work directory must be new and uniquely owned")
  endif()
  file(MAKE_DIRECTORY "${TWX_PAL_DIAG_ORDER_WORK_DIR}")
  set(TWX_PAL_CTRL_REPO "${TWX_PAL_DIAG_ORDER_WORK_DIR}/repo")
  set(TWX_PAL_CTRL_FIXTURE "${TWX_PAL_CTRL_REPO}/tests/fixtures/pal_diagnostic")
  file(MAKE_DIRECTORY "${TWX_PAL_CTRL_FIXTURE}")

  execute_process(
    COMMAND git init -q "${TWX_PAL_CTRL_REPO}"
    RESULT_VARIABLE TWX_PAL_CTRL_GIT_RESULT
    ERROR_QUIET)
  if(NOT TWX_PAL_CTRL_GIT_RESULT EQUAL 0)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: git init failed for the control repository")
  endif()
  execute_process(COMMAND git -C "${TWX_PAL_CTRL_REPO}" config user.email "control@example.invalid" ERROR_QUIET)
  execute_process(COMMAND git -C "${TWX_PAL_CTRL_REPO}" config user.name "control" ERROR_QUIET)
  # Copy the real header so the pinned digest holds, and author a minimal guest.
  file(COPY_FILE "${TWX_PAL_ORDER_EXPECTATIONS}"
    "${TWX_PAL_CTRL_FIXTURE}/pal_diagnostic_expectations.h")
  file(WRITE "${TWX_PAL_CTRL_FIXTURE}/pal_diagnostic.asm" "; control guest\n")
  file(COPY_FILE "${TWX_PAL_ORDER_MANIFEST}" "${TWX_PAL_CTRL_FIXTURE}/admission.cmake")

  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO}" add tests/fixtures/pal_diagnostic/pal_diagnostic.asm
    RESULT_VARIABLE TWX_PAL_CTRL_ADD_RESULT ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO}" commit -q -m "add guest"
    RESULT_VARIABLE TWX_PAL_CTRL_COMMIT_RESULT ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO}" rev-parse HEAD
    RESULT_VARIABLE TWX_PAL_CTRL_REV_RESULT
    OUTPUT_VARIABLE TWX_PAL_CTRL_GUEST
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO}" add tests/fixtures/pal_diagnostic/pal_diagnostic_expectations.h
    RESULT_VARIABLE TWX_PAL_CTRL_ADD2_RESULT ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO}" commit -q -m "add expectations"
    RESULT_VARIABLE TWX_PAL_CTRL_COMMIT2_RESULT ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO}" rev-parse HEAD
    RESULT_VARIABLE TWX_PAL_CTRL_REV2_RESULT
    OUTPUT_VARIABLE TWX_PAL_CTRL_EXPECT
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(NOT TWX_PAL_CTRL_ADD_RESULT EQUAL 0 OR NOT TWX_PAL_CTRL_COMMIT_RESULT EQUAL 0 OR
     NOT TWX_PAL_CTRL_ADD2_RESULT EQUAL 0 OR NOT TWX_PAL_CTRL_COMMIT2_RESULT EQUAL 0 OR
     NOT TWX_PAL_CTRL_REV_RESULT EQUAL 0 OR NOT TWX_PAL_CTRL_REV2_RESULT EQUAL 0 OR
     "${TWX_PAL_CTRL_GUEST}" STREQUAL "" OR "${TWX_PAL_CTRL_EXPECT}" STREQUAL "")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: could not build the synthetic control repository")
  endif()
  file(WRITE "${TWX_PAL_CTRL_FIXTURE}/pal_diagnostic_order.lock.cmake"
    "set(TWX_PAL_DIAG_EXPECTATIONS_COMMIT \"${TWX_PAL_CTRL_EXPECT}\")\n"
    "set(TWX_PAL_DIAG_GUEST_COMMIT \"${TWX_PAL_CTRL_GUEST}\")\n")

  set(TWX_PAL_DIAG_ROOT "${TWX_PAL_CTRL_REPO}")

  # reversed: the guest add-commit supplied as the expectations commit is
  # refused at re-derivation, before the ancestry compare.
  twx_pal_order_ancestry("${TWX_PAL_CTRL_GUEST}" "${TWX_PAL_CTRL_EXPECT}"
    TWX_PAL_CTRL_RESULT TWX_PAL_CTRL_DETAIL)
  if(NOT TWX_PAL_CTRL_RESULT STREQUAL "input")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the reversed pair reported '${TWX_PAL_CTRL_RESULT}'")
  endif()
  message(STATUS "PAL_DIAGNOSTIC_ORDER_CONTROL_REJECTED: reversed (${TWX_PAL_CTRL_RESULT})")

  twx_pal_order_ancestry("${TWX_PAL_CTRL_EXPECT}" "${TWX_PAL_CTRL_EXPECT}"
    TWX_PAL_CTRL_RESULT TWX_PAL_CTRL_DETAIL)
  if(NOT TWX_PAL_CTRL_RESULT STREQUAL "input")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the equal pair reported '${TWX_PAL_CTRL_RESULT}'")
  endif()
  message(STATUS "PAL_DIAGNOSTIC_ORDER_CONTROL_REJECTED: equal (${TWX_PAL_CTRL_RESULT})")

  twx_pal_order_ancestry("${TWX_PAL_CTRL_EXPECT}"
    "0000000000000000000000000000000000000000" TWX_PAL_CTRL_RESULT TWX_PAL_CTRL_DETAIL)
  if(NOT TWX_PAL_CTRL_RESULT STREQUAL "unavailable")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the missing commit reported '${TWX_PAL_CTRL_RESULT}'")
  endif()
  message(STATUS "PAL_DIAGNOSTIC_ORDER_CONTROL_REJECTED: missing (${TWX_PAL_CTRL_RESULT})")

  # violation: both are the real add-commits, but the expectations header was
  # committed after the guest, so it is not an ancestor of the guest commit.
  twx_pal_order_ancestry("${TWX_PAL_CTRL_EXPECT}" "${TWX_PAL_CTRL_GUEST}"
    TWX_PAL_CTRL_RESULT TWX_PAL_CTRL_DETAIL)
  if(NOT TWX_PAL_CTRL_RESULT STREQUAL "violation")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the misordered add-commits reported '${TWX_PAL_CTRL_RESULT}'")
  endif()
  message(STATUS "PAL_DIAGNOSTIC_ORDER_CONTROL_REJECTED: violation (${TWX_PAL_CTRL_RESULT})")

  message(STATUS "PAL_DIAGNOSTIC_ORDER_CONTROLS_OK modes=4")
  file(REMOVE_RECURSE "${TWX_PAL_DIAG_ORDER_WORK_DIR}")
  return()
endif()

twx_pal_order_ancestry("${TWX_PAL_DIAG_EXPECTATIONS_COMMIT}" "${TWX_PAL_DIAG_GUEST_COMMIT}"
  TWX_PAL_ORDER_RESULT TWX_PAL_ORDER_DETAIL)
if(TWX_PAL_ORDER_RESULT STREQUAL "ok")
  message(STATUS "PAL_DIAGNOSTIC_ORDER_OK: expectations add-commit is an ancestor of the guest add-commit")
elseif(TWX_PAL_ORDER_RESULT STREQUAL "unavailable")
  message(STATUS "${TWX_PAL_ORDER_DETAIL}")
elseif(TWX_PAL_ORDER_RESULT STREQUAL "input")
  message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: ${TWX_PAL_ORDER_DETAIL}")
elseif(TWX_PAL_ORDER_RESULT STREQUAL "violation")
  message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_VIOLATION: ${TWX_PAL_ORDER_DETAIL}")
else()
  message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: the guard produced no status")
endif()
