# Negative controls for the SingleStepTests data layer. Offline: every case
# builds its inputs inside a fresh marked directory under TWX_SST_CONTROL_ROOT,
# runs the real script under test, and passes only when that script fails with
# the expected diagnostic code.
#
#   cmake -DTWX_SST_CONTROL=<case> -DTWX_SST_CONTROL_ROOT=<dir> \
#         -DTWX_SST_SCRIPTS=<scripts dir> -DTWX_SST_SUBSET_TOOL=<sst_subset> \
#         [-DTWX_SST_FIXTURE_SRC=<tests/fixtures/sst6502>] -P tests/sst_controls.cmake
cmake_minimum_required(VERSION 3.21)

foreach(REQUIRED IN ITEMS TWX_SST_CONTROL TWX_SST_CONTROL_ROOT TWX_SST_SCRIPTS)
  if(NOT DEFINED ${REQUIRED} OR "${${REQUIRED}}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: ${REQUIRED} is required")
  endif()
endforeach()

set(SSTC_MARKER_NAME ".twx-sst-control-owner")

# Fresh per-case directory carrying an owner marker; reused names are removed
# only when they carry the marker.
function(sstc_fresh_case NAME OUT_DIR)
  file(MAKE_DIRECTORY "${TWX_SST_CONTROL_ROOT}")
  set(DIR "${TWX_SST_CONTROL_ROOT}/${NAME}")
  if(EXISTS "${DIR}" OR IS_SYMLINK "${DIR}")
    if(IS_SYMLINK "${DIR}" OR NOT IS_DIRECTORY "${DIR}"
       OR NOT EXISTS "${DIR}/${SSTC_MARKER_NAME}")
      message(FATAL_ERROR "HARNESS_FAILURE: refusing to reuse unowned ${NAME}")
    endif()
    file(REMOVE_RECURSE "${DIR}")
  endif()
  file(MAKE_DIRECTORY "${DIR}")
  file(WRITE "${DIR}/${SSTC_MARKER_NAME}" "${NAME}\n")
  set(${OUT_DIR} "${DIR}" PARENT_SCOPE)
endfunction()

function(sstc_cleanup DIR)
  if(IS_DIRECTORY "${DIR}" AND NOT IS_SYMLINK "${DIR}" AND EXISTS "${DIR}/${SSTC_MARKER_NAME}")
    file(REMOVE_RECURSE "${DIR}")
  endif()
endfunction()

# Run a script; require failure and the expected code in its diagnostics.
function(sstc_expect_failure LABEL EXPECTED_CODE SCRIPT)
  set(ARGS ${ARGN})
  execute_process(
    COMMAND "${CMAKE_COMMAND}" ${ARGS} -P "${TWX_SST_SCRIPTS}/${SCRIPT}"
    RESULT_VARIABLE RESULT
    OUTPUT_VARIABLE OUTPUT
    ERROR_VARIABLE ERROR_TEXT
    TIMEOUT 25)
  if(RESULT EQUAL 0)
    message(FATAL_ERROR "SST_CONTROL_UNEXPECTED_SUCCESS: ${LABEL}: ${SCRIPT} accepted a bad input")
  endif()
  string(FIND "${OUTPUT}${ERROR_TEXT}" "${EXPECTED_CODE}:" CODE_AT)
  if(CODE_AT EQUAL -1)
    message(FATAL_ERROR
      "SST_CONTROL_WRONG_CODE: ${LABEL}: expected ${EXPECTED_CODE}, got: ${OUTPUT}${ERROR_TEXT}")
  endif()
  # Optional: the caller may set SSTC_DETAIL to pin the specific reason.
  if(DEFINED SSTC_DETAIL)
    string(FIND "${OUTPUT}${ERROR_TEXT}" "${SSTC_DETAIL}" DETAIL_AT)
    if(DETAIL_AT EQUAL -1)
      message(FATAL_ERROR
        "SST_CONTROL_WRONG_CODE: ${LABEL}: expected detail '${SSTC_DETAIL}', got: ${OUTPUT}${ERROR_TEXT}")
    endif()
  endif()
  message(STATUS "SST_CONTROL_OK ${LABEL}: ${EXPECTED_CODE}")
endfunction()

# Synthetic one-opcode archive manifest (project-authored bytes only).
function(sstc_write_synthetic_manifest PATH EXPECTED_TEXT)
  string(SHA256 TEXT_SHA256 "${EXPECTED_TEXT}")
  string(LENGTH "${EXPECTED_TEXT}" TEXT_LENGTH)
  file(WRITE "${PATH}"
    "set(TWX_SST_COMMIT \"2f6980a2d95757486c7bee24355c360e40e2a224\")\n"
    "set(TWX_SST_OPCODES \"ea\")\n"
    "set(TWX_SST_FULL_SIZE_ea ${TEXT_LENGTH})\n"
    "set(TWX_SST_FULL_SHA256_ea \"${TEXT_SHA256}\")\n")
endfunction()

function(sstc_archive_args DIR OUT_ARGS)
  set(${OUT_ARGS}
    -DTWX_SST_MODE=archive
    "-DTWX_SST_ONLY=ea"
    "-DTWX_SST_MANIFEST=${DIR}/manifest.cmake"
    "-DTWX_SST_ARCHIVE=${DIR}/archive"
    "-DTWX_SST_VECTOR_DIR=${DIR}/vectors"
    "-DTWX_SST_SUBSET_TOOL=${TWX_SST_SUBSET_TOOL}"
    PARENT_SCOPE)
endfunction()

function(sstc_case_archive_wrong_digest)
  sstc_fresh_case(archive-wrong-digest DIR)
  file(MAKE_DIRECTORY "${DIR}/archive" "${DIR}/vectors")
  sstc_write_synthetic_manifest("${DIR}/manifest.cmake" "synthetic content A\n")
  file(WRITE "${DIR}/archive/ea.json" "synthetic content B\n")
  sstc_archive_args("${DIR}" ARGS)
  sstc_expect_failure(archive-wrong-digest SST_ARCHIVE_HASH sst-verify.cmake ${ARGS})
  sstc_cleanup("${DIR}")
endfunction()

function(sstc_case_archive_missing)
  sstc_fresh_case(archive-missing DIR)
  file(MAKE_DIRECTORY "${DIR}/archive" "${DIR}/vectors")
  sstc_write_synthetic_manifest("${DIR}/manifest.cmake" "synthetic content A\n")
  sstc_archive_args("${DIR}" ARGS)
  sstc_expect_failure(archive-missing SST_ARCHIVE_MISSING sst-verify.cmake ${ARGS})
  sstc_cleanup("${DIR}")
endfunction()

function(sstc_case_archive_wrong_size)
  sstc_fresh_case(archive-wrong-size DIR)
  file(MAKE_DIRECTORY "${DIR}/archive" "${DIR}/vectors")
  sstc_write_synthetic_manifest("${DIR}/manifest.cmake" "synthetic content A\n")
  file(WRITE "${DIR}/archive/ea.json" "short\n")
  sstc_archive_args("${DIR}" ARGS)
  sstc_expect_failure(archive-wrong-size SST_ARCHIVE_SIZE sst-verify.cmake ${ARGS})
  sstc_cleanup("${DIR}")
endfunction()

function(sstc_provision_args DIR OUT_ARGS)
  set(${OUT_ARGS}
    -DTWX_SST_MODE=record
    "-DTWX_SST_ONLY=ea"
    "-DTWX_SST_MANIFEST_OUT=${DIR}/out/manifest.cmake"
    PARENT_SCOPE)
endfunction()

function(sstc_case_provision_symlink_dest)
  sstc_fresh_case(provision-symlink-dest DIR)
  file(MAKE_DIRECTORY "${DIR}/elsewhere")
  file(CREATE_LINK "${DIR}/elsewhere" "${DIR}/link" SYMBOLIC)
  sstc_provision_args("${DIR}" ARGS)
  set(SSTC_DETAIL "symlink component")
  sstc_expect_failure(provision-symlink-dest SST_DEST_UNSAFE sst-provision.cmake
    ${ARGS} "-DTWX_SST_DEST=${DIR}/link")
  # A path whose parent component is the symlink is refused as well.
  sstc_expect_failure(provision-symlink-parent SST_DEST_UNSAFE sst-provision.cmake
    ${ARGS} "-DTWX_SST_DEST=${DIR}/link/child")
  unset(SSTC_DETAIL)
  sstc_cleanup("${DIR}")
endfunction()

function(sstc_case_provision_foreign_owner)
  sstc_fresh_case(provision-foreign-owner DIR)
  file(MAKE_DIRECTORY "${DIR}/foreign")
  file(WRITE "${DIR}/foreign/keep.txt" "not ours\n")
  sstc_provision_args("${DIR}" ARGS)
  set(SSTC_DETAIL "lacks the owner marker")
  sstc_expect_failure(provision-foreign-owner SST_DEST_UNSAFE sst-provision.cmake
    ${ARGS} "-DTWX_SST_DEST=${DIR}/foreign")
  if(NOT EXISTS "${DIR}/foreign/keep.txt" OR EXISTS "${DIR}/foreign/.twx-sst-owner")
    message(FATAL_ERROR "SST_CONTROL_SIDE_EFFECT: foreign directory was modified")
  endif()
  # A regular file in place of the directory is refused too.
  file(WRITE "${DIR}/plainfile" "x\n")
  set(SSTC_DETAIL "exists and is not a directory")
  sstc_expect_failure(provision-file-dest SST_DEST_UNSAFE sst-provision.cmake
    ${ARGS} "-DTWX_SST_DEST=${DIR}/plainfile")
  unset(SSTC_DETAIL)
  sstc_cleanup("${DIR}")
endfunction()

function(sstc_case_provision_bad_opcode)
  sstc_fresh_case(provision-bad-opcode DIR)
  foreach(BAD IN ITEMS "zz" "../x" "EA" "e")
    string(REPLACE ";" "," BAD_LABEL "${BAD}")
    set(ARGS -DTWX_SST_MODE=record "-DTWX_SST_MANIFEST_OUT=${DIR}/out/manifest.cmake"
      "-DTWX_SST_DEST=${DIR}/dest")
    sstc_expect_failure("provision-bad-opcode(${BAD_LABEL})" SST_MANIFEST_INVALID
      sst-provision.cmake ${ARGS} "-DTWX_SST_ONLY=${BAD}")
  endforeach()
  if(EXISTS "${DIR}/dest")
    message(FATAL_ERROR "SST_CONTROL_SIDE_EFFECT: a refused opcode still created the destination")
  endif()
  sstc_cleanup("${DIR}")
endfunction()

function(sstc_case_provision_tree_mismatch)
  sstc_fresh_case(provision-tree-mismatch DIR)
  file(WRITE "${DIR}/commit.json"
    "{\"sha\":\"2f6980a2d95757486c7bee24355c360e40e2a224\",\"tree\":{\"sha\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"}}\n")
  file(WRITE "${DIR}/tree.json"
    "{\"sha\":\"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\",\"tree\":[],\"truncated\":false}\n")
  sstc_provision_args("${DIR}" ARGS)
  sstc_expect_failure(provision-tree-mismatch SST_TREE_MISMATCH sst-provision.cmake
    ${ARGS} "-DTWX_SST_DEST=${DIR}/dest"
    "-DTWX_SST_TREE_JSON=${DIR}/tree.json" "-DTWX_SST_COMMIT_JSON=${DIR}/commit.json")
  # No file may have been downloaded before the refusal.
  file(GLOB DOWNLOADED "${DIR}/dest/*.json" "${DIR}/dest/LICENSE*")
  if(NOT "${DOWNLOADED}" STREQUAL "")
    message(FATAL_ERROR "SST_CONTROL_SIDE_EFFECT: files were downloaded before the tree check")
  endif()
  # One offline file without the other is refused as invalid.
  sstc_expect_failure(provision-one-json SST_MANIFEST_INVALID sst-provision.cmake
    ${ARGS} "-DTWX_SST_DEST=${DIR}/dest2" "-DTWX_SST_TREE_JSON=${DIR}/tree.json")
  sstc_cleanup("${DIR}")
endfunction()

# --- committed-fixture controls (subset mode) -----------------------------
function(sstc_fixture_copy NAME OUT_DIR)
  if(NOT DEFINED TWX_SST_FIXTURE_SRC OR NOT IS_DIRECTORY "${TWX_SST_FIXTURE_SRC}")
    message(FATAL_ERROR "HARNESS_FAILURE: TWX_SST_FIXTURE_SRC is required for ${NAME}")
  endif()
  sstc_fresh_case("${NAME}" DIR)
  file(COPY "${TWX_SST_FIXTURE_SRC}/vectors" DESTINATION "${DIR}")
  file(COPY "${TWX_SST_FIXTURE_SRC}/manifest.cmake"
    "${TWX_SST_FIXTURE_SRC}/LICENSE-MIT" "${TWX_SST_FIXTURE_SRC}/NOTICE.md"
    DESTINATION "${DIR}")
  set(${OUT_DIR} "${DIR}" PARENT_SCOPE)
endfunction()

function(sstc_verify_args DIR OUT_ARGS)
  set(${OUT_ARGS}
    -DTWX_SST_MODE=subset
    "-DTWX_SST_MANIFEST=${DIR}/manifest.cmake"
    "-DTWX_SST_VECTOR_DIR=${DIR}/vectors"
    "-DTWX_SST_FIXTURE_DIR=${DIR}"
    PARENT_SCOPE)
endfunction()

function(sstc_first_opcode DIR OUT_OPCODE)
  include("${DIR}/manifest.cmake")
  list(GET TWX_SST_OPCODES 0 FIRST)
  set(${OUT_OPCODE} "${FIRST}" PARENT_SCOPE)
endfunction()

function(sstc_flip_first_digit PATH)
  file(READ "${PATH}" TEXT)
  string(REGEX MATCH "[0-9]" DIGIT "${TEXT}")
  if("${DIGIT}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: no digit to alter in ${PATH}")
  endif()
  string(FIND "${TEXT}" "${DIGIT}" AT)
  if(DIGIT STREQUAL "1")
    set(REPLACEMENT "2")
  else()
    set(REPLACEMENT "1")
  endif()
  string(SUBSTRING "${TEXT}" 0 ${AT} HEAD)
  math(EXPR TAIL_AT "${AT} + 1")
  string(SUBSTRING "${TEXT}" ${TAIL_AT} -1 TAIL)
  file(WRITE "${PATH}" "${HEAD}${REPLACEMENT}${TAIL}")
endfunction()

function(sstc_case_manifest_wrong_digest)
  sstc_fixture_copy(manifest-wrong-digest DIR)
  sstc_first_opcode("${DIR}" OP)
  sstc_flip_first_digit("${DIR}/vectors/${OP}.json")
  sstc_verify_args("${DIR}" ARGS)
  sstc_expect_failure(manifest-wrong-digest SST_MANIFEST_DIGEST sst-verify.cmake ${ARGS})
  sstc_cleanup("${DIR}")
endfunction()

function(sstc_case_manifest_missing_file)
  sstc_fixture_copy(manifest-missing-file DIR)
  sstc_first_opcode("${DIR}" OP)
  file(REMOVE "${DIR}/vectors/${OP}.json")
  sstc_verify_args("${DIR}" ARGS)
  sstc_expect_failure(manifest-missing-file SST_MANIFEST_MISSING sst-verify.cmake ${ARGS})
  sstc_cleanup("${DIR}")
endfunction()

function(sstc_case_manifest_extra_file)
  sstc_fixture_copy(manifest-extra-file DIR)
  file(WRITE "${DIR}/vectors/02.json" "[]\n")
  sstc_verify_args("${DIR}" ARGS)
  sstc_expect_failure(manifest-extra-file SST_MANIFEST_EXTRA sst-verify.cmake ${ARGS})
  sstc_cleanup("${DIR}")
endfunction()

function(sstc_case_license_altered)
  sstc_fixture_copy(license-altered DIR)
  file(READ "${DIR}/LICENSE-MIT" TEXT)
  string(REPLACE "Software" "Softwore" TEXT "${TEXT}")
  file(WRITE "${DIR}/LICENSE-MIT" "${TEXT}")
  sstc_verify_args("${DIR}" ARGS)
  sstc_expect_failure(license-altered SST_LICENSE_ALTERED sst-verify.cmake ${ARGS})
  sstc_cleanup("${DIR}")
endfunction()

function(sstc_case_notice_missing)
  sstc_fixture_copy(notice-missing DIR)
  file(REMOVE "${DIR}/NOTICE.md")
  sstc_verify_args("${DIR}" ARGS)
  sstc_expect_failure(notice-missing SST_NOTICE_MISSING sst-verify.cmake ${ARGS})
  sstc_cleanup("${DIR}")
endfunction()

function(sstc_case_notice_private)
  sstc_fixture_copy(notice-private DIR)
  # Assembled from fragments so no committed file contains a private path.
  set(PRIVATE_PATH "/Us" "ers/" "someone/" "work/file")
  string(CONCAT PRIVATE_PATH ${PRIVATE_PATH})
  file(APPEND "${DIR}/NOTICE.md" "\nSee ${PRIVATE_PATH} for details.\n")
  sstc_verify_args("${DIR}" ARGS)
  sstc_expect_failure(notice-private SST_NOTICE_PRIVATE sst-verify.cmake ${ARGS})
  sstc_cleanup("${DIR}")
endfunction()

# Manual self-check of the control framework: a valid input must make the
# control itself fail, never pass.
function(sstc_case_control_sees_success)
  sstc_fresh_case(control-sees-success DIR)
  file(MAKE_DIRECTORY "${DIR}/archive" "${DIR}/vectors")
  sstc_write_synthetic_manifest("${DIR}/manifest.cmake" "synthetic content A\n")
  file(WRITE "${DIR}/vectors/ea.json" "unused\n")
  set(ARGS
    -DTWX_SST_MODE=subset "-DTWX_SST_ONLY=ea"
    "-DTWX_SST_MANIFEST=${DIR}/manifest.cmake"
    "-DTWX_SST_VECTOR_DIR=${DIR}/vectors")
  file(APPEND "${DIR}/manifest.cmake"
    "set(TWX_SST_SUBSET_BYTES_ea 7)\n"
    "set(TWX_SST_SUBSET_SHA256_ea \"")
  file(SHA256 "${DIR}/vectors/ea.json" SELF_SHA256)
  file(APPEND "${DIR}/manifest.cmake" "${SELF_SHA256}\")\n")
  sstc_expect_failure(control-sees-success SST_MANIFEST_DIGEST sst-verify.cmake ${ARGS})
  sstc_cleanup("${DIR}")
endfunction()

if(TWX_SST_CONTROL STREQUAL "archive-wrong-digest")
  sstc_case_archive_wrong_digest()
elseif(TWX_SST_CONTROL STREQUAL "archive-missing")
  sstc_case_archive_missing()
  sstc_case_archive_wrong_size()
elseif(TWX_SST_CONTROL STREQUAL "provision-all")
  sstc_case_provision_symlink_dest()
  sstc_case_provision_foreign_owner()
  sstc_case_provision_bad_opcode()
elseif(TWX_SST_CONTROL STREQUAL "provision-tree-mismatch")
  sstc_case_provision_tree_mismatch()
elseif(TWX_SST_CONTROL STREQUAL "manifest-wrong-digest")
  sstc_case_manifest_wrong_digest()
elseif(TWX_SST_CONTROL STREQUAL "manifest-missing-file")
  sstc_case_manifest_missing_file()
elseif(TWX_SST_CONTROL STREQUAL "manifest-extra-file")
  sstc_case_manifest_extra_file()
elseif(TWX_SST_CONTROL STREQUAL "license-altered")
  sstc_case_license_altered()
elseif(TWX_SST_CONTROL STREQUAL "notice-missing")
  sstc_case_notice_missing()
elseif(TWX_SST_CONTROL STREQUAL "notice-private")
  sstc_case_notice_private()
elseif(TWX_SST_CONTROL STREQUAL "control-sees-success")
  sstc_case_control_sees_success()
else()
  message(FATAL_ERROR "HARNESS_FAILURE: unknown TWX_SST_CONTROL=${TWX_SST_CONTROL}")
endif()
message(STATUS "SST_CONTROL_PASS ${TWX_SST_CONTROL}")
