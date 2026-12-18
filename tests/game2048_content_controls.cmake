cmake_minimum_required(VERSION 3.21)

if(NOT DEFINED TWX_GAME2048_CONTROL)
  message(FATAL_ERROR "HARNESS_FAILURE: TWX_GAME2048_CONTROL is required")
endif()

if(TWX_GAME2048_CONTROL STREQUAL "verify")
  if(NOT DEFINED TWX_GAME2048_REPORT OR
     NOT EXISTS "${TWX_GAME2048_REPORT}" OR
     IS_DIRECTORY "${TWX_GAME2048_REPORT}")
    message(FATAL_ERROR "CONTENT_ADMISSION_REPORT_MISSING: canonical admission report is absent")
  endif()
  include("${TWX_GAME2048_REPORT}")
  if(NOT CONTENT_ADMITTED OR
     NOT TWX_LISTING_INSTRUCTION_COUNT EQUAL 691 OR
     NOT TWX_LISTING_PAIR_COUNT EQUAL 57 OR
     NOT TWX_GAME2048_IMAGE_SHA256 STREQUAL
       "eab50b6c4376868884a22399a32ffab0c676740c7a7efce1655240a44759bb97")
    message(FATAL_ERROR "CONTENT_ADMISSION_REPORT_INVALID: expected the exact 2 KiB image and 691/57 listing")
  endif()
  foreach(TWX_ARTIFACT IN ITEMS
      "${TWX_GAME2048_IMAGE}" "${TWX_GAME2048_LISTING}" "${TWX_GAME2048_SYMBOLS}")
    if(NOT EXISTS "${TWX_ARTIFACT}" OR IS_DIRECTORY "${TWX_ARTIFACT}" OR
       IS_SYMLINK "${TWX_ARTIFACT}")
      message(FATAL_ERROR "CONTENT_ADMISSION_ARTIFACT_MISSING: ${TWX_ARTIFACT}")
    endif()
  endforeach()
  file(SIZE "${TWX_GAME2048_IMAGE}" TWX_IMAGE_SIZE)
  file(SHA256 "${TWX_GAME2048_IMAGE}" TWX_ACTUAL_IMAGE_SHA256)
  # The admission report records CR-stripped listing and symbol digests so the
  # pinned LF digests hold on Windows, where DASM writes CRLF. Re-hash the same
  # CR-stripped text here instead of the raw file bytes.
  file(READ "${TWX_GAME2048_LISTING}" TWX_LISTING_TEXT)
  string(REPLACE "\r" "" TWX_LISTING_TEXT "${TWX_LISTING_TEXT}")
  string(SHA256 TWX_ACTUAL_LISTING_SHA256 "${TWX_LISTING_TEXT}")
  file(READ "${TWX_GAME2048_SYMBOLS}" TWX_SYMBOL_TEXT)
  string(REPLACE "\r" "" TWX_SYMBOL_TEXT "${TWX_SYMBOL_TEXT}")
  string(SHA256 TWX_ACTUAL_SYMBOL_SHA256 "${TWX_SYMBOL_TEXT}")
  if(NOT TWX_IMAGE_SIZE EQUAL 2048 OR
     NOT TWX_ACTUAL_IMAGE_SHA256 STREQUAL TWX_GAME2048_IMAGE_SHA256 OR
     NOT TWX_ACTUAL_LISTING_SHA256 STREQUAL TWX_GAME2048_LISTING_SHA256 OR
     NOT TWX_ACTUAL_SYMBOL_SHA256 STREQUAL TWX_GAME2048_SYMBOL_SHA256)
    message(FATAL_ERROR "CONTENT_ADMISSION_ARTIFACT_IDENTITY: report does not match its image, listing, or symbols")
  endif()
  message(STATUS "CONTENT_ADMITTED: reused verified image and 691/57 listing")
  return()
elseif(NOT TWX_GAME2048_CONTROL STREQUAL "all")
  message(FATAL_ERROR "HARNESS_FAILURE: unknown TWX_GAME2048_CONTROL=${TWX_GAME2048_CONTROL}")
endif()

foreach(TWX_REQUIRED IN ITEMS TWX_GAME2048_ROOT TWX_GAME2048_TOOL
    TWX_GAME2048_PROVENANCE TWX_GAME2048_REFERENCE_IMAGE
    TWX_GAME2048_REFERENCE_LISTING TWX_GAME2048_REFERENCE_SYMBOLS
    TWX_GAME2048_CONTROLS_ROOT)
  if(NOT DEFINED ${TWX_REQUIRED} OR "${${TWX_REQUIRED}}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: ${TWX_REQUIRED} is required")
  endif()
endforeach()
if(EXISTS "${TWX_GAME2048_CONTROLS_ROOT}" OR
   IS_SYMLINK "${TWX_GAME2048_CONTROLS_ROOT}")
  message(FATAL_ERROR "HARNESS_FAILURE: control root must be new and uniquely owned")
endif()
file(MAKE_DIRECTORY "${TWX_GAME2048_CONTROLS_ROOT}")

function(twx_prepare_admission_case NAME)
  set(TWX_CASE_ROOT "${TWX_GAME2048_CONTROLS_ROOT}/${NAME}")
  file(MAKE_DIRECTORY
    "${TWX_CASE_ROOT}/scripts"
    "${TWX_CASE_ROOT}/tests/fixtures/game2048"
    "${TWX_CASE_ROOT}/tool/bin")
  foreach(TWX_RELATIVE IN ITEMS
      scripts/build-game2048.cmake
      scripts/provision-dasm.cmake
      scripts/verify-game2048-listing.cmake
      tests/fixtures/game2048/2048.asm
      tests/fixtures/game2048/graphics.asm
      tests/fixtures/game2048/vcs.h
      tests/fixtures/game2048/NOTICE.md
      tests/fixtures/game2048/cpu-manifest.json
      tests/fixtures/game2048/admission.cmake)
    get_filename_component(TWX_DESTINATION_DIR "${TWX_CASE_ROOT}/${TWX_RELATIVE}" DIRECTORY)
    file(MAKE_DIRECTORY "${TWX_DESTINATION_DIR}")
    file(COPY_FILE "${TWX_GAME2048_ROOT}/${TWX_RELATIVE}"
      "${TWX_CASE_ROOT}/${TWX_RELATIVE}")
  endforeach()
  get_filename_component(TWX_TOOL_NAME "${TWX_GAME2048_TOOL}" NAME)
  set(TWX_CASE_TOOL "${TWX_CASE_ROOT}/tool/bin/${TWX_TOOL_NAME}")
  file(COPY_FILE "${TWX_GAME2048_TOOL}" "${TWX_CASE_TOOL}")
  file(COPY_FILE "${TWX_GAME2048_PROVENANCE}"
    "${TWX_CASE_ROOT}/tool/dasm-provenance.cmake")
  set(TWX_CASE_ROOT "${TWX_CASE_ROOT}" PARENT_SCOPE)
  set(TWX_CASE_TOOL "${TWX_CASE_TOOL}" PARENT_SCOPE)
  set(TWX_CASE_PROVENANCE "${TWX_CASE_ROOT}/tool/dasm-provenance.cmake" PARENT_SCOPE)
endfunction()

function(twx_execute_rejected_build EXPECTED_DIAGNOSTIC)
  if(DEFINED TWX_CASE_TOOL_OVERRIDE)
    set(TWX_EXECUTABLE "${TWX_CASE_TOOL_OVERRIDE}")
  else()
    set(TWX_EXECUTABLE "${TWX_CASE_TOOL}")
  endif()
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_GAME2048_ROOT=${TWX_CASE_ROOT}"
      "-DTWX_GAME2048_SOURCE_DIR=${TWX_CASE_ROOT}/tests/fixtures/game2048"
      "-DTWX_DASM_EXECUTABLE=${TWX_EXECUTABLE}"
      "-DTWX_DASM_PROVENANCE=${TWX_CASE_PROVENANCE}"
      "-DTWX_GAME2048_WORK_DIR=${TWX_CASE_ROOT}/build-output"
      -P "${TWX_CASE_ROOT}/scripts/build-game2048.cmake"
    TIMEOUT 30
    RESULT_VARIABLE TWX_CASE_RESULT
    OUTPUT_VARIABLE TWX_CASE_OUTPUT
    ERROR_VARIABLE TWX_CASE_ERROR)
  set(TWX_CASE_LOG "${TWX_CASE_OUTPUT}${TWX_CASE_ERROR}")
  string(FIND "${TWX_CASE_LOG}" "${EXPECTED_DIAGNOSTIC}" TWX_DIAGNOSTIC_POSITION)
  if("${TWX_CASE_RESULT}" STREQUAL "0" OR TWX_DIAGNOSTIC_POSITION EQUAL -1)
    message(FATAL_ERROR
      "HARNESS_FAILURE: ${EXPECTED_DIAGNOSTIC} control produced ${TWX_CASE_RESULT}: ${TWX_CASE_LOG}")
  endif()
  message(STATUS "CONTROL_REJECTED: ${EXPECTED_DIAGNOSTIC}")
endfunction()

twx_prepare_admission_case(source)
file(APPEND "${TWX_CASE_ROOT}/tests/fixtures/game2048/2048.asm"
  "\n; controlled source mutation\n")
twx_execute_rejected_build("CONTENT_INPUT_HASH:")

twx_prepare_admission_case(tool-hash)
file(APPEND "${TWX_CASE_TOOL}" "changed")
twx_execute_rejected_build("CONTENT_DASM_IDENTITY:")

twx_prepare_admission_case(tool-version)
file(READ "${TWX_CASE_PROVENANCE}" TWX_PROVENANCE_TEXT)
string(REPLACE "2.20.18" "2.20.17" TWX_PROVENANCE_TEXT "${TWX_PROVENANCE_TEXT}")
file(WRITE "${TWX_CASE_PROVENANCE}" "${TWX_PROVENANCE_TEXT}")
twx_execute_rejected_build("CONTENT_DASM_PROVENANCE_INVALID:")

twx_prepare_admission_case(provenance-missing)
file(REMOVE "${TWX_CASE_PROVENANCE}")
twx_execute_rejected_build("CONTENT_DASM_PROVENANCE_MISSING:")

twx_prepare_admission_case(notice-missing)
file(REMOVE "${TWX_CASE_ROOT}/tests/fixtures/game2048/NOTICE.md")
twx_execute_rejected_build("CONTENT_NOTICE_MISSING:")

twx_prepare_admission_case(notice-changed)
file(APPEND "${TWX_CASE_ROOT}/tests/fixtures/game2048/NOTICE.md"
  "\ncontrolled mutation\n")
twx_execute_rejected_build("CONTENT_NOTICE_HASH:")

twx_prepare_admission_case(expected-digest)
file(READ "${TWX_CASE_ROOT}/tests/fixtures/game2048/admission.cmake" TWX_ADMISSION_TEXT)
string(REPLACE
  "eab50b6c4376868884a22399a32ffab0c676740c7a7efce1655240a44759bb97"
  "0000000000000000000000000000000000000000000000000000000000000000"
  TWX_ADMISSION_TEXT "${TWX_ADMISSION_TEXT}")
file(WRITE "${TWX_CASE_ROOT}/tests/fixtures/game2048/admission.cmake"
  "${TWX_ADMISSION_TEXT}")
twx_execute_rejected_build("CONTENT_ADMISSION_MANIFEST_INVALID:")

function(twx_set_case_tool_hash)
  file(SHA256 "${TWX_CASE_TOOL}" TWX_CASE_TOOL_SHA256)
  file(STRINGS "${TWX_CASE_PROVENANCE}" TWX_PROVENANCE_LINES)
  set(TWX_UPDATED_LINES)
  foreach(TWX_LINE IN LISTS TWX_PROVENANCE_LINES)
    if(TWX_LINE MATCHES "^set\\(TWX_DASM_EXECUTABLE_SHA256")
      list(APPEND TWX_UPDATED_LINES
        "set(TWX_DASM_EXECUTABLE_SHA256 \"${TWX_CASE_TOOL_SHA256}\")")
    else()
      list(APPEND TWX_UPDATED_LINES "${TWX_LINE}")
    endif()
  endforeach()
  string(REPLACE ";" "\n" TWX_UPDATED_PROVENANCE "${TWX_UPDATED_LINES}")
  file(WRITE "${TWX_CASE_PROVENANCE}" "${TWX_UPDATED_PROVENANCE}\n")
endfunction()

twx_prepare_admission_case(image-length)
if(WIN32)
  # A batch wrapper cannot be relied on to receive the assembler's arguments
  # through execute_process on Windows, so build a small native stand-in: it
  # parses the same -o/-s/-l options and writes a 2047-byte image plus the
  # reference symbols and listing.
  find_program(TWX_CASE_CC NAMES clang gcc cc)
  if(NOT TWX_CASE_CC)
    message(FATAL_ERROR "HARNESS_FAILURE: no C compiler is available for the image-length control wrapper")
  endif()
  set(TWX_WRAPPER_SOURCE "${TWX_CASE_ROOT}/tool/bin/dasm-control.c")
  file(WRITE "${TWX_WRAPPER_SOURCE}" [==[
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *twx_find(int argc, char **argv, const char *prefix)
{
    size_t length = strlen(prefix);
    int i;
    for (i = 1; i < argc; ++i) {
        if (strncmp(argv[i], prefix, length) == 0) {
            return argv[i] + length;
        }
    }
    return NULL;
}

static int twx_copy(const char *from, const char *to, size_t limit)
{
    FILE *in = fopen(from, "rb");
    FILE *out;
    char buffer[4096];
    size_t written = 0;
    if (in == NULL) {
        return 0;
    }
    out = fopen(to, "wb");
    if (out == NULL) {
        fclose(in);
        return 0;
    }
    for (;;) {
        size_t want = sizeof buffer;
        size_t got;
        if (limit != 0 && written + want > limit) {
            want = limit - written;
        }
        if (want == 0) {
            break;
        }
        got = fread(buffer, 1, want, in);
        if (got == 0) {
            break;
        }
        if (fwrite(buffer, 1, got, out) != got) {
            fclose(in);
            fclose(out);
            return 0;
        }
        written += got;
    }
    fclose(in);
    return fclose(out) == 0;
}

int main(int argc, char **argv)
{
    const char *image = twx_find(argc, argv, "-o");
    const char *symbols = twx_find(argc, argv, "-s");
    const char *listing = twx_find(argc, argv, "-l");
    const char *ref_image = getenv("TWX_CONTROL_REFERENCE_IMAGE");
    const char *ref_symbols = getenv("TWX_CONTROL_REFERENCE_SYMBOLS");
    const char *ref_listing = getenv("TWX_CONTROL_REFERENCE_LISTING");
    if (image == NULL || symbols == NULL || listing == NULL ||
        ref_image == NULL || ref_symbols == NULL || ref_listing == NULL) {
        fputs("dasm-control: missing output argument or reference path\n", stderr);
        return 11;
    }
    if (!twx_copy(ref_image, image, 2047)) {
        fputs("dasm-control: could not write the short image\n", stderr);
        return 12;
    }
    if (!twx_copy(ref_symbols, symbols, 0)) {
        fputs("dasm-control: could not write the symbols\n", stderr);
        return 13;
    }
    if (!twx_copy(ref_listing, listing, 0)) {
        fputs("dasm-control: could not write the listing\n", stderr);
        return 14;
    }
    return 0;
}
]==])
  set(TWX_WRAPPER "${TWX_CASE_ROOT}/tool/bin/dasm-control.exe")
  execute_process(
    COMMAND "${TWX_CASE_CC}" -std=c17 -O0
      "${TWX_WRAPPER_SOURCE}" -o "${TWX_WRAPPER}"
    RESULT_VARIABLE TWX_WRAPPER_RESULT
    OUTPUT_VARIABLE TWX_WRAPPER_OUTPUT
    ERROR_VARIABLE TWX_WRAPPER_ERROR
    TIMEOUT 60)
  if(NOT "${TWX_WRAPPER_RESULT}" STREQUAL "0" OR
     NOT EXISTS "${TWX_WRAPPER}" OR IS_DIRECTORY "${TWX_WRAPPER}")
    message(FATAL_ERROR
      "HARNESS_FAILURE: image-length control wrapper did not compile: ${TWX_WRAPPER_OUTPUT}${TWX_WRAPPER_ERROR}")
  endif()
  file(REMOVE "${TWX_CASE_TOOL}")
  set(TWX_CASE_TOOL "${TWX_WRAPPER}")
  set(TWX_CASE_TOOL_OVERRIDE "${TWX_WRAPPER}")
else()
  set(TWX_WRAPPER "${TWX_CASE_ROOT}/tool/bin/dasm-control")
  file(WRITE "${TWX_WRAPPER}" [=[#!/bin/sh
set -eu
image=
symbols=
listing=
for arg in "$@"; do
  case "$arg" in
    -o*) image=${arg#-o} ;;
    -s*) symbols=${arg#-s} ;;
    -l*) listing=${arg#-l} ;;
  esac
done
cp "$TWX_CONTROL_REFERENCE_IMAGE" "$image"
dd if="$image" of="$image.short" bs=1 count=2047 2>/dev/null
mv "$image.short" "$image"
cp "$TWX_CONTROL_REFERENCE_SYMBOLS" "$symbols"
cp "$TWX_CONTROL_REFERENCE_LISTING" "$listing"
]=])
  file(CHMOD "${TWX_WRAPPER}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
endif()
if(NOT WIN32)
  file(COPY_FILE "${TWX_WRAPPER}" "${TWX_CASE_TOOL}")
  file(CHMOD "${TWX_CASE_TOOL}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
endif()
twx_set_case_tool_hash()
set(ENV{TWX_CONTROL_REFERENCE_IMAGE} "${TWX_GAME2048_REFERENCE_IMAGE}")
set(ENV{TWX_CONTROL_REFERENCE_LISTING} "${TWX_GAME2048_REFERENCE_LISTING}")
set(ENV{TWX_CONTROL_REFERENCE_SYMBOLS} "${TWX_GAME2048_REFERENCE_SYMBOLS}")
twx_execute_rejected_build("CONTENT_IMAGE_LENGTH:")
unset(TWX_CASE_TOOL_OVERRIDE)
unset(ENV{TWX_CONTROL_REFERENCE_IMAGE})
unset(ENV{TWX_CONTROL_REFERENCE_LISTING})
unset(ENV{TWX_CONTROL_REFERENCE_SYMBOLS})

twx_prepare_admission_case(executable-missing)
set(TWX_CASE_TOOL_OVERRIDE "${TWX_CASE_ROOT}/missing/dasm")
twx_execute_rejected_build("CONTENT_DASM_MISSING:")
unset(TWX_CASE_TOOL_OVERRIDE)

twx_prepare_admission_case(output-missing)
if(WIN32)
  set(TWX_WRAPPER "${TWX_CASE_ROOT}/tool/bin/dasm-control.cmd")
  file(WRITE "${TWX_WRAPPER}" "@echo off\r\nexit /b 0\r\n")
  file(REMOVE "${TWX_CASE_TOOL}")
  set(TWX_CASE_TOOL "${TWX_WRAPPER}")
  set(TWX_CASE_TOOL_OVERRIDE "${TWX_WRAPPER}")
else()
  set(TWX_WRAPPER "${TWX_CASE_ROOT}/tool/bin/dasm-control")
  file(WRITE "${TWX_WRAPPER}" "#!/bin/sh\nexit 0\n")
  file(CHMOD "${TWX_WRAPPER}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
endif()
if(NOT WIN32)
  file(COPY_FILE "${TWX_WRAPPER}" "${TWX_CASE_TOOL}")
  file(CHMOD "${TWX_CASE_TOOL}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
endif()
twx_set_case_tool_hash()
twx_execute_rejected_build("HARNESS_FAILURE: DASM omitted expected output")
unset(TWX_CASE_TOOL_OVERRIDE)

function(twx_expect_listing_rejection NAME MUTATION EXPECTED_DIAGNOSTIC)
  set(TWX_LISTING_CASE "${TWX_GAME2048_CONTROLS_ROOT}/listing-${NAME}")
  file(MAKE_DIRECTORY "${TWX_LISTING_CASE}")
  file(COPY_FILE "${TWX_GAME2048_REFERENCE_LISTING}"
    "${TWX_LISTING_CASE}/game2048.lst")
  file(READ "${TWX_LISTING_CASE}/game2048.lst" TWX_LISTING_TEXT)
  if(MUTATION STREQUAL "remove-sec")
    string(REGEX MATCH "[^\n]*fcd4[^\n]*" TWX_TARGET_ROW "${TWX_LISTING_TEXT}")
    if(TWX_TARGET_ROW STREQUAL "")
      message(FATAL_ERROR "HARNESS_FAILURE: SEC row missing from reference listing")
    endif()
    string(REPLACE "${TWX_TARGET_ROW}" "" TWX_LISTING_TEXT "${TWX_LISTING_TEXT}")
  elseif(MUTATION STREQUAL "wrong-opcode")
    string(REGEX MATCH "[^\n]*fcd4[^\n]*" TWX_TARGET_ROW "${TWX_LISTING_TEXT}")
    string(REPLACE "38" "18" TWX_MUTATED_ROW "${TWX_TARGET_ROW}")
    string(REPLACE "${TWX_TARGET_ROW}" "${TWX_MUTATED_ROW}"
      TWX_LISTING_TEXT "${TWX_LISTING_TEXT}")
  elseif(MUTATION STREQUAL "extra-pair")
    string(REGEX MATCH "[^\n]*fcd4[^\n]*" TWX_TARGET_ROW "${TWX_LISTING_TEXT}")
    string(REPLACE "sec" "clc" TWX_MUTATED_ROW "${TWX_TARGET_ROW}")
    string(REPLACE "${TWX_TARGET_ROW}" "${TWX_MUTATED_ROW}"
      TWX_LISTING_TEXT "${TWX_LISTING_TEXT}")
  elseif(MUTATION STREQUAL "data-as-instruction")
    string(REGEX MATCH "[^\n]*f956[^\n]*\\.byte[^\n]*" TWX_TARGET_ROW "${TWX_LISTING_TEXT}")
    if(TWX_TARGET_ROW STREQUAL "")
      message(FATAL_ERROR "HARNESS_FAILURE: embedded TitleTiles data row missing")
    endif()
    string(REPLACE ".byte.b" "nop" TWX_MUTATED_ROW "${TWX_TARGET_ROW}")
    string(REPLACE "${TWX_TARGET_ROW}" "${TWX_MUTATED_ROW}"
      TWX_LISTING_TEXT "${TWX_LISTING_TEXT}")
  else()
    message(FATAL_ERROR "HARNESS_FAILURE: unknown listing mutation ${MUTATION}")
  endif()
  file(WRITE "${TWX_LISTING_CASE}/game2048.lst" "${TWX_LISTING_TEXT}")
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_GAME2048_LISTING=${TWX_LISTING_CASE}/game2048.lst"
      "-DTWX_GAME2048_CPU_MANIFEST=${TWX_GAME2048_ROOT}/tests/fixtures/game2048/cpu-manifest.json"
      -P "${TWX_GAME2048_ROOT}/scripts/verify-game2048-listing.cmake"
    TIMEOUT 30
    RESULT_VARIABLE TWX_LISTING_RESULT
    OUTPUT_VARIABLE TWX_LISTING_OUTPUT
    ERROR_VARIABLE TWX_LISTING_ERROR)
  set(TWX_LISTING_LOG "${TWX_LISTING_OUTPUT}${TWX_LISTING_ERROR}")
  string(FIND "${TWX_LISTING_LOG}" "${EXPECTED_DIAGNOSTIC}" TWX_DIAGNOSTIC_POSITION)
  if("${TWX_LISTING_RESULT}" STREQUAL "0" OR TWX_DIAGNOSTIC_POSITION EQUAL -1)
    message(FATAL_ERROR
      "HARNESS_FAILURE: ${MUTATION} expected ${EXPECTED_DIAGNOSTIC}, got ${TWX_LISTING_RESULT}: ${TWX_LISTING_LOG}")
  endif()
  message(STATUS "CONTROL_REJECTED: ${EXPECTED_DIAGNOSTIC}")
endfunction()

twx_expect_listing_rejection(removed-pair remove-sec "LISTING_INVENTORY_COUNT:")
twx_expect_listing_rejection(wrong-opcode wrong-opcode "LISTING_UNEXPECTED_OPCODE_PAIR:")
twx_expect_listing_rejection(extra-pair extra-pair "LISTING_UNEXPECTED_OPCODE_PAIR:")
twx_expect_listing_rejection(data-as-instruction data-as-instruction "LISTING_UNEXPECTED_OPCODE_PAIR:")
message(STATUS "GAME2048_CONTROLS_OK: all admission and listing mutations failed at their intended gate")
