cmake_minimum_required(VERSION 3.21)

# Admission verification and poison-case controls for the PAL diagnostic fixture.
#   -DTWX_PAL_DIAG_CONTROL=verify : checks the check's own admission report
#   -DTWX_PAL_DIAG_CONTROL=all    : every mutated input, output or commit pair
#                                   must be rejected with its own diagnostic
#
# The standalone path accepts the pinned archive as -DTWX_DASM_ARCHIVE (the
# builder's own interface) and maps it to the internal TWX_PAL_DIAG_DASM_ARCHIVE,
# so a task verify can drive all twelve cases without a caller-supplied tool.

if(NOT DEFINED TWX_PAL_DIAG_ROOT OR "${TWX_PAL_DIAG_ROOT}" STREQUAL "")
  message(FATAL_ERROR "HARNESS_FAILURE: TWX_PAL_DIAG_ROOT is required")
endif()
get_filename_component(TWX_PAL_DIAG_ROOT "${TWX_PAL_DIAG_ROOT}" ABSOLUTE)
if(NOT DEFINED TWX_PAL_DIAG_CONTROL OR "${TWX_PAL_DIAG_CONTROL}" STREQUAL "")
  message(FATAL_ERROR "HARNESS_FAILURE: TWX_PAL_DIAG_CONTROL is required")
endif()

if(DEFINED TWX_DASM_ARCHIVE AND NOT "${TWX_DASM_ARCHIVE}" STREQUAL "")
  set(TWX_PAL_DIAG_DASM_ARCHIVE "${TWX_DASM_ARCHIVE}")
endif()

function(twx_pal_require_regular PATH LABEL)
  if(NOT EXISTS "${PATH}" OR IS_DIRECTORY "${PATH}" OR IS_SYMLINK "${PATH}")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_CONTENT_ARTIFACT_MISSING: ${LABEL} is not a regular file")
  endif()
endfunction()

if(TWX_PAL_DIAG_CONTROL STREQUAL "verify")
  foreach(TWX_REQUIRED IN ITEMS TWX_PAL_DIAG_REPORT)
    if(NOT DEFINED ${TWX_REQUIRED} OR "${${TWX_REQUIRED}}" STREQUAL "")
      message(FATAL_ERROR "HARNESS_FAILURE: ${TWX_REQUIRED} is required")
    endif()
  endforeach()
  if(NOT EXISTS "${TWX_PAL_DIAG_REPORT}" OR IS_DIRECTORY "${TWX_PAL_DIAG_REPORT}")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_CONTENT_ARTIFACT_MISSING: the canonical admission report is absent")
  endif()
  include("${TWX_PAL_DIAG_ROOT}/tests/fixtures/pal_diagnostic/admission.cmake")
  include("${TWX_PAL_DIAG_REPORT}")
  if(NOT CONTENT_ADMITTED OR NOT TWX_PAL_DIAG_LAYOUT_OK)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_CONTENT_DRIFT: the report does not record an admitted image with a passed layout")
  endif()
  twx_pal_require_regular("${TWX_PAL_DIAG_IMAGE}" image)
  twx_pal_require_regular("${TWX_PAL_DIAG_LISTING}" listing)
  twx_pal_require_regular("${TWX_PAL_DIAG_SYMBOLS}" symbols)
  file(SIZE "${TWX_PAL_DIAG_IMAGE}" TWX_PAL_IMAGE_SIZE)
  file(SHA256 "${TWX_PAL_DIAG_IMAGE}" TWX_PAL_ACTUAL_IMAGE_SHA256)
  # The report records CR-stripped listing and symbol digests so the pinned LF
  # digests hold on Windows, where DASM writes CRLF. Re-hash the same text.
  file(READ "${TWX_PAL_DIAG_LISTING}" TWX_PAL_LISTING_TEXT)
  string(REPLACE "\r" "" TWX_PAL_LISTING_TEXT "${TWX_PAL_LISTING_TEXT}")
  string(SHA256 TWX_PAL_ACTUAL_LISTING_SHA256 "${TWX_PAL_LISTING_TEXT}")
  file(READ "${TWX_PAL_DIAG_SYMBOLS}" TWX_PAL_SYMBOL_TEXT)
  string(REPLACE "\r" "" TWX_PAL_SYMBOL_TEXT "${TWX_PAL_SYMBOL_TEXT}")
  string(SHA256 TWX_PAL_ACTUAL_SYMBOL_SHA256 "${TWX_PAL_SYMBOL_TEXT}")
  if(NOT TWX_PAL_IMAGE_SIZE EQUAL TWX_PAL_DIAG_IMAGE_SIZE OR
     NOT TWX_PAL_ACTUAL_IMAGE_SHA256 STREQUAL TWX_PAL_DIAG_IMAGE_SHA256 OR
     NOT TWX_PAL_ACTUAL_LISTING_SHA256 STREQUAL TWX_PAL_DIAG_LISTING_SHA256 OR
     NOT TWX_PAL_ACTUAL_SYMBOL_SHA256 STREQUAL TWX_PAL_DIAG_SYMBOL_SHA256)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_CONTENT_DRIFT: the report does not match its image, listing or symbols")
  endif()
  if(NOT TWX_PAL_ACTUAL_IMAGE_SHA256 STREQUAL TWX_PAL_DIAG_PIN_IMAGE_SHA256 OR
     NOT TWX_PAL_ACTUAL_LISTING_SHA256 STREQUAL TWX_PAL_DIAG_PIN_LISTING_SHA256 OR
     NOT TWX_PAL_ACTUAL_SYMBOL_SHA256 STREQUAL TWX_PAL_DIAG_PIN_SYMBOL_SHA256)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_CONTENT_DRIFT: an admitted artifact differs from the pinned manifest")
  endif()
  message(STATUS "PAL_DIAGNOSTIC_CONTENT_OK: ${TWX_PAL_IMAGE_SIZE}-byte image, listing and symbols match the report and the manifest")
  return()
elseif(NOT TWX_PAL_DIAG_CONTROL STREQUAL "all")
  message(FATAL_ERROR "HARNESS_FAILURE: unknown TWX_PAL_DIAG_CONTROL=${TWX_PAL_DIAG_CONTROL}")
endif()

foreach(TWX_REQUIRED IN ITEMS TWX_PAL_DIAG_CONTROLS_ROOT TWX_PAL_DIAG_DASM_ARCHIVE)
  if(NOT DEFINED ${TWX_REQUIRED} OR "${${TWX_REQUIRED}}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: ${TWX_REQUIRED} is required")
  endif()
endforeach()
twx_pal_require_regular("${TWX_PAL_DIAG_DASM_ARCHIVE}" "the pinned DASM archive")
if(EXISTS "${TWX_PAL_DIAG_CONTROLS_ROOT}" OR IS_SYMLINK "${TWX_PAL_DIAG_CONTROLS_ROOT}")
  message(FATAL_ERROR "HARNESS_FAILURE: the control root must be new and uniquely owned")
endif()
file(MAKE_DIRECTORY "${TWX_PAL_DIAG_CONTROLS_ROOT}")

# The real lock supplies the pair the inverted-order control swaps.
include("${TWX_PAL_DIAG_ROOT}/tests/fixtures/pal_diagnostic/pal_diagnostic_order.lock.cmake")

# One staged tool and its provenance, provisioned from the pinned archive, so
# the two tool-identity cases do not depend on a caller-supplied tool.
set(TWX_PAL_TOOL_PREFIX "${TWX_PAL_DIAG_CONTROLS_ROOT}/tool")
execute_process(
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_DASM_ARCHIVE=${TWX_PAL_DIAG_DASM_ARCHIVE}"
    "-DTWX_DASM_PREFIX=${TWX_PAL_TOOL_PREFIX}"
    -P "${TWX_PAL_DIAG_ROOT}/scripts/provision-dasm.cmake"
  TIMEOUT 300
  RESULT_VARIABLE TWX_PAL_PROVISION_RESULT
  OUTPUT_VARIABLE TWX_PAL_PROVISION_OUTPUT
  ERROR_VARIABLE TWX_PAL_PROVISION_ERROR)
if(NOT "${TWX_PAL_PROVISION_RESULT}" STREQUAL "0")
  message(FATAL_ERROR "HARNESS_FAILURE: the staged DASM provisioning failed (${TWX_PAL_PROVISION_RESULT})\n${TWX_PAL_PROVISION_OUTPUT}\n${TWX_PAL_PROVISION_ERROR}")
endif()
if(WIN32)
  set(TWX_PAL_DIAG_TOOL "${TWX_PAL_TOOL_PREFIX}/bin/dasm.exe")
else()
  set(TWX_PAL_DIAG_TOOL "${TWX_PAL_TOOL_PREFIX}/bin/dasm")
endif()
set(TWX_PAL_DIAG_PROVENANCE "${TWX_PAL_TOOL_PREFIX}/dasm-provenance.cmake")
twx_pal_require_regular("${TWX_PAL_DIAG_TOOL}" "the provisioned DASM executable")
twx_pal_require_regular("${TWX_PAL_DIAG_PROVENANCE}" "the provisioned DASM provenance")

set(TWX_PAL_COPIED
  scripts/build-pal-diagnostic.cmake
  scripts/provision-dasm.cmake
  scripts/verify-pal-diagnostic-expectations.cmake
  scripts/verify-pal-diagnostic-layout.cmake
  scripts/pal-expectations-order.cmake
  tests/fixtures/pal_diagnostic/pal_diagnostic.asm
  tests/fixtures/pal_diagnostic/regs.h
  tests/fixtures/pal_diagnostic/NOTICE.md
  tests/fixtures/pal_diagnostic/pal_diagnostic_expectations.h
  tests/fixtures/pal_diagnostic/admission.cmake
  tests/fixtures/pal_diagnostic/pal_diagnostic_order.lock.cmake)

# Digest the originals now and again at the end: a control may only edit copies.
set(TWX_PAL_ORIGINAL_PATHS "")
foreach(TWX_RELATIVE IN LISTS TWX_PAL_COPIED)
  list(APPEND TWX_PAL_ORIGINAL_PATHS "${TWX_PAL_DIAG_ROOT}/${TWX_RELATIVE}")
endforeach()
list(APPEND TWX_PAL_ORIGINAL_PATHS "${TWX_PAL_DIAG_DASM_ARCHIVE}")
set(TWX_PAL_BEFORE "")
foreach(TWX_PATH IN LISTS TWX_PAL_ORIGINAL_PATHS)
  twx_pal_require_regular("${TWX_PATH}" "${TWX_PATH}")
  file(SHA256 "${TWX_PATH}" TWX_DIGEST)
  list(APPEND TWX_PAL_BEFORE "${TWX_DIGEST}")
endforeach()

set_property(GLOBAL PROPERTY TWX_PAL_CASE_COUNT 0)
function(twx_pal_note_rejected LABEL)
  get_property(TWX_COUNT GLOBAL PROPERTY TWX_PAL_CASE_COUNT)
  math(EXPR TWX_COUNT "${TWX_COUNT} + 1")
  set_property(GLOBAL PROPERTY TWX_PAL_CASE_COUNT "${TWX_COUNT}")
  message(STATUS "PAL_DIAGNOSTIC_CONTROL_REJECTED: ${LABEL}")
endfunction()

function(twx_pal_prepare_case NAME)
  set(TWX_CASE_ROOT "${TWX_PAL_DIAG_CONTROLS_ROOT}/${NAME}")
  file(MAKE_DIRECTORY "${TWX_CASE_ROOT}")
  foreach(TWX_RELATIVE IN LISTS TWX_PAL_COPIED)
    get_filename_component(TWX_DESTINATION_DIR "${TWX_CASE_ROOT}/${TWX_RELATIVE}" DIRECTORY)
    file(MAKE_DIRECTORY "${TWX_DESTINATION_DIR}")
    file(COPY_FILE "${TWX_PAL_DIAG_ROOT}/${TWX_RELATIVE}" "${TWX_CASE_ROOT}/${TWX_RELATIVE}")
  endforeach()
  set(TWX_CASE_ROOT "${TWX_CASE_ROOT}" PARENT_SCOPE)
endfunction()

function(twx_pal_prepare_staged_case NAME)
  twx_pal_prepare_case("${NAME}")
  file(MAKE_DIRECTORY "${TWX_CASE_ROOT}/tool/bin")
  get_filename_component(TWX_TOOL_NAME "${TWX_PAL_DIAG_TOOL}" NAME)
  set(TWX_CASE_TOOL "${TWX_CASE_ROOT}/tool/bin/${TWX_TOOL_NAME}")
  file(COPY_FILE "${TWX_PAL_DIAG_TOOL}" "${TWX_CASE_TOOL}")
  set(TWX_CASE_PROVENANCE "${TWX_CASE_ROOT}/tool/dasm-provenance.cmake")
  file(COPY_FILE "${TWX_PAL_DIAG_PROVENANCE}" "${TWX_CASE_PROVENANCE}")
  set(TWX_CASE_ROOT "${TWX_CASE_ROOT}" PARENT_SCOPE)
  set(TWX_CASE_TOOL "${TWX_CASE_TOOL}" PARENT_SCOPE)
  set(TWX_CASE_PROVENANCE "${TWX_CASE_PROVENANCE}" PARENT_SCOPE)
endfunction()

function(twx_pal_run_builder EXPECTED_DIAGNOSTIC MODE)
  set(TWX_BUILD_ARGS
    "-DTWX_PAL_DIAG_ROOT=${TWX_CASE_ROOT}"
    "-DTWX_PAL_DIAG_SOURCE_DIR=${TWX_CASE_ROOT}/tests/fixtures/pal_diagnostic"
    "-DTWX_PAL_DIAG_WORK_DIR=${TWX_CASE_ROOT}/build-output")
  if(MODE STREQUAL "staged")
    list(APPEND TWX_BUILD_ARGS
      "-DTWX_DASM_EXECUTABLE=${TWX_CASE_TOOL}"
      "-DTWX_DASM_PROVENANCE=${TWX_CASE_PROVENANCE}")
  else()
    list(APPEND TWX_BUILD_ARGS "-DTWX_DASM_ARCHIVE=${TWX_PAL_DIAG_DASM_ARCHIVE}")
  endif()
  execute_process(
    COMMAND "${CMAKE_COMMAND}" ${TWX_BUILD_ARGS}
      -P "${TWX_CASE_ROOT}/scripts/build-pal-diagnostic.cmake"
    TIMEOUT 300
    RESULT_VARIABLE TWX_CASE_RESULT
    OUTPUT_VARIABLE TWX_CASE_OUTPUT
    ERROR_VARIABLE TWX_CASE_ERROR)
  set(TWX_CASE_LOG "${TWX_CASE_OUTPUT}${TWX_CASE_ERROR}")
  string(FIND "${TWX_CASE_LOG}" "${EXPECTED_DIAGNOSTIC}:" TWX_DIAGNOSTIC_POSITION)
  if("${TWX_CASE_RESULT}" STREQUAL "0" OR TWX_DIAGNOSTIC_POSITION EQUAL -1 OR
     EXISTS "${TWX_CASE_ROOT}/build-output/admission-report.cmake")
    message(FATAL_ERROR
      "PAL_DIAGNOSTIC_CONTENT_CONTROL_VACUOUS: ${EXPECTED_DIAGNOSTIC} control produced ${TWX_CASE_RESULT}: ${TWX_CASE_LOG}")
  endif()
  twx_pal_note_rejected("${EXPECTED_DIAGNOSTIC}")
endfunction()

function(twx_pal_build_clean)
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_PAL_DIAG_ROOT=${TWX_CASE_ROOT}"
      "-DTWX_PAL_DIAG_SOURCE_DIR=${TWX_CASE_ROOT}/tests/fixtures/pal_diagnostic"
      "-DTWX_DASM_EXECUTABLE=${TWX_CASE_TOOL}"
      "-DTWX_DASM_PROVENANCE=${TWX_CASE_PROVENANCE}"
      "-DTWX_PAL_DIAG_WORK_DIR=${TWX_CASE_ROOT}/build-output"
      -P "${TWX_CASE_ROOT}/scripts/build-pal-diagnostic.cmake"
    TIMEOUT 300
    RESULT_VARIABLE TWX_CLEAN_RESULT
    OUTPUT_VARIABLE TWX_CLEAN_OUTPUT
    ERROR_VARIABLE TWX_CLEAN_ERROR)
  if(NOT "${TWX_CLEAN_RESULT}" STREQUAL "0" OR
     NOT EXISTS "${TWX_CASE_ROOT}/build-output/admission-report.cmake")
    message(FATAL_ERROR
      "HARNESS_FAILURE: the reference build failed (${TWX_CLEAN_RESULT}): ${TWX_CLEAN_OUTPUT}${TWX_CLEAN_ERROR}")
  endif()
endfunction()

# Replace the byte at OFFSET, requiring that it currently holds EXPECTED.
function(twx_pal_set_byte HEX OFFSET EXPECTED VALUE OUT)
  math(EXPR TWX_AT "${OFFSET} * 2")
  math(EXPR TWX_AFTER "${TWX_AT} + 2")
  string(LENGTH "${HEX}" TWX_LENGTH)
  math(EXPR TWX_REMAINING "${TWX_LENGTH} - ${TWX_AFTER}")
  string(SUBSTRING "${HEX}" 0 ${TWX_AT} TWX_PREFIX)
  string(SUBSTRING "${HEX}" ${TWX_AT} 2 TWX_ORIGINAL)
  string(SUBSTRING "${HEX}" ${TWX_AFTER} ${TWX_REMAINING} TWX_SUFFIX)
  if(NOT TWX_ORIGINAL STREQUAL EXPECTED OR TWX_ORIGINAL STREQUAL VALUE)
    message(FATAL_ERROR "HARNESS_FAILURE: offset ${OFFSET} holds ${TWX_ORIGINAL}, expected ${EXPECTED} and a different replacement ${VALUE}")
  endif()
  set(${OUT} "${TWX_PREFIX}${VALUE}${TWX_SUFFIX}" PARENT_SCOPE)
endfunction()

# The input pins, read from the real manifest for the digest controls.
include("${TWX_PAL_DIAG_ROOT}/tests/fixtures/pal_diagnostic/admission.cmake")

# 1. Changed assembly.
twx_pal_prepare_case(source)
file(APPEND "${TWX_CASE_ROOT}/tests/fixtures/pal_diagnostic/pal_diagnostic.asm" "\n; controlled source mutation\n")
twx_pal_run_builder("PAL_DIAGNOSTIC_INPUT_HASH" "standalone")

# 2. Changed register file.
twx_pal_prepare_case(regs)
file(APPEND "${TWX_CASE_ROOT}/tests/fixtures/pal_diagnostic/regs.h" "\n; controlled register mutation\n")
twx_pal_run_builder("PAL_DIAGNOSTIC_INPUT_HASH" "standalone")

# 3. Changed notice.
twx_pal_prepare_case(notice-changed)
file(APPEND "${TWX_CASE_ROOT}/tests/fixtures/pal_diagnostic/NOTICE.md" "\ncontrolled mutation\n")
twx_pal_run_builder("PAL_DIAGNOSTIC_NOTICE_HASH" "standalone")

# 4. Changed expectations header.
twx_pal_prepare_case(expectations)
file(APPEND "${TWX_CASE_ROOT}/tests/fixtures/pal_diagnostic/pal_diagnostic_expectations.h" "\n/* controlled mutation */\n")
twx_pal_run_builder("PAL_DIAGNOSTIC_EXPECTATIONS_HASH" "standalone")

# 5. Missing notice.
twx_pal_prepare_case(notice-missing)
file(REMOVE "${TWX_CASE_ROOT}/tests/fixtures/pal_diagnostic/NOTICE.md")
twx_pal_run_builder("PAL_DIAGNOSTIC_INPUT_MISSING" "standalone")

# 6. Changed tool executable (staged).
twx_pal_prepare_staged_case(tool-hash)
file(APPEND "${TWX_CASE_TOOL}" "changed")
twx_pal_run_builder("PAL_DIAGNOSTIC_DASM_IDENTITY" "staged")

# 7. Invalid tool provenance (staged).
twx_pal_prepare_staged_case(provenance)
file(READ "${TWX_CASE_PROVENANCE}" TWX_PROVENANCE_TEXT)
string(REPLACE "2.20.18" "2.20.17" TWX_PROVENANCE_TEXT "${TWX_PROVENANCE_TEXT}")
file(WRITE "${TWX_CASE_PROVENANCE}" "${TWX_PROVENANCE_TEXT}")
twx_pal_run_builder("PAL_DIAGNOSTIC_DASM_PROVENANCE_INVALID" "staged")

# 8. Wrong pinned image digest. This is the one standalone case: it provisions
# the pinned tool from the archive, assembles, and fails at the output-hash
# check, so it also proves the owned tool prefix is removed again.
twx_pal_prepare_case(image-digest)
file(READ "${TWX_CASE_ROOT}/tests/fixtures/pal_diagnostic/admission.cmake" TWX_ADMISSION_TEXT)
string(REPLACE "${TWX_PAL_DIAG_PIN_IMAGE_SHA256}"
  "0000000000000000000000000000000000000000000000000000000000000000"
  TWX_ADMISSION_TEXT "${TWX_ADMISSION_TEXT}")
file(WRITE "${TWX_CASE_ROOT}/tests/fixtures/pal_diagnostic/admission.cmake" "${TWX_ADMISSION_TEXT}")
twx_pal_run_builder("PAL_DIAGNOSTIC_OUTPUT_HASH" "standalone")
file(GLOB TWX_PAL_LEFTOVER "${TWX_CASE_ROOT}/build/pal-diag-dasm-*")
if(TWX_PAL_LEFTOVER)
  message(FATAL_ERROR
    "PAL_DIAGNOSTIC_CONTENT_CONTROL_VACUOUS: the owned DASM prefix survived cleanup: ${TWX_PAL_LEFTOVER}")
endif()

# 9. Wrong pinned listing digest (staged tool; no per-case provisioning).
twx_pal_prepare_staged_case(listing-digest)
file(READ "${TWX_CASE_ROOT}/tests/fixtures/pal_diagnostic/admission.cmake" TWX_ADMISSION_TEXT)
string(REPLACE "${TWX_PAL_DIAG_PIN_LISTING_SHA256}"
  "0000000000000000000000000000000000000000000000000000000000000000"
  TWX_ADMISSION_TEXT "${TWX_ADMISSION_TEXT}")
file(WRITE "${TWX_CASE_ROOT}/tests/fixtures/pal_diagnostic/admission.cmake" "${TWX_ADMISSION_TEXT}")
twx_pal_run_builder("PAL_DIAGNOSTIC_OUTPUT_HASH" "staged")

# 10. Wrong pinned symbol digest (staged tool; no per-case provisioning).
twx_pal_prepare_staged_case(symbol-digest)
file(READ "${TWX_CASE_ROOT}/tests/fixtures/pal_diagnostic/admission.cmake" TWX_ADMISSION_TEXT)
string(REPLACE "${TWX_PAL_DIAG_PIN_SYMBOL_SHA256}"
  "0000000000000000000000000000000000000000000000000000000000000000"
  TWX_ADMISSION_TEXT "${TWX_ADMISSION_TEXT}")
file(WRITE "${TWX_CASE_ROOT}/tests/fixtures/pal_diagnostic/admission.cmake" "${TWX_ADMISSION_TEXT}")
twx_pal_run_builder("PAL_DIAGNOSTIC_OUTPUT_HASH" "staged")

# 11. A mutated image that trips exactly one layout kind. The reference build
# runs through the real builder; the mutation drives the copied verifier.
twx_pal_prepare_staged_case(layout)
twx_pal_build_clean()
file(READ "${TWX_CASE_ROOT}/build-output/pal_diagnostic.bin" TWX_LAYOUT_HEX HEX)
twx_pal_set_byte("${TWX_LAYOUT_HEX}" 4090 00 01 TWX_LAYOUT_MUTATED)
set(TWX_LAYOUT_DIR "${TWX_PAL_DIAG_CONTROLS_ROOT}/layout-mutation")
file(MAKE_DIRECTORY "${TWX_LAYOUT_DIR}")
file(WRITE "${TWX_LAYOUT_DIR}/image.hex" "${TWX_LAYOUT_MUTATED}")
execute_process(
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PAL_DIAG_IMAGE_HEX=${TWX_LAYOUT_DIR}/image.hex"
    "-DTWX_PAL_DIAG_SYMBOLS=${TWX_CASE_ROOT}/build-output/pal_diagnostic.sym"
    -P "${TWX_CASE_ROOT}/scripts/verify-pal-diagnostic-layout.cmake"
  TIMEOUT 60
  RESULT_VARIABLE TWX_LAYOUT_RESULT
  OUTPUT_VARIABLE TWX_LAYOUT_OUTPUT
  ERROR_VARIABLE TWX_LAYOUT_ERROR)
set(TWX_LAYOUT_LOG "${TWX_LAYOUT_OUTPUT}${TWX_LAYOUT_ERROR}")
if("${TWX_LAYOUT_RESULT}" STREQUAL "0")
  message(FATAL_ERROR "PAL_DIAGNOSTIC_CONTENT_CONTROL_VACUOUS: the mutated image was accepted: ${TWX_LAYOUT_LOG}")
endif()
foreach(TWX_KIND IN ITEMS
    size vector fill color-table vsync-widths variant-table samples-table
    region-markers symbol)
  string(FIND "${TWX_LAYOUT_LOG}" "PAL_DIAGNOSTIC_LAYOUT: ${TWX_KIND} " TWX_KIND_POSITION)
  if(TWX_KIND STREQUAL "vector" AND TWX_KIND_POSITION EQUAL -1)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_CONTENT_CONTROL_VACUOUS: the mutated image did not trip the vector kind: ${TWX_LAYOUT_LOG}")
  elseif(NOT TWX_KIND STREQUAL "vector" AND NOT TWX_KIND_POSITION EQUAL -1)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_CONTENT_CONTROL_VACUOUS: the mutated image also tripped ${TWX_KIND}: ${TWX_LAYOUT_LOG}")
  endif()
endforeach()
twx_pal_note_rejected("PAL_DIAGNOSTIC_LAYOUT: vector (mutated image)")

# 13-14. The expectations and layout mutation-control suites. The positive
# builder and lanes run only the accept path, so these are folded in here to
# keep every control suite inside the fail-closed lane rather than letting it
# rot unexercised.
set(TWX_PAL_EXPECT_CONTROL_DIR "${TWX_PAL_DIAG_CONTROLS_ROOT}/expectations-controls")
execute_process(
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PAL_DIAG_EXPECTATIONS=${TWX_PAL_DIAG_ROOT}/tests/fixtures/pal_diagnostic/pal_diagnostic_expectations.h"
    "-DTWX_PAL_DIAG_EXPECTATIONS_CONTROL=all"
    "-DTWX_PAL_DIAG_EXPECTATIONS_WORK_DIR=${TWX_PAL_EXPECT_CONTROL_DIR}"
    -P "${TWX_PAL_DIAG_ROOT}/scripts/verify-pal-diagnostic-expectations.cmake"
  TIMEOUT 60
  RESULT_VARIABLE TWX_PAL_EXPECT_CTRL_RESULT
  OUTPUT_VARIABLE TWX_PAL_EXPECT_CTRL_OUTPUT
  ERROR_VARIABLE TWX_PAL_EXPECT_CTRL_ERROR)
set(TWX_PAL_EXPECT_CTRL_LOG "${TWX_PAL_EXPECT_CTRL_OUTPUT}${TWX_PAL_EXPECT_CTRL_ERROR}")
if(NOT "${TWX_PAL_EXPECT_CTRL_RESULT}" STREQUAL "0" OR
   NOT TWX_PAL_EXPECT_CTRL_LOG MATCHES "PAL_DIAGNOSTIC_EXPECTATIONS_CONTROLS_OK modes=9")
  message(FATAL_ERROR
    "PAL_DIAGNOSTIC_CONTENT_CONTROL_VACUOUS: the expectations control suite did not pass (${TWX_PAL_EXPECT_CTRL_RESULT}): ${TWX_PAL_EXPECT_CTRL_LOG}")
endif()
message(STATUS "PAL_DIAGNOSTIC_CONTROL_REJECTED: expectations-controls (modes=9)")

set(TWX_PAL_LAYOUT_CONTROL_DIR "${TWX_PAL_DIAG_CONTROLS_ROOT}/layout-controls")
execute_process(
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PAL_DIAG_IMAGE=${TWX_CASE_ROOT}/build-output/pal_diagnostic.bin"
    "-DTWX_PAL_DIAG_SYMBOLS=${TWX_CASE_ROOT}/build-output/pal_diagnostic.sym"
    "-DTWX_PAL_DIAG_EXPECTATIONS=${TWX_PAL_DIAG_ROOT}/tests/fixtures/pal_diagnostic/pal_diagnostic_expectations.h"
    "-DTWX_PAL_DIAG_LAYOUT_CONTROL=all"
    "-DTWX_PAL_DIAG_LAYOUT_WORK_DIR=${TWX_PAL_LAYOUT_CONTROL_DIR}"
    -P "${TWX_PAL_DIAG_ROOT}/scripts/verify-pal-diagnostic-layout.cmake"
  TIMEOUT 60
  RESULT_VARIABLE TWX_PAL_LAYOUT_CTRL_RESULT
  OUTPUT_VARIABLE TWX_PAL_LAYOUT_CTRL_OUTPUT
  ERROR_VARIABLE TWX_PAL_LAYOUT_CTRL_ERROR)
set(TWX_PAL_LAYOUT_CTRL_LOG "${TWX_PAL_LAYOUT_CTRL_OUTPUT}${TWX_PAL_LAYOUT_CTRL_ERROR}")
if(NOT "${TWX_PAL_LAYOUT_CTRL_RESULT}" STREQUAL "0" OR
   NOT TWX_PAL_LAYOUT_CTRL_LOG MATCHES "PAL_DIAGNOSTIC_LAYOUT_CONTROLS_OK kinds=11")
  message(FATAL_ERROR
    "PAL_DIAGNOSTIC_CONTENT_CONTROL_VACUOUS: the layout control suite did not pass (${TWX_PAL_LAYOUT_CTRL_RESULT}): ${TWX_PAL_LAYOUT_CTRL_LOG}")
endif()
message(STATUS "PAL_DIAGNOSTIC_CONTROL_REJECTED: layout-controls (kinds=11)")

# 12. A substituted digest pair driven through the real guard. The case fixture
# rewrites the guest marker to the asm digest and re-pins the mutated asm, so the
# binding no longer commits to the frozen header. This is the snapshot-valid
# inverted-order control: it is refused by the digest stage with or without git
# history, where a swapped commit pair would stay vacuous on a historyless clone.
twx_pal_prepare_case(order)
set(TWX_ORDER_CASE_FIXTURE "${TWX_CASE_ROOT}/tests/fixtures/pal_diagnostic")
file(READ "${TWX_ORDER_CASE_FIXTURE}/pal_diagnostic.asm" TWX_ORDER_ASM_TEXT)
string(REGEX REPLACE "FROZEN-EXPECTATIONS-SHA256: [0-9a-f]+"
  "FROZEN-EXPECTATIONS-SHA256: ${TWX_PAL_DIAG_INPUT_ASM_SHA256}"
  TWX_ORDER_ASM_TEXT "${TWX_ORDER_ASM_TEXT}")
file(WRITE "${TWX_ORDER_CASE_FIXTURE}/pal_diagnostic.asm" "${TWX_ORDER_ASM_TEXT}")
file(SHA256 "${TWX_ORDER_CASE_FIXTURE}/pal_diagnostic.asm" TWX_ORDER_MUTATED_ASM_SHA256)
file(READ "${TWX_ORDER_CASE_FIXTURE}/admission.cmake" TWX_ORDER_ADMISSION_TEXT)
string(REPLACE "${TWX_PAL_DIAG_INPUT_ASM_SHA256}" "${TWX_ORDER_MUTATED_ASM_SHA256}"
  TWX_ORDER_ADMISSION_TEXT "${TWX_ORDER_ADMISSION_TEXT}")
file(WRITE "${TWX_ORDER_CASE_FIXTURE}/admission.cmake" "${TWX_ORDER_ADMISSION_TEXT}")
execute_process(
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PAL_DIAG_ROOT=${TWX_PAL_DIAG_ROOT}"
    "-DTWX_PAL_DIAG_FIXTURE_DIR=${TWX_ORDER_CASE_FIXTURE}"
    -P "${TWX_PAL_DIAG_ROOT}/scripts/pal-expectations-order.cmake"
  TIMEOUT 60
  RESULT_VARIABLE TWX_ORDER_RESULT
  OUTPUT_VARIABLE TWX_ORDER_OUTPUT
  ERROR_VARIABLE TWX_ORDER_ERROR)
set(TWX_ORDER_LOG "${TWX_ORDER_OUTPUT}${TWX_ORDER_ERROR}")
string(FIND "${TWX_ORDER_LOG}" "PAL_DIAGNOSTIC_ORDER_DIGEST:" TWX_ORDER_POSITION)
if("${TWX_ORDER_RESULT}" STREQUAL "0" OR TWX_ORDER_POSITION EQUAL -1)
  message(FATAL_ERROR "PAL_DIAGNOSTIC_CONTENT_CONTROL_VACUOUS: the substituted digest pair was accepted (${TWX_ORDER_RESULT}): ${TWX_ORDER_LOG}")
endif()
twx_pal_note_rejected("PAL_DIAGNOSTIC_ORDER_DIGEST (substituted pair)")

# 15. The order mutation-control suite. It runs against a synthetic repository,
# so the ancestry-violation branch is reachable and the suite does not depend on
# this clone's history.
set(TWX_PAL_ORDER_CONTROL_DIR "${TWX_PAL_DIAG_CONTROLS_ROOT}/order-controls")
execute_process(
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PAL_DIAG_ROOT=${TWX_PAL_DIAG_ROOT}"
    "-DTWX_PAL_DIAG_ORDER_CONTROL=all"
    "-DTWX_PAL_DIAG_ORDER_WORK_DIR=${TWX_PAL_ORDER_CONTROL_DIR}"
    -P "${TWX_PAL_DIAG_ROOT}/scripts/pal-expectations-order.cmake"
  TIMEOUT 60
  RESULT_VARIABLE TWX_PAL_ORDER_CTRL_RESULT
  OUTPUT_VARIABLE TWX_PAL_ORDER_CTRL_OUTPUT
  ERROR_VARIABLE TWX_PAL_ORDER_CTRL_ERROR)
set(TWX_PAL_ORDER_CTRL_LOG "${TWX_PAL_ORDER_CTRL_OUTPUT}${TWX_PAL_ORDER_CTRL_ERROR}")
if(NOT "${TWX_PAL_ORDER_CTRL_RESULT}" STREQUAL "0" OR
   NOT TWX_PAL_ORDER_CTRL_LOG MATCHES "PAL_DIAGNOSTIC_ORDER_CONTROLS_OK modes=9")
  message(FATAL_ERROR
    "PAL_DIAGNOSTIC_CONTENT_CONTROL_VACUOUS: the order control suite did not pass (${TWX_PAL_ORDER_CTRL_RESULT}): ${TWX_PAL_ORDER_CTRL_LOG}")
endif()
# Surface the order sub-suite's own markers in this transcript, so the ordered,
# misordered and unavailable controls are observable evidence here rather than a
# captured string that a green run discards.
message(STATUS "${TWX_PAL_ORDER_CTRL_LOG}")
message(STATUS "PAL_DIAGNOSTIC_CONTROL_REJECTED: order-controls (modes=9)")

# The originals must be unchanged.
set(TWX_PAL_AFTER "")
foreach(TWX_PATH IN LISTS TWX_PAL_ORIGINAL_PATHS)
  file(SHA256 "${TWX_PATH}" TWX_DIGEST)
  list(APPEND TWX_PAL_AFTER "${TWX_DIGEST}")
endforeach()
if(NOT TWX_PAL_BEFORE STREQUAL TWX_PAL_AFTER)
  message(FATAL_ERROR "HARNESS_FAILURE: a control changed a repository or pinned file")
endif()
get_property(TWX_PAL_CASE_COUNT GLOBAL PROPERTY TWX_PAL_CASE_COUNT)
if(NOT TWX_PAL_CASE_COUNT EQUAL 12)
  message(FATAL_ERROR "HARNESS_FAILURE: expected 12 rejected cases, counted ${TWX_PAL_CASE_COUNT}")
endif()
file(REMOVE_RECURSE "${TWX_PAL_DIAG_CONTROLS_ROOT}")
message(STATUS "PAL_DIAGNOSTIC_CONTENT_CONTROLS_OK cases=12")
