cmake_minimum_required(VERSION 3.21)

# Commit-order guard for the frozen PAL diagnostic expectations.
#   -DTWX_PAL_DIAG_ROOT=<repository root>            (defaults to the script's parent)
#   -DTWX_PAL_DIAG_FIXTURE_DIR=<fixture directory>   (defaults to root/tests/fixtures/pal_diagnostic)
#
# Requirement PAL-GATE-05 says the expectations are frozen before the guest. A
# commit and a digest are the only mechanical form of that claim, and the
# published mirror is a fresh-history single-commit snapshot with no development
# history at all. The guard therefore proves order two ways, in this order, and
# neither proof can be skipped:
#
#   1. digest-pair binding (always, before any git query): the live expectations
#      header equals its pinned digest, the live guest source equals its pinned
#      digest, and the guest's trailing FROZEN-EXPECTATIONS-SHA256 marker equals
#      the pinned expectations digest, so the frozen guest bytes commit to the
#      frozen header content. This is the snapshot proof: it needs no history.
#   2. pair sanity: an empty or equal commit pair is non-evidence.
#   3. commit ancestry (where history exists): not a git work tree, or either
#      recorded commit absent, is the history-unavailable result; a recorded sha
#      that is not the path's re-derived add-commit is input; and the
#      expectations add-commit must be an ancestor of the guest add-commit.
#
# Success markers: PAL_DIAGNOSTIC_ORDER_OK on a full-history tree and
# PAL_DIAGNOSTIC_ORDER_DIGEST_PROOF_OK on a tree with no usable history, which
# also prints PAL_DIAGNOSTIC_ORDER_HISTORY_UNAVAILABLE naming the absent fact.
# Failure codes: PAL_DIAGNOSTIC_ORDER_INPUT, PAL_DIAGNOSTIC_ORDER_DIGEST and
# PAL_DIAGNOSTIC_ORDER_VIOLATION. The history-unavailable path never returns a
# bare pass, and its detail names the git command, exit status and stderr it ran
# so a portability failure self-describes instead of surfacing as a bare code.
# Every history query is invoked with `git -C <root>`, the form already proven on
# the Windows runner, so the queries do not depend on the process working
# directory.
#
# Control modes (nine) run against synthetic repositories and each prove the
# guard refuses a substituted or misordered pair or reports the named history
# gap: reversed, equal, missing, violation, pair-substituted, snapshot,
# snapshot-pair-substituted, ordered (repo-c, present-commit path returns ok) and
# diagnostic (repo-c, a bogus guest commit is refused with the command and
# stderr). The suite covers the ordered, misordered and unavailable paths; a
# control that reports the wrong result is _CONTROL_VACUOUS.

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
set(TWX_PAL_ORDER_GUEST_ASM "${TWX_PAL_DIAG_FIXTURE_DIR}/pal_diagnostic.asm")
foreach(TWX_PAL_ORDER_REQUIRED IN ITEMS
    "${TWX_PAL_ORDER_MANIFEST}" "${TWX_PAL_ORDER_LOCK}"
    "${TWX_PAL_ORDER_EXPECTATIONS}" "${TWX_PAL_ORDER_GUEST_ASM}")
  if(NOT EXISTS "${TWX_PAL_ORDER_REQUIRED}" OR IS_DIRECTORY "${TWX_PAL_ORDER_REQUIRED}" OR
     IS_SYMLINK "${TWX_PAL_ORDER_REQUIRED}")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: ${TWX_PAL_ORDER_REQUIRED} is not a regular file")
  endif()
endforeach()
include("${TWX_PAL_ORDER_MANIFEST}")
include("${TWX_PAL_ORDER_LOCK}")

# The add-commit paths are canonical and independent of a fixture-dir override,
# so a substituted lock is still compared against the real history.
set(TWX_PAL_ORDER_EXPECT_PATH "tests/fixtures/pal_diagnostic/pal_diagnostic_expectations.h")
set(TWX_PAL_ORDER_GUEST_PATH "tests/fixtures/pal_diagnostic/pal_diagnostic.asm")

# Stage one: the digest-pair binding. It includes the fixture directory's own
# admission manifest and lock, requires both input pins, and refuses a drifted
# header, a drifted guest source, a missing or duplicated marker, or a marker
# that disagrees with the pinned expectations digest. Any failure is the digest
# result, and this stage runs before any git query.
function(twx_pal_order_digest FIXTURE_DIR OUT_RESULT OUT_DETAIL)
  set(TWX_PAL_ORDER_D_MANIFEST "${FIXTURE_DIR}/admission.cmake")
  set(TWX_PAL_ORDER_D_LOCK "${FIXTURE_DIR}/pal_diagnostic_order.lock.cmake")
  set(TWX_PAL_ORDER_D_EXPECTATIONS "${FIXTURE_DIR}/pal_diagnostic_expectations.h")
  set(TWX_PAL_ORDER_D_GUEST_ASM "${FIXTURE_DIR}/pal_diagnostic.asm")
  foreach(TWX_PAL_ORDER_D_REQUIRED IN ITEMS
      "${TWX_PAL_ORDER_D_MANIFEST}" "${TWX_PAL_ORDER_D_LOCK}"
      "${TWX_PAL_ORDER_D_EXPECTATIONS}" "${TWX_PAL_ORDER_D_GUEST_ASM}")
    if(NOT EXISTS "${TWX_PAL_ORDER_D_REQUIRED}" OR IS_DIRECTORY "${TWX_PAL_ORDER_D_REQUIRED}" OR
       IS_SYMLINK "${TWX_PAL_ORDER_D_REQUIRED}")
      set(${OUT_RESULT} "input" PARENT_SCOPE)
      set(${OUT_DETAIL} "${TWX_PAL_ORDER_D_REQUIRED} is not a regular file" PARENT_SCOPE)
      return()
    endif()
  endforeach()
  # Clear any inherited pins so the fixture directory's own manifest is required.
  unset(TWX_PAL_DIAG_EXPECTATIONS_SHA256)
  unset(TWX_PAL_DIAG_INPUT_ASM_SHA256)
  include("${TWX_PAL_ORDER_D_MANIFEST}")
  include("${TWX_PAL_ORDER_D_LOCK}")
  if(NOT DEFINED TWX_PAL_DIAG_EXPECTATIONS_SHA256 OR
     "${TWX_PAL_DIAG_EXPECTATIONS_SHA256}" STREQUAL "")
    set(${OUT_RESULT} "input" PARENT_SCOPE)
    set(${OUT_DETAIL} "TWX_PAL_DIAG_EXPECTATIONS_SHA256 is not pinned" PARENT_SCOPE)
    return()
  endif()
  if(NOT DEFINED TWX_PAL_DIAG_INPUT_ASM_SHA256 OR
     "${TWX_PAL_DIAG_INPUT_ASM_SHA256}" STREQUAL "")
    set(${OUT_RESULT} "input" PARENT_SCOPE)
    set(${OUT_DETAIL} "TWX_PAL_DIAG_INPUT_ASM_SHA256 is not pinned" PARENT_SCOPE)
    return()
  endif()
  file(SHA256 "${TWX_PAL_ORDER_D_EXPECTATIONS}" TWX_PAL_ORDER_D_ACTUAL_EXPECTATIONS)
  if(NOT TWX_PAL_ORDER_D_ACTUAL_EXPECTATIONS STREQUAL TWX_PAL_DIAG_EXPECTATIONS_SHA256)
    set(${OUT_RESULT} "digest" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "the live expectations header ${TWX_PAL_ORDER_D_ACTUAL_EXPECTATIONS} differs from the pinned ${TWX_PAL_DIAG_EXPECTATIONS_SHA256}"
      PARENT_SCOPE)
    return()
  endif()
  file(SHA256 "${TWX_PAL_ORDER_D_GUEST_ASM}" TWX_PAL_ORDER_D_ACTUAL_ASM)
  if(NOT TWX_PAL_ORDER_D_ACTUAL_ASM STREQUAL TWX_PAL_DIAG_INPUT_ASM_SHA256)
    set(${OUT_RESULT} "digest" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "the live guest source ${TWX_PAL_ORDER_D_ACTUAL_ASM} differs from the pinned ${TWX_PAL_DIAG_INPUT_ASM_SHA256}"
      PARENT_SCOPE)
    return()
  endif()
  file(STRINGS "${TWX_PAL_ORDER_D_GUEST_ASM}" TWX_PAL_ORDER_D_MARKERS
    REGEX "^; FROZEN-EXPECTATIONS-SHA256: [0-9a-f]+$")
  list(LENGTH TWX_PAL_ORDER_D_MARKERS TWX_PAL_ORDER_D_MARKER_COUNT)
  if(NOT TWX_PAL_ORDER_D_MARKER_COUNT EQUAL 1)
    set(${OUT_RESULT} "digest" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "the guest source carries ${TWX_PAL_ORDER_D_MARKER_COUNT} FROZEN-EXPECTATIONS-SHA256 markers, expected exactly one"
      PARENT_SCOPE)
    return()
  endif()
  list(GET TWX_PAL_ORDER_D_MARKERS 0 TWX_PAL_ORDER_D_MARKER_LINE)
  string(REGEX REPLACE "^; FROZEN-EXPECTATIONS-SHA256: " ""
    TWX_PAL_ORDER_D_MARKER_VALUE "${TWX_PAL_ORDER_D_MARKER_LINE}")
  if(NOT TWX_PAL_ORDER_D_MARKER_VALUE STREQUAL TWX_PAL_DIAG_EXPECTATIONS_SHA256)
    set(${OUT_RESULT} "digest" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "the guest marker ${TWX_PAL_ORDER_D_MARKER_VALUE} differs from the pinned expectations digest ${TWX_PAL_DIAG_EXPECTATIONS_SHA256}"
      PARENT_SCOPE)
    return()
  endif()
  set(${OUT_RESULT} "bound" PARENT_SCOPE)
  set(${OUT_DETAIL} "${TWX_PAL_DIAG_EXPECTATIONS_SHA256}" PARENT_SCOPE)
endfunction()

# Run one git query against the PAL diagnostic root with the `git -C` form. The
# invocation does not depend on the process working directory, so it resolves the
# same on macOS, Linux and the Windows runner that already proves `git -C` for
# the synthetic repositories. Every call captures the exit status, stdout and
# stderr, and normalizes CRLF before any comparison.
function(twx_pal_git OUT_RESULT OUT_OUTPUT OUT_ERROR)
  execute_process(
    COMMAND git -C "${TWX_PAL_DIAG_ROOT}" ${ARGN}
    RESULT_VARIABLE TWX_PAL_GIT_R
    OUTPUT_VARIABLE TWX_PAL_GIT_O
    ERROR_VARIABLE TWX_PAL_GIT_E)
  string(REPLACE "\r" "" TWX_PAL_GIT_O "${TWX_PAL_GIT_O}")
  string(REPLACE "\r" "" TWX_PAL_GIT_E "${TWX_PAL_GIT_E}")
  set(${OUT_RESULT} "${TWX_PAL_GIT_R}" PARENT_SCOPE)
  set(${OUT_OUTPUT} "${TWX_PAL_GIT_O}" PARENT_SCOPE)
  set(${OUT_ERROR} "${TWX_PAL_GIT_E}" PARENT_SCOPE)
endfunction()

# Stages two and three: pair sanity and commit ancestry. Returns one of: ok,
# input, unavailable, violation, with a detail message. Every git query uses the
# `git -C` form and every unavailable detail names the command, exit status and
# stderr it ran, so a future portability failure self-describes. A broken git can
# neither manufacture a violation nor an ok: only exit 1 from the ancestry check
# is a violation, and only exit 0 is ok.
function(twx_pal_order_history EXPECT GUEST OUT_RESULT OUT_DETAIL)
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

  # Work-tree probe: a nonzero exit or an output other than true is the
  # history-unavailable result, and the detail carries the exact command.
  twx_pal_git(TWX_PAL_GIT_RESULT TWX_PAL_GIT_OUTPUT TWX_PAL_GIT_ERROR
    rev-parse --is-inside-work-tree)
  string(STRIP "${TWX_PAL_GIT_OUTPUT}" TWX_PAL_GIT_OUTPUT)
  string(STRIP "${TWX_PAL_GIT_ERROR}" TWX_PAL_GIT_ERROR)
  if(NOT TWX_PAL_GIT_RESULT EQUAL 0 OR NOT TWX_PAL_GIT_OUTPUT STREQUAL "true")
    set(${OUT_RESULT} "unavailable" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "PAL_DIAGNOSTIC_ORDER_HISTORY_UNAVAILABLE: ${TWX_PAL_DIAG_ROOT} is not a git work tree (git -C ${TWX_PAL_DIAG_ROOT} rev-parse --is-inside-work-tree exited ${TWX_PAL_GIT_RESULT}: ${TWX_PAL_GIT_ERROR}); the digest-pair binding verified"
      PARENT_SCOPE)
    return()
  endif()

  # Commit presence: the plain 40-hex value, no peel suffix. On a nonzero exit
  # the rev-parse --verify probe supplies the human-readable reason, and the
  # detail names the absent sha and both commands.
  foreach(TWX_PAL_SHA IN ITEMS "${EXPECT}" "${GUEST}")
    twx_pal_git(TWX_PAL_CAT_RESULT TWX_PAL_CAT_OUTPUT TWX_PAL_CAT_ERROR
      cat-file -e "${TWX_PAL_SHA}")
    if(NOT TWX_PAL_CAT_RESULT EQUAL 0)
      twx_pal_git(TWX_PAL_VERIFY_RESULT TWX_PAL_VERIFY_OUTPUT TWX_PAL_VERIFY_ERROR
        rev-parse --verify "${TWX_PAL_SHA}^{commit}")
      string(STRIP "${TWX_PAL_CAT_ERROR}" TWX_PAL_CAT_ERROR)
      string(STRIP "${TWX_PAL_VERIFY_ERROR}" TWX_PAL_VERIFY_ERROR)
      set(${OUT_RESULT} "unavailable" PARENT_SCOPE)
      set(${OUT_DETAIL}
        "PAL_DIAGNOSTIC_ORDER_HISTORY_UNAVAILABLE: commit ${TWX_PAL_SHA} is not in this clone (git -C ${TWX_PAL_DIAG_ROOT} cat-file -e ${TWX_PAL_SHA} exited ${TWX_PAL_CAT_RESULT}: ${TWX_PAL_CAT_ERROR}; git -C ${TWX_PAL_DIAG_ROOT} rev-parse --verify ${TWX_PAL_SHA}^{commit} exited ${TWX_PAL_VERIFY_RESULT}: ${TWX_PAL_VERIFY_ERROR}); the digest-pair binding verified"
        PARENT_SCOPE)
      return()
    endif()
  endforeach()

  # Re-derive both add-commits; a hand-written sha cannot match. A broken query
  # is unavailable, not evidence of a mismatch; only a successful query whose
  # add-commit differs from the recorded value is input.
  twx_pal_git(TWX_PAL_EXPECT_RESULT TWX_PAL_EXPECT_OUTPUT TWX_PAL_EXPECT_ERROR
    log --diff-filter=A --format=%H -- "${TWX_PAL_ORDER_EXPECT_PATH}")
  if(NOT TWX_PAL_EXPECT_RESULT EQUAL 0)
    string(STRIP "${TWX_PAL_EXPECT_ERROR}" TWX_PAL_EXPECT_ERROR)
    set(${OUT_RESULT} "unavailable" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "PAL_DIAGNOSTIC_ORDER_HISTORY_UNAVAILABLE: git -C ${TWX_PAL_DIAG_ROOT} log --diff-filter=A --format=%H -- ${TWX_PAL_ORDER_EXPECT_PATH} exited ${TWX_PAL_EXPECT_RESULT}: ${TWX_PAL_EXPECT_ERROR}; the digest-pair binding verified"
      PARENT_SCOPE)
    return()
  endif()
  string(STRIP "${TWX_PAL_EXPECT_OUTPUT}" TWX_PAL_EXPECT_DERIVED)
  if(NOT TWX_PAL_EXPECT_DERIVED STREQUAL "${EXPECT}")
    set(${OUT_RESULT} "input" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "the recorded expectations commit '${EXPECT}' is not the add-commit '${TWX_PAL_EXPECT_DERIVED}' of ${TWX_PAL_ORDER_EXPECT_PATH}"
      PARENT_SCOPE)
    return()
  endif()
  twx_pal_git(TWX_PAL_GUEST_RESULT TWX_PAL_GUEST_OUTPUT TWX_PAL_GUEST_ERROR
    log --diff-filter=A --format=%H -- "${TWX_PAL_ORDER_GUEST_PATH}")
  if(NOT TWX_PAL_GUEST_RESULT EQUAL 0)
    string(STRIP "${TWX_PAL_GUEST_ERROR}" TWX_PAL_GUEST_ERROR)
    set(${OUT_RESULT} "unavailable" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "PAL_DIAGNOSTIC_ORDER_HISTORY_UNAVAILABLE: git -C ${TWX_PAL_DIAG_ROOT} log --diff-filter=A --format=%H -- ${TWX_PAL_ORDER_GUEST_PATH} exited ${TWX_PAL_GUEST_RESULT}: ${TWX_PAL_GUEST_ERROR}; the digest-pair binding verified"
      PARENT_SCOPE)
    return()
  endif()
  string(STRIP "${TWX_PAL_GUEST_OUTPUT}" TWX_PAL_GUEST_DERIVED)
  if(NOT TWX_PAL_GUEST_DERIVED STREQUAL "${GUEST}")
    set(${OUT_RESULT} "input" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "the recorded guest commit '${GUEST}' is not the add-commit '${TWX_PAL_GUEST_DERIVED}' of ${TWX_PAL_ORDER_GUEST_PATH}"
      PARENT_SCOPE)
    return()
  endif()

  # Ancestry: exit 0 is ok, exit 1 is the violation result, and any other exit is
  # unavailable with the command, exit status and stderr.
  twx_pal_git(TWX_PAL_ANCESTRY_RESULT TWX_PAL_ANCESTRY_OUTPUT TWX_PAL_ANCESTRY_ERROR
    merge-base --is-ancestor "${EXPECT}" "${GUEST}")
  if(TWX_PAL_ANCESTRY_RESULT EQUAL 0)
    set(${OUT_RESULT} "ok" PARENT_SCOPE)
    set(${OUT_DETAIL} "" PARENT_SCOPE)
    return()
  elseif(TWX_PAL_ANCESTRY_RESULT EQUAL 1)
    set(${OUT_RESULT} "violation" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "the expectations add-commit ${EXPECT} is not an ancestor of the guest add-commit ${GUEST}"
      PARENT_SCOPE)
    return()
  else()
    string(STRIP "${TWX_PAL_ANCESTRY_ERROR}" TWX_PAL_ANCESTRY_ERROR)
    set(${OUT_RESULT} "unavailable" PARENT_SCOPE)
    set(${OUT_DETAIL}
      "PAL_DIAGNOSTIC_ORDER_HISTORY_UNAVAILABLE: git -C ${TWX_PAL_DIAG_ROOT} merge-base --is-ancestor ${EXPECT} ${GUEST} exited ${TWX_PAL_ANCESTRY_RESULT}: ${TWX_PAL_ANCESTRY_ERROR}; the digest-pair binding verified"
      PARENT_SCOPE)
    return()
  endif()
endfunction()

# The ordered proof: the digest stage always runs first and gates the history
# stage, so no path reaches history without a verified binding.
function(twx_pal_order_proof FIXTURE_DIR EXPECT GUEST OUT_RESULT OUT_DETAIL)
  twx_pal_order_digest("${FIXTURE_DIR}"
    TWX_PAL_ORDER_P_DIGEST_RESULT TWX_PAL_ORDER_P_DIGEST_DETAIL)
  if(NOT TWX_PAL_ORDER_P_DIGEST_RESULT STREQUAL "bound")
    set(${OUT_RESULT} "${TWX_PAL_ORDER_P_DIGEST_RESULT}" PARENT_SCOPE)
    set(${OUT_DETAIL} "${TWX_PAL_ORDER_P_DIGEST_DETAIL}" PARENT_SCOPE)
    return()
  endif()
  twx_pal_order_history("${EXPECT}" "${GUEST}"
    TWX_PAL_ORDER_P_HISTORY_RESULT TWX_PAL_ORDER_P_HISTORY_DETAIL)
  set(${OUT_RESULT} "${TWX_PAL_ORDER_P_HISTORY_RESULT}" PARENT_SCOPE)
  set(${OUT_DETAIL} "${TWX_PAL_ORDER_P_HISTORY_DETAIL}" PARENT_SCOPE)
endfunction()

# Copy the real fixture files into a new directory so a control can mutate them
# without touching the repository.
function(twx_pal_order_copy_fixture DESTINATION)
  file(MAKE_DIRECTORY "${DESTINATION}")
  foreach(TWX_PAL_ORDER_F IN ITEMS
      pal_diagnostic_expectations.h pal_diagnostic.asm admission.cmake)
    file(COPY_FILE "${TWX_PAL_DIAG_FIXTURE_DIR}/${TWX_PAL_ORDER_F}"
      "${DESTINATION}/${TWX_PAL_ORDER_F}")
  endforeach()
endfunction()

# Substitute the digest pair: rewrite the copied guest marker to the asm digest
# and re-pin the mutated asm, so the asm-hash check passes but the binding no
# longer commits to the frozen header. The result must be the digest diagnostic.
function(twx_pal_order_substitute_fixture SOURCE_FIXTURE DESTINATION)
  file(MAKE_DIRECTORY "${DESTINATION}")
  foreach(TWX_PAL_ORDER_F IN ITEMS
      pal_diagnostic_expectations.h pal_diagnostic.asm admission.cmake
      pal_diagnostic_order.lock.cmake)
    file(COPY_FILE "${SOURCE_FIXTURE}/${TWX_PAL_ORDER_F}"
      "${DESTINATION}/${TWX_PAL_ORDER_F}")
  endforeach()
  unset(TWX_PAL_DIAG_INPUT_ASM_SHA256)
  include("${DESTINATION}/admission.cmake")
  set(TWX_PAL_ORDER_S_ASM_PIN "${TWX_PAL_DIAG_INPUT_ASM_SHA256}")
  if("${TWX_PAL_ORDER_S_ASM_PIN}" STREQUAL "")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the source fixture does not pin the asm digest")
  endif()
  file(READ "${DESTINATION}/pal_diagnostic.asm" TWX_PAL_ORDER_S_ASM_TEXT)
  string(REGEX REPLACE "FROZEN-EXPECTATIONS-SHA256: [0-9a-f]+"
    "FROZEN-EXPECTATIONS-SHA256: ${TWX_PAL_ORDER_S_ASM_PIN}"
    TWX_PAL_ORDER_S_ASM_TEXT "${TWX_PAL_ORDER_S_ASM_TEXT}")
  file(WRITE "${DESTINATION}/pal_diagnostic.asm" "${TWX_PAL_ORDER_S_ASM_TEXT}")
  file(SHA256 "${DESTINATION}/pal_diagnostic.asm" TWX_PAL_ORDER_S_MUTATED_ASM)
  file(READ "${DESTINATION}/admission.cmake" TWX_PAL_ORDER_S_ADMISSION_TEXT)
  string(REPLACE "${TWX_PAL_ORDER_S_ASM_PIN}" "${TWX_PAL_ORDER_S_MUTATED_ASM}"
    TWX_PAL_ORDER_S_ADMISSION_TEXT "${TWX_PAL_ORDER_S_ADMISSION_TEXT}")
  file(WRITE "${DESTINATION}/admission.cmake" "${TWX_PAL_ORDER_S_ADMISSION_TEXT}")
endfunction()

# Control modes run against synthetic repositories so they do not depend on the
# clone's history. Repo A has real history with the guest committed first and
# the expectations header second, so the real add-commits are misordered; repo B
# is a single-commit snapshot whose lock records commits absent from it.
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

  # Repo A: real history, valid binding, guest added before the header.
  set(TWX_PAL_CTRL_REPO_A "${TWX_PAL_DIAG_ORDER_WORK_DIR}/repo-a")
  set(TWX_PAL_CTRL_FIXTURE_A "${TWX_PAL_CTRL_REPO_A}/tests/fixtures/pal_diagnostic")
  twx_pal_order_copy_fixture("${TWX_PAL_CTRL_FIXTURE_A}")
  execute_process(
    COMMAND git init -q "${TWX_PAL_CTRL_REPO_A}"
    RESULT_VARIABLE TWX_PAL_CTRL_A_INIT
    ERROR_QUIET)
  if(NOT TWX_PAL_CTRL_A_INIT EQUAL 0)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: git init failed for control repo A")
  endif()
  execute_process(COMMAND git -C "${TWX_PAL_CTRL_REPO_A}" config user.email "control@example.invalid" ERROR_QUIET)
  execute_process(COMMAND git -C "${TWX_PAL_CTRL_REPO_A}" config user.name "control" ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO_A}" add tests/fixtures/pal_diagnostic/pal_diagnostic.asm
    RESULT_VARIABLE TWX_PAL_CTRL_A_ADD_GUEST ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO_A}" commit -q -m "add guest"
    RESULT_VARIABLE TWX_PAL_CTRL_A_COMMIT_GUEST ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO_A}" rev-parse HEAD
    RESULT_VARIABLE TWX_PAL_CTRL_A_REV_GUEST
    OUTPUT_VARIABLE TWX_PAL_CTRL_A_GUEST
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO_A}" add tests/fixtures/pal_diagnostic/pal_diagnostic_expectations.h
    RESULT_VARIABLE TWX_PAL_CTRL_A_ADD_EXPECT ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO_A}" commit -q -m "add expectations"
    RESULT_VARIABLE TWX_PAL_CTRL_A_COMMIT_EXPECT ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO_A}" rev-parse HEAD
    RESULT_VARIABLE TWX_PAL_CTRL_A_REV_EXPECT
    OUTPUT_VARIABLE TWX_PAL_CTRL_A_EXPECT
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  string(REPLACE "\r" "" TWX_PAL_CTRL_A_GUEST "${TWX_PAL_CTRL_A_GUEST}")
  string(REPLACE "\r" "" TWX_PAL_CTRL_A_EXPECT "${TWX_PAL_CTRL_A_EXPECT}")
  if(NOT TWX_PAL_CTRL_A_ADD_GUEST EQUAL 0 OR NOT TWX_PAL_CTRL_A_COMMIT_GUEST EQUAL 0 OR
     NOT TWX_PAL_CTRL_A_ADD_EXPECT EQUAL 0 OR NOT TWX_PAL_CTRL_A_COMMIT_EXPECT EQUAL 0 OR
     NOT TWX_PAL_CTRL_A_REV_GUEST EQUAL 0 OR NOT TWX_PAL_CTRL_A_REV_EXPECT EQUAL 0 OR
     "${TWX_PAL_CTRL_A_GUEST}" STREQUAL "" OR "${TWX_PAL_CTRL_A_EXPECT}" STREQUAL "")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: could not build control repository A")
  endif()
  file(WRITE "${TWX_PAL_CTRL_FIXTURE_A}/pal_diagnostic_order.lock.cmake"
    "set(TWX_PAL_DIAG_EXPECTATIONS_COMMIT \"${TWX_PAL_CTRL_A_EXPECT}\")\n"
    "set(TWX_PAL_DIAG_GUEST_COMMIT \"${TWX_PAL_CTRL_A_GUEST}\")\n")

  set(TWX_PAL_DIAG_ROOT "${TWX_PAL_CTRL_REPO_A}")

  # reversed: the guest add-commit supplied as the expectations commit is
  # refused at re-derivation, before the ancestry compare.
  twx_pal_order_proof("${TWX_PAL_CTRL_FIXTURE_A}" "${TWX_PAL_CTRL_A_GUEST}" "${TWX_PAL_CTRL_A_EXPECT}"
    TWX_PAL_CTRL_RESULT TWX_PAL_CTRL_DETAIL)
  if(NOT TWX_PAL_CTRL_RESULT STREQUAL "input")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the reversed pair reported '${TWX_PAL_CTRL_RESULT}': ${TWX_PAL_CTRL_DETAIL}")
  endif()
  message(STATUS "PAL_DIAGNOSTIC_ORDER_CONTROL_REJECTED: reversed (${TWX_PAL_CTRL_RESULT})")

  twx_pal_order_proof("${TWX_PAL_CTRL_FIXTURE_A}" "${TWX_PAL_CTRL_A_EXPECT}" "${TWX_PAL_CTRL_A_EXPECT}"
    TWX_PAL_CTRL_RESULT TWX_PAL_CTRL_DETAIL)
  if(NOT TWX_PAL_CTRL_RESULT STREQUAL "input")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the equal pair reported '${TWX_PAL_CTRL_RESULT}': ${TWX_PAL_CTRL_DETAIL}")
  endif()
  message(STATUS "PAL_DIAGNOSTIC_ORDER_CONTROL_REJECTED: equal (${TWX_PAL_CTRL_RESULT})")

  # missing: an absent commit is the digest-only result naming the absent fact,
  # not a rejection, because the binding still proves the frozen pair.
  twx_pal_order_proof("${TWX_PAL_CTRL_FIXTURE_A}" "${TWX_PAL_CTRL_A_EXPECT}"
    "0000000000000000000000000000000000000000" TWX_PAL_CTRL_RESULT TWX_PAL_CTRL_DETAIL)
  if(NOT TWX_PAL_CTRL_RESULT STREQUAL "unavailable")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the missing commit reported '${TWX_PAL_CTRL_RESULT}': ${TWX_PAL_CTRL_DETAIL}")
  endif()
  string(FIND "${TWX_PAL_CTRL_DETAIL}" "0000000000000000000000000000000000000000" TWX_PAL_CTRL_MISSING_POS)
  if(TWX_PAL_CTRL_MISSING_POS EQUAL -1)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the missing-commit detail did not name the absent commit: ${TWX_PAL_CTRL_DETAIL}")
  endif()
  message(STATUS "PAL_DIAGNOSTIC_ORDER_CONTROL_DIGEST_ONLY: missing (${TWX_PAL_CTRL_RESULT})")

  # violation: both are the real add-commits, but the expectations header was
  # committed after the guest, so it is not an ancestor of the guest commit.
  twx_pal_order_proof("${TWX_PAL_CTRL_FIXTURE_A}" "${TWX_PAL_CTRL_A_EXPECT}" "${TWX_PAL_CTRL_A_GUEST}"
    TWX_PAL_CTRL_RESULT TWX_PAL_CTRL_DETAIL)
  if(NOT TWX_PAL_CTRL_RESULT STREQUAL "violation")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the misordered add-commits reported '${TWX_PAL_CTRL_RESULT}': ${TWX_PAL_CTRL_DETAIL}")
  endif()
  message(STATUS "PAL_DIAGNOSTIC_ORDER_CONTROL_REJECTED: violation (${TWX_PAL_CTRL_RESULT})")

  # pair-substituted in repo A: the digest stage refuses the substituted pair
  # before any history query, in a tree that has history.
  twx_pal_order_substitute_fixture("${TWX_PAL_CTRL_FIXTURE_A}"
    "${TWX_PAL_DIAG_ORDER_WORK_DIR}/repo-a-substituted")
  twx_pal_order_proof("${TWX_PAL_DIAG_ORDER_WORK_DIR}/repo-a-substituted"
    "${TWX_PAL_CTRL_A_EXPECT}" "${TWX_PAL_CTRL_A_GUEST}"
    TWX_PAL_CTRL_RESULT TWX_PAL_CTRL_DETAIL)
  if(NOT TWX_PAL_CTRL_RESULT STREQUAL "digest")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the substituted pair reported '${TWX_PAL_CTRL_RESULT}' in repo A: ${TWX_PAL_CTRL_DETAIL}")
  endif()
  message(STATUS "PAL_DIAGNOSTIC_ORDER_CONTROL_REJECTED: pair-substituted (${TWX_PAL_CTRL_RESULT})")

  # Repo B: a single-commit snapshot holding both fixture files, with the lock
  # recording commits absent from it.
  set(TWX_PAL_CTRL_REPO_B "${TWX_PAL_DIAG_ORDER_WORK_DIR}/repo-b")
  set(TWX_PAL_CTRL_FIXTURE_B "${TWX_PAL_CTRL_REPO_B}/tests/fixtures/pal_diagnostic")
  twx_pal_order_copy_fixture("${TWX_PAL_CTRL_FIXTURE_B}")
  execute_process(
    COMMAND git init -q "${TWX_PAL_CTRL_REPO_B}"
    RESULT_VARIABLE TWX_PAL_CTRL_B_INIT
    ERROR_QUIET)
  if(NOT TWX_PAL_CTRL_B_INIT EQUAL 0)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: git init failed for control repo B")
  endif()
  execute_process(COMMAND git -C "${TWX_PAL_CTRL_REPO_B}" config user.email "control@example.invalid" ERROR_QUIET)
  execute_process(COMMAND git -C "${TWX_PAL_CTRL_REPO_B}" config user.name "control" ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO_B}" add
      tests/fixtures/pal_diagnostic/pal_diagnostic.asm
      tests/fixtures/pal_diagnostic/pal_diagnostic_expectations.h
    RESULT_VARIABLE TWX_PAL_CTRL_B_ADD ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO_B}" commit -q -m "snapshot fixture"
    RESULT_VARIABLE TWX_PAL_CTRL_B_COMMIT ERROR_QUIET)
  if(NOT TWX_PAL_CTRL_B_ADD EQUAL 0 OR NOT TWX_PAL_CTRL_B_COMMIT EQUAL 0)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: could not build control repository B")
  endif()
  file(WRITE "${TWX_PAL_CTRL_FIXTURE_B}/pal_diagnostic_order.lock.cmake"
    "set(TWX_PAL_DIAG_EXPECTATIONS_COMMIT \"${TWX_PAL_DIAG_EXPECTATIONS_COMMIT}\")\n"
    "set(TWX_PAL_DIAG_GUEST_COMMIT \"${TWX_PAL_DIAG_GUEST_COMMIT}\")\n")

  set(TWX_PAL_DIAG_ROOT "${TWX_PAL_CTRL_REPO_B}")

  # snapshot: the recorded commits are absent from the single-commit repo, so the
  # guard reports the digest-only result with a valid binding.
  twx_pal_order_proof("${TWX_PAL_CTRL_FIXTURE_B}"
    "${TWX_PAL_DIAG_EXPECTATIONS_COMMIT}" "${TWX_PAL_DIAG_GUEST_COMMIT}"
    TWX_PAL_CTRL_RESULT TWX_PAL_CTRL_DETAIL)
  if(NOT TWX_PAL_CTRL_RESULT STREQUAL "unavailable")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the snapshot repo reported '${TWX_PAL_CTRL_RESULT}': ${TWX_PAL_CTRL_DETAIL}")
  endif()
  message(STATUS "PAL_DIAGNOSTIC_ORDER_CONTROL_DIGEST_ONLY: snapshot (${TWX_PAL_CTRL_RESULT})")

  # snapshot pair-substituted: the same substitution is refused in the snapshot
  # tree, proving the digest control is non-vacuous with no history at all.
  twx_pal_order_substitute_fixture("${TWX_PAL_CTRL_FIXTURE_B}"
    "${TWX_PAL_DIAG_ORDER_WORK_DIR}/repo-b-substituted")
  twx_pal_order_proof("${TWX_PAL_DIAG_ORDER_WORK_DIR}/repo-b-substituted"
    "${TWX_PAL_DIAG_EXPECTATIONS_COMMIT}" "${TWX_PAL_DIAG_GUEST_COMMIT}"
    TWX_PAL_CTRL_RESULT TWX_PAL_CTRL_DETAIL)
  if(NOT TWX_PAL_CTRL_RESULT STREQUAL "digest")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the substituted pair reported '${TWX_PAL_CTRL_RESULT}' in repo B: ${TWX_PAL_CTRL_DETAIL}")
  endif()
  message(STATUS "PAL_DIAGNOSTIC_ORDER_CONTROL_REJECTED: snapshot-pair-substituted (${TWX_PAL_CTRL_RESULT})")

  # Repo C: real history with the expectations header committed first and the
  # guest second, so the present-commit path (commit resolution, add-commit
  # re-derivation and ancestry) returns ok on every OS, including the Windows
  # runner that never reached this path before. A second mode supplies a
  # non-commit guest value and requires the self-describing unavailable detail.
  set(TWX_PAL_CTRL_REPO_C "${TWX_PAL_DIAG_ORDER_WORK_DIR}/repo-c")
  set(TWX_PAL_CTRL_FIXTURE_C "${TWX_PAL_CTRL_REPO_C}/tests/fixtures/pal_diagnostic")
  twx_pal_order_copy_fixture("${TWX_PAL_CTRL_FIXTURE_C}")
  execute_process(
    COMMAND git init -q "${TWX_PAL_CTRL_REPO_C}"
    RESULT_VARIABLE TWX_PAL_CTRL_C_INIT
    ERROR_QUIET)
  if(NOT TWX_PAL_CTRL_C_INIT EQUAL 0)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: git init failed for control repo C")
  endif()
  execute_process(COMMAND git -C "${TWX_PAL_CTRL_REPO_C}" config user.email "control@example.invalid" ERROR_QUIET)
  execute_process(COMMAND git -C "${TWX_PAL_CTRL_REPO_C}" config user.name "control" ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO_C}" add tests/fixtures/pal_diagnostic/pal_diagnostic_expectations.h
    RESULT_VARIABLE TWX_PAL_CTRL_C_ADD_EXPECT ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO_C}" commit -q -m "add expectations"
    RESULT_VARIABLE TWX_PAL_CTRL_C_COMMIT_EXPECT ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO_C}" rev-parse HEAD
    RESULT_VARIABLE TWX_PAL_CTRL_C_REV_EXPECT
    OUTPUT_VARIABLE TWX_PAL_CTRL_C_EXPECT
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO_C}" add tests/fixtures/pal_diagnostic/pal_diagnostic.asm
    RESULT_VARIABLE TWX_PAL_CTRL_C_ADD_GUEST ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO_C}" commit -q -m "add guest"
    RESULT_VARIABLE TWX_PAL_CTRL_C_COMMIT_GUEST ERROR_QUIET)
  execute_process(
    COMMAND git -C "${TWX_PAL_CTRL_REPO_C}" rev-parse HEAD
    RESULT_VARIABLE TWX_PAL_CTRL_C_REV_GUEST
    OUTPUT_VARIABLE TWX_PAL_CTRL_C_GUEST
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  string(REPLACE "\r" "" TWX_PAL_CTRL_C_EXPECT "${TWX_PAL_CTRL_C_EXPECT}")
  string(REPLACE "\r" "" TWX_PAL_CTRL_C_GUEST "${TWX_PAL_CTRL_C_GUEST}")
  if(NOT TWX_PAL_CTRL_C_ADD_EXPECT EQUAL 0 OR NOT TWX_PAL_CTRL_C_COMMIT_EXPECT EQUAL 0 OR
     NOT TWX_PAL_CTRL_C_ADD_GUEST EQUAL 0 OR NOT TWX_PAL_CTRL_C_COMMIT_GUEST EQUAL 0 OR
     NOT TWX_PAL_CTRL_C_REV_EXPECT EQUAL 0 OR NOT TWX_PAL_CTRL_C_REV_GUEST EQUAL 0 OR
     "${TWX_PAL_CTRL_C_EXPECT}" STREQUAL "" OR "${TWX_PAL_CTRL_C_GUEST}" STREQUAL "")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: could not build control repository C")
  endif()
  file(WRITE "${TWX_PAL_CTRL_FIXTURE_C}/pal_diagnostic_order.lock.cmake"
    "set(TWX_PAL_DIAG_EXPECTATIONS_COMMIT \"${TWX_PAL_CTRL_C_EXPECT}\")\n"
    "set(TWX_PAL_DIAG_GUEST_COMMIT \"${TWX_PAL_CTRL_C_GUEST}\")\n")

  set(TWX_PAL_DIAG_ROOT "${TWX_PAL_CTRL_REPO_C}")

  # ordered: the expectations add-commit is an ancestor of the guest add-commit,
  # so the present-commit path resolves commits, re-derives both add-commits and
  # confirms ancestry on every OS.
  twx_pal_order_proof("${TWX_PAL_CTRL_FIXTURE_C}" "${TWX_PAL_CTRL_C_EXPECT}" "${TWX_PAL_CTRL_C_GUEST}"
    TWX_PAL_CTRL_RESULT TWX_PAL_CTRL_DETAIL)
  if(NOT TWX_PAL_CTRL_RESULT STREQUAL "ok")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the ordered repository reported '${TWX_PAL_CTRL_RESULT}': ${TWX_PAL_CTRL_DETAIL}")
  endif()
  message(STATUS "PAL_DIAGNOSTIC_ORDER_CONTROL_OK: ordered (${TWX_PAL_CTRL_RESULT})")

  # diagnostic: a non-commit guest value must be refused as unavailable, and the
  # detail must name the rev-parse probe and its fatal stderr, so a future
  # portability failure self-describes instead of surfacing as a bare code.
  twx_pal_order_proof("${TWX_PAL_CTRL_FIXTURE_C}" "${TWX_PAL_CTRL_C_EXPECT}" "not-a-commit"
    TWX_PAL_CTRL_RESULT TWX_PAL_CTRL_DETAIL)
  if(NOT TWX_PAL_CTRL_RESULT STREQUAL "unavailable")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the bogus guest commit reported '${TWX_PAL_CTRL_RESULT}': ${TWX_PAL_CTRL_DETAIL}")
  endif()
  string(FIND "${TWX_PAL_CTRL_DETAIL}" "rev-parse" TWX_PAL_CTRL_DIAG_REV_POS)
  string(FIND "${TWX_PAL_CTRL_DETAIL}" "fatal:" TWX_PAL_CTRL_DIAG_FATAL_POS)
  if(TWX_PAL_CTRL_DIAG_REV_POS EQUAL -1 OR TWX_PAL_CTRL_DIAG_FATAL_POS EQUAL -1)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_CONTROL_VACUOUS: the bogus-commit detail did not name rev-parse and fatal: ${TWX_PAL_CTRL_DETAIL}")
  endif()
  message(STATUS "PAL_DIAGNOSTIC_ORDER_CONTROL_DIAGNOSTIC: unavailable")

  message(STATUS "PAL_DIAGNOSTIC_ORDER_CONTROLS_OK modes=9")
  file(REMOVE_RECURSE "${TWX_PAL_DIAG_ORDER_WORK_DIR}")
  return()
endif()

twx_pal_order_proof("${TWX_PAL_DIAG_FIXTURE_DIR}"
  "${TWX_PAL_DIAG_EXPECTATIONS_COMMIT}" "${TWX_PAL_DIAG_GUEST_COMMIT}"
  TWX_PAL_ORDER_RESULT TWX_PAL_ORDER_DETAIL)
if(TWX_PAL_ORDER_RESULT STREQUAL "ok")
  message(STATUS "PAL_DIAGNOSTIC_ORDER_OK: expectations add-commit is an ancestor of the guest add-commit")
elseif(TWX_PAL_ORDER_RESULT STREQUAL "unavailable")
  message(STATUS "${TWX_PAL_ORDER_DETAIL}")
  message(STATUS "PAL_DIAGNOSTIC_ORDER_DIGEST_PROOF_OK: the guest source commits to the frozen expectations digest ${TWX_PAL_DIAG_EXPECTATIONS_SHA256}")
elseif(TWX_PAL_ORDER_RESULT STREQUAL "input")
  message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: ${TWX_PAL_ORDER_DETAIL}")
elseif(TWX_PAL_ORDER_RESULT STREQUAL "violation")
  message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_VIOLATION: ${TWX_PAL_ORDER_DETAIL}")
elseif(TWX_PAL_ORDER_RESULT STREQUAL "digest")
  message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_DIGEST: ${TWX_PAL_ORDER_DETAIL}")
else()
  message(FATAL_ERROR "PAL_DIAGNOSTIC_ORDER_INPUT: the guard produced no status")
endif()
