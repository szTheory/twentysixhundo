cmake_minimum_required(VERSION 3.21)

# Assembles the project-authored PAL diagnostic guest with the pinned DASM.
#   staged:     -DTWX_DASM_EXECUTABLE=<dasm> -DTWX_DASM_PROVENANCE=<file>
#   standalone: -DTWX_DASM_ARCHIVE=<verified local archive> (no network)
# Required: -DTWX_PAL_DIAG_WORK_DIR=<new path>. Outputs pal_diagnostic.bin,
# pal_diagnostic.lst, pal_diagnostic.sym and admission-report.cmake in the work
# directory. The frozen expectations header is verified before any assembly.

if(NOT DEFINED TWX_PAL_DIAG_ROOT OR "${TWX_PAL_DIAG_ROOT}" STREQUAL "")
  set(TWX_PAL_DIAG_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
endif()
get_filename_component(TWX_PAL_DIAG_ROOT "${TWX_PAL_DIAG_ROOT}" ABSOLUTE)
if(NOT DEFINED TWX_PAL_DIAG_SOURCE_DIR OR "${TWX_PAL_DIAG_SOURCE_DIR}" STREQUAL "")
  set(TWX_PAL_DIAG_SOURCE_DIR "${TWX_PAL_DIAG_ROOT}/tests/fixtures/pal_diagnostic")
endif()
get_filename_component(TWX_PAL_DIAG_SOURCE_DIR "${TWX_PAL_DIAG_SOURCE_DIR}" ABSOLUTE)
set(TWX_PAL_DIAG_EXPECTED_ARCHIVE_SHA256
  "7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1")
set(TWX_PAL_DIAG_EXPECTED_IMAGE_SIZE 4096)

# A caller -D flag must never choose a directory to delete. Only the
# provisioning branch below marks a tool prefix as owned, and only a prefix that
# is exactly <root>/build/pal-diag-dasm-<24 hex> and carries the ownership
# marker is ever removed.
unset(TWX_PAL_DIAG_REMOVE_TOOL)
unset(TWX_PAL_DIAG_REMOVE_TOOL CACHE)
unset(TWX_PAL_DIAG_OWNED_TOOL)
unset(TWX_PAL_DIAG_OWNED_TOOL CACHE)
set(TWX_PAL_DIAG_TOOL_MARKER ".twx-pal-diag-tool-owned")
# The owned prefix is <root>/build/pal-diag-dasm-<24 hex>; derive its exact
# length instead of hard-coding it, so the cleanup guard cannot drift from the
# name the provisioning branch creates.
set(TWX_PAL_DIAG_TOOL_PREFIX_NAME "pal-diag-dasm-")
set(TWX_PAL_DIAG_TOOL_TOKEN_LENGTH 24)
string(LENGTH "${TWX_PAL_DIAG_TOOL_PREFIX_NAME}" TWX_PAL_DIAG_TOOL_PREFIX_LENGTH)
math(EXPR TWX_PAL_DIAG_OWNED_EXPECTED_LENGTH
  "${TWX_PAL_DIAG_TOOL_PREFIX_LENGTH} + ${TWX_PAL_DIAG_TOOL_TOKEN_LENGTH}")
function(twx_pal_diag_cleanup_tool)
  if(NOT DEFINED TWX_PAL_DIAG_OWNED_TOOL OR "${TWX_PAL_DIAG_OWNED_TOOL}" STREQUAL "")
    return()
  endif()
  get_filename_component(TWX_PAL_DIAG_OWNED_PARENT "${TWX_PAL_DIAG_OWNED_TOOL}" DIRECTORY)
  get_filename_component(TWX_PAL_DIAG_OWNED_NAME "${TWX_PAL_DIAG_OWNED_TOOL}" NAME)
  if("${TWX_PAL_DIAG_OWNED_PARENT}" STREQUAL "${TWX_PAL_DIAG_ROOT}/build" AND
     "${TWX_PAL_DIAG_OWNED_NAME}" MATCHES "^${TWX_PAL_DIAG_TOOL_PREFIX_NAME}[0-9a-f]+$" AND
     IS_DIRECTORY "${TWX_PAL_DIAG_OWNED_TOOL}" AND
     NOT IS_SYMLINK "${TWX_PAL_DIAG_OWNED_TOOL}" AND
     EXISTS "${TWX_PAL_DIAG_OWNED_TOOL}/${TWX_PAL_DIAG_TOOL_MARKER}")
    string(LENGTH "${TWX_PAL_DIAG_OWNED_NAME}" TWX_PAL_DIAG_OWNED_LENGTH)
    if(TWX_PAL_DIAG_OWNED_LENGTH EQUAL "${TWX_PAL_DIAG_OWNED_EXPECTED_LENGTH}")
      file(REMOVE_RECURSE "${TWX_PAL_DIAG_OWNED_TOOL}")
    endif()
  endif()
endfunction()
# Failure helper: drop the owned provisioned tool (if any), then raise the error.
function(twx_pal_diag_fail MESSAGE)
  twx_pal_diag_cleanup_tool()
  message(FATAL_ERROR "${MESSAGE}")
endfunction()

if(NOT DEFINED TWX_PAL_DIAG_WORK_DIR OR "${TWX_PAL_DIAG_WORK_DIR}" STREQUAL "")
  message(FATAL_ERROR "PAL_DIAGNOSTIC_WORK_DIR_REQUIRED: -DTWX_PAL_DIAG_WORK_DIR=<new path>")
endif()
get_filename_component(TWX_PAL_DIAG_WORK_DIR "${TWX_PAL_DIAG_WORK_DIR}" ABSOLUTE)
# Resolve symlinks in the parent (for example a temporary directory reached
# through a link) because the DASM provisioner refuses prefixes behind links.
get_filename_component(TWX_PAL_DIAG_WORK_PARENT "${TWX_PAL_DIAG_WORK_DIR}" DIRECTORY)
get_filename_component(TWX_PAL_DIAG_WORK_NAME "${TWX_PAL_DIAG_WORK_DIR}" NAME)
if(IS_DIRECTORY "${TWX_PAL_DIAG_WORK_PARENT}")
  file(REAL_PATH "${TWX_PAL_DIAG_WORK_PARENT}" TWX_PAL_DIAG_WORK_PARENT)
  set(TWX_PAL_DIAG_WORK_DIR "${TWX_PAL_DIAG_WORK_PARENT}/${TWX_PAL_DIAG_WORK_NAME}")
endif()
# The admission report writes these paths as bracket arguments that later runs
# include(); a closing bracket in the path could end the argument early.
string(FIND "${TWX_PAL_DIAG_WORK_DIR}" "]" TWX_PAL_DIAG_WORK_BRACKET)
if(NOT TWX_PAL_DIAG_WORK_BRACKET EQUAL -1)
  message(FATAL_ERROR "PAL_DIAGNOSTIC_WORK_DIR_INVALID: the work directory path must not contain a closing bracket")
endif()
if(EXISTS "${TWX_PAL_DIAG_WORK_DIR}" OR IS_SYMLINK "${TWX_PAL_DIAG_WORK_DIR}")
  message(FATAL_ERROR "PAL_DIAGNOSTIC_WORK_DIR_EXISTS: the work directory must be a new, uniquely owned path")
endif()
set(TWX_PAL_DIAG_MANIFEST "${TWX_PAL_DIAG_SOURCE_DIR}/admission.cmake")
if(NOT EXISTS "${TWX_PAL_DIAG_MANIFEST}" OR IS_DIRECTORY "${TWX_PAL_DIAG_MANIFEST}")
  message(FATAL_ERROR "PAL_DIAGNOSTIC_ADMISSION_MANIFEST_MISSING: ${TWX_PAL_DIAG_MANIFEST}")
endif()
include("${TWX_PAL_DIAG_MANIFEST}")
foreach(TWX_PAL_DIAG_PIN IN ITEMS
    TWX_PAL_DIAG_INPUT_ASM_SHA256 TWX_PAL_DIAG_INPUT_REGS_SHA256
    TWX_PAL_DIAG_INPUT_NOTICE_SHA256 TWX_PAL_DIAG_EXPECTATIONS_SHA256
    TWX_PAL_DIAG_SCRIPT_SHA256_PROVISIONER
    TWX_PAL_DIAG_SCRIPT_SHA256_EXPECTATIONS_VERIFIER
    TWX_PAL_DIAG_SCRIPT_SHA256_LAYOUT_VERIFIER
    TWX_PAL_DIAG_ADMISSION_DASM_ARCHIVE_SHA256)
  if(NOT DEFINED ${TWX_PAL_DIAG_PIN})
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ADMISSION_MANIFEST_INVALID: ${TWX_PAL_DIAG_PIN} is missing")
  endif()
  string(LENGTH "${${TWX_PAL_DIAG_PIN}}" TWX_PAL_DIAG_PIN_LENGTH)
  if(NOT TWX_PAL_DIAG_PIN_LENGTH EQUAL 64 OR
     NOT "${${TWX_PAL_DIAG_PIN}}" MATCHES "^[0-9a-f]+$")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_ADMISSION_MANIFEST_INVALID: ${TWX_PAL_DIAG_PIN} is not a SHA-256 digest")
  endif()
endforeach()
# Output pins are optional until Plan 03 records two agreeing assemblies; when
# present they must still be well-formed digests.
foreach(TWX_PAL_DIAG_PIN IN ITEMS
    TWX_PAL_DIAG_PIN_IMAGE_SHA256 TWX_PAL_DIAG_PIN_LISTING_SHA256
    TWX_PAL_DIAG_PIN_SYMBOL_SHA256)
  if(DEFINED ${TWX_PAL_DIAG_PIN} AND NOT "${${TWX_PAL_DIAG_PIN}}" STREQUAL "")
    string(LENGTH "${${TWX_PAL_DIAG_PIN}}" TWX_PAL_DIAG_PIN_LENGTH)
    if(NOT TWX_PAL_DIAG_PIN_LENGTH EQUAL 64 OR
       NOT "${${TWX_PAL_DIAG_PIN}}" MATCHES "^[0-9a-f]+$")
      message(FATAL_ERROR "PAL_DIAGNOSTIC_ADMISSION_MANIFEST_INVALID: ${TWX_PAL_DIAG_PIN} is not a SHA-256 digest")
    endif()
  endif()
endforeach()
if(NOT "${TWX_PAL_DIAG_ADMISSION_DASM_VERSION}" STREQUAL "2.20.18" OR
   NOT "${TWX_PAL_DIAG_ADMISSION_DASM_SOURCE_REVISION}" STREQUAL "e629d260b92dd8d2b5c2ff11cbbc6265ebb46946" OR
   NOT "${TWX_PAL_DIAG_ADMISSION_DASM_ARCHIVE_SHA256}" STREQUAL "${TWX_PAL_DIAG_EXPECTED_ARCHIVE_SHA256}" OR
   NOT "${TWX_PAL_DIAG_IMAGE_SIZE}" STREQUAL "${TWX_PAL_DIAG_EXPECTED_IMAGE_SIZE}")
  message(FATAL_ERROR "PAL_DIAGNOSTIC_ADMISSION_MANIFEST_INVALID: tool identity or image size differs from the build script")
endif()
foreach(TWX_PAL_DIAG_INPUT IN ITEMS
    pal_diagnostic.asm regs.h NOTICE.md pal_diagnostic_expectations.h)
  if(NOT EXISTS "${TWX_PAL_DIAG_SOURCE_DIR}/${TWX_PAL_DIAG_INPUT}" OR
     IS_DIRECTORY "${TWX_PAL_DIAG_SOURCE_DIR}/${TWX_PAL_DIAG_INPUT}")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_INPUT_MISSING: ${TWX_PAL_DIAG_INPUT}")
  endif()
endforeach()
file(SHA256 "${TWX_PAL_DIAG_SOURCE_DIR}/pal_diagnostic.asm" TWX_PAL_DIAG_ACTUAL_ASM_SHA256)
file(SHA256 "${TWX_PAL_DIAG_SOURCE_DIR}/regs.h" TWX_PAL_DIAG_ACTUAL_REGS_SHA256)
file(SHA256 "${TWX_PAL_DIAG_SOURCE_DIR}/NOTICE.md" TWX_PAL_DIAG_ACTUAL_NOTICE_SHA256)
file(SHA256 "${TWX_PAL_DIAG_SOURCE_DIR}/pal_diagnostic_expectations.h" TWX_PAL_DIAG_ACTUAL_EXPECTATIONS_SHA256)
if(NOT TWX_PAL_DIAG_ACTUAL_ASM_SHA256 STREQUAL TWX_PAL_DIAG_INPUT_ASM_SHA256)
  message(FATAL_ERROR "PAL_DIAGNOSTIC_INPUT_HASH: pal_diagnostic.asm differs from its pinned digest")
endif()
if(NOT TWX_PAL_DIAG_ACTUAL_REGS_SHA256 STREQUAL TWX_PAL_DIAG_INPUT_REGS_SHA256)
  message(FATAL_ERROR "PAL_DIAGNOSTIC_INPUT_HASH: regs.h differs from its pinned digest")
endif()
if(NOT TWX_PAL_DIAG_ACTUAL_NOTICE_SHA256 STREQUAL TWX_PAL_DIAG_INPUT_NOTICE_SHA256)
  message(FATAL_ERROR "PAL_DIAGNOSTIC_NOTICE_HASH: NOTICE.md differs from its pinned digest")
endif()
if(NOT TWX_PAL_DIAG_ACTUAL_EXPECTATIONS_SHA256 STREQUAL TWX_PAL_DIAG_EXPECTATIONS_SHA256)
  message(FATAL_ERROR "PAL_DIAGNOSTIC_EXPECTATIONS_HASH: pal_diagnostic_expectations.h differs from its pinned digest")
endif()
foreach(TWX_PAL_DIAG_SCRIPT IN ITEMS
    provision-dasm verify-pal-diagnostic-expectations verify-pal-diagnostic-layout)
  set(TWX_PAL_DIAG_SCRIPT_PATH "${TWX_PAL_DIAG_ROOT}/scripts/${TWX_PAL_DIAG_SCRIPT}.cmake")
  if(NOT EXISTS "${TWX_PAL_DIAG_SCRIPT_PATH}" OR IS_DIRECTORY "${TWX_PAL_DIAG_SCRIPT_PATH}")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_SCRIPT_MISSING: scripts/${TWX_PAL_DIAG_SCRIPT}.cmake")
  endif()
  file(SHA256 "${TWX_PAL_DIAG_SCRIPT_PATH}" TWX_PAL_DIAG_ACTUAL_SCRIPT_SHA256)
  if(TWX_PAL_DIAG_SCRIPT STREQUAL "provision-dasm")
    set(TWX_PAL_DIAG_PINNED_SCRIPT_SHA256 "${TWX_PAL_DIAG_SCRIPT_SHA256_PROVISIONER}")
  elseif(TWX_PAL_DIAG_SCRIPT STREQUAL "verify-pal-diagnostic-expectations")
    set(TWX_PAL_DIAG_PINNED_SCRIPT_SHA256 "${TWX_PAL_DIAG_SCRIPT_SHA256_EXPECTATIONS_VERIFIER}")
  else()
    set(TWX_PAL_DIAG_PINNED_SCRIPT_SHA256 "${TWX_PAL_DIAG_SCRIPT_SHA256_LAYOUT_VERIFIER}")
  endif()
  if(NOT TWX_PAL_DIAG_ACTUAL_SCRIPT_SHA256 STREQUAL TWX_PAL_DIAG_PINNED_SCRIPT_SHA256)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_SCRIPT_HASH: scripts/${TWX_PAL_DIAG_SCRIPT}.cmake differs from its pinned digest")
  endif()
endforeach()

# The frozen header is machine-checked inside the canonical admission stage,
# before any assembly, so the contract cannot be refreshed from a run.
execute_process(
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PAL_DIAG_EXPECTATIONS=${TWX_PAL_DIAG_SOURCE_DIR}/pal_diagnostic_expectations.h"
    -P "${TWX_PAL_DIAG_ROOT}/scripts/verify-pal-diagnostic-expectations.cmake"
  TIMEOUT 60
  RESULT_VARIABLE TWX_PAL_DIAG_EXPECTATIONS_RESULT
  OUTPUT_VARIABLE TWX_PAL_DIAG_EXPECTATIONS_OUTPUT
  ERROR_VARIABLE TWX_PAL_DIAG_EXPECTATIONS_ERROR)
if(NOT "${TWX_PAL_DIAG_EXPECTATIONS_RESULT}" STREQUAL "0" OR
   NOT "${TWX_PAL_DIAG_EXPECTATIONS_OUTPUT}${TWX_PAL_DIAG_EXPECTATIONS_ERROR}" MATCHES "PAL_DIAGNOSTIC_EXPECTATIONS_OK")
  twx_pal_diag_fail("PAL_DIAGNOSTIC_EXPECTATIONS_FAILED: the frozen-header verifier returned ${TWX_PAL_DIAG_EXPECTATIONS_RESULT}\n${TWX_PAL_DIAG_EXPECTATIONS_OUTPUT}\n${TWX_PAL_DIAG_EXPECTATIONS_ERROR}")
endif()

file(MAKE_DIRECTORY "${TWX_PAL_DIAG_WORK_DIR}")

if(NOT DEFINED TWX_DASM_EXECUTABLE OR "${TWX_DASM_EXECUTABLE}" STREQUAL "")
  # Standalone mode: provision the tool from the verified local archive.
  if(NOT DEFINED TWX_DASM_ARCHIVE OR "${TWX_DASM_ARCHIVE}" STREQUAL "")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_DASM_MISSING: give -DTWX_DASM_EXECUTABLE with -DTWX_DASM_PROVENANCE, or -DTWX_DASM_ARCHIVE")
  endif()
  get_filename_component(TWX_DASM_ARCHIVE "${TWX_DASM_ARCHIVE}" ABSOLUTE)
  if(NOT EXISTS "${TWX_DASM_ARCHIVE}" OR IS_DIRECTORY "${TWX_DASM_ARCHIVE}" OR
     IS_SYMLINK "${TWX_DASM_ARCHIVE}")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_DASM_MISSING: the local DASM archive is missing or unsafe")
  endif()
  file(SHA256 "${TWX_DASM_ARCHIVE}" TWX_PAL_DIAG_ARCHIVE_SHA256)
  if(NOT TWX_PAL_DIAG_ARCHIVE_SHA256 STREQUAL TWX_PAL_DIAG_EXPECTED_ARCHIVE_SHA256)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_DASM_IDENTITY: archive digest ${TWX_PAL_DIAG_ARCHIVE_SHA256} differs from the pinned archive")
  endif()
  # The provisioner rejects any prefix with a two-character path component,
  # which temporary directories commonly contain, so the tool is installed
  # under the repository's build directory and removed again at the end.
  string(RANDOM LENGTH ${TWX_PAL_DIAG_TOOL_TOKEN_LENGTH} ALPHABET 0123456789abcdef TWX_PAL_DIAG_TOOL_TOKEN)
  set(TWX_PAL_DIAG_DASM_PREFIX
    "${TWX_PAL_DIAG_ROOT}/build/${TWX_PAL_DIAG_TOOL_PREFIX_NAME}${TWX_PAL_DIAG_TOOL_TOKEN}")
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
      "-DTWX_DASM_PREFIX=${TWX_PAL_DIAG_DASM_PREFIX}"
      -P "${TWX_PAL_DIAG_ROOT}/scripts/provision-dasm.cmake"
    TIMEOUT 120
    RESULT_VARIABLE TWX_PAL_DIAG_PROVISION_RESULT
    OUTPUT_VARIABLE TWX_PAL_DIAG_PROVISION_OUTPUT
    ERROR_VARIABLE TWX_PAL_DIAG_PROVISION_ERROR)
  # The prefix name carries a fresh random token, so it is ours; mark it so a
  # failure from here on may remove it (and nothing else).
  if(IS_DIRECTORY "${TWX_PAL_DIAG_DASM_PREFIX}" AND NOT IS_SYMLINK "${TWX_PAL_DIAG_DASM_PREFIX}")
    file(WRITE "${TWX_PAL_DIAG_DASM_PREFIX}/${TWX_PAL_DIAG_TOOL_MARKER}" "owned\n")
    set(TWX_PAL_DIAG_OWNED_TOOL "${TWX_PAL_DIAG_DASM_PREFIX}")
  endif()
  if(NOT "${TWX_PAL_DIAG_PROVISION_RESULT}" STREQUAL "0")
    twx_pal_diag_fail("PAL_DIAGNOSTIC_DASM_MISSING: pinned offline provisioning failed (${TWX_PAL_DIAG_PROVISION_RESULT})\n${TWX_PAL_DIAG_PROVISION_OUTPUT}\n${TWX_PAL_DIAG_PROVISION_ERROR}")
  endif()
  # The provisioner installs dasm.exe on Windows; match its platform name.
  if(WIN32)
    set(TWX_DASM_EXECUTABLE "${TWX_PAL_DIAG_DASM_PREFIX}/bin/dasm.exe")
  else()
    set(TWX_DASM_EXECUTABLE "${TWX_PAL_DIAG_DASM_PREFIX}/bin/dasm")
  endif()
  set(TWX_DASM_PROVENANCE "${TWX_PAL_DIAG_DASM_PREFIX}/dasm-provenance.cmake")
elseif(NOT DEFINED TWX_DASM_PROVENANCE OR "${TWX_DASM_PROVENANCE}" STREQUAL "")
  twx_pal_diag_fail("PAL_DIAGNOSTIC_DASM_PROVENANCE_INVALID: an explicit executable needs its provenance file")
endif()

get_filename_component(TWX_DASM_EXECUTABLE "${TWX_DASM_EXECUTABLE}" ABSOLUTE)
get_filename_component(TWX_DASM_PROVENANCE "${TWX_DASM_PROVENANCE}" ABSOLUTE)
if(NOT EXISTS "${TWX_DASM_EXECUTABLE}" OR IS_DIRECTORY "${TWX_DASM_EXECUTABLE}" OR
   IS_SYMLINK "${TWX_DASM_EXECUTABLE}")
  twx_pal_diag_fail("PAL_DIAGNOSTIC_DASM_MISSING: DASM executable is missing or unsafe")
endif()
if(NOT EXISTS "${TWX_DASM_PROVENANCE}" OR IS_DIRECTORY "${TWX_DASM_PROVENANCE}")
  twx_pal_diag_fail("PAL_DIAGNOSTIC_DASM_PROVENANCE_MISSING: provenance file is missing")
endif()
file(STRINGS "${TWX_DASM_PROVENANCE}" TWX_PAL_DIAG_PROVENANCE_LINES)
list(LENGTH TWX_PAL_DIAG_PROVENANCE_LINES TWX_PAL_DIAG_PROVENANCE_LINE_COUNT)
if(NOT TWX_PAL_DIAG_PROVENANCE_LINE_COUNT EQUAL 6)
  twx_pal_diag_fail("PAL_DIAGNOSTIC_DASM_PROVENANCE_INVALID: expected exactly six data fields")
endif()
set(TWX_PAL_DIAG_P_VERSION FALSE)
set(TWX_PAL_DIAG_P_REVISION FALSE)
set(TWX_PAL_DIAG_P_ARCHIVE FALSE)
set(TWX_PAL_DIAG_P_PLATFORM FALSE)
set(TWX_PAL_DIAG_P_BUILD FALSE)
set(TWX_PAL_DIAG_P_EXECUTABLE_SHA256 "")
foreach(TWX_PAL_DIAG_LINE IN LISTS TWX_PAL_DIAG_PROVENANCE_LINES)
  if(TWX_PAL_DIAG_LINE STREQUAL "set(TWX_DASM_VERSION \"2.20.18\")")
    set(TWX_PAL_DIAG_P_VERSION TRUE)
  elseif(TWX_PAL_DIAG_LINE STREQUAL "set(TWX_DASM_SOURCE_REVISION \"e629d260b92dd8d2b5c2ff11cbbc6265ebb46946\")")
    set(TWX_PAL_DIAG_P_REVISION TRUE)
  elseif(TWX_PAL_DIAG_LINE STREQUAL "set(TWX_DASM_ARCHIVE_SHA256 \"${TWX_PAL_DIAG_EXPECTED_ARCHIVE_SHA256}\")")
    set(TWX_PAL_DIAG_P_ARCHIVE TRUE)
  elseif(TWX_PAL_DIAG_LINE MATCHES "^set\\(TWX_DASM_EXECUTABLE_SHA256 \"([0-9a-f]+)\"\\)$")
    set(TWX_PAL_DIAG_P_EXECUTABLE_SHA256 "${CMAKE_MATCH_1}")
  elseif(TWX_PAL_DIAG_LINE MATCHES "^set\\(TWX_DASM_PLATFORM \"[A-Za-z0-9._-]+\"\\)$")
    set(TWX_PAL_DIAG_P_PLATFORM TRUE)
  elseif(TWX_PAL_DIAG_LINE STREQUAL "set(TWX_DASM_BUILD_COMMAND \"make -j1\")")
    set(TWX_PAL_DIAG_P_BUILD TRUE)
  else()
    twx_pal_diag_fail("PAL_DIAGNOSTIC_DASM_PROVENANCE_INVALID: unexpected or malformed data field")
  endif()
endforeach()
string(LENGTH "${TWX_PAL_DIAG_P_EXECUTABLE_SHA256}" TWX_PAL_DIAG_P_HASH_LENGTH)
if(NOT TWX_PAL_DIAG_P_VERSION OR NOT TWX_PAL_DIAG_P_REVISION OR
   NOT TWX_PAL_DIAG_P_ARCHIVE OR NOT TWX_PAL_DIAG_P_PLATFORM OR
   NOT TWX_PAL_DIAG_P_BUILD OR NOT TWX_PAL_DIAG_P_HASH_LENGTH EQUAL 64)
  twx_pal_diag_fail("PAL_DIAGNOSTIC_DASM_PROVENANCE_INVALID: source/tool/build identity is incomplete")
endif()
file(SHA256 "${TWX_DASM_EXECUTABLE}" TWX_PAL_DIAG_ACTUAL_DASM_SHA256)
if(NOT TWX_PAL_DIAG_ACTUAL_DASM_SHA256 STREQUAL TWX_PAL_DIAG_P_EXECUTABLE_SHA256)
  twx_pal_diag_fail("PAL_DIAGNOSTIC_DASM_IDENTITY: executable does not match its provisioned provenance")
endif()

function(twx_assemble_pal_diag DESTINATION)
  file(MAKE_DIRECTORY "${DESTINATION}")
  execute_process(
    COMMAND "${TWX_DASM_EXECUTABLE}" "pal_diagnostic.asm"
      "-o${DESTINATION}/pal_diagnostic.bin" "-s${DESTINATION}/pal_diagnostic.sym"
      "-l${DESTINATION}/pal_diagnostic.lst" -f3 -T2
    WORKING_DIRECTORY "${TWX_PAL_DIAG_SOURCE_DIR}"
    TIMEOUT 30
    RESULT_VARIABLE TWX_PAL_DIAG_ASM_RESULT
    OUTPUT_VARIABLE TWX_PAL_DIAG_ASM_OUTPUT
    ERROR_VARIABLE TWX_PAL_DIAG_ASM_ERROR)
  if(NOT "${TWX_PAL_DIAG_ASM_RESULT}" STREQUAL "0")
    twx_pal_diag_fail("PAL_DIAGNOSTIC_ASSEMBLY_FAILED: DASM returned ${TWX_PAL_DIAG_ASM_RESULT}\n${TWX_PAL_DIAG_ASM_OUTPUT}\n${TWX_PAL_DIAG_ASM_ERROR}")
  endif()
  foreach(TWX_PAL_DIAG_EXT IN ITEMS bin lst sym)
    if(NOT EXISTS "${DESTINATION}/pal_diagnostic.${TWX_PAL_DIAG_EXT}")
      twx_pal_diag_fail("PAL_DIAGNOSTIC_ASSEMBLY_FAILED: DASM omitted pal_diagnostic.${TWX_PAL_DIAG_EXT}")
    endif()
  endforeach()
endfunction()

set(TWX_PAL_DIAG_BUILD_A "${TWX_PAL_DIAG_WORK_DIR}/clean-a")
set(TWX_PAL_DIAG_BUILD_B "${TWX_PAL_DIAG_WORK_DIR}/clean-b")
twx_assemble_pal_diag("${TWX_PAL_DIAG_BUILD_A}")
twx_assemble_pal_diag("${TWX_PAL_DIAG_BUILD_B}")
foreach(TWX_PAL_DIAG_EXT IN ITEMS bin lst sym)
  file(SHA256 "${TWX_PAL_DIAG_BUILD_A}/pal_diagnostic.${TWX_PAL_DIAG_EXT}" TWX_PAL_DIAG_HASH_A)
  file(SHA256 "${TWX_PAL_DIAG_BUILD_B}/pal_diagnostic.${TWX_PAL_DIAG_EXT}" TWX_PAL_DIAG_HASH_B)
  if(NOT TWX_PAL_DIAG_HASH_A STREQUAL TWX_PAL_DIAG_HASH_B)
    twx_pal_diag_fail("PAL_DIAGNOSTIC_NONREPRODUCIBLE: pal_diagnostic.${TWX_PAL_DIAG_EXT} differs between clean assemblies")
  endif()
endforeach()
file(SIZE "${TWX_PAL_DIAG_BUILD_A}/pal_diagnostic.bin" TWX_PAL_DIAG_ACTUAL_SIZE)
if(NOT TWX_PAL_DIAG_ACTUAL_SIZE EQUAL TWX_PAL_DIAG_IMAGE_SIZE)
  twx_pal_diag_fail("PAL_DIAGNOSTIC_IMAGE_LENGTH: expected ${TWX_PAL_DIAG_IMAGE_SIZE} bytes, got ${TWX_PAL_DIAG_ACTUAL_SIZE}")
endif()

file(SHA256 "${TWX_PAL_DIAG_BUILD_A}/pal_diagnostic.bin" TWX_PAL_DIAG_IMAGE_SHA256)
# DASM writes the listing and symbol in different line-ending modes on
# Windows. Hash a CR-stripped copy so the pinned LF digests match.
file(READ "${TWX_PAL_DIAG_BUILD_A}/pal_diagnostic.lst" TWX_PAL_DIAG_LISTING_TEXT)
string(REPLACE "\r" "" TWX_PAL_DIAG_LISTING_TEXT "${TWX_PAL_DIAG_LISTING_TEXT}")
string(SHA256 TWX_PAL_DIAG_LISTING_SHA256 "${TWX_PAL_DIAG_LISTING_TEXT}")
file(READ "${TWX_PAL_DIAG_BUILD_A}/pal_diagnostic.sym" TWX_PAL_DIAG_SYMBOL_TEXT)
string(REPLACE "\r" "" TWX_PAL_DIAG_SYMBOL_TEXT "${TWX_PAL_DIAG_SYMBOL_TEXT}")
string(SHA256 TWX_PAL_DIAG_SYMBOL_SHA256 "${TWX_PAL_DIAG_SYMBOL_TEXT}")
if(DEFINED TWX_PAL_DIAG_PIN_IMAGE_SHA256 AND NOT "${TWX_PAL_DIAG_PIN_IMAGE_SHA256}" STREQUAL "" AND
   NOT TWX_PAL_DIAG_IMAGE_SHA256 STREQUAL TWX_PAL_DIAG_PIN_IMAGE_SHA256)
  twx_pal_diag_fail("PAL_DIAGNOSTIC_OUTPUT_HASH: assembled image ${TWX_PAL_DIAG_IMAGE_SHA256} differs from the pinned digest")
endif()
if(DEFINED TWX_PAL_DIAG_PIN_LISTING_SHA256 AND NOT "${TWX_PAL_DIAG_PIN_LISTING_SHA256}" STREQUAL "" AND
   NOT TWX_PAL_DIAG_LISTING_SHA256 STREQUAL TWX_PAL_DIAG_PIN_LISTING_SHA256)
  twx_pal_diag_fail("PAL_DIAGNOSTIC_OUTPUT_HASH: assembled listing ${TWX_PAL_DIAG_LISTING_SHA256} differs from the pinned digest")
endif()
if(DEFINED TWX_PAL_DIAG_PIN_SYMBOL_SHA256 AND NOT "${TWX_PAL_DIAG_PIN_SYMBOL_SHA256}" STREQUAL "" AND
   NOT TWX_PAL_DIAG_SYMBOL_SHA256 STREQUAL TWX_PAL_DIAG_PIN_SYMBOL_SHA256)
  twx_pal_diag_fail("PAL_DIAGNOSTIC_OUTPUT_HASH: assembled symbols ${TWX_PAL_DIAG_SYMBOL_SHA256} differ from the pinned digest")
endif()
# Layout invariants run on the fresh image before the report exists. The
# verifier proves structure only: extent, vectors, fill, the colour table, the
# width and variant tables, the sample ceilings, the region markers, the audio
# schedule, the header-to-image table equality and symbols.
execute_process(
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PAL_DIAG_IMAGE=${TWX_PAL_DIAG_BUILD_A}/pal_diagnostic.bin"
    "-DTWX_PAL_DIAG_SYMBOLS=${TWX_PAL_DIAG_BUILD_A}/pal_diagnostic.sym"
    "-DTWX_PAL_DIAG_EXPECTATIONS=${TWX_PAL_DIAG_SOURCE_DIR}/pal_diagnostic_expectations.h"
    -P "${TWX_PAL_DIAG_ROOT}/scripts/verify-pal-diagnostic-layout.cmake"
  TIMEOUT 60
  RESULT_VARIABLE TWX_PAL_DIAG_LAYOUT_RESULT
  OUTPUT_VARIABLE TWX_PAL_DIAG_LAYOUT_OUTPUT
  ERROR_VARIABLE TWX_PAL_DIAG_LAYOUT_ERROR)
if(NOT "${TWX_PAL_DIAG_LAYOUT_RESULT}" STREQUAL "0" OR
   NOT "${TWX_PAL_DIAG_LAYOUT_OUTPUT}${TWX_PAL_DIAG_LAYOUT_ERROR}" MATCHES "PAL_DIAGNOSTIC_LAYOUT_OK")
  twx_pal_diag_fail("PAL_DIAGNOSTIC_LAYOUT_FAILED: the layout verifier returned ${TWX_PAL_DIAG_LAYOUT_RESULT}\n${TWX_PAL_DIAG_LAYOUT_OUTPUT}\n${TWX_PAL_DIAG_LAYOUT_ERROR}")
endif()
foreach(TWX_PAL_DIAG_EXT IN ITEMS bin lst sym)
  file(COPY_FILE "${TWX_PAL_DIAG_BUILD_A}/pal_diagnostic.${TWX_PAL_DIAG_EXT}"
    "${TWX_PAL_DIAG_WORK_DIR}/pal_diagnostic.${TWX_PAL_DIAG_EXT}")
endforeach()
file(WRITE "${TWX_PAL_DIAG_WORK_DIR}/admission-report.cmake"
  "set(CONTENT_ADMITTED TRUE)\n"
  "set(TWX_PAL_DIAG_IMAGE [==[${TWX_PAL_DIAG_WORK_DIR}/pal_diagnostic.bin]==])\n"
  "set(TWX_PAL_DIAG_LISTING [==[${TWX_PAL_DIAG_WORK_DIR}/pal_diagnostic.lst]==])\n"
  "set(TWX_PAL_DIAG_SYMBOLS [==[${TWX_PAL_DIAG_WORK_DIR}/pal_diagnostic.sym]==])\n"
  "set(TWX_PAL_DIAG_IMAGE_SHA256 [==[${TWX_PAL_DIAG_IMAGE_SHA256}]==])\n"
  "set(TWX_PAL_DIAG_LISTING_SHA256 [==[${TWX_PAL_DIAG_LISTING_SHA256}]==])\n"
  "set(TWX_PAL_DIAG_SYMBOL_SHA256 [==[${TWX_PAL_DIAG_SYMBOL_SHA256}]==])\n"
  "set(TWX_PAL_DIAG_LAYOUT_OK TRUE)\n")
twx_pal_diag_cleanup_tool()
message(STATUS "PAL_DIAGNOSTIC_CONTENT_ADMITTED TRUE: ${TWX_PAL_DIAG_ACTUAL_SIZE} bytes; sha256=${TWX_PAL_DIAG_IMAGE_SHA256}")
