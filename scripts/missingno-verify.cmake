# Verify the committed missingno self-test fixture offline.
#
#   cmake -DTWX_MISSINGNO_MODE=subset \
#         -DTWX_MISSINGNO_MANIFEST=tests/fixtures/missingno/manifest.cmake \
#         -DTWX_MISSINGNO_FIXTURE_DIR=tests/fixtures/missingno \
#         -P scripts/missingno-verify.cmake
#
# The check never downloads, writes nothing into the fixture tree and fails
# closed. Each failure is `CODE: detail` with the code first. Checks run in
# this order: unexpected entries, selected-file identity, license, notice,
# public-path hygiene, then manifest selection hygiene.
cmake_minimum_required(VERSION 3.21)

function(missingno_fail CODE DETAIL)
  message(FATAL_ERROR "${CODE}: ${DETAIL}")
endfunction()

function(missingno_need VAR_NAME)
  if(NOT DEFINED ${VAR_NAME} OR "${${VAR_NAME}}" STREQUAL "")
    missingno_fail(MISSINGNO_MANIFEST_INVALID "${VAR_NAME} is required")
  endif()
endfunction()

function(missingno_regular PATH OUT_OK)
  if(EXISTS "${PATH}" AND NOT IS_SYMLINK "${PATH}" AND NOT IS_DIRECTORY "${PATH}")
    set(${OUT_OK} TRUE PARENT_SCOPE)
  else()
    set(${OUT_OK} FALSE PARENT_SCOPE)
  endif()
endfunction()

# Same deterministic key the manifest uses for per-file variables.
function(missingno_key PATH OUT_KEY)
  string(REPLACE "/" "_" KEY "${PATH}")
  string(REPLACE "-" "_" KEY "${KEY}")
  string(REPLACE "." "_" KEY "${KEY}")
  set(${OUT_KEY} "${KEY}" PARENT_SCOPE)
endfunction()

# A same-stem `_<region>.png` for a selected `.asm` is a screenshot test.
function(missingno_reject_unexpected REL_PATH)
  set(IS_SCREENSHOT FALSE)
  if(REL_PATH MATCHES "^(.*)_(ntsc|pal|secam|pal_capture|ntsc_capture|secam_capture)\\.png$")
    if("${CMAKE_MATCH_1}.asm" IN_LIST TWX_MISSINGNO_SELECTED)
      set(IS_SCREENSHOT TRUE)
    endif()
  endif()
  if(IS_SCREENSHOT)
    missingno_fail(MISSINGNO_SCREENSHOT_REJECTED
      "'${REL_PATH}' is a same-stem screenshot for a selected self-test")
  else()
    missingno_fail(MISSINGNO_MANIFEST_EXTRA "unexpected entry '${REL_PATH}'")
  endif()
endfunction()

function(missingno_scan_tree DIR REL_PREFIX)
  file(GLOB ENTRIES RELATIVE "${DIR}" "${DIR}/*" "${DIR}/.*")
  foreach(ENTRY IN LISTS ENTRIES)
    if(ENTRY STREQUAL "." OR ENTRY STREQUAL "..")
      continue()
    endif()
    if(REL_PREFIX STREQUAL "")
      set(REL_PATH "${ENTRY}")
    else()
      set(REL_PATH "${REL_PREFIX}/${ENTRY}")
    endif()
    set(FULL_PATH "${DIR}/${ENTRY}")
    if(IS_SYMLINK "${FULL_PATH}")
      missingno_reject_unexpected("${REL_PATH}")
    elseif(IS_DIRECTORY "${FULL_PATH}")
      if(REL_PATH IN_LIST MISSINGNO_ALLOWED_DIRS)
        missingno_scan_tree("${FULL_PATH}" "${REL_PATH}")
      else()
        missingno_fail(MISSINGNO_MANIFEST_EXTRA "unexpected directory '${REL_PATH}'")
      endif()
    elseif(NOT REL_PATH IN_LIST MISSINGNO_ALLOWED_FILES)
      missingno_reject_unexpected("${REL_PATH}")
    endif()
  endforeach()
endfunction()

# --------------------------------------------------------------------------
if(NOT DEFINED TWX_MISSINGNO_MODE OR NOT TWX_MISSINGNO_MODE STREQUAL "subset")
  missingno_fail(MISSINGNO_MANIFEST_INVALID "TWX_MISSINGNO_MODE must be subset")
endif()
missingno_need(TWX_MISSINGNO_MANIFEST)
missingno_need(TWX_MISSINGNO_FIXTURE_DIR)

# Resolve relative inputs against the repository root (the parent of scripts/).
get_filename_component(MISSINGNO_REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
if(NOT IS_ABSOLUTE "${TWX_MISSINGNO_MANIFEST}")
  set(TWX_MISSINGNO_MANIFEST "${MISSINGNO_REPO_ROOT}/${TWX_MISSINGNO_MANIFEST}")
endif()
if(NOT IS_ABSOLUTE "${TWX_MISSINGNO_FIXTURE_DIR}")
  set(TWX_MISSINGNO_FIXTURE_DIR "${MISSINGNO_REPO_ROOT}/${TWX_MISSINGNO_FIXTURE_DIR}")
endif()

missingno_regular("${TWX_MISSINGNO_MANIFEST}" MANIFEST_OK)
if(NOT MANIFEST_OK)
  missingno_fail(MISSINGNO_MANIFEST_INVALID "manifest file is missing")
endif()
if(NOT IS_DIRECTORY "${TWX_MISSINGNO_FIXTURE_DIR}" OR IS_SYMLINK "${TWX_MISSINGNO_FIXTURE_DIR}")
  missingno_fail(MISSINGNO_MANIFEST_INVALID "fixture directory is missing or a symlink")
endif()

include("${TWX_MISSINGNO_MANIFEST}")
foreach(REQUIRED IN ITEMS
    TWX_MISSINGNO_COMMIT
    TWX_MISSINGNO_UPSTREAM
    TWX_MISSINGNO_LICENSE_SHA256
    TWX_MISSINGNO_SELECTED
    TWX_MISSINGNO_CLASSIFICATION_RULE)
  missingno_need(${REQUIRED})
endforeach()
list(LENGTH TWX_MISSINGNO_SELECTED MISSINGNO_SELECTED_COUNT)
if(MISSINGNO_SELECTED_COUNT EQUAL 0)
  missingno_fail(MISSINGNO_MANIFEST_INVALID "the selected file list is empty")
endif()

# (1) Exactly the selected regular files, no extras, no symlinks, no binaries.
set(MISSINGNO_ALLOWED_FILES
  "LICENSE"
  "NOTICE.md"
  "manifest.cmake"
  ${TWX_MISSINGNO_SELECTED})
set(MISSINGNO_ALLOWED_DIRS
  "include"
  "roms"
  "roms/collision"
  "roms/cpu"
  "roms/tia-render"
  "roms/tia-timing")
missingno_scan_tree("${TWX_MISSINGNO_FIXTURE_DIR}" "")

# (2) Every selected file is a regular file of the recorded size and SHA-256.
foreach(ENTRY IN LISTS TWX_MISSINGNO_SELECTED)
  set(FILE_PATH "${TWX_MISSINGNO_FIXTURE_DIR}/${ENTRY}")
  missingno_regular("${FILE_PATH}" FILE_OK)
  if(NOT FILE_OK)
    missingno_fail(MISSINGNO_MANIFEST_MISSING "${ENTRY} is missing or not a regular file")
  endif()
  missingno_key("${ENTRY}" KEY)
  if(NOT DEFINED TWX_MISSINGNO_SIZE_${KEY} OR NOT DEFINED TWX_MISSINGNO_SHA256_${KEY})
    missingno_fail(MISSINGNO_MANIFEST_DIGEST "manifest has no size/SHA-256 for ${ENTRY}")
  endif()
  file(SIZE "${FILE_PATH}" HAVE_SIZE)
  if(NOT HAVE_SIZE EQUAL TWX_MISSINGNO_SIZE_${KEY})
    missingno_fail(MISSINGNO_MANIFEST_DIGEST
      "${ENTRY} size ${HAVE_SIZE} differs from recorded ${TWX_MISSINGNO_SIZE_${KEY}}")
  endif()
  file(SHA256 "${FILE_PATH}" HAVE_SHA256)
  if(NOT HAVE_SHA256 STREQUAL TWX_MISSINGNO_SHA256_${KEY})
    missingno_fail(MISSINGNO_MANIFEST_DIGEST "${ENTRY} SHA-256 differs from the manifest")
  endif()
endforeach()

# (3) Verbatim license with the required MIT phrases.
set(LICENSE_PATH "${TWX_MISSINGNO_FIXTURE_DIR}/LICENSE")
missingno_regular("${LICENSE_PATH}" LICENSE_OK)
if(NOT LICENSE_OK)
  missingno_fail(MISSINGNO_LICENSE_ALTERED "LICENSE is missing or not a regular file")
endif()
file(SHA256 "${LICENSE_PATH}" LICENSE_SHA256)
if(NOT LICENSE_SHA256 STREQUAL TWX_MISSINGNO_LICENSE_SHA256)
  missingno_fail(MISSINGNO_LICENSE_ALTERED "LICENSE SHA-256 differs from the manifest")
endif()
file(READ "${LICENSE_PATH}" LICENSE_TEXT)
string(REGEX REPLACE "[ \t\r\n]+" " " LICENSE_FLAT "${LICENSE_TEXT}")
foreach(PHRASE IN ITEMS
    "MIT License"
    "Copyright (c) 2026 Andrew O'Neil"
    "Permission is hereby granted, free of charge"
    "The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software."
    "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND")
  string(FIND "${LICENSE_FLAT}" "${PHRASE}" PHRASE_AT)
  if(PHRASE_AT EQUAL -1)
    missingno_fail(MISSINGNO_LICENSE_ALTERED "LICENSE lacks a required MIT phrase")
  endif()
endforeach()

# (4) The notice records the pin, rights, build flag and offline posture.
set(NOTICE_PATH "${TWX_MISSINGNO_FIXTURE_DIR}/NOTICE.md")
missingno_regular("${NOTICE_PATH}" NOTICE_OK)
if(NOT NOTICE_OK)
  missingno_fail(MISSINGNO_NOTICE_MISSING "NOTICE.md is missing or not a regular file")
endif()
file(READ "${NOTICE_PATH}" NOTICE_TEXT)
# Flatten whitespace so a required phrase may wrap across source lines.
string(REGEX REPLACE "[ \t\r\n]+" " " NOTICE_FLAT "${NOTICE_TEXT}")
foreach(FIELD IN ITEMS
    "${TWX_MISSINGNO_COMMIT}"
    "${TWX_MISSINGNO_UPSTREAM}"
    "MIT"
    "-DNO_ILLEGAL_OPCODES"
    "differential"
    "never downloads")
  string(FIND "${NOTICE_FLAT}" "${FIELD}" FIELD_AT)
  if(FIELD_AT EQUAL -1)
    missingno_fail(MISSINGNO_NOTICE_MISSING "NOTICE.md lacks required text '${FIELD}'")
  endif()
endforeach()

# (5) Public text carries no private machine or planning locators.
string(CONCAT PUBLIC_TEXT "${LICENSE_TEXT}" "\n" "${NOTICE_FLAT}")
if(PUBLIC_TEXT MATCHES "(^|[^A-Za-z0-9_])/Users/"
   OR PUBLIC_TEXT MATCHES "(^|[^A-Za-z0-9_])/private/"
   OR PUBLIC_TEXT MATCHES "(^|[^A-Za-z0-9_])/home/[A-Za-z0-9._-]+/"
   OR PUBLIC_TEXT MATCHES "\\.planning/")
  missingno_fail(MISSINGNO_NOTICE_PRIVATE "a public text contains a private path or planning locator")
endif()

# (6) The manifest rule and selected list carry no screenshot-only reference.
string(FIND "${TWX_MISSINGNO_CLASSIFICATION_RULE}" "same-stem" RULE_STEM_AT)
string(FIND "${TWX_MISSINGNO_CLASSIFICATION_RULE}" "_<region>.png" RULE_REGION_AT)
if(RULE_STEM_AT EQUAL -1 OR RULE_REGION_AT EQUAL -1)
  missingno_fail(MISSINGNO_MANIFEST_INVALID "the classification rule is missing its same-stem PNG test")
endif()
foreach(ENTRY IN LISTS TWX_MISSINGNO_SELECTED)
  if(ENTRY MATCHES "\\.png$"
     OR ENTRY MATCHES "_(ntsc|pal|secam|pal_capture|ntsc_capture|secam_capture)\\.")
    missingno_fail(MISSINGNO_SCREENSHOT_REJECTED "the selected list names a screenshot '${ENTRY}'")
  endif()
endforeach()

message(STATUS "MISSINGNO_VERIFY_SUBSET_OK files=${MISSINGNO_SELECTED_COUNT}")
