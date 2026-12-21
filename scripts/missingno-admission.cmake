# Assemble the committed missingno self-tests into admitted 4 KiB images.
#
#   cmake -DTWX_MISSINGNO_FIXTURE_DIR=tests/fixtures/missingno \
#         -DTWX_MISSINGNO_WORK_DIR=<build>/missingno-admission \
#         -DTWX_DASM_ARCHIVE=<verified dasm archive> \
#         -DTWX_DASM_EXECUTABLE=<staged dasm executable> \
#         -P scripts/missingno-admission.cmake
#
# The stage is offline: it reads only the committed fixture, the verified DASM
# archive and the staged DASM executable. It never downloads anything.
#
# Per selected self-test the source is assembled twice in separate work
# directories with the pinned DASM, `-f3`, `-DNO_ILLEGAL_OPCODES` and the
# documented TIA read-register base `$30`. The two images must be byte
# identical, exactly 4096 bytes and carry a reset vector inside `$F000-$FFFF`.
# Each image SHA-256 must equal the digest recorded in the committed manifest.
# A runtime manifest is written for the differential runner.
#
# The `-DTIA_BASE_READ_ADDRESS=$30` define is required. DASM's `vcs.h` defaults
# the read registers to `TIA_BASE_ADDRESS` (`$00`), which would make `CXM1P`
# resolve to a write register. The selected model decodes a TIA read register by
# A0-A3 (A4-A6 alias), so the collision reads must use the documented read
# addresses `$30-$3D`. The canonical check never reads a system DASM header path: the
# two headers are extracted from the SHA-256-verified archive.
cmake_minimum_required(VERSION 3.21)

function(missingno_admission_fail CODE DETAIL)
  message(FATAL_ERROR "${CODE}: ${DETAIL}")
endfunction()

function(missingno_admission_need VAR_NAME)
  if(NOT DEFINED ${VAR_NAME} OR "${${VAR_NAME}}" STREQUAL "")
    missingno_admission_fail(MISSINGNO_ADMISSION_INVALID
      "${VAR_NAME} is required")
  endif()
endfunction()

function(missingno_admission_regular PATH OUT_OK)
  if(EXISTS "${PATH}" AND NOT IS_SYMLINK "${PATH}"
     AND NOT IS_DIRECTORY "${PATH}")
    set(${OUT_OK} TRUE PARENT_SCOPE)
  else()
    set(${OUT_OK} FALSE PARENT_SCOPE)
  endif()
endfunction()

# Same deterministic key the committed manifest uses for per-file variables.
function(missingno_admission_key PATH OUT_KEY)
  string(REPLACE "/" "_" KEY "${PATH}")
  string(REPLACE "-" "_" KEY "${KEY}")
  string(REPLACE "." "_" KEY "${KEY}")
  set(${OUT_KEY} "${KEY}" PARENT_SCOPE)
endfunction()

# A same-stem `_<region>.png` for a selected `.asm` is a screenshot test.
function(missingno_admission_reject REL_PATH)
  if(REL_PATH MATCHES "^(.*)_(ntsc|pal|secam|pal_capture|ntsc_capture|secam_capture)\\.png$")
    missingno_admission_fail(MISSINGNO_SCREENSHOT_REJECTED
      "'${REL_PATH}' is a same-stem screenshot for a selected self-test")
  endif()
  missingno_admission_fail(MISSINGNO_MANIFEST_EXTRA
    "unexpected entry '${REL_PATH}'")
endfunction()

function(missingno_admission_scan DIR REL_PREFIX ALLOWED_DIRS ALLOWED_FILES)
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
      missingno_admission_reject("${REL_PATH}")
    elseif(IS_DIRECTORY "${FULL_PATH}")
      if(REL_PATH IN_LIST ALLOWED_DIRS)
        missingno_admission_scan("${FULL_PATH}" "${REL_PATH}"
          "${ALLOWED_DIRS}" "${ALLOWED_FILES}")
      else()
        missingno_admission_fail(MISSINGNO_MANIFEST_EXTRA
          "unexpected directory '${REL_PATH}'")
      endif()
    elseif(NOT REL_PATH IN_LIST ALLOWED_FILES)
      missingno_admission_reject("${REL_PATH}")
    endif()
  endforeach()
endfunction()

foreach(REQUIRED IN ITEMS
    TWX_MISSINGNO_FIXTURE_DIR
    TWX_MISSINGNO_WORK_DIR
    TWX_DASM_ARCHIVE
    TWX_DASM_EXECUTABLE)
  missingno_admission_need(${REQUIRED})
endforeach()

# Resolve relative inputs against the repository root (the parent of scripts/).
get_filename_component(MISSINGNO_REPO_ROOT
  "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
foreach(VAR IN ITEMS
    TWX_MISSINGNO_FIXTURE_DIR
    TWX_MISSINGNO_WORK_DIR
    TWX_DASM_ARCHIVE
    TWX_DASM_EXECUTABLE)
  if(NOT IS_ABSOLUTE "${${VAR}}")
    set(${VAR} "${MISSINGNO_REPO_ROOT}/${${VAR}}")
  endif()
endforeach()

if(NOT IS_DIRECTORY "${TWX_MISSINGNO_FIXTURE_DIR}"
   OR IS_SYMLINK "${TWX_MISSINGNO_FIXTURE_DIR}")
  missingno_admission_fail(MISSINGNO_ADMISSION_INVALID
    "TWX_MISSINGNO_FIXTURE_DIR is missing or a symlink")
endif()
missingno_admission_regular("${TWX_MISSINGNO_FIXTURE_DIR}/manifest.cmake"
  MANIFEST_OK)
if(NOT MANIFEST_OK)
  missingno_admission_fail(MISSINGNO_MANIFEST_MISSING
    "the fixture manifest is missing or not a regular file")
endif()
include("${TWX_MISSINGNO_FIXTURE_DIR}/manifest.cmake")
foreach(REQUIRED IN ITEMS
    TWX_MISSINGNO_SELECTED
    TWX_MISSINGNO_DASM_ARCHIVE_SHA256
    TWX_MISSINGNO_DASM_VCS_HEADER
    TWX_MISSINGNO_DASM_VCS_HEADER_SHA256
    TWX_MISSINGNO_DASM_MACRO_HEADER
    TWX_MISSINGNO_DASM_MACRO_HEADER_SHA256
    TWX_MISSINGNO_BUILD_FLAGS
    TWX_MISSINGNO_IMAGE_EXTENT
    TWX_MISSINGNO_PASS_MAGIC)
  if(NOT DEFINED ${REQUIRED} OR "${${REQUIRED}}" STREQUAL "")
    missingno_admission_fail(MISSINGNO_MANIFEST_INVALID
      "${REQUIRED} is required")
  endif()
endforeach()
if(NOT TWX_MISSINGNO_IMAGE_EXTENT EQUAL 4096)
  missingno_admission_fail(MISSINGNO_MANIFEST_INVALID
    "the admitted image extent must be 4096 bytes")
endif()
if(NOT TWX_MISSINGNO_PASS_MAGIC EQUAL 165)
  missingno_admission_fail(MISSINGNO_MANIFEST_INVALID
    "the admitted pass magic must be \$A5")
endif()

# The exact selected regular files, no extras, no symlinks, no screenshots.
set(ALLOWED_FILES
  "LICENSE"
  "NOTICE.md"
  "manifest.cmake"
  ${TWX_MISSINGNO_SELECTED})
set(ALLOWED_DIRS
  "include"
  "roms"
  "roms/collision"
  "roms/cpu"
  "roms/tia-render"
  "roms/tia-timing")
missingno_admission_scan("${TWX_MISSINGNO_FIXTURE_DIR}" ""
  "${ALLOWED_DIRS}" "${ALLOWED_FILES}")

# The verified DASM archive: pinned digest, regular non-symlink input.
missingno_admission_regular("${TWX_DASM_ARCHIVE}" ARCHIVE_OK)
if(NOT ARCHIVE_OK)
  missingno_admission_fail(MISSINGNO_ADMISSION_INVALID
    "TWX_DASM_ARCHIVE is missing or not a regular file")
endif()
file(SHA256 "${TWX_DASM_ARCHIVE}" ARCHIVE_SHA256)
if(NOT ARCHIVE_SHA256 STREQUAL TWX_MISSINGNO_DASM_ARCHIVE_SHA256)
  missingno_admission_fail(MISSINGNO_ADMISSION_INVALID
    "the DASM archive SHA-256 differs from the pinned manifest")
endif()
missingno_admission_regular("${TWX_DASM_EXECUTABLE}" DASM_OK)
if(NOT DASM_OK)
  missingno_admission_fail(MISSINGNO_ADMISSION_INVALID
    "TWX_DASM_EXECUTABLE is missing or not a regular file")
endif()

# A fresh, owner-marked work directory. An existing unowned or symlinked
# directory is refused; only a directory carrying this stage's marker is
# removed and recreated.
set(WORK_MARKER_NAME ".twx-missingno-admission-owner")
if(EXISTS "${TWX_MISSINGNO_WORK_DIR}" OR IS_SYMLINK "${TWX_MISSINGNO_WORK_DIR}")
  if(IS_SYMLINK "${TWX_MISSINGNO_WORK_DIR}"
     OR NOT IS_DIRECTORY "${TWX_MISSINGNO_WORK_DIR}"
     OR NOT EXISTS "${TWX_MISSINGNO_WORK_DIR}/${WORK_MARKER_NAME}")
    missingno_admission_fail(MISSINGNO_ADMISSION_INVALID
      "refusing to reuse an unowned or symlinked work directory")
  endif()
  file(REMOVE_RECURSE "${TWX_MISSINGNO_WORK_DIR}")
endif()
file(MAKE_DIRECTORY "${TWX_MISSINGNO_WORK_DIR}")
file(WRITE "${TWX_MISSINGNO_WORK_DIR}/${WORK_MARKER_NAME}" "missingno-admission\n")
set(EXTRACT_DIR "${TWX_MISSINGNO_WORK_DIR}/dasm-headers")
set(IMAGE_DIR "${TWX_MISSINGNO_WORK_DIR}/images")
file(MAKE_DIRECTORY "${EXTRACT_DIR}" "${IMAGE_DIR}")

file(ARCHIVE_EXTRACT INPUT "${TWX_DASM_ARCHIVE}" DESTINATION "${EXTRACT_DIR}"
  PATTERNS "dasm-*/machines/atari2600/vcs.h"
           "dasm-*/machines/atari2600/macro.h")
file(GLOB EXTRACTED_HEADERS
  "${EXTRACT_DIR}/dasm-*/machines/atari2600/vcs.h"
  "${EXTRACT_DIR}/dasm-*/machines/atari2600/macro.h")
list(LENGTH EXTRACTED_HEADERS HEADER_COUNT)
if(NOT HEADER_COUNT EQUAL 2)
  missingno_admission_fail(MISSINGNO_ADMISSION_INVALID
    "the verified archive did not extract exactly the two Atari 2600 headers")
endif()
foreach(HEADER IN LISTS EXTRACTED_HEADERS)
  get_filename_component(HEADER_NAME "${HEADER}" NAME)
  missingno_admission_regular("${HEADER}" HEADER_OK)
  if(NOT HEADER_OK)
    missingno_admission_fail(MISSINGNO_ADMISSION_INVALID
      "extracted ${HEADER_NAME} is not a regular non-symlink file")
  endif()
  file(SHA256 "${HEADER}" HEADER_SHA256)
  if(HEADER_NAME STREQUAL "vcs.h")
    if(NOT HEADER_SHA256 STREQUAL TWX_MISSINGNO_DASM_VCS_HEADER_SHA256)
      missingno_admission_fail(MISSINGNO_ADMISSION_INVALID
        "extracted vcs.h SHA-256 differs from the pinned manifest")
    endif()
  elseif(HEADER_NAME STREQUAL "macro.h")
    if(NOT HEADER_SHA256 STREQUAL TWX_MISSINGNO_DASM_MACRO_HEADER_SHA256)
      missingno_admission_fail(MISSINGNO_ADMISSION_INVALID
        "extracted macro.h SHA-256 differs from the pinned manifest")
    endif()
  else()
    missingno_admission_fail(MISSINGNO_ADMISSION_INVALID
      "unexpected extracted header ${HEADER_NAME}")
  endif()
endforeach()
# The two headers live in the same machines/atari2600 directory.
set(EXTRACTED_VCS "")
foreach(HEADER IN LISTS EXTRACTED_HEADERS)
  if(HEADER MATCHES "/vcs\\.h$")
    get_filename_component(EXTRACTED_VCS "${HEADER}" DIRECTORY)
  endif()
endforeach()
if(EXTRACTED_VCS STREQUAL "")
  missingno_admission_fail(MISSINGNO_ADMISSION_INVALID
    "the verified archive did not yield a vcs.h include directory")
endif()

set(RUNTIME_MANIFEST "${TWX_MISSINGNO_WORK_DIR}/runtime-manifest.txt")
set(RUNTIME_LINES "")
set(TEST_COUNT 0)
set(SELECTED_COUNT 0)
foreach(ENTRY IN LISTS TWX_MISSINGNO_SELECTED)
  if(NOT ENTRY MATCHES "^roms/[^/]+/[^/]+\\.asm$")
    continue()
  endif()
  math(EXPR SELECTED_COUNT "${SELECTED_COUNT} + 1")
  set(SOURCE_PATH "${TWX_MISSINGNO_FIXTURE_DIR}/${ENTRY}")
  missingno_admission_regular("${SOURCE_PATH}" SOURCE_OK)
  if(NOT SOURCE_OK)
    missingno_admission_fail(MISSINGNO_MANIFEST_MISSING
      "${ENTRY} is missing or not a regular file")
  endif()
  missingno_admission_key("${ENTRY}" KEY)
  if(NOT DEFINED TWX_MISSINGNO_SHA256_${KEY}
     OR NOT DEFINED TWX_MISSINGNO_IMAGE_SHA256_${KEY})
    missingno_admission_fail(MISSINGNO_MANIFEST_DIGEST
      "manifest has no source/image digest for ${ENTRY}")
  endif()
  file(SHA256 "${SOURCE_PATH}" SOURCE_SHA256)
  if(NOT SOURCE_SHA256 STREQUAL TWX_MISSINGNO_SHA256_${KEY})
    missingno_admission_fail(MISSINGNO_MANIFEST_DIGEST
      "${ENTRY} source SHA-256 differs from the manifest")
  endif()

  string(REPLACE "/" "_" TEST_NAME "${ENTRY}")
  string(REPLACE ".asm" "" TEST_NAME "${TEST_NAME}")
  set(FIRST_DIR "${TWX_MISSINGNO_WORK_DIR}/assemble/${TEST_NAME}/first")
  set(SECOND_DIR "${TWX_MISSINGNO_WORK_DIR}/assemble/${TEST_NAME}/second")
  file(MAKE_DIRECTORY "${FIRST_DIR}" "${SECOND_DIR}")
  set(FIRST_IMAGE "${FIRST_DIR}/image.bin")
  set(SECOND_IMAGE "${SECOND_DIR}/image.bin")
  foreach(BUILD_IMAGE IN ITEMS "${FIRST_IMAGE}" "${SECOND_IMAGE}")
    execute_process(
      COMMAND "${TWX_DASM_EXECUTABLE}" "${ENTRY}"
        -f3 -DNO_ILLEGAL_OPCODES "-DTIA_BASE_READ_ADDRESS=\$30"
        "-I${TWX_MISSINGNO_FIXTURE_DIR}/include"
        "-I${EXTRACTED_VCS}"
        "-o${BUILD_IMAGE}"
      # Run from the fixture root and pass the relative entry, matching every
      # other DASM invocation in the check. An absolute drive-letter source
      # path fails to assemble on the Windows MinGW build.
      WORKING_DIRECTORY "${TWX_MISSINGNO_FIXTURE_DIR}"
      RESULT_VARIABLE BUILD_RESULT
      OUTPUT_VARIABLE BUILD_OUTPUT
      ERROR_VARIABLE BUILD_ERROR
      TIMEOUT 60)
    if(NOT "${BUILD_RESULT}" STREQUAL "0")
      missingno_admission_fail(MISSINGNO_ADMISSION_BUILD
        "${ENTRY} did not assemble (result ${BUILD_RESULT}): ${BUILD_OUTPUT}${BUILD_ERROR}")
    endif()
    missingno_admission_regular("${BUILD_IMAGE}" BUILD_OK)
    if(NOT BUILD_OK)
      missingno_admission_fail(MISSINGNO_ADMISSION_BUILD
        "${ENTRY} produced no regular image")
    endif()
  endforeach()

  file(SIZE "${FIRST_IMAGE}" FIRST_SIZE)
  file(SIZE "${SECOND_IMAGE}" SECOND_SIZE)
  if(NOT FIRST_SIZE EQUAL TWX_MISSINGNO_IMAGE_EXTENT
     OR NOT SECOND_SIZE EQUAL TWX_MISSINGNO_IMAGE_EXTENT)
    missingno_admission_fail(MISSINGNO_ADMISSION_BUILD
      "${ENTRY} did not produce two ${TWX_MISSINGNO_IMAGE_EXTENT}-byte images")
  endif()
  file(SHA256 "${FIRST_IMAGE}" FIRST_SHA256)
  file(SHA256 "${SECOND_IMAGE}" SECOND_SHA256)
  if(NOT FIRST_SHA256 STREQUAL SECOND_SHA256)
    missingno_admission_fail(MISSINGNO_ADMISSION_NONREPRODUCIBLE
      "${ENTRY} assembled to two different images")
  endif()
  if(NOT FIRST_SHA256 STREQUAL TWX_MISSINGNO_IMAGE_SHA256_${KEY})
    missingno_admission_fail(MISSINGNO_ADMISSION_BUILD
      "${ENTRY} image SHA-256 differs from the manifest")
  endif()

  file(READ "${FIRST_IMAGE}" IMAGE_HEX HEX)
  string(SUBSTRING "${IMAGE_HEX}" 8184 4 VECTOR_HEX)
  string(SUBSTRING "${VECTOR_HEX}" 0 2 VECTOR_LOW_HEX)
  string(SUBSTRING "${VECTOR_HEX}" 2 2 VECTOR_HIGH_HEX)
  math(EXPR VECTOR_HIGH "0x${VECTOR_HIGH_HEX}")
  math(EXPR VECTOR_LOW "0x${VECTOR_LOW_HEX}")
  math(EXPR RESET_VECTOR "${VECTOR_HIGH} * 256 + ${VECTOR_LOW}")
  if(RESET_VECTOR LESS 61440 OR RESET_VECTOR GREATER 65535)
    missingno_admission_fail(MISSINGNO_ADMISSION_BUILD
      "${ENTRY} reset vector 0x${VECTOR_HIGH_HEX}${VECTOR_LOW_HEX} is outside \$F000-\$FFFF")
  endif()

  set(ADMITTED_IMAGE "${IMAGE_DIR}/${TEST_NAME}.bin")
  file(COPY_FILE "${FIRST_IMAGE}" "${ADMITTED_IMAGE}")
  set(TEST_LABEL "${ENTRY}")
  string(REPLACE ".asm" "" TEST_LABEL "${TEST_LABEL}")
  string(APPEND RUNTIME_LINES
    "test ${TEST_LABEL} ${FIRST_SHA256} ${ADMITTED_IMAGE}\n")
  math(EXPR TEST_COUNT "${TEST_COUNT} + 1")
endforeach()

if(TEST_COUNT EQUAL 0 OR NOT TEST_COUNT EQUAL SELECTED_COUNT)
  missingno_admission_fail(MISSINGNO_ADMISSION_INVALID
    "the selected list named ${SELECTED_COUNT} tests but ${TEST_COUNT} assembled")
endif()
string(PREPEND RUNTIME_LINES "selected ${TEST_COUNT}\n")
file(WRITE "${RUNTIME_MANIFEST}" "${RUNTIME_LINES}")
message(STATUS "MISSINGNO_ADMISSION_OK tests=${TEST_COUNT} selected=${SELECTED_COUNT}")
