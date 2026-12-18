cmake_minimum_required(VERSION 3.21)

foreach(TWX_REQUIRED IN ITEMS TWX_PROVISION_CONTROL TWX_PROVISION_REPORT)
  if(NOT DEFINED ${TWX_REQUIRED} OR "${${TWX_REQUIRED}}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: ${TWX_REQUIRED} is required")
  endif()
endforeach()

if(TWX_PROVISION_CONTROL STREQUAL "verify")
  if(NOT EXISTS "${TWX_PROVISION_REPORT}" OR
     IS_DIRECTORY "${TWX_PROVISION_REPORT}" OR
     IS_SYMLINK "${TWX_PROVISION_REPORT}")
    message(FATAL_ERROR
      "HARNESS_FAILURE: canonical DASM provisioning controls report is absent")
  endif()
  include("${TWX_PROVISION_REPORT}")
  foreach(TWX_REQUIRED_RESULT IN ITEMS
      TWX_PROVISION_CONTROLS_PASSED
      TWX_PROVISION_CACHE_POISON_REJECTED
      TWX_PROVISION_PREFIX_SYMLINK_REJECTED
      TWX_PROVISION_OUTPUT_SYMLINK_REJECTED
      TWX_PROVISION_TRAVERSAL_REJECTED)
    if(NOT DEFINED ${TWX_REQUIRED_RESULT} OR
       NOT ${TWX_REQUIRED_RESULT})
      message(FATAL_ERROR
        "HARNESS_FAILURE: provisioning control result ${TWX_REQUIRED_RESULT} is absent or false")
    endif()
  endforeach()
  if(NOT EXISTS "${TWX_PROVISION_EXECUTABLE}" OR
     IS_DIRECTORY "${TWX_PROVISION_EXECUTABLE}" OR
     IS_SYMLINK "${TWX_PROVISION_EXECUTABLE}" OR
     NOT EXISTS "${TWX_PROVISION_PROVENANCE}" OR
     IS_DIRECTORY "${TWX_PROVISION_PROVENANCE}" OR
     IS_SYMLINK "${TWX_PROVISION_PROVENANCE}")
    message(FATAL_ERROR
      "HARNESS_FAILURE: fresh controlled DASM outputs are missing or unsafe")
  endif()
  file(SHA256 "${TWX_PROVISION_EXECUTABLE}" TWX_REPORTED_EXECUTABLE_SHA256)
  if(NOT TWX_REPORTED_EXECUTABLE_SHA256 STREQUAL
      TWX_PROVISION_EXECUTABLE_SHA256)
    message(FATAL_ERROR
      "HARNESS_FAILURE: controlled DASM report hash does not match its executable")
  endif()
  message(STATUS
    "PROVISION_CONTROLS_OK: fresh source build, poisoned cache, and unsafe-path refusals")
  return()
elseif(NOT TWX_PROVISION_CONTROL STREQUAL "run")
  message(FATAL_ERROR
    "HARNESS_FAILURE: unknown TWX_PROVISION_CONTROL=${TWX_PROVISION_CONTROL}")
endif()

foreach(TWX_REQUIRED IN ITEMS
    TWX_GAME2048_ROOT TWX_DASM_ARCHIVE TWX_DASM_PREFIX
    TWX_PROVISION_TEST_ROOT)
  if(NOT DEFINED ${TWX_REQUIRED} OR "${${TWX_REQUIRED}}" STREQUAL "")
    message(FATAL_ERROR "HARNESS_FAILURE: ${TWX_REQUIRED} is required")
  endif()
endforeach()
set(TWX_EXPECTED_ARCHIVE_SHA256
  "7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1")
if(NOT EXISTS "${TWX_DASM_ARCHIVE}" OR
   IS_DIRECTORY "${TWX_DASM_ARCHIVE}" OR IS_SYMLINK "${TWX_DASM_ARCHIVE}")
  message(FATAL_ERROR
    "CONTENT_DASM_ARCHIVE_MISSING: provide the verified archive with -DTWX_DASM_ARCHIVE=<local-path>; no network fetch is performed")
endif()
file(SHA256 "${TWX_DASM_ARCHIVE}" TWX_ACTUAL_ARCHIVE_SHA256)
if(NOT TWX_ACTUAL_ARCHIVE_SHA256 STREQUAL TWX_EXPECTED_ARCHIVE_SHA256)
  message(FATAL_ERROR
    "CONTENT_DASM_ARCHIVE_HASH: expected ${TWX_EXPECTED_ARCHIVE_SHA256}, got ${TWX_ACTUAL_ARCHIVE_SHA256}")
endif()
if(EXISTS "${TWX_PROVISION_TEST_ROOT}" OR
   IS_SYMLINK "${TWX_PROVISION_TEST_ROOT}")
  message(FATAL_ERROR
    "HARNESS_FAILURE: provisioning controls root must be new and unique")
endif()
file(MAKE_DIRECTORY "${TWX_PROVISION_TEST_ROOT}")
string(RANDOM LENGTH 24 ALPHABET 0123456789abcdef TWX_TEST_OWNER_TOKEN)
set(TWX_TEST_OWNER_MARKER
  "${TWX_PROVISION_TEST_ROOT}/.twx-provision-controls-owner")
file(WRITE "${TWX_TEST_OWNER_MARKER}" "${TWX_TEST_OWNER_TOKEN}\n")

function(twx_expect_provision_refusal NAME PREFIX EXPECTED_DIAGNOSTIC)
  set(TWX_DIAG_WRAPPER "${TWX_PROVISION_TEST_ROOT}/diag-wrapper.cmake")
  file(WRITE "${TWX_DIAG_WRAPPER}"
    "message(STATUS \"DIAG raw-archive=[\${TWX_DASM_ARCHIVE}] raw-prefix=[\${TWX_DASM_PREFIX}]\")\n"
    "string(REPLACE \"\\\\\" \"/\" TWX_DIAG_A \"\${TWX_DASM_ARCHIVE}\")\n"
    "string(REPLACE \"\\\\\" \"/\" TWX_DIAG_P \"\${TWX_DASM_PREFIX}\")\n"
    "message(STATUS \"DIAG norm-archive=[\${TWX_DIAG_A}] norm-prefix=[\${TWX_DIAG_P}]\")\n"
    "if(\"\${TWX_DIAG_A}\" MATCHES \"[;\\r\\n]\")\n"
    "  message(STATUS \"DIAG archive matched semicolon-or-crlf\")\n"
    "endif()\n"
    "if(\"\${TWX_DIAG_P}\" MATCHES \"[;\\r\\n]\")\n"
    "  message(STATUS \"DIAG prefix matched semicolon-or-crlf\")\n"
    "endif()\n"
    "if(\"\${TWX_DIAG_P}\" MATCHES \"(^|/)\\\\.\\\\.(/|$)\")\n"
    "  message(STATUS \"DIAG prefix matched dotdot\")\n"
    "endif()\n"
    "include(\"${TWX_GAME2048_ROOT}/scripts/provision-dasm.cmake\")\n")
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
      "-DTWX_DASM_PREFIX=${PREFIX}"
      -P "${TWX_DIAG_WRAPPER}"
    RESULT_VARIABLE TWX_CONTROL_RESULT
    OUTPUT_VARIABLE TWX_CONTROL_OUTPUT
    ERROR_VARIABLE TWX_CONTROL_ERROR
    TIMEOUT 30
  )
  set(TWX_CONTROL_LOG "${TWX_CONTROL_OUTPUT}${TWX_CONTROL_ERROR}")
  string(FIND "${TWX_CONTROL_LOG}" "${EXPECTED_DIAGNOSTIC}"
    TWX_EXPECTED_DIAGNOSTIC_POSITION)
  if("${TWX_CONTROL_RESULT}" STREQUAL "0" OR
     TWX_EXPECTED_DIAGNOSTIC_POSITION EQUAL -1)
    message(FATAL_ERROR
      "HARNESS_FAILURE: ${NAME} expected ${EXPECTED_DIAGNOSTIC}, got ${TWX_CONTROL_RESULT} (archive='${TWX_DASM_ARCHIVE}' prefix='${PREFIX}'): ${TWX_CONTROL_LOG}")
  endif()
  message(STATUS "PROVISION_CONTROL_REJECTED: ${NAME} (${EXPECTED_DIAGNOSTIC})")
endfunction()

# Prefix symlink: the provisioner must stop before creating work beneath the
# linked target, and must leave its outside canary untouched.
set(TWX_PREFIX_LINK_TARGET "${TWX_PROVISION_TEST_ROOT}/prefix-link-target")
set(TWX_PREFIX_LINK_CANARY "${TWX_PREFIX_LINK_TARGET}/canary.txt")
set(TWX_PREFIX_LINK "${TWX_PROVISION_TEST_ROOT}/prefix-symlink")
file(MAKE_DIRECTORY "${TWX_PREFIX_LINK_TARGET}")
file(WRITE "${TWX_PREFIX_LINK_CANARY}" "preserve-prefix-canary\n")
file(CREATE_LINK "${TWX_PREFIX_LINK_TARGET}" "${TWX_PREFIX_LINK}"
  SYMBOLIC RESULT TWX_PREFIX_LINK_RESULT)
if(NOT "${TWX_PREFIX_LINK_RESULT}" STREQUAL "0")
  message(FATAL_ERROR
    "HARNESS_FAILURE: unable to create required directory symlink control: ${TWX_PREFIX_LINK_RESULT}")
endif()
twx_expect_provision_refusal("prefix symlink" "${TWX_PREFIX_LINK}"
  "CONTENT_DASM_PREFIX_SYMLINK:")
file(SHA256 "${TWX_PREFIX_LINK_CANARY}" TWX_PREFIX_CANARY_SHA256)
file(READ "${TWX_PREFIX_LINK_CANARY}" TWX_PREFIX_CANARY_TEXT)
file(GLOB TWX_PREFIX_LINK_RUNS
  "${TWX_PREFIX_LINK_TARGET}/.twx-dasm-run-*")
if(NOT TWX_PREFIX_CANARY_TEXT STREQUAL "preserve-prefix-canary\n" OR
   TWX_PREFIX_LINK_RUNS)
  message(FATAL_ERROR
    "HARNESS_FAILURE: prefix symlink refusal changed its outside canary or created a work directory")
endif()

# Output symlink: an existing tool pathname that points outside the owned
# prefix is rejected before a fresh extraction or publication attempt.
set(TWX_OUTPUT_SYMLINK_PREFIX
  "${TWX_PROVISION_TEST_ROOT}/output-symlink-prefix")
set(TWX_OUTPUT_CANARY "${TWX_PROVISION_TEST_ROOT}/outside-dasm-canary")
file(MAKE_DIRECTORY "${TWX_OUTPUT_SYMLINK_PREFIX}/bin")
file(WRITE "${TWX_OUTPUT_SYMLINK_PREFIX}/.twx-dasm-owner"
  "e629d260b92dd8d2b5c2ff11cbbc6265ebb46946\n${TWX_EXPECTED_ARCHIVE_SHA256}\n")
file(WRITE "${TWX_OUTPUT_CANARY}" "preserve-output-canary\n")
if(WIN32)
  set(TWX_OUTPUT_NAME "dasm.exe")
else()
  set(TWX_OUTPUT_NAME "dasm")
endif()
file(CREATE_LINK "${TWX_OUTPUT_CANARY}"
  "${TWX_OUTPUT_SYMLINK_PREFIX}/bin/${TWX_OUTPUT_NAME}"
  SYMBOLIC RESULT TWX_OUTPUT_LINK_RESULT)
if(NOT "${TWX_OUTPUT_LINK_RESULT}" STREQUAL "0")
  message(FATAL_ERROR
    "HARNESS_FAILURE: unable to create required output symlink control: ${TWX_OUTPUT_LINK_RESULT}")
endif()
twx_expect_provision_refusal("output symlink" "${TWX_OUTPUT_SYMLINK_PREFIX}"
  "CONTENT_DASM_OUTPUT_SYMLINK:")
file(READ "${TWX_OUTPUT_CANARY}" TWX_OUTPUT_CANARY_TEXT)
if(NOT TWX_OUTPUT_CANARY_TEXT STREQUAL "preserve-output-canary\n")
  message(FATAL_ERROR
    "HARNESS_FAILURE: output symlink refusal changed its outside canary")
endif()
file(GLOB TWX_OUTPUT_SYMLINK_RUNS
  "${TWX_OUTPUT_SYMLINK_PREFIX}/.twx-dasm-run-*")
if(TWX_OUTPUT_SYMLINK_RUNS)
  message(FATAL_ERROR
    "HARNESS_FAILURE: output symlink refusal created a work directory before rejecting the path")
endif()

# Lexical traversal: reject the unsafe raw path before it can be normalized to
# a seemingly ordinary output location.
set(TWX_TRAVERSAL_CANARY "${TWX_PROVISION_TEST_ROOT}/traversal-canary")
set(TWX_TRAVERSAL_PREFIX
  "${TWX_PROVISION_TEST_ROOT}/unused/../traversal-canary-prefix")
file(WRITE "${TWX_TRAVERSAL_CANARY}" "preserve-traversal-canary\n")
twx_expect_provision_refusal("prefix traversal" "${TWX_TRAVERSAL_PREFIX}"
  "CONTENT_DASM_PREFIX_UNSAFE:")
file(READ "${TWX_TRAVERSAL_CANARY}" TWX_TRAVERSAL_CANARY_TEXT)
if(NOT TWX_TRAVERSAL_CANARY_TEXT STREQUAL "preserve-traversal-canary\n" OR
   EXISTS "${TWX_PROVISION_TEST_ROOT}/traversal-canary-prefix")
  message(FATAL_ERROR
    "HARNESS_FAILURE: traversal refusal changed its canary or created an output")
endif()

# Poisoned cache: old source/version/Makefile/bin paths are present in a valid
# owned prefix. The new provisioner must build only a unique archive extraction.
set(TWX_CACHE_PREFIX "${TWX_DASM_PREFIX}")
set(TWX_CACHE_SOURCE_ROOT
  "${TWX_CACHE_PREFIX}/source/dasm-e629d260b92dd8d2b5c2ff11cbbc6265ebb46946")
file(MAKE_DIRECTORY "${TWX_CACHE_SOURCE_ROOT}/src"
  "${TWX_CACHE_SOURCE_ROOT}/bin" "${TWX_CACHE_PREFIX}/bin")
file(WRITE "${TWX_CACHE_PREFIX}/.twx-dasm-owner"
  "e629d260b92dd8d2b5c2ff11cbbc6265ebb46946\n${TWX_EXPECTED_ARCHIVE_SHA256}\n")
file(WRITE "${TWX_CACHE_SOURCE_ROOT}/src/version.h"
  "#define DASM_RELEASE \"2.20.18\"\n/* poisoned cached source */\n")
file(WRITE "${TWX_CACHE_SOURCE_ROOT}/Makefile"
  "all:\n\t@\"${CMAKE_COMMAND}\" -E touch .twx-poison-make-ran\n")
file(WRITE "${TWX_CACHE_SOURCE_ROOT}/bin/dasm"
  "poisoned cached executable\n")
if(WIN32)
  set(TWX_FRESH_EXECUTABLE "${TWX_CACHE_PREFIX}/bin/dasm.exe")
else()
  set(TWX_FRESH_EXECUTABLE "${TWX_CACHE_PREFIX}/bin/dasm")
endif()
file(WRITE "${TWX_FRESH_EXECUTABLE}" "poisoned installed executable\n")
file(WRITE "${TWX_CACHE_PREFIX}/dasm-provenance.cmake"
  "set(TWX_DASM_VERSION \"2.20.18\")\nset(TWX_DASM_EXECUTABLE_SHA256 \"poisoned\")\n")
file(SHA256 "${TWX_CACHE_SOURCE_ROOT}/src/version.h" TWX_CACHED_VERSION_SHA256)
file(SHA256 "${TWX_CACHE_SOURCE_ROOT}/Makefile" TWX_CACHED_MAKEFILE_SHA256)
file(SHA256 "${TWX_CACHE_SOURCE_ROOT}/bin/dasm" TWX_CACHED_BINARY_SHA256)
file(SHA256 "${TWX_FRESH_EXECUTABLE}" TWX_OLD_INSTALLED_BINARY_SHA256)

execute_process(
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
    "-DTWX_DASM_PREFIX=${TWX_CACHE_PREFIX}"
    -P "${TWX_GAME2048_ROOT}/scripts/provision-dasm.cmake"
  RESULT_VARIABLE TWX_FRESH_BUILD_RESULT
  OUTPUT_VARIABLE TWX_FRESH_BUILD_OUTPUT
  ERROR_VARIABLE TWX_FRESH_BUILD_ERROR
  TIMEOUT 240
)
if(NOT "${TWX_FRESH_BUILD_RESULT}" STREQUAL "0" OR
   NOT "${TWX_FRESH_BUILD_OUTPUT}${TWX_FRESH_BUILD_ERROR}" MATCHES
     "DASM_PROVISIONED: version=2.20.18; source=e629d260b92dd8d2b5c2ff11cbbc6265ebb46946")
  message(FATAL_ERROR
    "HARNESS_FAILURE: fresh poisoned-cache provision failed (${TWX_FRESH_BUILD_RESULT}): ${TWX_FRESH_BUILD_OUTPUT}${TWX_FRESH_BUILD_ERROR}")
endif()
if(EXISTS "${TWX_CACHE_SOURCE_ROOT}/.twx-poison-make-ran")
  message(FATAL_ERROR
    "CONTENT_DASM_CACHE_EXECUTED: poisoned cached Makefile ran during provisioning")
endif()
file(SHA256 "${TWX_CACHE_SOURCE_ROOT}/src/version.h" TWX_CACHED_VERSION_AFTER_SHA256)
file(SHA256 "${TWX_CACHE_SOURCE_ROOT}/Makefile" TWX_CACHED_MAKEFILE_AFTER_SHA256)
file(SHA256 "${TWX_CACHE_SOURCE_ROOT}/bin/dasm" TWX_CACHED_BINARY_AFTER_SHA256)
if(NOT TWX_CACHED_VERSION_AFTER_SHA256 STREQUAL TWX_CACHED_VERSION_SHA256 OR
   NOT TWX_CACHED_MAKEFILE_AFTER_SHA256 STREQUAL TWX_CACHED_MAKEFILE_SHA256 OR
   NOT TWX_CACHED_BINARY_AFTER_SHA256 STREQUAL TWX_CACHED_BINARY_SHA256)
  message(FATAL_ERROR
    "CONTENT_DASM_CACHE_MUTATED: cached source or executable changed during fresh provisioning")
endif()
file(SHA256 "${TWX_FRESH_EXECUTABLE}" TWX_FRESH_EXECUTABLE_SHA256)
if(TWX_FRESH_EXECUTABLE_SHA256 STREQUAL TWX_OLD_INSTALLED_BINARY_SHA256)
  message(FATAL_ERROR
    "CONTENT_DASM_CACHE_BLESSED: poisoned installed binary remained the published executable")
endif()
file(READ "${TWX_CACHE_PREFIX}/dasm-provenance.cmake" TWX_FRESH_PROVENANCE_TEXT)
string(FIND "${TWX_FRESH_PROVENANCE_TEXT}"
  "set(TWX_DASM_VERSION \"2.20.18\")" TWX_FRESH_VERSION_POSITION)
string(FIND "${TWX_FRESH_PROVENANCE_TEXT}"
  "set(TWX_DASM_SOURCE_REVISION \"e629d260b92dd8d2b5c2ff11cbbc6265ebb46946\")"
  TWX_FRESH_REVISION_POSITION)
string(FIND "${TWX_FRESH_PROVENANCE_TEXT}"
  "set(TWX_DASM_ARCHIVE_SHA256 \"${TWX_EXPECTED_ARCHIVE_SHA256}\")"
  TWX_FRESH_ARCHIVE_POSITION)
string(FIND "${TWX_FRESH_PROVENANCE_TEXT}"
  "set(TWX_DASM_EXECUTABLE_SHA256 \"${TWX_FRESH_EXECUTABLE_SHA256}\")"
  TWX_FRESH_HASH_POSITION)
if(TWX_FRESH_VERSION_POSITION EQUAL -1 OR
   TWX_FRESH_REVISION_POSITION EQUAL -1 OR
   TWX_FRESH_ARCHIVE_POSITION EQUAL -1 OR
   TWX_FRESH_HASH_POSITION EQUAL -1)
  message(FATAL_ERROR
    "CONTENT_DASM_PROVENANCE_INVALID: published provenance does not bind the fresh executable to the pinned archive")
endif()
file(GLOB TWX_REMAINING_RUNS "${TWX_CACHE_PREFIX}/.twx-dasm-run-*")
if(TWX_REMAINING_RUNS)
  message(FATAL_ERROR
    "HARNESS_FAILURE: successful provisioning left temporary work directories")
endif()

file(WRITE "${TWX_PROVISION_REPORT}"
  "set(TWX_PROVISION_CONTROLS_PASSED TRUE)\n"
  "set(TWX_PROVISION_CACHE_POISON_REJECTED TRUE)\n"
  "set(TWX_PROVISION_PREFIX_SYMLINK_REJECTED TRUE)\n"
  "set(TWX_PROVISION_OUTPUT_SYMLINK_REJECTED TRUE)\n"
  "set(TWX_PROVISION_TRAVERSAL_REJECTED TRUE)\n"
  "set(TWX_PROVISION_EXECUTABLE \"${TWX_FRESH_EXECUTABLE}\")\n"
  "set(TWX_PROVISION_PROVENANCE \"${TWX_CACHE_PREFIX}/dasm-provenance.cmake\")\n"
  "set(TWX_PROVISION_PREFIX \"${TWX_CACHE_PREFIX}\")\n"
  "set(TWX_PROVISION_EXECUTABLE_SHA256 \"${TWX_FRESH_EXECUTABLE_SHA256}\")\n"
  "set(TWX_PROVISION_ARCHIVE_SHA256 \"${TWX_EXPECTED_ARCHIVE_SHA256}\")\n")
message(STATUS
  "PROVISION_CONTROLS_PASSED: fresh archive build; poisoned source/Makefile/binary ignored; symlink and traversal paths refused; canaries unchanged")
