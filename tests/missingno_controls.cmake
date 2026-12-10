# Negative controls for the offline missingno fixture verifier. Every case
# copies the committed fixture into a fresh owner-marked case directory under
# TWX_MISSINGNO_CONTROL_ROOT, applies exactly one mutation, runs the real
# verifier and passes only when it fails with the expected diagnostic code.
#
#   cmake -DTWX_MISSINGNO_CONTROL=<case> \
#         -DTWX_MISSINGNO_CONTROL_ROOT=<dir> \
#         -DTWX_MISSINGNO_SCRIPTS=<scripts dir> \
#         -DTWX_MISSINGNO_FIXTURE_SRC=<tests/fixtures/missingno> \
#         -P tests/missingno_controls.cmake
cmake_minimum_required(VERSION 3.21)

foreach(REQUIRED IN ITEMS
    TWX_MISSINGNO_CONTROL
    TWX_MISSINGNO_CONTROL_ROOT
    TWX_MISSINGNO_SCRIPTS
    TWX_MISSINGNO_FIXTURE_SRC)
  if(NOT DEFINED ${REQUIRED} OR "${${REQUIRED}}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: ${REQUIRED} is required")
  endif()
endforeach()

get_filename_component(MISSINGNOC_REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
foreach(VAR IN ITEMS
    TWX_MISSINGNO_CONTROL_ROOT
    TWX_MISSINGNO_SCRIPTS
    TWX_MISSINGNO_FIXTURE_SRC)
  if(NOT IS_ABSOLUTE "${${VAR}}")
    set(${VAR} "${MISSINGNOC_REPO_ROOT}/${${VAR}}")
  endif()
endforeach()

if(NOT IS_DIRECTORY "${TWX_MISSINGNO_FIXTURE_SRC}"
   OR IS_SYMLINK "${TWX_MISSINGNO_FIXTURE_SRC}")
  message(FATAL_ERROR "HARNESS_FAILURE: TWX_MISSINGNO_FIXTURE_SRC is not a directory")
endif()

set(MISSINGNOC_MARKER_NAME ".twx-missingno-control-owner")

# Fresh per-case directory carrying an owner marker; an existing name is
# removed only when it is a real directory that carries the marker.
function(missingnoc_fresh_case NAME OUT_DIR)
  file(MAKE_DIRECTORY "${TWX_MISSINGNO_CONTROL_ROOT}")
  set(DIR "${TWX_MISSINGNO_CONTROL_ROOT}/${NAME}")
  if(EXISTS "${DIR}" OR IS_SYMLINK "${DIR}")
    if(IS_SYMLINK "${DIR}" OR NOT IS_DIRECTORY "${DIR}"
       OR NOT EXISTS "${DIR}/${MISSINGNOC_MARKER_NAME}")
      message(FATAL_ERROR "HARNESS_FAILURE: refusing to reuse unowned ${NAME}")
    endif()
    file(REMOVE_RECURSE "${DIR}")
  endif()
  file(MAKE_DIRECTORY "${DIR}")
  file(WRITE "${DIR}/${MISSINGNOC_MARKER_NAME}" "${NAME}\n")
  set(${OUT_DIR} "${DIR}" PARENT_SCOPE)
endfunction()

function(missingnoc_cleanup DIR)
  if(IS_DIRECTORY "${DIR}" AND NOT IS_SYMLINK "${DIR}"
     AND EXISTS "${DIR}/${MISSINGNOC_MARKER_NAME}")
    file(REMOVE_RECURSE "${DIR}")
  endif()
endfunction()

# Copy the committed fixture into <case>/fixture; the owner marker stays
# outside the verified subtree so it cannot appear as an unexpected entry.
function(missingnoc_fixture_copy NAME OUT_CASE OUT_FIXTURE)
  missingnoc_fresh_case("${NAME}" CASE_DIR)
  set(FIXTURE_DIR "${CASE_DIR}/fixture")
  file(MAKE_DIRECTORY "${FIXTURE_DIR}")
  file(COPY "${TWX_MISSINGNO_FIXTURE_SRC}/" DESTINATION "${FIXTURE_DIR}")
  set(${OUT_CASE} "${CASE_DIR}" PARENT_SCOPE)
  set(${OUT_FIXTURE} "${FIXTURE_DIR}" PARENT_SCOPE)
endfunction()

function(missingnoc_verify_args FIXTURE_DIR OUT_ARGS)
  set(${OUT_ARGS}
    -DTWX_MISSINGNO_MODE=subset
    "-DTWX_MISSINGNO_MANIFEST=${FIXTURE_DIR}/manifest.cmake"
    "-DTWX_MISSINGNO_FIXTURE_DIR=${FIXTURE_DIR}"
    PARENT_SCOPE)
endfunction()

# Run the verifier; require failure and the expected `CODE:` in its output.
function(missingnoc_expect_failure LABEL EXPECTED_CODE)
  set(ARGS ${ARGN})
  execute_process(
    COMMAND "${CMAKE_COMMAND}" ${ARGS} -P "${TWX_MISSINGNO_SCRIPTS}/missingno-verify.cmake"
    RESULT_VARIABLE RESULT
    OUTPUT_VARIABLE OUTPUT
    ERROR_VARIABLE ERROR_TEXT
    TIMEOUT 25)
  if(RESULT EQUAL 0)
    message(FATAL_ERROR
      "MISSINGNO_CONTROL_UNEXPECTED_SUCCESS: ${LABEL}: the verifier accepted a bad input")
  endif()
  string(FIND "${OUTPUT}${ERROR_TEXT}" "${EXPECTED_CODE}:" CODE_AT)
  if(CODE_AT EQUAL -1)
    message(FATAL_ERROR
      "MISSINGNO_CONTROL_WRONG_CODE: ${LABEL}: expected ${EXPECTED_CODE}, got: ${OUTPUT}${ERROR_TEXT}")
  endif()
  message(STATUS "MISSINGNO_CONTROL_OK ${LABEL}: ${EXPECTED_CODE}")
endfunction()

# Change one letter in place so the file keeps its size and only its digest moves.
function(missingnoc_flip_letter PATH)
  file(READ "${PATH}" TEXT)
  string(REGEX MATCH "[A-Za-z]" LETTER "${TEXT}")
  if("${LETTER}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: no letter to alter in ${PATH}")
  endif()
  string(FIND "${TEXT}" "${LETTER}" AT)
  if(LETTER STREQUAL "a")
    set(REPLACEMENT "b")
  else()
    set(REPLACEMENT "a")
  endif()
  string(SUBSTRING "${TEXT}" 0 ${AT} HEAD)
  math(EXPR TAIL_AT "${AT} + 1")
  string(SUBSTRING "${TEXT}" ${TAIL_AT} -1 TAIL)
  file(WRITE "${PATH}" "${HEAD}${REPLACEMENT}${TAIL}")
endfunction()

function(missingnoc_case_manifest_wrong_digest)
  missingnoc_fixture_copy(manifest-wrong-digest CASE_DIR FIXTURE_DIR)
  missingnoc_flip_letter("${FIXTURE_DIR}/include/result.h")
  missingnoc_verify_args("${FIXTURE_DIR}" ARGS)
  missingnoc_expect_failure(manifest-wrong-digest MISSINGNO_MANIFEST_DIGEST ${ARGS})
  missingnoc_cleanup("${CASE_DIR}")
endfunction()

function(missingnoc_case_manifest_missing_file)
  missingnoc_fixture_copy(manifest-missing-file CASE_DIR FIXTURE_DIR)
  file(REMOVE "${FIXTURE_DIR}/include/result.h")
  missingnoc_verify_args("${FIXTURE_DIR}" ARGS)
  missingnoc_expect_failure(manifest-missing-file MISSINGNO_MANIFEST_MISSING ${ARGS})
  missingnoc_cleanup("${CASE_DIR}")
endfunction()

function(missingnoc_case_manifest_extra_file)
  missingnoc_fixture_copy(manifest-extra-file CASE_DIR FIXTURE_DIR)
  file(WRITE "${FIXTURE_DIR}/roms/tia-render/extra.asm" "; not a selected file\n")
  missingnoc_verify_args("${FIXTURE_DIR}" ARGS)
  missingnoc_expect_failure(manifest-extra-file MISSINGNO_MANIFEST_EXTRA ${ARGS})
  missingnoc_cleanup("${CASE_DIR}")
endfunction()

function(missingnoc_case_license_altered)
  missingnoc_fixture_copy(license-altered CASE_DIR FIXTURE_DIR)
  file(READ "${FIXTURE_DIR}/LICENSE" TEXT)
  string(REPLACE "Software" "Softwore" TEXT "${TEXT}")
  file(WRITE "${FIXTURE_DIR}/LICENSE" "${TEXT}")
  missingnoc_verify_args("${FIXTURE_DIR}" ARGS)
  missingnoc_expect_failure(license-altered MISSINGNO_LICENSE_ALTERED ${ARGS})
  missingnoc_cleanup("${CASE_DIR}")
endfunction()

function(missingnoc_case_notice_missing)
  missingnoc_fixture_copy(notice-missing CASE_DIR FIXTURE_DIR)
  file(REMOVE "${FIXTURE_DIR}/NOTICE.md")
  missingnoc_verify_args("${FIXTURE_DIR}" ARGS)
  missingnoc_expect_failure(notice-missing MISSINGNO_NOTICE_MISSING ${ARGS})
  missingnoc_cleanup("${CASE_DIR}")
endfunction()

function(missingnoc_case_notice_private)
  missingnoc_fixture_copy(notice-private CASE_DIR FIXTURE_DIR)
  # Assembled from fragments so no committed file contains a private path.
  set(PRIVATE_PATH "/Us" "ers/" "someone/" "work/file")
  string(CONCAT PRIVATE_PATH ${PRIVATE_PATH})
  file(APPEND "${FIXTURE_DIR}/NOTICE.md" "\nSee ${PRIVATE_PATH} for details.\n")
  missingnoc_verify_args("${FIXTURE_DIR}" ARGS)
  missingnoc_expect_failure(notice-private MISSINGNO_NOTICE_PRIVATE ${ARGS})
  missingnoc_cleanup("${CASE_DIR}")
endfunction()

function(missingnoc_case_screenshot_rejected)
  missingnoc_fixture_copy(screenshot-rejected CASE_DIR FIXTURE_DIR)
  # A same-stem `_<region>.png` for the selected players self-test.
  file(WRITE "${FIXTURE_DIR}/roms/tia-render/players_ntsc.png" "not a real png\n")
  missingnoc_verify_args("${FIXTURE_DIR}" ARGS)
  missingnoc_expect_failure(screenshot-rejected MISSINGNO_SCREENSHOT_REJECTED ${ARGS})
  missingnoc_cleanup("${CASE_DIR}")
endfunction()

if(TWX_MISSINGNO_CONTROL STREQUAL "manifest-wrong-digest")
  missingnoc_case_manifest_wrong_digest()
elseif(TWX_MISSINGNO_CONTROL STREQUAL "manifest-missing-file")
  missingnoc_case_manifest_missing_file()
elseif(TWX_MISSINGNO_CONTROL STREQUAL "manifest-extra-file")
  missingnoc_case_manifest_extra_file()
elseif(TWX_MISSINGNO_CONTROL STREQUAL "license-altered")
  missingnoc_case_license_altered()
elseif(TWX_MISSINGNO_CONTROL STREQUAL "notice-missing")
  missingnoc_case_notice_missing()
elseif(TWX_MISSINGNO_CONTROL STREQUAL "notice-private")
  missingnoc_case_notice_private()
elseif(TWX_MISSINGNO_CONTROL STREQUAL "screenshot-rejected")
  missingnoc_case_screenshot_rejected()
else()
  message(FATAL_ERROR "HARNESS_FAILURE: unknown TWX_MISSINGNO_CONTROL=${TWX_MISSINGNO_CONTROL}")
endif()
message(STATUS "MISSINGNO_CONTROL_PASS ${TWX_MISSINGNO_CONTROL}")
