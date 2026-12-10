cmake_minimum_required(VERSION 3.21)

# One-command owner proof build. This wrapper composes the documented Release
# core/install/host recipe and the pinned Beacon Relay builder. It never
# downloads a tool, archive or SDL.
#
# Documented production command:
#   cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -P scripts/build-owner-proof.cmake
#
# Test-only gate control (never the documented build command):
#   cmake -DTWX_OWNER_PROOF_CONTROL=1 \
#     -DTWX_OWNER_PROOF_SOURCE_ROOT=<temporary-git-root> \
#     -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -P scripts/build-owner-proof.cmake
# TWX_OWNER_PROOF_SOURCE_ROOT exists only to exercise the dirty gate in controls.
# It is honored only with the explicit TWX_OWNER_PROOF_CONTROL=1 flag, is not
# part of the documented build command, and must not be set for production
# builds. The manifest records the control state so a control build cannot
# masquerade as a production build.

get_filename_component(OWNER_PROOF_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." REALPATH)

function(owner_proof_fail DIAGNOSTIC DETAIL)
  message(FATAL_ERROR "${DIAGNOSTIC}: ${DETAIL}")
endfunction()

function(owner_proof_find_symlink_component INPUT_PATH OUT_PATH)
  set(TWX_CURSOR "${INPUT_PATH}")
  set(TWX_LINK "")
  while(NOT "${TWX_CURSOR}" STREQUAL "")
    if(IS_SYMLINK "${TWX_CURSOR}")
      set(TWX_LINK "${TWX_CURSOR}")
      break()
    endif()
    get_filename_component(TWX_PARENT "${TWX_CURSOR}" DIRECTORY)
    if(TWX_PARENT STREQUAL TWX_CURSOR)
      break()
    endif()
    set(TWX_CURSOR "${TWX_PARENT}")
  endwhile()
  set(${OUT_PATH} "${TWX_LINK}" PARENT_SCOPE)
endfunction()

function(owner_proof_require_plain_path INPUT_PATH LABEL)
  string(REPLACE "\\" "/" TWX_NORMALIZED_PATH "${INPUT_PATH}")
  set(TWX_UNSAFE_PATH FALSE)
  foreach(TWX_FORBIDDEN IN ITEMS ";" "$" "\r" "\n" "\"" "]==]")
    string(FIND "${TWX_NORMALIZED_PATH}" "${TWX_FORBIDDEN}" TWX_FORBIDDEN_POSITION)
    if(NOT TWX_FORBIDDEN_POSITION EQUAL -1)
      set(TWX_UNSAFE_PATH TRUE)
    endif()
  endforeach()
  if(TWX_NORMALIZED_PATH MATCHES "(^|/)[.][.](/|$)")
    set(TWX_UNSAFE_PATH TRUE)
  endif()
  if(TWX_UNSAFE_PATH)
    owner_proof_fail(OWNER_PROOF_PATH_INVALID "${LABEL} contains an unsafe path delimiter")
  endif()
  owner_proof_find_symlink_component("${INPUT_PATH}" TWX_PATH_SYMLINK)
  if(NOT TWX_PATH_SYMLINK STREQUAL "")
    owner_proof_fail(OWNER_PROOF_PATH_SYMLINK "${LABEL} traverses symlink ${TWX_PATH_SYMLINK}")
  endif()
endfunction()

# 1. Argument and tool validation. Release only, pinned local DASM archive only.

if(DEFINED CMAKE_BUILD_TYPE AND NOT "${CMAKE_BUILD_TYPE}" STREQUAL "Release")
  owner_proof_fail(OWNER_PROOF_BUILD_TYPE "Release is required")
endif()

if(NOT DEFINED TWX_DASM_ARCHIVE OR "${TWX_DASM_ARCHIVE}" STREQUAL "")
  owner_proof_fail(OWNER_PROOF_DASM_MISSING "pass -DTWX_DASM_ARCHIVE=<verified archive>")
endif()
get_filename_component(OWNER_PROOF_ARCHIVE "${TWX_DASM_ARCHIVE}" ABSOLUTE
  BASE_DIR "${OWNER_PROOF_ROOT}")
# Resolve the archive's parent so a symlinked system prefix such as /tmp does not
# masquerade as an unsafe archive path. The archive file itself is still checked
# for a symlink below.
get_filename_component(OWNER_PROOF_ARCHIVE_PARENT "${OWNER_PROOF_ARCHIVE}" DIRECTORY)
get_filename_component(OWNER_PROOF_ARCHIVE_NAME "${OWNER_PROOF_ARCHIVE}" NAME)
if(IS_DIRECTORY "${OWNER_PROOF_ARCHIVE_PARENT}")
  file(REAL_PATH "${OWNER_PROOF_ARCHIVE_PARENT}" OWNER_PROOF_ARCHIVE_PARENT_REAL)
  set(OWNER_PROOF_ARCHIVE
    "${OWNER_PROOF_ARCHIVE_PARENT_REAL}/${OWNER_PROOF_ARCHIVE_NAME}")
endif()
owner_proof_require_plain_path("${OWNER_PROOF_ARCHIVE}" "DASM archive")
if(NOT EXISTS "${OWNER_PROOF_ARCHIVE}" OR IS_DIRECTORY "${OWNER_PROOF_ARCHIVE}" OR
   IS_SYMLINK "${OWNER_PROOF_ARCHIVE}")
  owner_proof_fail(OWNER_PROOF_DASM_MISSING "archive is not a regular file")
endif()
file(SHA256 "${OWNER_PROOF_ARCHIVE}" OWNER_PROOF_ARCHIVE_SHA256)
if(NOT OWNER_PROOF_ARCHIVE_SHA256 STREQUAL
    "7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1")
  owner_proof_fail(OWNER_PROOF_DASM_HASH
    "archive digest differs from the pinned 2.20.18 archive")
endif()

find_program(OWNER_PROOF_GIT NAMES git)
if(NOT OWNER_PROOF_GIT)
  owner_proof_fail(OWNER_PROOF_GIT "git is required")
endif()

# 2. Source identity.

execute_process(COMMAND "${OWNER_PROOF_GIT}" -C "${OWNER_PROOF_ROOT}" rev-parse HEAD
  RESULT_VARIABLE OWNER_PROOF_REV_RESULT
  OUTPUT_VARIABLE OWNER_PROOF_COMMIT
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_QUIET)
string(LENGTH "${OWNER_PROOF_COMMIT}" OWNER_PROOF_COMMIT_LENGTH)
if(NOT OWNER_PROOF_REV_RESULT EQUAL 0 OR
   NOT OWNER_PROOF_COMMIT_LENGTH EQUAL 40 OR
   NOT OWNER_PROOF_COMMIT MATCHES "^[0-9a-f]+$")
  owner_proof_fail(OWNER_PROOF_GIT "a git checkout with a full HEAD commit is required")
endif()

set(OWNER_PROOF_BUILD_ROOT "${OWNER_PROOF_ROOT}/build/owner-proof")
set(OWNER_PROOF_COMMIT_ROOT "${OWNER_PROOF_BUILD_ROOT}/${OWNER_PROOF_COMMIT}")
set(OWNER_PROOF_CORE_BUILD "${OWNER_PROOF_COMMIT_ROOT}/core")
set(OWNER_PROOF_NATIVE_STAGE "${OWNER_PROOF_COMMIT_ROOT}/native-stage")
set(OWNER_PROOF_NATIVE_RELOCATED "${OWNER_PROOF_COMMIT_ROOT}/native-relocated")
set(OWNER_PROOF_HOST_BUILD "${OWNER_PROOF_COMMIT_ROOT}/sdl3")
set(OWNER_PROOF_HOST_DIR "${OWNER_PROOF_COMMIT_ROOT}/host")

# 3. Path safety for the artifact root and every build directory.
owner_proof_require_plain_path("${OWNER_PROOF_COMMIT_ROOT}" "commit root")
foreach(OWNER_PROOF_BUILD_DIR IN ITEMS
    core native-stage native-relocated sdl3 host f6-16k f4-32k f6 f4)
  owner_proof_require_plain_path(
    "${OWNER_PROOF_COMMIT_ROOT}/${OWNER_PROOF_BUILD_DIR}"
    "build directory ${OWNER_PROOF_BUILD_DIR}")
endforeach()

# 4. Dirty-source refusal. This gate precedes the exists gate so a dirty tree
# reports OWNER_PROOF_DIRTY and never a preempted OWNER_PROOF_EXISTS.
#
# TWX_OWNER_PROOF_SOURCE_ROOT is a test-only control. It is honored only with
# the explicit TWX_OWNER_PROOF_CONTROL=1 flag, selects the git root for this gate
# only, is not part of the documented build command, and is recorded in the
# manifest so a control build cannot masquerade as a production build.
set(OWNER_PROOF_CONTROL_STATE 0)
if(DEFINED TWX_OWNER_PROOF_CONTROL AND
   "${TWX_OWNER_PROOF_CONTROL}" MATCHES "^(1|ON|TRUE|true|on)$")
  set(OWNER_PROOF_CONTROL_STATE 1)
endif()
set(OWNER_PROOF_SOURCE_OVERRIDE 0)
set(OWNER_PROOF_STATUS_ROOT "${OWNER_PROOF_ROOT}")
if(DEFINED TWX_OWNER_PROOF_SOURCE_ROOT AND
   NOT "${TWX_OWNER_PROOF_SOURCE_ROOT}" STREQUAL "")
  if(NOT OWNER_PROOF_CONTROL_STATE)
    owner_proof_fail(OWNER_PROOF_CONTROL
      "TWX_OWNER_PROOF_SOURCE_ROOT is test-only; pass TWX_OWNER_PROOF_CONTROL=1")
  endif()
  set(OWNER_PROOF_SOURCE_OVERRIDE 1)
  get_filename_component(OWNER_PROOF_STATUS_ROOT
    "${TWX_OWNER_PROOF_SOURCE_ROOT}" ABSOLUTE BASE_DIR "${OWNER_PROOF_ROOT}")
  if(NOT IS_DIRECTORY "${OWNER_PROOF_STATUS_ROOT}")
    owner_proof_fail(OWNER_PROOF_GIT
      "TWX_OWNER_PROOF_SOURCE_ROOT must name an existing directory")
  endif()
  execute_process(COMMAND "${OWNER_PROOF_GIT}" -C "${OWNER_PROOF_STATUS_ROOT}"
      rev-parse --is-inside-work-tree
    RESULT_VARIABLE OWNER_PROOF_OVERRIDE_RESULT
    OUTPUT_VARIABLE OWNER_PROOF_OVERRIDE_OUTPUT
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
  if(NOT OWNER_PROOF_OVERRIDE_RESULT EQUAL 0 OR
     NOT OWNER_PROOF_OVERRIDE_OUTPUT STREQUAL "true")
    owner_proof_fail(OWNER_PROOF_GIT
      "TWX_OWNER_PROOF_SOURCE_ROOT must name a git work tree")
  endif()
endif()

execute_process(COMMAND "${OWNER_PROOF_GIT}" -C "${OWNER_PROOF_STATUS_ROOT}"
    status --porcelain=v1 --untracked-files=no
  RESULT_VARIABLE OWNER_PROOF_STATUS_RESULT
  OUTPUT_VARIABLE OWNER_PROOF_STATUS_TEXT
  ERROR_VARIABLE OWNER_PROOF_STATUS_ERROR)
if(NOT OWNER_PROOF_STATUS_RESULT EQUAL 0)
  owner_proof_fail(OWNER_PROOF_GIT "git status failed")
endif()
string(REPLACE "\r\n" "\n" OWNER_PROOF_STATUS_TEXT "${OWNER_PROOF_STATUS_TEXT}")
string(REPLACE "\n" ";" OWNER_PROOF_STATUS_LINES "${OWNER_PROOF_STATUS_TEXT}")
set(OWNER_PROOF_FILTERED_STATUS "")
foreach(OWNER_PROOF_STATUS_LINE IN LISTS OWNER_PROOF_STATUS_LINES)
  if(OWNER_PROOF_STATUS_LINE STREQUAL "")
    continue()
  endif()
  if(OWNER_PROOF_STATUS_LINE MATCHES "^.. \\.planning/")
    continue()
  endif()
  string(APPEND OWNER_PROOF_FILTERED_STATUS "${OWNER_PROOF_STATUS_LINE}\n")
endforeach()
if(NOT OWNER_PROOF_FILTERED_STATUS STREQUAL "")
  owner_proof_fail(OWNER_PROOF_DIRTY
    "tracked files are modified outside .planning/")
endif()
# status_digest is the SHA-256 of the filtered tracked status. The dirty gate
# above already refuses any non-empty filtered status, so a published manifest
# always records the SHA-256 of the empty string; it attests that the gate ran
# on a clean tree, not per-build content (accepted low-risk redundancy).
string(SHA256 OWNER_PROOF_STATUS_DIGEST "${OWNER_PROOF_FILTERED_STATUS}")

# 5. Fresh per-commit artifact root.

if(EXISTS "${OWNER_PROOF_COMMIT_ROOT}" OR IS_SYMLINK "${OWNER_PROOF_COMMIT_ROOT}")
  owner_proof_fail(OWNER_PROOF_EXISTS
    "remove build/owner-proof/${OWNER_PROOF_COMMIT} to rebuild")
endif()
file(MAKE_DIRECTORY "${OWNER_PROOF_COMMIT_ROOT}")

# 6. Release core, relocated install.

execute_process(COMMAND "${CMAKE_COMMAND}"
    -S "${OWNER_PROOF_ROOT}" -B "${OWNER_PROOF_CORE_BUILD}"
    -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
  WORKING_DIRECTORY "${OWNER_PROOF_ROOT}"
  RESULT_VARIABLE OWNER_PROOF_CORE_CONFIGURE_RESULT
  OUTPUT_VARIABLE OWNER_PROOF_CORE_CONFIGURE_OUTPUT
  ERROR_VARIABLE OWNER_PROOF_CORE_CONFIGURE_ERROR)
if(NOT OWNER_PROOF_CORE_CONFIGURE_RESULT EQUAL 0)
  owner_proof_fail(OWNER_PROOF_STAGE_FAILED
    "core configure failed:\n${OWNER_PROOF_CORE_CONFIGURE_OUTPUT}\n${OWNER_PROOF_CORE_CONFIGURE_ERROR}")
endif()

execute_process(COMMAND "${CMAKE_COMMAND}" --build "${OWNER_PROOF_CORE_BUILD}"
  WORKING_DIRECTORY "${OWNER_PROOF_ROOT}"
  RESULT_VARIABLE OWNER_PROOF_CORE_BUILD_RESULT
  OUTPUT_VARIABLE OWNER_PROOF_CORE_BUILD_OUTPUT
  ERROR_VARIABLE OWNER_PROOF_CORE_BUILD_ERROR)
if(NOT OWNER_PROOF_CORE_BUILD_RESULT EQUAL 0)
  owner_proof_fail(OWNER_PROOF_STAGE_FAILED
    "core build failed:\n${OWNER_PROOF_CORE_BUILD_OUTPUT}\n${OWNER_PROOF_CORE_BUILD_ERROR}")
endif()

execute_process(COMMAND "${CMAKE_COMMAND}" --install "${OWNER_PROOF_CORE_BUILD}"
    --prefix "${OWNER_PROOF_NATIVE_STAGE}"
  WORKING_DIRECTORY "${OWNER_PROOF_ROOT}"
  RESULT_VARIABLE OWNER_PROOF_INSTALL_RESULT
  OUTPUT_VARIABLE OWNER_PROOF_INSTALL_OUTPUT
  ERROR_VARIABLE OWNER_PROOF_INSTALL_ERROR)
if(NOT OWNER_PROOF_INSTALL_RESULT EQUAL 0)
  owner_proof_fail(OWNER_PROOF_STAGE_FAILED
    "core install failed:\n${OWNER_PROOF_INSTALL_OUTPUT}\n${OWNER_PROOF_INSTALL_ERROR}")
endif()
file(RENAME "${OWNER_PROOF_NATIVE_STAGE}" "${OWNER_PROOF_NATIVE_RELOCATED}")

# 7. Release host and driver probe against the relocated package.

execute_process(COMMAND "${CMAKE_COMMAND}"
    -S "${OWNER_PROOF_ROOT}/hosts/sdl3" -B "${OWNER_PROOF_HOST_BUILD}"
    -DCMAKE_BUILD_TYPE=Release
    "-DTWX_PACKAGE_PREFIX=${OWNER_PROOF_NATIVE_RELOCATED}"
    -DBUILD_TESTING=OFF
  WORKING_DIRECTORY "${OWNER_PROOF_ROOT}"
  RESULT_VARIABLE OWNER_PROOF_HOST_CONFIGURE_RESULT
  OUTPUT_VARIABLE OWNER_PROOF_HOST_CONFIGURE_OUTPUT
  ERROR_VARIABLE OWNER_PROOF_HOST_CONFIGURE_ERROR)
set(OWNER_PROOF_HOST_CONFIGURE_LOG
  "${OWNER_PROOF_HOST_CONFIGURE_OUTPUT}${OWNER_PROOF_HOST_CONFIGURE_ERROR}")
if(NOT OWNER_PROOF_HOST_CONFIGURE_RESULT EQUAL 0)
  if(OWNER_PROOF_HOST_CONFIGURE_LOG MATCHES "SDL3")
    owner_proof_fail(OWNER_PROOF_SDL3_MISSING
      "an installed SDL3 CONFIG package is required")
  endif()
  owner_proof_fail(OWNER_PROOF_STAGE_FAILED
    "host configure failed:\n${OWNER_PROOF_HOST_CONFIGURE_LOG}")
endif()

execute_process(COMMAND "${CMAKE_COMMAND}" --build "${OWNER_PROOF_HOST_BUILD}"
    --target twx_sdl3_host twx_sdl3_driver_probe
  WORKING_DIRECTORY "${OWNER_PROOF_ROOT}"
  RESULT_VARIABLE OWNER_PROOF_HOST_BUILD_RESULT
  OUTPUT_VARIABLE OWNER_PROOF_HOST_BUILD_OUTPUT
  ERROR_VARIABLE OWNER_PROOF_HOST_BUILD_ERROR)
if(NOT OWNER_PROOF_HOST_BUILD_RESULT EQUAL 0)
  owner_proof_fail(OWNER_PROOF_STAGE_FAILED
    "host build failed:\n${OWNER_PROOF_HOST_BUILD_OUTPUT}\n${OWNER_PROOF_HOST_BUILD_ERROR}")
endif()

file(MAKE_DIRECTORY "${OWNER_PROOF_HOST_DIR}")
foreach(OWNER_PROOF_ARTIFACT IN ITEMS twx_sdl3_host twx_sdl3_driver_probe)
  set(OWNER_PROOF_ARTIFACT_PATH "${OWNER_PROOF_HOST_BUILD}/${OWNER_PROOF_ARTIFACT}")
  if(NOT EXISTS "${OWNER_PROOF_ARTIFACT_PATH}" OR
     IS_DIRECTORY "${OWNER_PROOF_ARTIFACT_PATH}" OR
     IS_SYMLINK "${OWNER_PROOF_ARTIFACT_PATH}")
    owner_proof_fail(OWNER_PROOF_STAGE_FAILED
      "host build omitted ${OWNER_PROOF_ARTIFACT}")
  endif()
  file(COPY_FILE "${OWNER_PROOF_ARTIFACT_PATH}"
    "${OWNER_PROOF_HOST_DIR}/${OWNER_PROOF_ARTIFACT}")
endforeach()

# 8. Beacon Relay F6 and F4 images from the pinned builder. The work directory
# names must be f6-16k / f4-32k, never f6 / f4: scripts/provision-dasm.cmake
# rejects two-character path components. The final f6 / f4 artifact directories
# are not passed to the provisioner.

function(owner_proof_build_beacon BOARD SHORT_NAME OUT_HASH)
  execute_process(COMMAND "${CMAKE_COMMAND}"
      "-DTWX_BEACON_BOARD=${BOARD}"
      "-DTWX_BEACON_WORK_DIR=${OWNER_PROOF_COMMIT_ROOT}/${BOARD}"
      "-DTWX_DASM_ARCHIVE=${OWNER_PROOF_ARCHIVE}"
      -P "${OWNER_PROOF_ROOT}/scripts/build-beacon-relay.cmake"
    WORKING_DIRECTORY "${OWNER_PROOF_ROOT}"
    TIMEOUT 300
    RESULT_VARIABLE OWNER_PROOF_BEACON_RESULT
    OUTPUT_VARIABLE OWNER_PROOF_BEACON_OUTPUT
    ERROR_VARIABLE OWNER_PROOF_BEACON_ERROR)
  if(NOT OWNER_PROOF_BEACON_RESULT EQUAL 0)
    owner_proof_fail(OWNER_PROOF_STAGE_FAILED
      "Beacon Relay ${BOARD} build failed:\n${OWNER_PROOF_BEACON_OUTPUT}\n${OWNER_PROOF_BEACON_ERROR}")
  endif()
  set(OWNER_PROOF_BEACON_REPORT "${OWNER_PROOF_COMMIT_ROOT}/${BOARD}/admission-report.cmake")
  if(NOT EXISTS "${OWNER_PROOF_BEACON_REPORT}" OR
     IS_DIRECTORY "${OWNER_PROOF_BEACON_REPORT}" OR
     IS_SYMLINK "${OWNER_PROOF_BEACON_REPORT}")
    owner_proof_fail(OWNER_PROOF_STAGE_FAILED
      "Beacon Relay ${BOARD} omitted its admission report")
  endif()
  include("${OWNER_PROOF_BEACON_REPORT}")
  string(LENGTH "${TWX_BEACON_REPORT_IMAGE_SHA256}" OWNER_PROOF_BEACON_HASH_LENGTH)
  if(NOT OWNER_PROOF_BEACON_HASH_LENGTH EQUAL 64 OR
     NOT TWX_BEACON_REPORT_IMAGE_SHA256 MATCHES "^[0-9a-f]+$")
    owner_proof_fail(OWNER_PROOF_STAGE_FAILED
      "Beacon Relay ${BOARD} report omitted a valid image hash")
  endif()
  file(SHA256 "${OWNER_PROOF_COMMIT_ROOT}/${BOARD}/beacon_relay.bin"
    OWNER_PROOF_BUILT_IMAGE_SHA256)
  if(NOT OWNER_PROOF_BUILT_IMAGE_SHA256 STREQUAL TWX_BEACON_REPORT_IMAGE_SHA256)
    owner_proof_fail(OWNER_PROOF_STAGE_FAILED
      "Beacon Relay ${BOARD} image differs from its admission report")
  endif()
  file(MAKE_DIRECTORY "${OWNER_PROOF_COMMIT_ROOT}/${SHORT_NAME}")
  file(COPY_FILE "${OWNER_PROOF_COMMIT_ROOT}/${BOARD}/beacon_relay.bin"
    "${OWNER_PROOF_COMMIT_ROOT}/${SHORT_NAME}/beacon_relay.bin")
  file(SHA256 "${OWNER_PROOF_COMMIT_ROOT}/${SHORT_NAME}/beacon_relay.bin"
    OWNER_PROOF_COPIED_IMAGE_SHA256)
  if(NOT OWNER_PROOF_COPIED_IMAGE_SHA256 STREQUAL TWX_BEACON_REPORT_IMAGE_SHA256)
    owner_proof_fail(OWNER_PROOF_STAGE_FAILED
      "Beacon Relay ${BOARD} copied image differs from its admission report")
  endif()
  set(${OUT_HASH} "${TWX_BEACON_REPORT_IMAGE_SHA256}" PARENT_SCOPE)
endfunction()

owner_proof_build_beacon(f6-16k f6 OWNER_PROOF_F6_SHA256)
owner_proof_build_beacon(f4-32k f4 OWNER_PROOF_F4_SHA256)

# 9. Path-free identity manifest and current pointer.

file(SHA256 "${OWNER_PROOF_HOST_DIR}/twx_sdl3_host" OWNER_PROOF_HOST_SHA256)
file(SHA256 "${OWNER_PROOF_HOST_DIR}/twx_sdl3_driver_probe"
  OWNER_PROOF_PROBE_SHA256)
if(NOT OWNER_PROOF_HOST_CONFIGURE_LOG MATCHES
    "HOST_SDL_SDK: ([0-9]+\\.[0-9]+\\.[0-9]+)")
  owner_proof_fail(OWNER_PROOF_STAGE_FAILED
    "host configure did not report the SDL version")
endif()
set(OWNER_PROOF_SDL_VERSION "${CMAKE_MATCH_1}")

if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
  execute_process(COMMAND sw_vers -productVersion
    RESULT_VARIABLE OWNER_PROOF_OS_RESULT
    OUTPUT_VARIABLE OWNER_PROOF_OS_VERSION
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
  if(NOT OWNER_PROOF_OS_RESULT EQUAL 0 OR OWNER_PROOF_OS_VERSION STREQUAL "")
    owner_proof_fail(OWNER_PROOF_STAGE_FAILED
      "sw_vers did not report the macOS version")
  endif()
  set(OWNER_PROOF_OS "macOS ${OWNER_PROOF_OS_VERSION}")
else()
  set(OWNER_PROOF_OS "${CMAKE_HOST_SYSTEM_NAME} ${CMAKE_HOST_SYSTEM_VERSION}")
endif()

execute_process(COMMAND uname -m
  RESULT_VARIABLE OWNER_PROOF_ARCH_RESULT
  OUTPUT_VARIABLE OWNER_PROOF_ARCH_VALUE
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_QUIET)
if(NOT OWNER_PROOF_ARCH_RESULT EQUAL 0 OR OWNER_PROOF_ARCH_VALUE STREQUAL "")
  set(OWNER_PROOF_ARCH_VALUE "${CMAKE_HOST_SYSTEM_PROCESSOR}")
endif()
if(OWNER_PROOF_ARCH_VALUE STREQUAL "")
  owner_proof_fail(OWNER_PROOF_STAGE_FAILED
    "could not determine the host architecture")
endif()

set(OWNER_PROOF_IDENTITIES "")
string(APPEND OWNER_PROOF_IDENTITIES "commit=${OWNER_PROOF_COMMIT}\n")
string(APPEND OWNER_PROOF_IDENTITIES "host=host/twx_sdl3_host\n")
string(APPEND OWNER_PROOF_IDENTITIES "host_sha256=${OWNER_PROOF_HOST_SHA256}\n")
string(APPEND OWNER_PROOF_IDENTITIES "probe=host/twx_sdl3_driver_probe\n")
string(APPEND OWNER_PROOF_IDENTITIES "probe_sha256=${OWNER_PROOF_PROBE_SHA256}\n")
string(APPEND OWNER_PROOF_IDENTITIES "f6=f6/beacon_relay.bin\n")
string(APPEND OWNER_PROOF_IDENTITIES "f6_sha256=${OWNER_PROOF_F6_SHA256}\n")
string(APPEND OWNER_PROOF_IDENTITIES "f4=f4/beacon_relay.bin\n")
string(APPEND OWNER_PROOF_IDENTITIES "f4_sha256=${OWNER_PROOF_F4_SHA256}\n")
string(APPEND OWNER_PROOF_IDENTITIES "os=${OWNER_PROOF_OS}\n")
string(APPEND OWNER_PROOF_IDENTITIES "arch=${OWNER_PROOF_ARCH_VALUE}\n")
string(APPEND OWNER_PROOF_IDENTITIES "sdl=${OWNER_PROOF_SDL_VERSION}\n")
string(APPEND OWNER_PROOF_IDENTITIES "control=${OWNER_PROOF_CONTROL_STATE}\n")
string(APPEND OWNER_PROOF_IDENTITIES
  "source_root_override=${OWNER_PROOF_SOURCE_OVERRIDE}\n")
string(APPEND OWNER_PROOF_IDENTITIES
  "build_command=cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -P scripts/build-owner-proof.cmake\n")
string(APPEND OWNER_PROOF_IDENTITIES "status_digest=${OWNER_PROOF_STATUS_DIGEST}\n")

set(OWNER_PROOF_IDENTITIES_TMP "${OWNER_PROOF_COMMIT_ROOT}/.identities.txt.tmp")
file(WRITE "${OWNER_PROOF_IDENTITIES_TMP}" "${OWNER_PROOF_IDENTITIES}")
file(RENAME "${OWNER_PROOF_IDENTITIES_TMP}"
  "${OWNER_PROOF_COMMIT_ROOT}/identities.txt")

# Publish current last, only after every build and hash has succeeded. It is a
# plain text file holding the 40-hex commit, never a symlink.
set(OWNER_PROOF_CURRENT_TMP "${OWNER_PROOF_BUILD_ROOT}/.current.tmp")
file(WRITE "${OWNER_PROOF_CURRENT_TMP}" "${OWNER_PROOF_COMMIT}\n")
file(RENAME "${OWNER_PROOF_CURRENT_TMP}" "${OWNER_PROOF_BUILD_ROOT}/current")

message(STATUS "OWNER_PROOF_BUILT: build/owner-proof/${OWNER_PROOF_COMMIT}")
