cmake_minimum_required(VERSION 3.21)

# Admission verification and poison-case controls for the F8 game fixture.
#   -DTWX_F8GAME_CONTROL=verify : checks the check's own admission report
#   -DTWX_F8GAME_CONTROL=all    : every mutated admission input or image must
#                                 be rejected with its own diagnostic

if(NOT DEFINED TWX_F8GAME_CONTROL)
  message(FATAL_ERROR "HARNESS_FAILURE: TWX_F8GAME_CONTROL is required")
endif()

function(twx_f8_require_regular PATH LABEL)
  if(NOT EXISTS "${PATH}" OR IS_DIRECTORY "${PATH}" OR IS_SYMLINK "${PATH}")
    message(FATAL_ERROR "F8GAME_CONTENT_ARTIFACT_MISSING: ${LABEL} is not a regular file")
  endif()
endfunction()

if(TWX_F8GAME_CONTROL STREQUAL "verify")
  foreach(TWX_REQUIRED IN ITEMS TWX_F8GAME_REPORT TWX_F8GAME_ROOT)
    if(NOT DEFINED ${TWX_REQUIRED} OR "${${TWX_REQUIRED}}" STREQUAL "")
      message(FATAL_ERROR "HARNESS_FAILURE: ${TWX_REQUIRED} is required")
    endif()
  endforeach()
  if(NOT EXISTS "${TWX_F8GAME_REPORT}" OR IS_DIRECTORY "${TWX_F8GAME_REPORT}")
    message(FATAL_ERROR "F8GAME_CONTENT_REPORT_MISSING: canonical admission report is absent")
  endif()
  include("${TWX_F8GAME_ROOT}/tests/fixtures/f8game/admission.cmake")
  include("${TWX_F8GAME_REPORT}")
  if(NOT CONTENT_ADMITTED OR NOT TWX_F8GAME_LAYOUT_OK)
    message(FATAL_ERROR "F8GAME_CONTENT_REPORT_INVALID: the report does not record an admitted image with a passed layout")
  endif()
  twx_f8_require_regular("${TWX_F8GAME_IMAGE}" image)
  twx_f8_require_regular("${TWX_F8GAME_LISTING}" listing)
  twx_f8_require_regular("${TWX_F8GAME_SYMBOLS}" symbols)
  file(SIZE "${TWX_F8GAME_IMAGE}" TWX_IMAGE_SIZE)
  file(SHA256 "${TWX_F8GAME_IMAGE}" TWX_ACTUAL_IMAGE_SHA256)
  # The admission report records CR-stripped listing and symbol digests so the
  # pinned LF digests hold on Windows, where DASM writes CRLF. Re-hash the same
  # CR-stripped text here instead of the raw file bytes.
  file(READ "${TWX_F8GAME_LISTING}" TWX_LISTING_TEXT)
  string(REPLACE "\r" "" TWX_LISTING_TEXT "${TWX_LISTING_TEXT}")
  string(SHA256 TWX_ACTUAL_LISTING_SHA256 "${TWX_LISTING_TEXT}")
  file(READ "${TWX_F8GAME_SYMBOLS}" TWX_SYMBOL_TEXT)
  string(REPLACE "\r" "" TWX_SYMBOL_TEXT "${TWX_SYMBOL_TEXT}")
  string(SHA256 TWX_ACTUAL_SYMBOL_SHA256 "${TWX_SYMBOL_TEXT}")
  if(NOT TWX_IMAGE_SIZE EQUAL 8192 OR
     NOT TWX_ACTUAL_IMAGE_SHA256 STREQUAL TWX_F8GAME_IMAGE_SHA256 OR
     NOT TWX_ACTUAL_LISTING_SHA256 STREQUAL TWX_F8GAME_LISTING_SHA256 OR
     NOT TWX_ACTUAL_SYMBOL_SHA256 STREQUAL TWX_F8GAME_SYMBOL_SHA256)
    message(FATAL_ERROR "F8GAME_CONTENT_IDENTITY: the report does not match its image, listing or symbols")
  endif()
  if(NOT TWX_ACTUAL_IMAGE_SHA256 STREQUAL TWX_F8GAME_PIN_IMAGE_SHA256 OR
     NOT TWX_ACTUAL_LISTING_SHA256 STREQUAL TWX_F8GAME_PIN_LISTING_SHA256 OR
     NOT TWX_ACTUAL_SYMBOL_SHA256 STREQUAL TWX_F8GAME_PIN_SYMBOL_SHA256)
    message(FATAL_ERROR "F8GAME_CONTENT_IDENTITY: an admitted artifact differs from the pinned manifest")
  endif()
  message(STATUS "F8GAME_CONTENT_OK: 8192-byte image, listing and symbols match the report and the manifest")
  return()
elseif(NOT TWX_F8GAME_CONTROL STREQUAL "all")
  message(FATAL_ERROR "HARNESS_FAILURE: unknown TWX_F8GAME_CONTROL=${TWX_F8GAME_CONTROL}")
endif()

foreach(TWX_REQUIRED IN ITEMS TWX_F8GAME_ROOT TWX_F8GAME_TOOL
    TWX_F8GAME_PROVENANCE TWX_F8GAME_REFERENCE_IMAGE
    TWX_F8GAME_REFERENCE_SYMBOLS TWX_F8GAME_CONTROLS_ROOT)
  if(NOT DEFINED ${TWX_REQUIRED} OR "${${TWX_REQUIRED}}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: ${TWX_REQUIRED} is required")
  endif()
endforeach()
if(EXISTS "${TWX_F8GAME_CONTROLS_ROOT}" OR IS_SYMLINK "${TWX_F8GAME_CONTROLS_ROOT}")
  message(FATAL_ERROR "HARNESS_FAILURE: control root must be new and uniquely owned")
endif()
file(MAKE_DIRECTORY "${TWX_F8GAME_CONTROLS_ROOT}")

set(TWX_F8_COPIED
  scripts/build-f8game.cmake
  scripts/provision-dasm.cmake
  scripts/verify-f8game-layout.cmake
  tests/fixtures/f8game/f8game.asm
  tests/fixtures/f8game/regs.h
  tests/fixtures/f8game/NOTICE.md
  tests/fixtures/f8game/admission.cmake)

# Digest the originals now and again at the end: a control may only edit copies.
set(TWX_F8_ORIGINALS ${TWX_F8_COPIED})
set(TWX_F8_ORIGINAL_PATHS "")
foreach(TWX_RELATIVE IN LISTS TWX_F8_ORIGINALS)
  list(APPEND TWX_F8_ORIGINAL_PATHS "${TWX_F8GAME_ROOT}/${TWX_RELATIVE}")
endforeach()
list(APPEND TWX_F8_ORIGINAL_PATHS "${TWX_F8GAME_TOOL}" "${TWX_F8GAME_PROVENANCE}"
  "${TWX_F8GAME_REFERENCE_IMAGE}" "${TWX_F8GAME_REFERENCE_SYMBOLS}")
set(TWX_F8_BEFORE "")
foreach(TWX_PATH IN LISTS TWX_F8_ORIGINAL_PATHS)
  twx_f8_require_regular("${TWX_PATH}" "${TWX_PATH}")
  file(SHA256 "${TWX_PATH}" TWX_DIGEST)
  list(APPEND TWX_F8_BEFORE "${TWX_DIGEST}")
endforeach()

set_property(GLOBAL PROPERTY TWX_F8_CASE_COUNT 0)
function(twx_f8_note_rejected LABEL)
  get_property(TWX_COUNT GLOBAL PROPERTY TWX_F8_CASE_COUNT)
  math(EXPR TWX_COUNT "${TWX_COUNT} + 1")
  set_property(GLOBAL PROPERTY TWX_F8_CASE_COUNT "${TWX_COUNT}")
  message(STATUS "F8GAME_CONTROL_REJECTED: ${LABEL}")
endfunction()

function(twx_prepare_f8_case NAME)
  set(TWX_CASE_ROOT "${TWX_F8GAME_CONTROLS_ROOT}/${NAME}")
  file(MAKE_DIRECTORY "${TWX_CASE_ROOT}/tool/bin")
  foreach(TWX_RELATIVE IN LISTS TWX_F8_COPIED)
    get_filename_component(TWX_DESTINATION_DIR "${TWX_CASE_ROOT}/${TWX_RELATIVE}" DIRECTORY)
    file(MAKE_DIRECTORY "${TWX_DESTINATION_DIR}")
    file(COPY_FILE "${TWX_F8GAME_ROOT}/${TWX_RELATIVE}" "${TWX_CASE_ROOT}/${TWX_RELATIVE}")
  endforeach()
  get_filename_component(TWX_TOOL_NAME "${TWX_F8GAME_TOOL}" NAME)
  set(TWX_CASE_TOOL "${TWX_CASE_ROOT}/tool/bin/${TWX_TOOL_NAME}")
  file(COPY_FILE "${TWX_F8GAME_TOOL}" "${TWX_CASE_TOOL}")
  file(COPY_FILE "${TWX_F8GAME_PROVENANCE}" "${TWX_CASE_ROOT}/tool/dasm-provenance.cmake")
  set(TWX_CASE_ROOT "${TWX_CASE_ROOT}" PARENT_SCOPE)
  set(TWX_CASE_TOOL "${TWX_CASE_TOOL}" PARENT_SCOPE)
  set(TWX_CASE_PROVENANCE "${TWX_CASE_ROOT}/tool/dasm-provenance.cmake" PARENT_SCOPE)
endfunction()

function(twx_execute_f8_rejected_build EXPECTED_DIAGNOSTIC)
  set(TWX_CASE_WORK "${TWX_CASE_ROOT}/build-output")
  if(ARGC GREATER 1)
    set(TWX_CASE_WORK "${ARGV1}")
  endif()
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_F8GAME_ROOT=${TWX_CASE_ROOT}"
      "-DTWX_F8GAME_SOURCE_DIR=${TWX_CASE_ROOT}/tests/fixtures/f8game"
      "-DTWX_DASM_EXECUTABLE=${TWX_CASE_TOOL}"
      "-DTWX_DASM_PROVENANCE=${TWX_CASE_PROVENANCE}"
      "-DTWX_F8GAME_WORK_DIR=${TWX_CASE_WORK}"
      -P "${TWX_CASE_ROOT}/scripts/build-f8game.cmake"
    TIMEOUT 30
    RESULT_VARIABLE TWX_CASE_RESULT
    OUTPUT_VARIABLE TWX_CASE_OUTPUT
    ERROR_VARIABLE TWX_CASE_ERROR)
  set(TWX_CASE_LOG "${TWX_CASE_OUTPUT}${TWX_CASE_ERROR}")
  string(FIND "${TWX_CASE_LOG}" "${EXPECTED_DIAGNOSTIC}:" TWX_DIAGNOSTIC_POSITION)
  if("${TWX_CASE_RESULT}" STREQUAL "0" OR TWX_DIAGNOSTIC_POSITION EQUAL -1 OR
     EXISTS "${TWX_CASE_WORK}/admission-report.cmake")
    message(FATAL_ERROR
      "HARNESS_FAILURE: ${EXPECTED_DIAGNOSTIC} control produced ${TWX_CASE_RESULT}: ${TWX_CASE_LOG}")
  endif()
  twx_f8_note_rejected("${EXPECTED_DIAGNOSTIC}")
endfunction()

# Build-script cases.
twx_prepare_f8_case(source)
file(APPEND "${TWX_CASE_ROOT}/tests/fixtures/f8game/f8game.asm" "\n; controlled source mutation\n")
twx_execute_f8_rejected_build("F8GAME_INPUT_HASH")

twx_prepare_f8_case(regs)
file(APPEND "${TWX_CASE_ROOT}/tests/fixtures/f8game/regs.h" "\n; controlled register mutation\n")
twx_execute_f8_rejected_build("F8GAME_INPUT_HASH")

twx_prepare_f8_case(notice-missing)
file(REMOVE "${TWX_CASE_ROOT}/tests/fixtures/f8game/NOTICE.md")
twx_execute_f8_rejected_build("F8GAME_NOTICE_MISSING")

twx_prepare_f8_case(notice-changed)
file(APPEND "${TWX_CASE_ROOT}/tests/fixtures/f8game/NOTICE.md" "\ncontrolled mutation\n")
twx_execute_f8_rejected_build("F8GAME_NOTICE_HASH")

twx_prepare_f8_case(tool-hash)
file(APPEND "${TWX_CASE_TOOL}" "changed")
twx_execute_f8_rejected_build("F8GAME_DASM_IDENTITY")

twx_prepare_f8_case(tool-version)
file(READ "${TWX_CASE_PROVENANCE}" TWX_PROVENANCE_TEXT)
string(REPLACE "2.20.18" "2.20.17" TWX_PROVENANCE_TEXT "${TWX_PROVENANCE_TEXT}")
file(WRITE "${TWX_CASE_PROVENANCE}" "${TWX_PROVENANCE_TEXT}")
twx_execute_f8_rejected_build("F8GAME_DASM_PROVENANCE_INVALID")

twx_prepare_f8_case(provenance-missing)
file(REMOVE "${TWX_CASE_PROVENANCE}")
twx_execute_f8_rejected_build("F8GAME_DASM_PROVENANCE_MISSING")

twx_prepare_f8_case(verifier-script)
file(APPEND "${TWX_CASE_ROOT}/scripts/verify-f8game-layout.cmake" "\n# controlled script mutation\n")
twx_execute_f8_rejected_build("F8GAME_SCRIPT_HASH")

twx_prepare_f8_case(work-dir-bracket)
twx_execute_f8_rejected_build("F8GAME_WORK_DIR_INVALID" "${TWX_CASE_ROOT}/out]dir")

# A caller-supplied removal flag must never delete anything: the build
# succeeds and the named directory is untouched.
twx_prepare_f8_case(caller-remove-flag)
file(MAKE_DIRECTORY "${TWX_CASE_ROOT}/victim")
file(WRITE "${TWX_CASE_ROOT}/victim/keep.txt" "keep\n")
execute_process(
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_F8GAME_ROOT=${TWX_CASE_ROOT}"
    "-DTWX_F8GAME_SOURCE_DIR=${TWX_CASE_ROOT}/tests/fixtures/f8game"
    "-DTWX_DASM_EXECUTABLE=${TWX_CASE_TOOL}"
    "-DTWX_DASM_PROVENANCE=${TWX_CASE_PROVENANCE}"
    "-DTWX_F8GAME_WORK_DIR=${TWX_CASE_ROOT}/build-output"
    "-DTWX_F8GAME_REMOVE_TOOL=${TWX_CASE_ROOT}/victim"
    -P "${TWX_CASE_ROOT}/scripts/build-f8game.cmake"
  TIMEOUT 30
  RESULT_VARIABLE TWX_CASE_RESULT
  OUTPUT_VARIABLE TWX_CASE_OUTPUT
  ERROR_VARIABLE TWX_CASE_ERROR)
if(NOT "${TWX_CASE_RESULT}" STREQUAL "0" OR
   NOT EXISTS "${TWX_CASE_ROOT}/victim/keep.txt")
  message(FATAL_ERROR "HARNESS_FAILURE: a caller removal flag deleted a directory or broke the build: ${TWX_CASE_OUTPUT}${TWX_CASE_ERROR}")
endif()
twx_f8_note_rejected("caller removal flag ignored")

twx_prepare_f8_case(image-digest)
file(READ "${TWX_CASE_ROOT}/tests/fixtures/f8game/admission.cmake" TWX_ADMISSION_TEXT)
include("${TWX_F8GAME_ROOT}/tests/fixtures/f8game/admission.cmake")
string(REPLACE "${TWX_F8GAME_PIN_IMAGE_SHA256}"
  "0000000000000000000000000000000000000000000000000000000000000000"
  TWX_ADMISSION_TEXT "${TWX_ADMISSION_TEXT}")
file(WRITE "${TWX_CASE_ROOT}/tests/fixtures/f8game/admission.cmake" "${TWX_ADMISSION_TEXT}")
twx_execute_f8_rejected_build("F8GAME_IMAGE_SHA256")

# Layout cases. A mutated image is written as hex text because CMake cannot
# write arbitrary bytes; the verifier accepts that form for exactly this use.
file(READ "${TWX_F8GAME_REFERENCE_IMAGE}" TWX_F8_REFERENCE_HEX HEX)
string(LENGTH "${TWX_F8_REFERENCE_HEX}" TWX_F8_REFERENCE_HEX_LENGTH)
if(NOT TWX_F8_REFERENCE_HEX_LENGTH EQUAL 16384)
  message(FATAL_ERROR "HARNESS_FAILURE: the reference image is not 8192 bytes")
endif()

# Replace the byte at OFFSET, requiring that it currently holds EXPECTED.
function(twx_f8_set_byte HEX OFFSET EXPECTED VALUE OUT)
  math(EXPR AT "${OFFSET} * 2")
  math(EXPR AFTER "${AT} + 2")
  string(LENGTH "${HEX}" LENGTH)
  math(EXPR REMAINING "${LENGTH} - ${AFTER}")
  string(SUBSTRING "${HEX}" 0 ${AT} PREFIX)
  string(SUBSTRING "${HEX}" ${AT} 2 ORIGINAL)
  string(SUBSTRING "${HEX}" ${AFTER} ${REMAINING} SUFFIX)
  if(NOT ORIGINAL STREQUAL EXPECTED OR ORIGINAL STREQUAL VALUE)
    message(FATAL_ERROR "HARNESS_FAILURE: offset ${OFFSET} holds ${ORIGINAL}, expected ${EXPECTED} and a different replacement ${VALUE}")
  endif()
  set(${OUT} "${PREFIX}${VALUE}${SUFFIX}" PARENT_SCOPE)
endfunction()

set(TWX_F8_KINDS size vector common signature stub hotspot filler symbol)
# Runs the copied verifier on a hex image and a symbol file. The exact kind is
# required and every other kind is forbidden.
function(twx_expect_f8_layout NAME KIND HEX SYMBOLS)
  set(TWX_LAYOUT_ROOT "${TWX_F8GAME_CONTROLS_ROOT}/layout-${NAME}")
  file(MAKE_DIRECTORY "${TWX_LAYOUT_ROOT}/scripts")
  file(COPY_FILE "${TWX_F8GAME_ROOT}/scripts/verify-f8game-layout.cmake"
    "${TWX_LAYOUT_ROOT}/scripts/verify-f8game-layout.cmake")
  file(WRITE "${TWX_LAYOUT_ROOT}/image.hex" "${HEX}")
  file(COPY_FILE "${SYMBOLS}" "${TWX_LAYOUT_ROOT}/f8game.sym")
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_F8GAME_IMAGE_HEX=${TWX_LAYOUT_ROOT}/image.hex"
      "-DTWX_F8GAME_SYMBOLS=${TWX_LAYOUT_ROOT}/f8game.sym"
      -P "${TWX_LAYOUT_ROOT}/scripts/verify-f8game-layout.cmake"
    TIMEOUT 30
    RESULT_VARIABLE TWX_LAYOUT_RESULT
    OUTPUT_VARIABLE TWX_LAYOUT_OUTPUT
    ERROR_VARIABLE TWX_LAYOUT_ERROR)
  set(TWX_LAYOUT_LOG "${TWX_LAYOUT_OUTPUT}${TWX_LAYOUT_ERROR}")
  if("${TWX_LAYOUT_RESULT}" STREQUAL "0")
    message(FATAL_ERROR "HARNESS_FAILURE: layout case ${NAME} was accepted: ${TWX_LAYOUT_LOG}")
  endif()
  foreach(TWX_OTHER IN LISTS TWX_F8_KINDS)
    string(FIND "${TWX_LAYOUT_LOG}" "F8GAME_LAYOUT: ${TWX_OTHER} " TWX_POSITION)
    if(TWX_OTHER STREQUAL KIND AND TWX_POSITION EQUAL -1)
      message(FATAL_ERROR "HARNESS_FAILURE: layout case ${NAME} did not print kind ${KIND}: ${TWX_LAYOUT_LOG}")
    elseif(NOT TWX_OTHER STREQUAL KIND AND NOT TWX_POSITION EQUAL -1)
      message(FATAL_ERROR "HARNESS_FAILURE: layout case ${NAME} expected only ${KIND} but also printed ${TWX_OTHER}: ${TWX_LAYOUT_LOG}")
    endif()
  endforeach()
  twx_f8_note_rejected("F8GAME_LAYOUT: ${KIND} (${NAME})")
endfunction()

# 0x1000 + 0xE0: a filler byte of bank 1's common region only.
twx_f8_set_byte("${TWX_F8_REFERENCE_HEX}" 4320 ea 00 TWX_F8_MUTATED)
twx_expect_f8_layout(common-one-bank common "${TWX_F8_MUTATED}" "${TWX_F8GAME_REFERENCE_SYMBOLS}")

twx_f8_set_byte("${TWX_F8_REFERENCE_HEX}" 8183 b1 b2 TWX_F8_MUTATED)
twx_expect_f8_layout(signature signature "${TWX_F8_MUTATED}" "${TWX_F8GAME_REFERENCE_SYMBOLS}")

twx_f8_set_byte("${TWX_F8_REFERENCE_HEX}" 8188 00 01 TWX_F8_MUTATED)
twx_expect_f8_layout(reset-vector vector "${TWX_F8_MUTATED}" "${TWX_F8GAME_REFERENCE_SYMBOLS}")

# The NMI vector low byte of bank 0 (bank offset 0xFFA).
twx_f8_set_byte("${TWX_F8_REFERENCE_HEX}" 4090 00 01 TWX_F8_MUTATED)
twx_expect_f8_layout(nmi-vector vector "${TWX_F8_MUTATED}" "${TWX_F8GAME_REFERENCE_SYMBOLS}")

# Bank 0 offset 0x200 is the stub for the bank 1 kernel.
twx_f8_set_byte("${TWX_F8_REFERENCE_HEX}" 512 60 ea TWX_F8_MUTATED)
twx_expect_f8_layout(wrong-bank-stub stub "${TWX_F8_MUTATED}" "${TWX_F8GAME_REFERENCE_SYMBOLS}")

# The operand low byte of one hotspot load, changed identically in both banks:
# the common region still matches, so only the hotspot check may fire.
twx_f8_set_byte("${TWX_F8_REFERENCE_HEX}" 129 f9 f7 TWX_F8_MUTATED)
twx_f8_set_byte("${TWX_F8_MUTATED}" 4225 f9 f7 TWX_F8_MUTATED)
twx_expect_f8_layout(hotspot-both-banks hotspot "${TWX_F8_MUTATED}" "${TWX_F8GAME_REFERENCE_SYMBOLS}")

twx_f8_set_byte("${TWX_F8_REFERENCE_HEX}" 4088 ea 00 TWX_F8_MUTATED)
twx_expect_f8_layout(hotspot-filler filler "${TWX_F8_MUTATED}" "${TWX_F8GAME_REFERENCE_SYMBOLS}")

string(SUBSTRING "${TWX_F8_REFERENCE_HEX}" 0 16382 TWX_F8_MUTATED)
twx_expect_f8_layout(truncated size "${TWX_F8_MUTATED}" "${TWX_F8GAME_REFERENCE_SYMBOLS}")

file(READ "${TWX_F8GAME_REFERENCE_SYMBOLS}" TWX_F8_SYMBOL_TEXT)
string(REGEX REPLACE "(^|\n)(Kernel +)f200" "\\1\\2f201" TWX_F8_MUTATED_SYMBOLS "${TWX_F8_SYMBOL_TEXT}")
if(TWX_F8_MUTATED_SYMBOLS STREQUAL TWX_F8_SYMBOL_TEXT)
  message(FATAL_ERROR "HARNESS_FAILURE: the Kernel symbol row was not found")
endif()
file(WRITE "${TWX_F8GAME_CONTROLS_ROOT}/mutated.sym" "${TWX_F8_MUTATED_SYMBOLS}")
twx_expect_f8_layout(symbol symbol "${TWX_F8_REFERENCE_HEX}" "${TWX_F8GAME_CONTROLS_ROOT}/mutated.sym")

# The originals must be unchanged.
set(TWX_F8_AFTER "")
foreach(TWX_PATH IN LISTS TWX_F8_ORIGINAL_PATHS)
  file(SHA256 "${TWX_PATH}" TWX_DIGEST)
  list(APPEND TWX_F8_AFTER "${TWX_DIGEST}")
endforeach()
if(NOT TWX_F8_BEFORE STREQUAL TWX_F8_AFTER)
  message(FATAL_ERROR "HARNESS_FAILURE: a control changed a repository or reference file")
endif()
get_property(TWX_F8_CASE_COUNT GLOBAL PROPERTY TWX_F8_CASE_COUNT)
message(STATUS "F8GAME_CONTENT_CONTROLS_PASS: ${TWX_F8_CASE_COUNT} cases rejected at their own gate")
