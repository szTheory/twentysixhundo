cmake_minimum_required(VERSION 3.21)

set(TWX_DASM_ARCHIVE_SHA256
  "7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1")
set(TWX_DASM_SOURCE_REVISION
  "e629d260b92dd8d2b5c2ff11cbbc6265ebb46946")
set(TWX_DASM_VERSION "2.20.18")
set(TWX_DASM_ARCHIVE_ROOT "dasm-${TWX_DASM_SOURCE_REVISION}")

foreach(TWX_REQUIRED IN ITEMS TWX_DASM_ARCHIVE TWX_DASM_PREFIX)
  if(NOT DEFINED ${TWX_REQUIRED} OR "${${TWX_REQUIRED}}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: ${TWX_REQUIRED} is required")
  endif()
endforeach()

function(twx_find_symlink_component PATH OUT_PATH)
  set(TWX_CURSOR "${PATH}")
  set(TWX_SYMLINK_COMPONENT "")
  while(NOT "${TWX_CURSOR}" STREQUAL "")
    if(IS_SYMLINK "${TWX_CURSOR}")
      set(TWX_SYMLINK_COMPONENT "${TWX_CURSOR}")
      break()
    endif()
    get_filename_component(TWX_PARENT "${TWX_CURSOR}" DIRECTORY)
    if("${TWX_PARENT}" STREQUAL "${TWX_CURSOR}")
      break()
    endif()
    set(TWX_CURSOR "${TWX_PARENT}")
  endwhile()
  set(${OUT_PATH} "${TWX_SYMLINK_COMPONENT}" PARENT_SCOPE)
endfunction()

function(twx_check_extracted_tree ROOT)
  file(GLOB_RECURSE TWX_EXTRACTED_ENTRIES LIST_DIRECTORIES TRUE
    "${ROOT}/*" "${ROOT}/.*")
  file(REAL_PATH "${ROOT}" TWX_EXTRACTED_ROOT_REAL)
  set(TWX_EXTRACTED_ROOT_PATH "${TWX_EXTRACTED_ROOT_REAL}")
  foreach(TWX_ENTRY IN LISTS TWX_EXTRACTED_ENTRIES)
    if(IS_SYMLINK "${TWX_ENTRY}")
      if(NOT EXISTS "${TWX_ENTRY}")
        set(TWX_TREE_HAS_SYMLINK "${TWX_ENTRY} (dangling)" PARENT_SCOPE)
        return()
      endif()
      file(REAL_PATH "${TWX_ENTRY}" TWX_ENTRY_REAL)
      cmake_path(IS_PREFIX TWX_EXTRACTED_ROOT_PATH "${TWX_ENTRY_REAL}"
        NORMALIZE TWX_LINK_TARGET_IS_INSIDE)
      if(NOT TWX_LINK_TARGET_IS_INSIDE OR
         TWX_ENTRY_REAL STREQUAL TWX_EXTRACTED_ROOT_REAL)
        set(TWX_TREE_HAS_SYMLINK
          "${TWX_ENTRY} -> ${TWX_ENTRY_REAL} (outside extraction root)"
          PARENT_SCOPE)
        return()
      endif()
    endif()
  endforeach()
  set(TWX_TREE_HAS_SYMLINK "" PARENT_SCOPE)
endfunction()

function(twx_cleanup_owned_run ROOT PREFIX TOKEN)
  if(NOT EXISTS "${ROOT}" AND NOT IS_SYMLINK "${ROOT}")
    return()
  endif()
  if(NOT IS_DIRECTORY "${ROOT}" OR IS_SYMLINK "${ROOT}")
    message(FATAL_ERROR
      "HARNESS_FAILURE: refusing cleanup of a missing or symlinked DASM run directory")
  endif()
  twx_find_symlink_component("${ROOT}" TWX_RUN_SYMLINK_COMPONENT)
  if(NOT "${TWX_RUN_SYMLINK_COMPONENT}" STREQUAL "")
    message(FATAL_ERROR
      "HARNESS_FAILURE: refusing cleanup through symlink ${TWX_RUN_SYMLINK_COMPONENT}")
  endif()
  set(TWX_RUN_MARKER "${ROOT}/.twx-dasm-run-owner")
  if(NOT EXISTS "${TWX_RUN_MARKER}" OR IS_SYMLINK "${TWX_RUN_MARKER}" OR
     IS_DIRECTORY "${TWX_RUN_MARKER}")
    message(FATAL_ERROR
      "HARNESS_FAILURE: refusing cleanup without the regular DASM run owner marker")
  endif()
  file(READ "${TWX_RUN_MARKER}" TWX_RUN_MARKER_TEXT)
  if(NOT TWX_RUN_MARKER_TEXT STREQUAL "${TOKEN}\n")
    message(FATAL_ERROR
      "HARNESS_FAILURE: refusing cleanup with a mismatched DASM run owner marker")
  endif()
  file(REAL_PATH "${ROOT}" TWX_RUN_REAL)
  file(REAL_PATH "${PREFIX}" TWX_PREFIX_REAL)
  set(TWX_PREFIX_PATH "${TWX_PREFIX_REAL}")
  cmake_path(IS_PREFIX TWX_PREFIX_PATH "${TWX_RUN_REAL}" NORMALIZE
    TWX_RUN_IS_CHILD)
  if(NOT TWX_RUN_IS_CHILD OR TWX_RUN_REAL STREQUAL TWX_PREFIX_REAL)
    message(FATAL_ERROR
      "HARNESS_FAILURE: refusing cleanup outside the marked DASM prefix")
  endif()
  twx_check_extracted_tree("${ROOT}")
  if(NOT "${TWX_TREE_HAS_SYMLINK}" STREQUAL "")
    message(FATAL_ERROR
      "HARNESS_FAILURE: refusing recursive cleanup of a run directory containing symlink ${TWX_TREE_HAS_SYMLINK}")
  endif()
  file(REMOVE_RECURSE "${TWX_RUN_REAL}")
endfunction()

function(twx_fail DIAGNOSTIC DETAIL)
  if(DEFINED TWX_RUN_ROOT AND NOT "${TWX_RUN_ROOT}" STREQUAL "")
    twx_cleanup_owned_run("${TWX_RUN_ROOT}" "${TWX_PREFIX}" "${TWX_RUN_TOKEN}")
  endif()
  message(FATAL_ERROR "${DIAGNOSTIC}: ${DETAIL}")
endfunction()

function(twx_validate_archive_members ARCHIVE)
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E tar tf "${ARCHIVE}"
    RESULT_VARIABLE TWX_LIST_RESULT
    OUTPUT_VARIABLE TWX_ARCHIVE_MEMBERS
    ERROR_VARIABLE TWX_LIST_ERROR
    TIMEOUT 15
  )
  if(NOT "${TWX_LIST_RESULT}" STREQUAL "0" OR
     "${TWX_ARCHIVE_MEMBERS}" STREQUAL "" OR
     "${TWX_ARCHIVE_MEMBERS}" MATCHES "[;\r]")
    message(FATAL_ERROR
      "CONTENT_DASM_ARCHIVE_LAYOUT: could not list the verified DASM archive: ${TWX_LIST_ERROR}")
  endif()
  string(REPLACE "\n" ";" TWX_ARCHIVE_MEMBER_LIST "${TWX_ARCHIVE_MEMBERS}")
  list(LENGTH TWX_ARCHIVE_MEMBER_LIST TWX_ARCHIVE_MEMBER_COUNT)
  if(TWX_ARCHIVE_MEMBER_COUNT GREATER 2048)
    message(FATAL_ERROR
      "CONTENT_DASM_ARCHIVE_LAYOUT: verified DASM archive has too many members")
  endif()
  set(TWX_ROOT_PREFIX "${TWX_DASM_ARCHIVE_ROOT}/")
  foreach(TWX_MEMBER IN LISTS TWX_ARCHIVE_MEMBER_LIST)
    string(STRIP "${TWX_MEMBER}" TWX_MEMBER)
    if(TWX_MEMBER STREQUAL "")
      continue()
    endif()
    string(REGEX REPLACE "/+$" "" TWX_MEMBER_NORMALIZED "${TWX_MEMBER}")
    if(TWX_MEMBER_NORMALIZED STREQUAL "${TWX_DASM_ARCHIVE_ROOT}")
      continue()
    endif()
    if(TWX_MEMBER_NORMALIZED MATCHES "^[A-Za-z]:" OR
       TWX_MEMBER_NORMALIZED MATCHES "^/" OR
       TWX_MEMBER_NORMALIZED MATCHES "\\\\" OR
       TWX_MEMBER_NORMALIZED MATCHES "[\t ]" OR
       NOT TWX_MEMBER_NORMALIZED MATCHES "^${TWX_ROOT_PREFIX}")
      message(FATAL_ERROR
        "CONTENT_DASM_ARCHIVE_MEMBER: unsafe or unexpected member '${TWX_MEMBER}'")
    endif()
    string(REPLACE "/" ";" TWX_MEMBER_PARTS "${TWX_MEMBER_NORMALIZED}")
    foreach(TWX_MEMBER_PART IN LISTS TWX_MEMBER_PARTS)
      if(TWX_MEMBER_PART STREQUAL "" OR TWX_MEMBER_PART STREQUAL "." OR
         TWX_MEMBER_PART STREQUAL "..")
        message(FATAL_ERROR
          "CONTENT_DASM_ARCHIVE_MEMBER: unsafe member path '${TWX_MEMBER}'")
      endif()
    endforeach()
  endforeach()

  # The pinned archive includes a few in-tree test-fixture symlinks. Inspect
  # their targets before extraction so the older supported CMake versions do
  # not get a chance to follow a link outside the fresh run directory.
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E tar tvf "${ARCHIVE}"
    RESULT_VARIABLE TWX_VERBOSE_LIST_RESULT
    OUTPUT_VARIABLE TWX_VERBOSE_ARCHIVE_MEMBERS
    ERROR_VARIABLE TWX_VERBOSE_LIST_ERROR
    TIMEOUT 15
  )
  if(NOT "${TWX_VERBOSE_LIST_RESULT}" STREQUAL "0" OR
     "${TWX_VERBOSE_ARCHIVE_MEMBERS}" MATCHES "[;\r]")
    message(FATAL_ERROR
      "CONTENT_DASM_ARCHIVE_LAYOUT: could not inspect verified archive member types: ${TWX_VERBOSE_LIST_ERROR}")
  endif()
  string(REPLACE "\n" ";" TWX_VERBOSE_MEMBER_LIST
    "${TWX_VERBOSE_ARCHIVE_MEMBERS}")
  foreach(TWX_VERBOSE_MEMBER IN LISTS TWX_VERBOSE_MEMBER_LIST)
    string(STRIP "${TWX_VERBOSE_MEMBER}" TWX_VERBOSE_MEMBER)
    if(NOT TWX_VERBOSE_MEMBER MATCHES "^l")
      continue()
    endif()
    string(REGEX MATCH
      "${TWX_DASM_ARCHIVE_ROOT}/([^ ]+) -> ([^ \t\r\n]+)$"
      TWX_LINK_MATCH "${TWX_VERBOSE_MEMBER}")
    if(TWX_LINK_MATCH STREQUAL "" OR
       "${CMAKE_MATCH_2}" MATCHES "^(\/|[A-Za-z]:|\\\\)" OR
       "${CMAKE_MATCH_2}" MATCHES "[;\r\n]")
      message(FATAL_ERROR
        "CONTENT_DASM_ARCHIVE_MEMBER: unsafe or unreadable symlink member '${TWX_VERBOSE_MEMBER}'")
    endif()
    set(TWX_LINK_MEMBER "${CMAKE_MATCH_1}")
    set(TWX_LINK_TARGET "${CMAKE_MATCH_2}")
    get_filename_component(TWX_LINK_MEMBER_DIR "${TWX_LINK_MEMBER}" DIRECTORY)
    if(TWX_LINK_MEMBER_DIR STREQUAL ".")
      set(TWX_LINK_RESOLVED "${TWX_DASM_ARCHIVE_ROOT}/${TWX_LINK_TARGET}")
    else()
      set(TWX_LINK_RESOLVED
        "${TWX_DASM_ARCHIVE_ROOT}/${TWX_LINK_MEMBER_DIR}/${TWX_LINK_TARGET}")
    endif()
    cmake_path(NORMAL_PATH TWX_LINK_RESOLVED)
    set(TWX_ARCHIVE_ROOT_PATH "${TWX_DASM_ARCHIVE_ROOT}")
    cmake_path(IS_PREFIX TWX_ARCHIVE_ROOT_PATH "${TWX_LINK_RESOLVED}"
      NORMALIZE TWX_LINK_TARGET_IS_INSIDE)
    if(NOT TWX_LINK_TARGET_IS_INSIDE OR
       TWX_LINK_RESOLVED STREQUAL TWX_DASM_ARCHIVE_ROOT)
      message(FATAL_ERROR
        "CONTENT_DASM_ARCHIVE_MEMBER: symlink target escapes the archive root: ${TWX_VERBOSE_MEMBER}")
    endif()
  endforeach()
endfunction()

string(REPLACE "\\" "/" TWX_ARCHIVE_INPUT_NORMALIZED "${TWX_DASM_ARCHIVE}")
string(REPLACE "\\" "/" TWX_PREFIX_INPUT_NORMALIZED "${TWX_DASM_PREFIX}")
if("${TWX_ARCHIVE_INPUT_NORMALIZED}" MATCHES "[;\r\n]" OR
   "${TWX_PREFIX_INPUT_NORMALIZED}" MATCHES "[;\r\n]" OR
   "${TWX_PREFIX_INPUT_NORMALIZED}" MATCHES "(^|/)[.][.](/|$)")
  message(FATAL_ERROR
    "CONTENT_DASM_PREFIX_UNSAFE: archive/prefix contains an unsafe path component")
endif()

get_filename_component(TWX_ARCHIVE "${TWX_DASM_ARCHIVE}" ABSOLUTE)
twx_find_symlink_component("${TWX_ARCHIVE}" TWX_ARCHIVE_SYMLINK_COMPONENT)
if(NOT "${TWX_ARCHIVE_SYMLINK_COMPONENT}" STREQUAL "")
  message(FATAL_ERROR
    "CONTENT_DASM_ARCHIVE_SYMLINK: archive path traverses symlink ${TWX_ARCHIVE_SYMLINK_COMPONENT}")
endif()
if(NOT EXISTS "${TWX_ARCHIVE}" OR IS_DIRECTORY "${TWX_ARCHIVE}")
  message(FATAL_ERROR "CONTENT_DASM_ARCHIVE_MISSING: ${TWX_ARCHIVE}")
endif()
file(SIZE "${TWX_ARCHIVE}" TWX_ARCHIVE_SIZE)
if(TWX_ARCHIVE_SIZE GREATER 25000000)
  message(FATAL_ERROR
    "CONTENT_DASM_ARCHIVE_SIZE: pinned DASM source archive exceeds 25 MB")
endif()
file(SHA256 "${TWX_ARCHIVE}" TWX_ACTUAL_ARCHIVE_SHA256)
if(NOT TWX_ACTUAL_ARCHIVE_SHA256 STREQUAL TWX_DASM_ARCHIVE_SHA256)
  message(FATAL_ERROR
    "CONTENT_DASM_ARCHIVE_HASH: expected ${TWX_DASM_ARCHIVE_SHA256}, got ${TWX_ACTUAL_ARCHIVE_SHA256}")
endif()
twx_validate_archive_members("${TWX_ARCHIVE}")

get_filename_component(TWX_PREFIX "${TWX_DASM_PREFIX}" ABSOLUTE)
cmake_path(NORMAL_PATH TWX_PREFIX)
if(TWX_PREFIX STREQUAL "/" OR
   TWX_PREFIX STREQUAL "" OR
   TWX_PREFIX MATCHES "^[A-Za-z]:/$")
  message(FATAL_ERROR
    "CONTENT_DASM_PREFIX_UNSAFE: TWX_DASM_PREFIX must be a non-root directory")
endif()
twx_find_symlink_component("${TWX_PREFIX}" TWX_PREFIX_SYMLINK_COMPONENT)
if(NOT "${TWX_PREFIX_SYMLINK_COMPONENT}" STREQUAL "")
  message(FATAL_ERROR
    "CONTENT_DASM_PREFIX_SYMLINK: prefix path traverses symlink ${TWX_PREFIX_SYMLINK_COMPONENT}")
endif()
if(EXISTS "${TWX_PREFIX}" AND NOT IS_DIRECTORY "${TWX_PREFIX}")
  message(FATAL_ERROR
    "CONTENT_DASM_PREFIX_PATH: prefix exists but is not a directory")
endif()

set(TWX_OWNER_MARKER "${TWX_PREFIX}/.twx-dasm-owner")
if(IS_SYMLINK "${TWX_OWNER_MARKER}")
  message(FATAL_ERROR
    "CONTENT_DASM_PREFIX_SYMLINK: DASM owner marker is a symlink")
endif()
if(EXISTS "${TWX_PREFIX}" AND NOT EXISTS "${TWX_OWNER_MARKER}")
  message(FATAL_ERROR
    "CONTENT_DASM_PREFIX_UNOWNED: refusing to use a pre-existing prefix without its owner marker")
endif()
if(EXISTS "${TWX_OWNER_MARKER}")
  if(IS_DIRECTORY "${TWX_OWNER_MARKER}")
    message(FATAL_ERROR
      "CONTENT_DASM_PREFIX_PATH: DASM owner marker is not a regular file")
  endif()
  file(READ "${TWX_OWNER_MARKER}" TWX_OWNER_TEXT)
  if(NOT TWX_OWNER_TEXT STREQUAL
      "${TWX_DASM_SOURCE_REVISION}\n${TWX_DASM_ARCHIVE_SHA256}\n")
    message(FATAL_ERROR
      "CONTENT_DASM_PREFIX_IDENTITY: existing prefix belongs to a different source archive")
  endif()
endif()

if(WIN32)
  set(TWX_EXECUTABLE_NAME "dasm.exe")
else()
  set(TWX_EXECUTABLE_NAME "dasm")
endif()
set(TWX_BIN_DIR "${TWX_PREFIX}/bin")
set(TWX_INSTALLED_EXECUTABLE "${TWX_BIN_DIR}/${TWX_EXECUTABLE_NAME}")
set(TWX_PROVENANCE "${TWX_PREFIX}/dasm-provenance.cmake")
if(IS_SYMLINK "${TWX_BIN_DIR}")
  message(FATAL_ERROR "CONTENT_DASM_OUTPUT_SYMLINK: bin output directory is a symlink")
endif()
if(EXISTS "${TWX_BIN_DIR}" AND NOT IS_DIRECTORY "${TWX_BIN_DIR}")
  message(FATAL_ERROR "CONTENT_DASM_OUTPUT_PATH: bin output path is not a directory")
endif()
foreach(TWX_OUTPUT_PATH IN ITEMS "${TWX_INSTALLED_EXECUTABLE}" "${TWX_PROVENANCE}")
  if(IS_SYMLINK "${TWX_OUTPUT_PATH}")
    message(FATAL_ERROR
      "CONTENT_DASM_OUTPUT_SYMLINK: refusing symlink output ${TWX_OUTPUT_PATH}")
  endif()
  if(EXISTS "${TWX_OUTPUT_PATH}" AND IS_DIRECTORY "${TWX_OUTPUT_PATH}")
    message(FATAL_ERROR
      "CONTENT_DASM_OUTPUT_PATH: output path is a directory ${TWX_OUTPUT_PATH}")
  endif()
endforeach()

if(NOT EXISTS "${TWX_PREFIX}")
  file(MAKE_DIRECTORY "${TWX_PREFIX}")
  twx_find_symlink_component("${TWX_PREFIX}" TWX_PREFIX_SYMLINK_COMPONENT)
  if(NOT "${TWX_PREFIX_SYMLINK_COMPONENT}" STREQUAL "")
    message(FATAL_ERROR
      "CONTENT_DASM_PREFIX_SYMLINK: prefix changed to a symlink during setup")
  endif()
endif()
if(NOT EXISTS "${TWX_OWNER_MARKER}")
  file(WRITE "${TWX_OWNER_MARKER}"
    "${TWX_DASM_SOURCE_REVISION}\n${TWX_DASM_ARCHIVE_SHA256}\n")
endif()

string(RANDOM LENGTH 24 ALPHABET 0123456789abcdef TWX_RUN_TOKEN)
set(TWX_RUN_ROOT "${TWX_PREFIX}/.twx-dasm-run-${TWX_RUN_TOKEN}")
if(EXISTS "${TWX_RUN_ROOT}" OR IS_SYMLINK "${TWX_RUN_ROOT}")
  message(FATAL_ERROR
    "HARNESS_FAILURE: unique DASM run directory already exists")
endif()
file(MAKE_DIRECTORY "${TWX_RUN_ROOT}")
twx_find_symlink_component("${TWX_RUN_ROOT}" TWX_RUN_SYMLINK_COMPONENT)
if(NOT "${TWX_RUN_SYMLINK_COMPONENT}" STREQUAL "")
  message(FATAL_ERROR
    "CONTENT_DASM_PREFIX_SYMLINK: work path traverses symlink ${TWX_RUN_SYMLINK_COMPONENT}")
endif()
file(WRITE "${TWX_RUN_ROOT}/.twx-dasm-run-owner" "${TWX_RUN_TOKEN}\n")
set(TWX_FRESH_SOURCE_PARENT "${TWX_RUN_ROOT}/source")
set(TWX_SOURCE_ROOT "${TWX_FRESH_SOURCE_PARENT}/${TWX_DASM_ARCHIVE_ROOT}")
file(MAKE_DIRECTORY "${TWX_FRESH_SOURCE_PARENT}")
file(ARCHIVE_EXTRACT INPUT "${TWX_ARCHIVE}" DESTINATION "${TWX_FRESH_SOURCE_PARENT}")
if(NOT IS_DIRECTORY "${TWX_SOURCE_ROOT}" OR IS_SYMLINK "${TWX_SOURCE_ROOT}")
  twx_fail("CONTENT_DASM_ARCHIVE_LAYOUT"
    "expected a fresh ${TWX_DASM_ARCHIVE_ROOT} source tree")
endif()
twx_check_extracted_tree("${TWX_RUN_ROOT}")
if(NOT "${TWX_TREE_HAS_SYMLINK}" STREQUAL "")
  twx_fail("CONTENT_DASM_ARCHIVE_MEMBER"
    "verified archive extracted symlink member ${TWX_TREE_HAS_SYMLINK}")
endif()
foreach(TWX_REQUIRED_SOURCE IN ITEMS
    "${TWX_SOURCE_ROOT}/src/version.h" "${TWX_SOURCE_ROOT}/Makefile")
  if(NOT EXISTS "${TWX_REQUIRED_SOURCE}" OR
     IS_DIRECTORY "${TWX_REQUIRED_SOURCE}" OR IS_SYMLINK "${TWX_REQUIRED_SOURCE}")
    twx_fail("CONTENT_DASM_ARCHIVE_LAYOUT"
      "fresh verified archive is missing a regular ${TWX_REQUIRED_SOURCE}")
  endif()
endforeach()
file(STRINGS "${TWX_SOURCE_ROOT}/src/version.h" TWX_VERSION_LINE
  REGEX "^#define DASM_RELEASE \\\"2\\.20\\.18\\\"$")
if(NOT TWX_VERSION_LINE)
  twx_fail("CONTENT_DASM_VERSION"
    "pinned source does not declare DASM ${TWX_DASM_VERSION}")
endif()

# One documented portability patch over the pinned source (owner decision,
# 2026-12-18). The pinned source stores a macro REPEAT resume position in
# `unsigned long`, which is 32 bits on 64-bit Windows (LLP64), so the pointer
# truncates and any macro that uses REPEAT crashes the assembler there (for
# example macro.h's SLEEP). Widening the field to uintptr_t keeps the archive
# digest and source revision pinned, changes no assembled byte, and lets the
# Windows platform gate run the same lanes. Each rewrite fails closed if the
# pinned text is not found exactly once.
function(twx_apply_portability_patch PATH OLD NEW LABEL)
  if(NOT EXISTS "${PATH}" OR IS_DIRECTORY "${PATH}" OR IS_SYMLINK "${PATH}")
    twx_fail("CONTENT_DASM_PATCH" "pinned source is missing ${PATH}")
  endif()
  file(READ "${PATH}" TWX_PATCH_TEXT)
  # Count non-overlapping occurrences: the rewrite must hit exactly one site, so
  # a future source that duplicates or drops it fails closed instead of being
  # patched in an unknown number of places.
  set(TWX_PATCH_COUNT 0)
  set(TWX_PATCH_REST "${TWX_PATCH_TEXT}")
  string(LENGTH "${OLD}" TWX_PATCH_OLD_LENGTH)
  while(TRUE)
    string(FIND "${TWX_PATCH_REST}" "${OLD}" TWX_PATCH_POSITION)
    if(TWX_PATCH_POSITION EQUAL -1)
      break()
    endif()
    math(EXPR TWX_PATCH_COUNT "${TWX_PATCH_COUNT} + 1")
    math(EXPR TWX_PATCH_NEXT "${TWX_PATCH_POSITION} + ${TWX_PATCH_OLD_LENGTH}")
    string(SUBSTRING "${TWX_PATCH_REST}" ${TWX_PATCH_NEXT} -1 TWX_PATCH_REST)
  endwhile()
  if(NOT TWX_PATCH_COUNT EQUAL 1)
    twx_fail("CONTENT_DASM_PATCH"
      "${LABEL} appears ${TWX_PATCH_COUNT} times in the pinned source, expected exactly once")
  endif()
  string(REPLACE "${OLD}" "${NEW}" TWX_PATCH_TEXT "${TWX_PATCH_TEXT}")
  file(WRITE "${PATH}" "${TWX_PATCH_TEXT}")
endfunction()
twx_apply_portability_patch("${TWX_SOURCE_ROOT}/src/asm.h"
  "    unsigned long seek;   /*      seek to top of repeat     */"
  "    uintptr_t seek;       /*      seek to top of repeat     */"
  "the REPLOOP seek field")
twx_apply_portability_patch("${TWX_SOURCE_ROOT}/src/ops.c"
  "        rp->seek = (long)pIncfile->strlist;"
  "        rp->seek = (uintptr_t)pIncfile->strlist;"
  "the macro REPEAT resume assignment")
twx_apply_portability_patch("${TWX_SOURCE_ROOT}/src/ops.c"
  "                fseek(pIncfile->fi, Reploop->seek, 0);"
  "                fseek(pIncfile->fi, (long)Reploop->seek, 0);"
  "the REPEAT file seek")

find_program(TWX_MAKE_EXECUTABLE NAMES make gmake)
if(NOT TWX_MAKE_EXECUTABLE)
  twx_fail("CONTENT_DASM_BUILD_TOOL"
    "make or gmake is required to build pinned DASM")
endif()
execute_process(
  COMMAND "${TWX_MAKE_EXECUTABLE}" -j1
  WORKING_DIRECTORY "${TWX_SOURCE_ROOT}"
  TIMEOUT 180
  RESULT_VARIABLE TWX_MAKE_RESULT
  OUTPUT_VARIABLE TWX_MAKE_OUTPUT
  ERROR_VARIABLE TWX_MAKE_ERROR
)
if(NOT "${TWX_MAKE_RESULT}" STREQUAL "0")
  twx_fail("CONTENT_DASM_BUILD"
    "fresh pinned source build failed (${TWX_MAKE_RESULT})\n${TWX_MAKE_OUTPUT}\n${TWX_MAKE_ERROR}")
endif()

set(TWX_BUILT_EXECUTABLE "${TWX_SOURCE_ROOT}/bin/dasm")
if(NOT EXISTS "${TWX_BUILT_EXECUTABLE}" AND
   EXISTS "${TWX_SOURCE_ROOT}/bin/dasm.exe")
  set(TWX_BUILT_EXECUTABLE "${TWX_SOURCE_ROOT}/bin/dasm.exe")
endif()
if(NOT EXISTS "${TWX_BUILT_EXECUTABLE}" OR
   IS_DIRECTORY "${TWX_BUILT_EXECUTABLE}" OR
   IS_SYMLINK "${TWX_BUILT_EXECUTABLE}")
  twx_fail("CONTENT_DASM_BUILD_OUTPUT"
    "fresh archive build did not produce a regular bin/dasm executable")
endif()
file(SHA256 "${TWX_BUILT_EXECUTABLE}" TWX_EXECUTABLE_SHA256)
set(TWX_STAGED_EXECUTABLE "${TWX_RUN_ROOT}/${TWX_EXECUTABLE_NAME}")
file(COPY_FILE "${TWX_BUILT_EXECUTABLE}" "${TWX_STAGED_EXECUTABLE}")
file(CHMOD "${TWX_STAGED_EXECUTABLE}" PERMISSIONS
  OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE
  WORLD_READ WORLD_EXECUTE)

set(TWX_PROCESSOR "${CMAKE_HOST_SYSTEM_PROCESSOR}")
if(TWX_PROCESSOR STREQUAL "")
  find_program(TWX_UNAME_EXECUTABLE NAMES uname)
  if(TWX_UNAME_EXECUTABLE)
    execute_process(
      COMMAND "${TWX_UNAME_EXECUTABLE}" -m
      TIMEOUT 5
      RESULT_VARIABLE TWX_UNAME_RESULT
      OUTPUT_VARIABLE TWX_UNAME_OUTPUT
      ERROR_QUIET
    )
    if("${TWX_UNAME_RESULT}" STREQUAL "0")
      string(STRIP "${TWX_UNAME_OUTPUT}" TWX_PROCESSOR)
    endif()
  endif()
endif()
if(NOT TWX_PROCESSOR MATCHES "^[A-Za-z0-9._-]+$")
  set(TWX_PROCESSOR "unknown")
endif()
set(TWX_PLATFORM "${CMAKE_HOST_SYSTEM_NAME}-${TWX_PROCESSOR}")
set(TWX_STAGED_PROVENANCE "${TWX_RUN_ROOT}/dasm-provenance.cmake")
file(WRITE "${TWX_STAGED_PROVENANCE}"
  "set(TWX_DASM_VERSION \"${TWX_DASM_VERSION}\")\n"
  "set(TWX_DASM_SOURCE_REVISION \"${TWX_DASM_SOURCE_REVISION}\")\n"
  "set(TWX_DASM_ARCHIVE_SHA256 \"${TWX_DASM_ARCHIVE_SHA256}\")\n"
  "set(TWX_DASM_EXECUTABLE_SHA256 \"${TWX_EXECUTABLE_SHA256}\")\n"
  "set(TWX_DASM_PLATFORM \"${TWX_PLATFORM}\")\n"
  "set(TWX_DASM_BUILD_COMMAND \"make -j1\")\n")

# No published tool metadata changes until the fresh build and staged output
# checks have completed. Existing valid output files survive build failures.
if(IS_SYMLINK "${TWX_BIN_DIR}" OR IS_SYMLINK "${TWX_INSTALLED_EXECUTABLE}" OR
   IS_SYMLINK "${TWX_PROVENANCE}")
  twx_fail("CONTENT_DASM_OUTPUT_SYMLINK"
    "an output path changed to a symlink during provisioning")
endif()
file(MAKE_DIRECTORY "${TWX_BIN_DIR}")
file(COPY_FILE "${TWX_STAGED_EXECUTABLE}" "${TWX_INSTALLED_EXECUTABLE}"
  ONLY_IF_DIFFERENT)
file(CHMOD "${TWX_INSTALLED_EXECUTABLE}" PERMISSIONS
  OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE
  WORLD_READ WORLD_EXECUTE)
file(COPY_FILE "${TWX_STAGED_PROVENANCE}" "${TWX_PROVENANCE}"
  ONLY_IF_DIFFERENT)
file(SHA256 "${TWX_INSTALLED_EXECUTABLE}" TWX_PUBLISHED_EXECUTABLE_SHA256)
if(NOT TWX_PUBLISHED_EXECUTABLE_SHA256 STREQUAL TWX_EXECUTABLE_SHA256)
  twx_fail("CONTENT_DASM_PUBLISH"
    "published executable digest differs from the fresh staged build")
endif()

twx_cleanup_owned_run("${TWX_RUN_ROOT}" "${TWX_PREFIX}" "${TWX_RUN_TOKEN}")
message(STATUS
  "DASM_PROVISIONED: version=${TWX_DASM_VERSION}; source=${TWX_DASM_SOURCE_REVISION}; executable_sha256=${TWX_EXECUTABLE_SHA256}; source= freshly extracted verified archive")
