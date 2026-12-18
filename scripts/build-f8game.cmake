cmake_minimum_required(VERSION 3.21)

# Assembles the project-authored f8game guest with the pinned DASM.
#   staged:     -DTWX_DASM_EXECUTABLE=<dasm> -DTWX_DASM_PROVENANCE=<file>
#   standalone: -DTWX_DASM_ARCHIVE=<verified local archive> (no network)
# Required: -DTWX_F8GAME_WORK_DIR=<new path>. Outputs f8game.bin, f8game.lst,
# f8game.sym and admission-report.cmake in the work directory.

if(NOT DEFINED TWX_F8GAME_ROOT OR "${TWX_F8GAME_ROOT}" STREQUAL "")
  set(TWX_F8GAME_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
endif()
get_filename_component(TWX_F8GAME_ROOT "${TWX_F8GAME_ROOT}" ABSOLUTE)
if(NOT DEFINED TWX_F8GAME_SOURCE_DIR OR "${TWX_F8GAME_SOURCE_DIR}" STREQUAL "")
  set(TWX_F8GAME_SOURCE_DIR "${TWX_F8GAME_ROOT}/tests/fixtures/f8game")
endif()
get_filename_component(TWX_F8GAME_SOURCE_DIR "${TWX_F8GAME_SOURCE_DIR}" ABSOLUTE)
set(TWX_F8GAME_EXPECTED_ARCHIVE_SHA256
  "7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1")
set(TWX_F8GAME_IMAGE_SIZE 8192)

# A caller -D flag must never choose a directory to delete. Only the
# provisioning branch below marks a tool prefix as owned, and only a prefix that
# is exactly <root>/build/f8game-dasm-<24 hex> and carries the ownership marker
# is ever removed.
unset(TWX_F8GAME_REMOVE_TOOL)
unset(TWX_F8GAME_REMOVE_TOOL CACHE)
unset(TWX_F8GAME_OWNED_TOOL)
unset(TWX_F8GAME_OWNED_TOOL CACHE)
set(TWX_F8GAME_TOOL_MARKER ".twx-f8game-tool-owned")
function(twx_f8game_cleanup_tool)
  if(NOT DEFINED TWX_F8GAME_OWNED_TOOL OR "${TWX_F8GAME_OWNED_TOOL}" STREQUAL "")
    return()
  endif()
  get_filename_component(TWX_F8GAME_OWNED_PARENT "${TWX_F8GAME_OWNED_TOOL}" DIRECTORY)
  get_filename_component(TWX_F8GAME_OWNED_NAME "${TWX_F8GAME_OWNED_TOOL}" NAME)
  if("${TWX_F8GAME_OWNED_PARENT}" STREQUAL "${TWX_F8GAME_ROOT}/build" AND
     "${TWX_F8GAME_OWNED_NAME}" MATCHES "^f8game-dasm-[0-9a-f]+$" AND
     IS_DIRECTORY "${TWX_F8GAME_OWNED_TOOL}" AND
     NOT IS_SYMLINK "${TWX_F8GAME_OWNED_TOOL}" AND
     EXISTS "${TWX_F8GAME_OWNED_TOOL}/${TWX_F8GAME_TOOL_MARKER}")
    string(LENGTH "${TWX_F8GAME_OWNED_NAME}" TWX_F8GAME_OWNED_LENGTH)
    if(TWX_F8GAME_OWNED_LENGTH EQUAL 36)
      file(REMOVE_RECURSE "${TWX_F8GAME_OWNED_TOOL}")
    endif()
  endif()
endfunction()
# Failure helper: drop the owned provisioned tool (if any), then raise the error.
function(twx_f8game_fail MESSAGE)
  twx_f8game_cleanup_tool()
  message(FATAL_ERROR "${MESSAGE}")
endfunction()

if(NOT DEFINED TWX_F8GAME_WORK_DIR OR "${TWX_F8GAME_WORK_DIR}" STREQUAL "")
  message(FATAL_ERROR "F8GAME_WORK_DIR_REQUIRED: -DTWX_F8GAME_WORK_DIR=<new path>")
endif()
get_filename_component(TWX_F8GAME_WORK_DIR "${TWX_F8GAME_WORK_DIR}" ABSOLUTE)
# Resolve symlinks in the parent (for example a temporary directory reached
# through a link) because the DASM provisioner refuses prefixes behind links.
get_filename_component(TWX_F8GAME_WORK_PARENT "${TWX_F8GAME_WORK_DIR}" DIRECTORY)
get_filename_component(TWX_F8GAME_WORK_NAME "${TWX_F8GAME_WORK_DIR}" NAME)
if(IS_DIRECTORY "${TWX_F8GAME_WORK_PARENT}")
  file(REAL_PATH "${TWX_F8GAME_WORK_PARENT}" TWX_F8GAME_WORK_PARENT)
  set(TWX_F8GAME_WORK_DIR "${TWX_F8GAME_WORK_PARENT}/${TWX_F8GAME_WORK_NAME}")
endif()
# The admission report writes these paths as bracket arguments that later runs
# include(); a closing bracket in the path could end the argument early.
string(FIND "${TWX_F8GAME_WORK_DIR}" "]" TWX_F8GAME_WORK_BRACKET)
if(NOT TWX_F8GAME_WORK_BRACKET EQUAL -1)
  message(FATAL_ERROR "F8GAME_WORK_DIR_INVALID: the work directory path must not contain a closing bracket")
endif()
if(EXISTS "${TWX_F8GAME_WORK_DIR}" OR IS_SYMLINK "${TWX_F8GAME_WORK_DIR}")
  message(FATAL_ERROR "F8GAME_WORK_DIR_EXISTS: the work directory must be a new, uniquely owned path")
endif()
set(TWX_F8GAME_MANIFEST "${TWX_F8GAME_SOURCE_DIR}/admission.cmake")
if(NOT EXISTS "${TWX_F8GAME_MANIFEST}" OR IS_DIRECTORY "${TWX_F8GAME_MANIFEST}")
  message(FATAL_ERROR "F8GAME_ADMISSION_MANIFEST_MISSING: ${TWX_F8GAME_MANIFEST}")
endif()
include("${TWX_F8GAME_MANIFEST}")
foreach(TWX_F8GAME_PIN IN ITEMS
    TWX_F8GAME_PIN_IMAGE_SHA256 TWX_F8GAME_PIN_LISTING_SHA256
    TWX_F8GAME_PIN_SYMBOL_SHA256 TWX_F8GAME_INPUT_ASM_SHA256
    TWX_F8GAME_INPUT_REGS_SHA256 TWX_F8GAME_INPUT_NOTICE_SHA256
    TWX_F8GAME_SCRIPT_SHA256_PROVISIONER
    TWX_F8GAME_SCRIPT_SHA256_LAYOUT_VERIFIER
    TWX_F8GAME_ADMISSION_DASM_ARCHIVE_SHA256)
  string(LENGTH "${${TWX_F8GAME_PIN}}" TWX_F8GAME_PIN_LENGTH)
  if(NOT DEFINED ${TWX_F8GAME_PIN} OR NOT TWX_F8GAME_PIN_LENGTH EQUAL 64 OR
     NOT "${${TWX_F8GAME_PIN}}" MATCHES "^[0-9a-f]+$")
    message(FATAL_ERROR "F8GAME_ADMISSION_MANIFEST_INVALID: ${TWX_F8GAME_PIN} is not a SHA-256 digest")
  endif()
endforeach()
if(NOT "${TWX_F8GAME_ADMISSION_DASM_VERSION}" STREQUAL "2.20.18" OR
   NOT "${TWX_F8GAME_ADMISSION_DASM_SOURCE_REVISION}" STREQUAL "e629d260b92dd8d2b5c2ff11cbbc6265ebb46946" OR
   NOT "${TWX_F8GAME_ADMISSION_DASM_ARCHIVE_SHA256}" STREQUAL "${TWX_F8GAME_EXPECTED_ARCHIVE_SHA256}" OR
   NOT "${TWX_F8GAME_ADMISSION_IMAGE_SIZE}" STREQUAL "${TWX_F8GAME_IMAGE_SIZE}")
  message(FATAL_ERROR "F8GAME_ADMISSION_MANIFEST_INVALID: tool identity or image size differs from the build script")
endif()
foreach(TWX_F8GAME_INPUT IN ITEMS f8game.asm regs.h)
  if(NOT EXISTS "${TWX_F8GAME_SOURCE_DIR}/${TWX_F8GAME_INPUT}" OR
     IS_DIRECTORY "${TWX_F8GAME_SOURCE_DIR}/${TWX_F8GAME_INPUT}")
    message(FATAL_ERROR "F8GAME_INPUT_MISSING: ${TWX_F8GAME_INPUT}")
  endif()
endforeach()
file(SHA256 "${TWX_F8GAME_SOURCE_DIR}/f8game.asm" TWX_F8GAME_ACTUAL_ASM_SHA256)
file(SHA256 "${TWX_F8GAME_SOURCE_DIR}/regs.h" TWX_F8GAME_ACTUAL_REGS_SHA256)
if(NOT TWX_F8GAME_ACTUAL_ASM_SHA256 STREQUAL TWX_F8GAME_INPUT_ASM_SHA256)
  message(FATAL_ERROR "F8GAME_INPUT_HASH: f8game.asm differs from its pinned digest")
endif()
if(NOT TWX_F8GAME_ACTUAL_REGS_SHA256 STREQUAL TWX_F8GAME_INPUT_REGS_SHA256)
  message(FATAL_ERROR "F8GAME_INPUT_HASH: regs.h differs from its pinned digest")
endif()
if(NOT EXISTS "${TWX_F8GAME_SOURCE_DIR}/NOTICE.md" OR
   IS_DIRECTORY "${TWX_F8GAME_SOURCE_DIR}/NOTICE.md")
  message(FATAL_ERROR "F8GAME_NOTICE_MISSING: the rights notice is required")
endif()
file(SHA256 "${TWX_F8GAME_SOURCE_DIR}/NOTICE.md" TWX_F8GAME_ACTUAL_NOTICE_SHA256)
if(NOT TWX_F8GAME_ACTUAL_NOTICE_SHA256 STREQUAL TWX_F8GAME_INPUT_NOTICE_SHA256)
  message(FATAL_ERROR "F8GAME_NOTICE_HASH: NOTICE.md differs from its pinned digest")
endif()
foreach(TWX_F8GAME_SCRIPT IN ITEMS provision-dasm verify-f8game-layout)
  set(TWX_F8GAME_SCRIPT_PATH "${TWX_F8GAME_ROOT}/scripts/${TWX_F8GAME_SCRIPT}.cmake")
  if(NOT EXISTS "${TWX_F8GAME_SCRIPT_PATH}" OR IS_DIRECTORY "${TWX_F8GAME_SCRIPT_PATH}")
    message(FATAL_ERROR "F8GAME_SCRIPT_MISSING: scripts/${TWX_F8GAME_SCRIPT}.cmake")
  endif()
  file(SHA256 "${TWX_F8GAME_SCRIPT_PATH}" TWX_F8GAME_ACTUAL_SCRIPT_SHA256)
  if(TWX_F8GAME_SCRIPT STREQUAL "provision-dasm")
    set(TWX_F8GAME_PINNED_SCRIPT_SHA256 "${TWX_F8GAME_SCRIPT_SHA256_PROVISIONER}")
  else()
    set(TWX_F8GAME_PINNED_SCRIPT_SHA256 "${TWX_F8GAME_SCRIPT_SHA256_LAYOUT_VERIFIER}")
  endif()
  if(NOT TWX_F8GAME_ACTUAL_SCRIPT_SHA256 STREQUAL TWX_F8GAME_PINNED_SCRIPT_SHA256)
    message(FATAL_ERROR "F8GAME_SCRIPT_HASH: scripts/${TWX_F8GAME_SCRIPT}.cmake differs from its pinned digest")
  endif()
endforeach()
file(MAKE_DIRECTORY "${TWX_F8GAME_WORK_DIR}")

if(NOT DEFINED TWX_DASM_EXECUTABLE OR "${TWX_DASM_EXECUTABLE}" STREQUAL "")
  # Standalone mode: provision the tool from the verified local archive.
  if(NOT DEFINED TWX_DASM_ARCHIVE OR "${TWX_DASM_ARCHIVE}" STREQUAL "")
    message(FATAL_ERROR "F8GAME_DASM_MISSING: give -DTWX_DASM_EXECUTABLE with -DTWX_DASM_PROVENANCE, or -DTWX_DASM_ARCHIVE")
  endif()
  get_filename_component(TWX_DASM_ARCHIVE "${TWX_DASM_ARCHIVE}" ABSOLUTE)
  if(NOT EXISTS "${TWX_DASM_ARCHIVE}" OR IS_DIRECTORY "${TWX_DASM_ARCHIVE}" OR
     IS_SYMLINK "${TWX_DASM_ARCHIVE}")
    message(FATAL_ERROR "F8GAME_DASM_MISSING: the local DASM archive is missing or unsafe")
  endif()
  file(SHA256 "${TWX_DASM_ARCHIVE}" TWX_F8GAME_ARCHIVE_SHA256)
  if(NOT TWX_F8GAME_ARCHIVE_SHA256 STREQUAL TWX_F8GAME_EXPECTED_ARCHIVE_SHA256)
    message(FATAL_ERROR "F8GAME_DASM_IDENTITY: archive digest ${TWX_F8GAME_ARCHIVE_SHA256} differs from the pinned archive")
  endif()
  # The provisioner rejects any prefix with a two-character path component,
  # which temporary directories commonly contain, so the tool is installed
  # under the repository's build directory and removed again at the end.
  string(RANDOM LENGTH 24 ALPHABET 0123456789abcdef TWX_F8GAME_TOOL_TOKEN)
  set(TWX_F8GAME_DASM_PREFIX
    "${TWX_F8GAME_ROOT}/build/f8game-dasm-${TWX_F8GAME_TOOL_TOKEN}")
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
      "-DTWX_DASM_PREFIX=${TWX_F8GAME_DASM_PREFIX}"
      -P "${TWX_F8GAME_ROOT}/scripts/provision-dasm.cmake"
    TIMEOUT 120
    RESULT_VARIABLE TWX_F8GAME_PROVISION_RESULT
    OUTPUT_VARIABLE TWX_F8GAME_PROVISION_OUTPUT
    ERROR_VARIABLE TWX_F8GAME_PROVISION_ERROR)
  # The prefix name carries a fresh random token, so it is ours; mark it so a
  # failure from here on may remove it (and nothing else).
  if(IS_DIRECTORY "${TWX_F8GAME_DASM_PREFIX}" AND NOT IS_SYMLINK "${TWX_F8GAME_DASM_PREFIX}")
    file(WRITE "${TWX_F8GAME_DASM_PREFIX}/${TWX_F8GAME_TOOL_MARKER}" "owned\n")
    set(TWX_F8GAME_OWNED_TOOL "${TWX_F8GAME_DASM_PREFIX}")
  endif()
  if(NOT "${TWX_F8GAME_PROVISION_RESULT}" STREQUAL "0")
    twx_f8game_fail("F8GAME_DASM_MISSING: pinned offline provisioning failed (${TWX_F8GAME_PROVISION_RESULT})\n${TWX_F8GAME_PROVISION_OUTPUT}\n${TWX_F8GAME_PROVISION_ERROR}")
  endif()
  # The provisioner installs dasm.exe on Windows; match its platform name.
  if(WIN32)
    set(TWX_DASM_EXECUTABLE "${TWX_F8GAME_DASM_PREFIX}/bin/dasm.exe")
  else()
    set(TWX_DASM_EXECUTABLE "${TWX_F8GAME_DASM_PREFIX}/bin/dasm")
  endif()
  set(TWX_DASM_PROVENANCE "${TWX_F8GAME_DASM_PREFIX}/dasm-provenance.cmake")
elseif(NOT DEFINED TWX_DASM_PROVENANCE OR "${TWX_DASM_PROVENANCE}" STREQUAL "")
  twx_f8game_fail("F8GAME_DASM_PROVENANCE_INVALID: an explicit executable needs its provenance file")
endif()

get_filename_component(TWX_DASM_EXECUTABLE "${TWX_DASM_EXECUTABLE}" ABSOLUTE)
get_filename_component(TWX_DASM_PROVENANCE "${TWX_DASM_PROVENANCE}" ABSOLUTE)
if(NOT EXISTS "${TWX_DASM_EXECUTABLE}" OR IS_DIRECTORY "${TWX_DASM_EXECUTABLE}" OR
   IS_SYMLINK "${TWX_DASM_EXECUTABLE}")
  twx_f8game_fail("F8GAME_DASM_MISSING: DASM executable is missing or unsafe")
endif()
if(NOT EXISTS "${TWX_DASM_PROVENANCE}" OR IS_DIRECTORY "${TWX_DASM_PROVENANCE}")
  twx_f8game_fail("F8GAME_DASM_PROVENANCE_MISSING: provenance file is missing")
endif()
file(STRINGS "${TWX_DASM_PROVENANCE}" TWX_F8GAME_PROVENANCE_LINES)
list(LENGTH TWX_F8GAME_PROVENANCE_LINES TWX_F8GAME_PROVENANCE_LINE_COUNT)
if(NOT TWX_F8GAME_PROVENANCE_LINE_COUNT EQUAL 6)
  twx_f8game_fail("F8GAME_DASM_PROVENANCE_INVALID: expected exactly six data fields")
endif()
set(TWX_F8GAME_P_VERSION FALSE)
set(TWX_F8GAME_P_REVISION FALSE)
set(TWX_F8GAME_P_ARCHIVE FALSE)
set(TWX_F8GAME_P_PLATFORM FALSE)
set(TWX_F8GAME_P_BUILD FALSE)
set(TWX_F8GAME_P_EXECUTABLE_SHA256 "")
foreach(TWX_F8GAME_LINE IN LISTS TWX_F8GAME_PROVENANCE_LINES)
  if(TWX_F8GAME_LINE STREQUAL "set(TWX_DASM_VERSION \"2.20.18\")")
    set(TWX_F8GAME_P_VERSION TRUE)
  elseif(TWX_F8GAME_LINE STREQUAL "set(TWX_DASM_SOURCE_REVISION \"e629d260b92dd8d2b5c2ff11cbbc6265ebb46946\")")
    set(TWX_F8GAME_P_REVISION TRUE)
  elseif(TWX_F8GAME_LINE STREQUAL "set(TWX_DASM_ARCHIVE_SHA256 \"${TWX_F8GAME_EXPECTED_ARCHIVE_SHA256}\")")
    set(TWX_F8GAME_P_ARCHIVE TRUE)
  elseif(TWX_F8GAME_LINE MATCHES "^set\\(TWX_DASM_EXECUTABLE_SHA256 \"([0-9a-f]+)\"\\)$")
    set(TWX_F8GAME_P_EXECUTABLE_SHA256 "${CMAKE_MATCH_1}")
  elseif(TWX_F8GAME_LINE MATCHES "^set\\(TWX_DASM_PLATFORM \"[A-Za-z0-9._-]+\"\\)$")
    set(TWX_F8GAME_P_PLATFORM TRUE)
  elseif(TWX_F8GAME_LINE STREQUAL "set(TWX_DASM_BUILD_COMMAND \"make -j1\")")
    set(TWX_F8GAME_P_BUILD TRUE)
  else()
    twx_f8game_fail("F8GAME_DASM_PROVENANCE_INVALID: unexpected or malformed data field")
  endif()
endforeach()
string(LENGTH "${TWX_F8GAME_P_EXECUTABLE_SHA256}" TWX_F8GAME_P_HASH_LENGTH)
if(NOT TWX_F8GAME_P_VERSION OR NOT TWX_F8GAME_P_REVISION OR
   NOT TWX_F8GAME_P_ARCHIVE OR NOT TWX_F8GAME_P_PLATFORM OR
   NOT TWX_F8GAME_P_BUILD OR NOT TWX_F8GAME_P_HASH_LENGTH EQUAL 64)
  twx_f8game_fail("F8GAME_DASM_PROVENANCE_INVALID: source/tool/build identity is incomplete")
endif()
file(SHA256 "${TWX_DASM_EXECUTABLE}" TWX_F8GAME_ACTUAL_DASM_SHA256)
if(NOT TWX_F8GAME_ACTUAL_DASM_SHA256 STREQUAL TWX_F8GAME_P_EXECUTABLE_SHA256)
  twx_f8game_fail("F8GAME_DASM_IDENTITY: executable does not match its provisioned provenance")
endif()

function(twx_assemble_f8game DESTINATION)
  file(MAKE_DIRECTORY "${DESTINATION}")
  execute_process(
    COMMAND "${TWX_DASM_EXECUTABLE}" "f8game.asm"
      "-o${DESTINATION}/f8game.bin" "-s${DESTINATION}/f8game.sym"
      "-l${DESTINATION}/f8game.lst" -f3 -T2
    WORKING_DIRECTORY "${TWX_F8GAME_SOURCE_DIR}"
    TIMEOUT 30
    RESULT_VARIABLE TWX_F8GAME_ASM_RESULT
    OUTPUT_VARIABLE TWX_F8GAME_ASM_OUTPUT
    ERROR_VARIABLE TWX_F8GAME_ASM_ERROR)
  if(NOT "${TWX_F8GAME_ASM_RESULT}" STREQUAL "0")
    twx_f8game_fail("F8GAME_ASSEMBLY_FAILED: DASM returned ${TWX_F8GAME_ASM_RESULT}\n${TWX_F8GAME_ASM_OUTPUT}\n${TWX_F8GAME_ASM_ERROR}")
  endif()
  foreach(TWX_F8GAME_EXT IN ITEMS bin lst sym)
    if(NOT EXISTS "${DESTINATION}/f8game.${TWX_F8GAME_EXT}")
      twx_f8game_fail("F8GAME_ASSEMBLY_FAILED: DASM omitted f8game.${TWX_F8GAME_EXT}")
    endif()
  endforeach()
endfunction()

set(TWX_F8GAME_BUILD_A "${TWX_F8GAME_WORK_DIR}/clean-a")
set(TWX_F8GAME_BUILD_B "${TWX_F8GAME_WORK_DIR}/clean-b")
twx_assemble_f8game("${TWX_F8GAME_BUILD_A}")
twx_assemble_f8game("${TWX_F8GAME_BUILD_B}")
foreach(TWX_F8GAME_EXT IN ITEMS bin lst sym)
  file(SHA256 "${TWX_F8GAME_BUILD_A}/f8game.${TWX_F8GAME_EXT}" TWX_F8GAME_HASH_A)
  file(SHA256 "${TWX_F8GAME_BUILD_B}/f8game.${TWX_F8GAME_EXT}" TWX_F8GAME_HASH_B)
  if(NOT TWX_F8GAME_HASH_A STREQUAL TWX_F8GAME_HASH_B)
    twx_f8game_fail("F8GAME_NONREPRODUCIBLE: f8game.${TWX_F8GAME_EXT} differs between clean assemblies")
  endif()
endforeach()
file(SIZE "${TWX_F8GAME_BUILD_A}/f8game.bin" TWX_F8GAME_ACTUAL_SIZE)
if(NOT TWX_F8GAME_ACTUAL_SIZE EQUAL TWX_F8GAME_IMAGE_SIZE)
  twx_f8game_fail("F8GAME_IMAGE_LENGTH: expected ${TWX_F8GAME_IMAGE_SIZE} bytes, got ${TWX_F8GAME_ACTUAL_SIZE}")
endif()

file(SHA256 "${TWX_F8GAME_BUILD_A}/f8game.bin" TWX_F8GAME_IMAGE_SHA256)
# DASM writes the listing and symbol in different line-ending modes on
# Windows. Hash a CR-stripped copy so the pinned LF digests match.
file(READ "${TWX_F8GAME_BUILD_A}/f8game.lst" TWX_LISTING_TEXT)
string(REPLACE "\r" "" TWX_LISTING_TEXT "${TWX_LISTING_TEXT}")
string(SHA256 TWX_F8GAME_LISTING_SHA256 "${TWX_LISTING_TEXT}")
file(READ "${TWX_F8GAME_BUILD_A}/f8game.sym" TWX_SYMBOL_TEXT)
string(REPLACE "\r" "" TWX_SYMBOL_TEXT "${TWX_SYMBOL_TEXT}")
string(SHA256 TWX_F8GAME_SYMBOL_SHA256 "${TWX_SYMBOL_TEXT}")
if(NOT TWX_F8GAME_IMAGE_SHA256 STREQUAL TWX_F8GAME_PIN_IMAGE_SHA256)
  twx_f8game_fail("F8GAME_IMAGE_SHA256: assembled image ${TWX_F8GAME_IMAGE_SHA256} differs from the pinned digest")
endif()
if(NOT TWX_F8GAME_LISTING_SHA256 STREQUAL TWX_F8GAME_PIN_LISTING_SHA256)
  twx_f8game_fail("F8GAME_LISTING_SHA256: assembled listing ${TWX_F8GAME_LISTING_SHA256} differs from the pinned digest")
endif()
if(NOT TWX_F8GAME_SYMBOL_SHA256 STREQUAL TWX_F8GAME_PIN_SYMBOL_SHA256)
  twx_f8game_fail("F8GAME_SYMBOL_SHA256: assembled symbols ${TWX_F8GAME_SYMBOL_SHA256} differ from the pinned digest")
endif()
# Layout invariants run on the fresh image before the report exists.
execute_process(
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_F8GAME_IMAGE=${TWX_F8GAME_BUILD_A}/f8game.bin"
    "-DTWX_F8GAME_SYMBOLS=${TWX_F8GAME_BUILD_A}/f8game.sym"
    -P "${TWX_F8GAME_ROOT}/scripts/verify-f8game-layout.cmake"
  TIMEOUT 60
  RESULT_VARIABLE TWX_F8GAME_LAYOUT_RESULT
  OUTPUT_VARIABLE TWX_F8GAME_LAYOUT_OUTPUT
  ERROR_VARIABLE TWX_F8GAME_LAYOUT_ERROR)
if(NOT "${TWX_F8GAME_LAYOUT_RESULT}" STREQUAL "0" OR
   NOT "${TWX_F8GAME_LAYOUT_OUTPUT}${TWX_F8GAME_LAYOUT_ERROR}" MATCHES "F8GAME_LAYOUT_OK")
  twx_f8game_fail("F8GAME_LAYOUT_REJECTED: the layout verifier returned ${TWX_F8GAME_LAYOUT_RESULT}\n${TWX_F8GAME_LAYOUT_OUTPUT}\n${TWX_F8GAME_LAYOUT_ERROR}")
endif()
foreach(TWX_F8GAME_EXT IN ITEMS bin lst sym)
  file(COPY_FILE "${TWX_F8GAME_BUILD_A}/f8game.${TWX_F8GAME_EXT}"
    "${TWX_F8GAME_WORK_DIR}/f8game.${TWX_F8GAME_EXT}")
endforeach()
file(WRITE "${TWX_F8GAME_WORK_DIR}/admission-report.cmake"
  "set(CONTENT_ADMITTED TRUE)\n"
  "set(TWX_F8GAME_IMAGE [==[${TWX_F8GAME_WORK_DIR}/f8game.bin]==])\n"
  "set(TWX_F8GAME_LISTING [==[${TWX_F8GAME_WORK_DIR}/f8game.lst]==])\n"
  "set(TWX_F8GAME_SYMBOLS [==[${TWX_F8GAME_WORK_DIR}/f8game.sym]==])\n"
  "set(TWX_F8GAME_IMAGE_SHA256 [==[${TWX_F8GAME_IMAGE_SHA256}]==])\n"
  "set(TWX_F8GAME_LISTING_SHA256 [==[${TWX_F8GAME_LISTING_SHA256}]==])\n"
  "set(TWX_F8GAME_SYMBOL_SHA256 [==[${TWX_F8GAME_SYMBOL_SHA256}]==])\n"
  "set(TWX_F8GAME_LAYOUT_OK TRUE)\n")
twx_f8game_cleanup_tool()
message(STATUS "F8GAME_ADMITTED: ${TWX_F8GAME_ACTUAL_SIZE} bytes; sha256=${TWX_F8GAME_IMAGE_SHA256}")
