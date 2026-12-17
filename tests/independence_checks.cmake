cmake_minimum_required(VERSION 3.21)

# Shared, snapshot-safe checks for the frozen-model independence gates.
#
# The published repository is a fresh-history snapshot: a clone carries one
# commit per publish, not the local development history. The historical
# derivation commits therefore cannot be the operative evidence. Each gate
# instead:
#
#   1. re-hashes every frozen model file against a pinned digest recorded in a
#      tracked lock file or admission manifest and in tests/fixtures/PROVENANCE.md;
#   2. requires the recorded baseline and model commit to appear in PROVENANCE.md;
#   3. keeps the structural checks that the model is literal data with no
#      project include and is not a byte copy of an implementation source; and
#   4. runs the live `git diff <baseline>..<model-commit>` only when those
#      commits happen to be present (the local development repository), and
#      compares the live change set with the recorded one.
#
# A missing history is a visible `<MARKER>_HISTORY_UNAVAILABLE` status, never a
# silent pass. Replacing a model with implementation output changes its digest
# and fails closed.

function(twx_independence_fail MARKER DETAIL)
  message(FATAL_ERROR "${MARKER}_FAIL: ${DETAIL}")
endfunction()

function(twx_independence_require_regular_file PATH LABEL MARKER)
  if(NOT EXISTS "${PATH}" OR IS_DIRECTORY "${PATH}" OR IS_SYMLINK "${PATH}")
    twx_independence_fail("${MARKER}" "${LABEL} is not a regular file: ${PATH}")
  endif()
endfunction()

function(twx_independence_check_digest PATH EXPECTED LABEL MARKER)
  twx_independence_require_regular_file("${PATH}" "${LABEL}" "${MARKER}")
  string(LENGTH "${EXPECTED}" TWX_EXPECTED_LENGTH)
  if(NOT TWX_EXPECTED_LENGTH EQUAL 64 OR
     NOT "${EXPECTED}" MATCHES "^[0-9a-f]+$")
    twx_independence_fail("${MARKER}" "${LABEL} has no pinned 64-hex digest")
  endif()
  file(SHA256 "${PATH}" TWX_ACTUAL)
  if(NOT TWX_ACTUAL STREQUAL "${EXPECTED}")
    twx_independence_fail("${MARKER}"
      "${LABEL} digest ${TWX_ACTUAL} differs from pinned ${EXPECTED}")
  endif()
endfunction()

function(twx_independence_check_not_implementation MODEL_DIGEST ROOT MARKER LABEL)
  file(GLOB TWX_IMPLEMENTATION_FILES
    "${ROOT}/src/*.c" "${ROOT}/src/*.h" "${ROOT}/include/*.h")
  if(NOT TWX_IMPLEMENTATION_FILES)
    twx_independence_fail("${MARKER}" "no implementation sources found under ${ROOT}")
  endif()
  foreach(TWX_IMPLEMENTATION IN LISTS TWX_IMPLEMENTATION_FILES)
    file(SHA256 "${TWX_IMPLEMENTATION}" TWX_IMPLEMENTATION_DIGEST)
    if(TWX_IMPLEMENTATION_DIGEST STREQUAL "${MODEL_DIGEST}")
      twx_independence_fail("${MARKER}"
        "${LABEL} is byte-identical to implementation source ${TWX_IMPLEMENTATION}")
    endif()
  endforeach()
endfunction()

function(twx_independence_require_doc_text DOC NEEDLE MARKER DETAIL)
  twx_independence_require_regular_file("${DOC}" "provenance document" "${MARKER}")
  file(READ "${DOC}" TWX_DOC_TEXT)
  string(FIND "${TWX_DOC_TEXT}" "${NEEDLE}" TWX_NEEDLE_POSITION)
  if(TWX_NEEDLE_POSITION EQUAL -1)
    twx_independence_fail("${MARKER}"
      "${DETAIL} is absent from ${DOC}: ${NEEDLE}")
  endif()
endfunction()

function(twx_independence_require_recorded_history DOC BASELINE MODEL_COMMIT MARKER)
  if("${BASELINE}" STREQUAL "" OR "${MODEL_COMMIT}" STREQUAL "")
    twx_independence_fail("${MARKER}" "baseline and model commit are required")
  endif()
  # A gate over an empty range is not evidence of independence.
  if("${BASELINE}" STREQUAL "${MODEL_COMMIT}")
    twx_independence_fail("${MARKER}" "baseline equals model commit")
  endif()
  twx_independence_require_doc_text(
    "${DOC}" "${BASELINE}" "${MARKER}" "recorded baseline")
  twx_independence_require_doc_text(
    "${DOC}" "${MODEL_COMMIT}" "${MARKER}" "recorded model commit")
endfunction()

function(twx_independence_check_live_history
    ROOT BASELINE MODEL_COMMIT CHANGED_PATHS MARKER)
  execute_process(
    COMMAND git rev-parse --is-inside-work-tree
    WORKING_DIRECTORY "${ROOT}"
    RESULT_VARIABLE TWX_GIT_RESULT
    OUTPUT_VARIABLE TWX_GIT_OUTPUT
    ERROR_QUIET)
  string(STRIP "${TWX_GIT_OUTPUT}" TWX_GIT_OUTPUT)
  if(NOT TWX_GIT_RESULT EQUAL 0 OR NOT TWX_GIT_OUTPUT STREQUAL "true")
    message(STATUS
      "${MARKER}_HISTORY_UNAVAILABLE: ${ROOT} is not a git work tree; pinned model digests and recorded provenance verified")
    return()
  endif()
  foreach(TWX_SHA IN ITEMS "${BASELINE}" "${MODEL_COMMIT}")
    execute_process(
      COMMAND git cat-file -e "${TWX_SHA}^{commit}"
      WORKING_DIRECTORY "${ROOT}"
      RESULT_VARIABLE TWX_CAT_RESULT
      ERROR_QUIET)
    if(NOT TWX_CAT_RESULT EQUAL 0)
      message(STATUS
        "${MARKER}_HISTORY_UNAVAILABLE: commit ${TWX_SHA} is not in this clone; pinned model digests and recorded provenance verified")
      return()
    endif()
  endforeach()
  execute_process(
    COMMAND git diff --name-only "${BASELINE}..${MODEL_COMMIT}"
    WORKING_DIRECTORY "${ROOT}"
    RESULT_VARIABLE TWX_DIFF_RESULT
    OUTPUT_VARIABLE TWX_DIFF_OUTPUT
    ERROR_VARIABLE TWX_DIFF_ERROR)
  if(NOT TWX_DIFF_RESULT EQUAL 0)
    twx_independence_fail("${MARKER}" "git diff failed: ${TWX_DIFF_ERROR}")
  endif()
  string(REPLACE "\r\n" "\n" TWX_DIFF_OUTPUT "${TWX_DIFF_OUTPUT}")
  string(STRIP "${TWX_DIFF_OUTPUT}" TWX_DIFF_OUTPUT)
  if(TWX_DIFF_OUTPUT STREQUAL "")
    twx_independence_fail("${MARKER}"
      "empty change set between ${BASELINE} and ${MODEL_COMMIT}")
  endif()
  string(REPLACE "\n" ";" TWX_LIVE_PATHS "${TWX_DIFF_OUTPUT}")
  list(SORT TWX_LIVE_PATHS)
  set(TWX_RECORDED_PATHS "${CHANGED_PATHS}")
  list(SORT TWX_RECORDED_PATHS)
  if(NOT TWX_LIVE_PATHS STREQUAL TWX_RECORDED_PATHS)
    twx_independence_fail("${MARKER}"
      "live change set '${TWX_LIVE_PATHS}' differs from recorded '${TWX_RECORDED_PATHS}'")
  endif()
  foreach(TWX_PATH IN LISTS TWX_LIVE_PATHS)
    if(TWX_PATH MATCHES "^src/" OR TWX_PATH MATCHES "^include/")
      twx_independence_fail("${MARKER}"
        "project path in model commit: ${TWX_PATH}")
    endif()
  endforeach()
  message(STATUS
    "${MARKER}_HISTORY_VERIFIED: live change set matches the recorded provenance")
endfunction()
