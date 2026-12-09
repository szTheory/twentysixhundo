# Verify the committed SingleStepTests subset (offline) or, on request, prove
# it against a provisioned full archive.
#
#   subset mode:  cmake -DTWX_SST_MODE=subset -DTWX_SST_MANIFEST=<manifest.cmake> \
#                       -DTWX_SST_VECTOR_DIR=<dir> [-DTWX_SST_FIXTURE_DIR=<dir>] \
#                       [-DTWX_SST_AUDIT_TOOL=<sst_subset>] [-DTWX_SST_ONLY=ea] \
#                       -P scripts/sst-verify.cmake
#   archive mode: cmake -DTWX_SST_MODE=archive -DTWX_SST_MANIFEST=<manifest.cmake> \
#                       -DTWX_SST_ARCHIVE=<dir> -DTWX_SST_VECTOR_DIR=<dir> \
#                       -DTWX_SST_SUBSET_TOOL=<sst_subset> [-DTWX_SST_ONLY=ea] \
#                       -P scripts/sst-verify.cmake
#
# Each failure is `CODE: detail` with the code first.
cmake_minimum_required(VERSION 3.21)

function(sstv_fail CODE DETAIL)
  message(FATAL_ERROR "${CODE}: ${DETAIL}")
endfunction()

function(sstv_need VAR_NAME)
  if(NOT DEFINED ${VAR_NAME} OR "${${VAR_NAME}}" STREQUAL "")
    sstv_fail(SST_MANIFEST_INVALID "${VAR_NAME} is required")
  endif()
endfunction()

function(sstv_regular PATH OUT_OK)
  if(EXISTS "${PATH}" AND NOT IS_SYMLINK "${PATH}" AND NOT IS_DIRECTORY "${PATH}")
    set(${OUT_OK} TRUE PARENT_SCOPE)
  else()
    set(${OUT_OK} FALSE PARENT_SCOPE)
  endif()
endfunction()

if(NOT DEFINED TWX_SST_MODE OR NOT (TWX_SST_MODE STREQUAL "subset" OR TWX_SST_MODE STREQUAL "archive"))
  sstv_fail(SST_MANIFEST_INVALID "TWX_SST_MODE must be subset or archive")
endif()
sstv_need(TWX_SST_MANIFEST)
sstv_need(TWX_SST_VECTOR_DIR)
sstv_regular("${TWX_SST_MANIFEST}" MANIFEST_OK)
if(NOT MANIFEST_OK)
  sstv_fail(SST_MANIFEST_INVALID "manifest file is missing")
endif()
include("${TWX_SST_MANIFEST}")
if(NOT DEFINED TWX_SST_OPCODES OR "${TWX_SST_OPCODES}" STREQUAL "")
  sstv_fail(SST_MANIFEST_INVALID "manifest has no opcode list")
endif()
foreach(OP IN LISTS TWX_SST_OPCODES)
  if(NOT OP MATCHES "^[0-9a-f][0-9a-f]$")
    sstv_fail(SST_MANIFEST_INVALID "manifest opcode '${OP}' is not two lowercase hex digits")
  endif()
endforeach()

set(CHECK_OPCODES "${TWX_SST_OPCODES}")
if(DEFINED TWX_SST_ONLY AND NOT "${TWX_SST_ONLY}" STREQUAL "")
  set(CHECK_OPCODES "${TWX_SST_ONLY}")
  foreach(OP IN LISTS CHECK_OPCODES)
    if(NOT OP MATCHES "^[0-9a-f][0-9a-f]$")
      sstv_fail(SST_MANIFEST_INVALID "opcode element '${OP}' is not two lowercase hex digits")
    endif()
    if(NOT OP IN_LIST TWX_SST_OPCODES)
      sstv_fail(SST_MANIFEST_INVALID "opcode ${OP} is not in the manifest")
    endif()
  endforeach()
endif()

# --------------------------------------------------------------------------
if(TWX_SST_MODE STREQUAL "subset")
  # Exactly the manifest's files and no extras.
  file(GLOB PRESENT RELATIVE "${TWX_SST_VECTOR_DIR}" "${TWX_SST_VECTOR_DIR}/*" "${TWX_SST_VECTOR_DIR}/.*")
  foreach(ENTRY IN LISTS PRESENT)
    if(ENTRY STREQUAL "." OR ENTRY STREQUAL "..")
      continue()
    endif()
    if(NOT ENTRY MATCHES "^([0-9a-f][0-9a-f])\\.json$")
      sstv_fail(SST_MANIFEST_EXTRA "unexpected entry '${ENTRY}' in the vector directory")
    endif()
    if(NOT CMAKE_MATCH_1 IN_LIST TWX_SST_OPCODES)
      sstv_fail(SST_MANIFEST_EXTRA "${ENTRY} is not named by the manifest")
    endif()
  endforeach()

  foreach(OP IN LISTS CHECK_OPCODES)
    set(FILE_PATH "${TWX_SST_VECTOR_DIR}/${OP}.json")
    sstv_regular("${FILE_PATH}" FILE_OK)
    if(NOT FILE_OK)
      sstv_fail(SST_MANIFEST_MISSING "${OP}.json is missing")
    endif()
    if(NOT DEFINED TWX_SST_SUBSET_BYTES_${OP} OR NOT DEFINED TWX_SST_SUBSET_SHA256_${OP})
      sstv_fail(SST_MANIFEST_INVALID "manifest has no subset digest for ${OP}")
    endif()
    file(SIZE "${FILE_PATH}" HAVE_SIZE)
    if(NOT HAVE_SIZE EQUAL TWX_SST_SUBSET_BYTES_${OP})
      sstv_fail(SST_MANIFEST_DIGEST "${OP}.json size ${HAVE_SIZE} differs from recorded ${TWX_SST_SUBSET_BYTES_${OP}}")
    endif()
    file(SHA256 "${FILE_PATH}" HAVE_SHA256)
    if(NOT HAVE_SHA256 STREQUAL TWX_SST_SUBSET_SHA256_${OP})
      sstv_fail(SST_MANIFEST_DIGEST "${OP}.json SHA-256 differs from the manifest")
    endif()
    if(DEFINED TWX_SST_AUDIT_TOOL AND NOT "${TWX_SST_AUDIT_TOOL}" STREQUAL "")
      execute_process(
        COMMAND "${TWX_SST_AUDIT_TOOL}" audit "${FILE_PATH}" "${OP}"
        RESULT_VARIABLE RESULT ERROR_VARIABLE ERROR_TEXT TIMEOUT 60)
      if(NOT RESULT EQUAL 0)
        sstv_fail(SST_MANIFEST_DIGEST "${OP}.json failed the subset audit: ${ERROR_TEXT}")
      endif()
    endif()
  endforeach()

  if(DEFINED TWX_SST_FIXTURE_DIR AND NOT "${TWX_SST_FIXTURE_DIR}" STREQUAL "")
    set(LICENSE_PATH "${TWX_SST_FIXTURE_DIR}/LICENSE-MIT")
    set(NOTICE_PATH "${TWX_SST_FIXTURE_DIR}/NOTICE.md")

    sstv_regular("${LICENSE_PATH}" LICENSE_OK)
    if(NOT LICENSE_OK)
      sstv_fail(SST_LICENSE_ALTERED "LICENSE-MIT is missing")
    endif()
    if(NOT DEFINED TWX_SST_LICENSE_SHA256)
      sstv_fail(SST_MANIFEST_INVALID "manifest has no license digest")
    endif()
    file(SHA256 "${LICENSE_PATH}" LICENSE_SHA256)
    if(NOT LICENSE_SHA256 STREQUAL TWX_SST_LICENSE_SHA256)
      sstv_fail(SST_LICENSE_ALTERED "LICENSE-MIT SHA-256 differs from the manifest")
    endif()
    file(READ "${LICENSE_PATH}" LICENSE_TEXT)
    string(REGEX REPLACE "[ \t\r\n]+" " " LICENSE_FLAT "${LICENSE_TEXT}")
    foreach(PHRASE IN ITEMS
        "MIT License"
        "Copyright (c) 2024 Thomas Harte et al"
        "Permission is hereby granted, free of charge"
        "The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software."
        "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND")
      string(FIND "${LICENSE_FLAT}" "${PHRASE}" PHRASE_AT)
      if(PHRASE_AT EQUAL -1)
        sstv_fail(SST_LICENSE_ALTERED "LICENSE-MIT lacks a required MIT phrase")
      endif()
    endforeach()

    sstv_regular("${NOTICE_PATH}" NOTICE_OK)
    if(NOT NOTICE_OK)
      sstv_fail(SST_NOTICE_MISSING "NOTICE.md is missing")
    endif()
    file(READ "${NOTICE_PATH}" NOTICE_TEXT)
    foreach(FIELD IN ITEMS "${TWX_SST_COMMIT}" "${TWX_SST_UPSTREAM}" "verbatim" "differential")
      string(FIND "${NOTICE_TEXT}" "${FIELD}" FIELD_AT)
      if(FIELD_AT EQUAL -1)
        sstv_fail(SST_NOTICE_MISSING "NOTICE.md lacks required text '${FIELD}'")
      endif()
    endforeach()

    string(CONCAT PUBLIC_TEXT "${LICENSE_TEXT}" "\n" "${NOTICE_TEXT}")
    if(PUBLIC_TEXT MATCHES "(^|[^A-Za-z0-9_])/(Users|home)/[A-Za-z0-9._-]+/"
       OR PUBLIC_TEXT MATCHES "[A-Za-z]:\\\\Users\\\\")
      sstv_fail(SST_NOTICE_PRIVATE "a public text contains a private home-directory path")
    endif()
  endif()

  list(LENGTH CHECK_OPCODES CHECKED)
  message(STATUS "SST_VERIFY_SUBSET_OK files=${CHECKED}")
else()
  sstv_need(TWX_SST_ARCHIVE)
  set(WORK "${TWX_SST_ARCHIVE}/.twx-work")
  set(SUBSET_TOOL_READY FALSE)
  foreach(OP IN LISTS CHECK_OPCODES)
    set(ARCHIVE_FILE "${TWX_SST_ARCHIVE}/${OP}.json")
    sstv_regular("${ARCHIVE_FILE}" ARCHIVE_OK)
    if(NOT ARCHIVE_OK)
      sstv_fail(SST_ARCHIVE_MISSING "${OP}.json is missing or not a regular file in the archive")
    endif()
    if(NOT DEFINED TWX_SST_FULL_SIZE_${OP} OR NOT DEFINED TWX_SST_FULL_SHA256_${OP})
      sstv_fail(SST_MANIFEST_INVALID "manifest has no full digest for ${OP}")
    endif()
    file(SIZE "${ARCHIVE_FILE}" HAVE_SIZE)
    if(NOT HAVE_SIZE EQUAL TWX_SST_FULL_SIZE_${OP})
      sstv_fail(SST_ARCHIVE_SIZE "${OP}.json size ${HAVE_SIZE} differs from recorded ${TWX_SST_FULL_SIZE_${OP}}")
    endif()
    file(SHA256 "${ARCHIVE_FILE}" HAVE_SHA256)
    if(NOT HAVE_SHA256 STREQUAL TWX_SST_FULL_SHA256_${OP})
      sstv_fail(SST_ARCHIVE_HASH "${OP}.json SHA-256 differs from the manifest")
    endif()

    sstv_need(TWX_SST_SUBSET_TOOL)
    if(NOT DEFINED TWX_SST_SUBSET_LINES_${OP})
      sstv_fail(SST_MANIFEST_INVALID "manifest has no subset lines for ${OP}")
    endif()
    file(MAKE_DIRECTORY "${WORK}")
    string(REPLACE "," ";" LINE_LIST "${TWX_SST_SUBSET_LINES_${OP}}")
    string(JOIN "\n" LINE_TEXT ${LINE_LIST})
    file(WRITE "${WORK}/${OP}.verify-lines" "${LINE_TEXT}\n")
    execute_process(
      COMMAND "${TWX_SST_SUBSET_TOOL}" check "${ARCHIVE_FILE}"
        "${TWX_SST_VECTOR_DIR}/${OP}.json" "${WORK}/${OP}.verify-lines"
      RESULT_VARIABLE RESULT ERROR_VARIABLE ERROR_TEXT TIMEOUT 120)
    if(NOT RESULT EQUAL 0)
      sstv_fail(SST_ARCHIVE_LINES "${OP}.json subset is not the named upstream lines: ${ERROR_TEXT}")
    endif()
  endforeach()
  list(LENGTH CHECK_OPCODES CHECKED)
  message(STATUS "SST_VERIFY_ARCHIVE_OK files=${CHECKED}")
endif()
