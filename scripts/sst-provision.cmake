# On-request provisioning of the pinned SingleStepTests/65x02 `6502` vectors.
#
# This script is never run by the canonical check. It is the one explicit
# network step for this data (record mode derives the manifest; fetch mode
# reproduces the archive from a committed manifest).
#
#   cmake -DTWX_SST_MODE=record -DTWX_SST_DEST=<dir> \
#         -DTWX_SST_MANIFEST_OUT=<file> [-DTWX_SST_ONLY=ea;a9] \
#         [-DTWX_SST_TREE_JSON=<file> -DTWX_SST_COMMIT_JSON=<file>] \
#         -P scripts/sst-provision.cmake
#   cmake -DTWX_SST_MODE=fetch -DTWX_SST_DEST=<dir> \
#         -DTWX_SST_MANIFEST=<manifest.cmake> [-DTWX_SST_ONLY=ea] \
#         -P scripts/sst-provision.cmake
#
# Every refusal is reported as `CODE: detail` with the code first.
cmake_minimum_required(VERSION 3.21)

set(SSTP_UPSTREAM "https://github.com/SingleStepTests/65x02")
set(SSTP_API "https://api.github.com/repos/SingleStepTests/65x02")
set(SSTP_RAW "https://raw.githubusercontent.com/SingleStepTests/65x02")
set(SSTP_PINNED_COMMIT "2f6980a2d95757486c7bee24355c360e40e2a224")
set(SSTP_CLIENT "cmake-sst-provision")

function(sstp_fail CODE DETAIL)
  message(FATAL_ERROR "${CODE}: ${DETAIL}")
endfunction()

# ---------------------------------------------------------------------------
# The 151 documented NMOS opcodes (the 105 undocumented ones are out of scope).
# ---------------------------------------------------------------------------
function(sstp_documented_opcodes OUT_LIST)
  set(OPS "")
  foreach(BASE IN ITEMS 00 20 40 60 80 a0 c0 e0)
    foreach(COL IN ITEMS 01 05 09 0d 11 15 19 1d)
      math(EXPR VALUE "0x${BASE} + 0x${COL}")
      set(HEXDIGITS "0123456789abcdef")
      math(EXPR HI "${VALUE} / 16")
      math(EXPR LO "${VALUE} % 16")
      string(SUBSTRING "${HEXDIGITS}" ${HI} 1 HI_CHAR)
      string(SUBSTRING "${HEXDIGITS}" ${LO} 1 LO_CHAR)
      list(APPEND OPS "${HI_CHAR}${LO_CHAR}")
    endforeach()
  endforeach()
  list(REMOVE_ITEM OPS 89)
  list(APPEND OPS
    # group two: shifts/rotates, STX, LDX, DEC, INC
    0a 06 0e 16 1e  2a 26 2e 36 3e  4a 46 4e 56 5e  6a 66 6e 76 7e
    86 8e 96  a2 a6 ae b6 be  c6 ce d6 de  e6 ee f6 fe
    # group zero: BIT JMP STY LDY CPY CPX
    24 2c  4c 6c  84 8c 94  a0 a4 ac b4 bc  c0 c4 cc  e0 e4 ec
    # branches
    10 30 50 70 90 b0 d0 f0
    # implied, stack and control
    00 08 18 20 28 38 40 48 58 60 68 78 88 8a 98 9a a8 aa b8 ba c8 ca d8 e8 ea f8)
  list(LENGTH OPS COUNT_BEFORE)
  list(REMOVE_DUPLICATES OPS)
  list(LENGTH OPS COUNT_AFTER)
  if(NOT COUNT_BEFORE EQUAL COUNT_AFTER OR NOT COUNT_AFTER EQUAL 151)
    sstp_fail(SST_MANIFEST_INVALID
      "documented opcode list has ${COUNT_AFTER} unique of ${COUNT_BEFORE}, expected 151")
  endif()
  # Undocumented opcodes that must never appear.
  foreach(BAD IN ITEMS 02 03 07 0b 0c 0f 12 1a 1c 80 82 89 9c eb ff)
    if(BAD IN_LIST OPS)
      sstp_fail(SST_MANIFEST_INVALID "undocumented opcode ${BAD} in the documented list")
    endif()
  endforeach()
  list(SORT OPS)
  set(${OUT_LIST} "${OPS}" PARENT_SCOPE)
endfunction()

function(sstp_validate_only LIST_VALUE)
  foreach(OP IN LISTS LIST_VALUE)
    if(NOT OP MATCHES "^[0-9a-f][0-9a-f]$")
      sstp_fail(SST_MANIFEST_INVALID "opcode element '${OP}' is not two lowercase hex digits")
    endif()
  endforeach()
endfunction()

# ---------------------------------------------------------------------------
# Destination guard: symlink components, non-directories and foreign
# directories are refused before any network access. Symlinks that are direct
# children of the filesystem root (the platform's own /tmp and /var links on
# macOS) are trusted; any symlink below that, including the destination, is
# refused.
# ---------------------------------------------------------------------------
function(sstp_guard_dest DEST COMMIT OUT_ABS)
  get_filename_component(ABS "${DEST}" ABSOLUTE)
  set(CURSOR "${ABS}")
  while(NOT "${CURSOR}" STREQUAL "")
    get_filename_component(PARENT "${CURSOR}" DIRECTORY)
    get_filename_component(GRANDPARENT "${PARENT}" DIRECTORY)
    if(IS_SYMLINK "${CURSOR}")
      # A root-level link (parent is the root itself) is trusted unless it is
      # the destination.
      if("${CURSOR}" STREQUAL "${ABS}" OR NOT "${GRANDPARENT}" STREQUAL "${PARENT}")
        sstp_fail(SST_DEST_UNSAFE "destination path has a symlink component")
      endif()
    endif()
    if("${PARENT}" STREQUAL "${CURSOR}")
      break()
    endif()
    set(CURSOR "${PARENT}")
  endwhile()
  set(MARKER "${ABS}/.twx-sst-owner")
  if(EXISTS "${ABS}")
    if(NOT IS_DIRECTORY "${ABS}")
      sstp_fail(SST_DEST_UNSAFE "destination exists and is not a directory")
    endif()
    if(NOT EXISTS "${MARKER}" OR IS_SYMLINK "${MARKER}" OR IS_DIRECTORY "${MARKER}")
      sstp_fail(SST_DEST_UNSAFE "destination directory lacks the owner marker")
    endif()
    file(READ "${MARKER}" MARKER_TEXT)
    if(NOT MARKER_TEXT STREQUAL "${COMMIT}\n")
      sstp_fail(SST_DEST_UNSAFE "destination owner marker names a different commit")
    endif()
  else()
    file(MAKE_DIRECTORY "${ABS}")
    file(WRITE "${MARKER}" "${COMMIT}\n")
  endif()
  set(${OUT_ABS} "${ABS}" PARENT_SCOPE)
endfunction()

function(sstp_download URL PART)
  file(DOWNLOAD "${URL}" "${PART}"
    TIMEOUT 600
    INACTIVITY_TIMEOUT 60
    TLS_VERIFY ON
    HTTPHEADER "User-Agent: ${SSTP_CLIENT}"
    STATUS STATUS_LIST)
  list(GET STATUS_LIST 0 STATUS_CODE)
  if(NOT STATUS_CODE EQUAL 0)
    file(REMOVE "${PART}")
    sstp_fail(SST_PROVISION_DOWNLOAD "download failed (${STATUS_LIST})")
  endif()
endfunction()

function(sstp_blob_sha1 PATH OUT_SHA)
  execute_process(
    COMMAND "${SSTP_GIT}" hash-object --no-filters "${PATH}"
    RESULT_VARIABLE RESULT
    OUTPUT_VARIABLE OUTPUT
    ERROR_VARIABLE ERROR_TEXT
    TIMEOUT 120)
  if(NOT RESULT EQUAL 0)
    sstp_fail(SST_PROVISION_SHA1 "git hash-object failed: ${ERROR_TEXT}")
  endif()
  string(STRIP "${OUTPUT}" OUTPUT)
  set(${OUT_SHA} "${OUTPUT}" PARENT_SCOPE)
endfunction()

# ---------------------------------------------------------------------------
# Entry
# ---------------------------------------------------------------------------
if(NOT DEFINED TWX_SST_MODE OR NOT (TWX_SST_MODE STREQUAL "record" OR TWX_SST_MODE STREQUAL "fetch"))
  sstp_fail(SST_MANIFEST_INVALID "TWX_SST_MODE must be record or fetch")
endif()
if(NOT DEFINED TWX_SST_DEST OR "${TWX_SST_DEST}" STREQUAL "")
  sstp_fail(SST_MANIFEST_INVALID "TWX_SST_DEST is required")
endif()

set(SSTP_ONLY "")
if(DEFINED TWX_SST_ONLY AND NOT "${TWX_SST_ONLY}" STREQUAL "")
  set(SSTP_ONLY "${TWX_SST_ONLY}")
  sstp_validate_only("${SSTP_ONLY}")
endif()

if(TWX_SST_MODE STREQUAL "record")
  if(NOT DEFINED TWX_SST_MANIFEST_OUT OR "${TWX_SST_MANIFEST_OUT}" STREQUAL "")
    sstp_fail(SST_MANIFEST_INVALID "TWX_SST_MANIFEST_OUT is required in record mode")
  endif()
  set(SSTP_TREE_JSON_GIVEN FALSE)
  set(SSTP_COMMIT_JSON_GIVEN FALSE)
  if(DEFINED TWX_SST_TREE_JSON AND NOT "${TWX_SST_TREE_JSON}" STREQUAL "")
    set(SSTP_TREE_JSON_GIVEN TRUE)
  endif()
  if(DEFINED TWX_SST_COMMIT_JSON AND NOT "${TWX_SST_COMMIT_JSON}" STREQUAL "")
    set(SSTP_COMMIT_JSON_GIVEN TRUE)
  endif()
  if(NOT SSTP_TREE_JSON_GIVEN STREQUAL SSTP_COMMIT_JSON_GIVEN)
    sstp_fail(SST_MANIFEST_INVALID
      "TWX_SST_TREE_JSON and TWX_SST_COMMIT_JSON must be given together")
  endif()

  find_program(SSTP_GIT git)
  if(NOT SSTP_GIT)
    sstp_fail(SST_MANIFEST_INVALID "record mode requires the git executable")
  endif()

  sstp_documented_opcodes(SSTP_DOCUMENTED)
  if("${SSTP_ONLY}" STREQUAL "")
    set(SSTP_OPCODES "${SSTP_DOCUMENTED}")
  else()
    set(SSTP_OPCODES "${SSTP_ONLY}")
    list(REMOVE_DUPLICATES SSTP_OPCODES)
    foreach(OP IN LISTS SSTP_OPCODES)
      if(NOT OP IN_LIST SSTP_DOCUMENTED)
        sstp_fail(SST_MANIFEST_INVALID "opcode ${OP} is not a documented opcode")
      endif()
    endforeach()
    list(SORT SSTP_OPCODES)
  endif()

  sstp_guard_dest("${TWX_SST_DEST}" "${SSTP_PINNED_COMMIT}" SSTP_DEST_ABS)

  # Tree listing and commit object. Offline copies are used only when given.
  if(SSTP_TREE_JSON_GIVEN)
    foreach(F IN ITEMS "${TWX_SST_TREE_JSON}" "${TWX_SST_COMMIT_JSON}")
      if(NOT EXISTS "${F}" OR IS_DIRECTORY "${F}")
        sstp_fail(SST_MANIFEST_INVALID "offline JSON file is missing")
      endif()
    endforeach()
    file(READ "${TWX_SST_TREE_JSON}" SSTP_TREE_TEXT)
    file(READ "${TWX_SST_COMMIT_JSON}" SSTP_COMMIT_TEXT)
  else()
    # The tree endpoint answers with the requested object's own sha, so the
    # commit is fetched first and the tree is requested by the commit's tree sha.
    sstp_download("${SSTP_API}/git/commits/${SSTP_PINNED_COMMIT}"
      "${SSTP_DEST_ABS}/.commit.json.part")
    file(RENAME "${SSTP_DEST_ABS}/.commit.json.part" "${SSTP_DEST_ABS}/.commit.json")
    file(READ "${SSTP_DEST_ABS}/.commit.json" SSTP_COMMIT_TEXT)
    string(JSON SSTP_FETCH_TREE ERROR_VARIABLE SSTP_ERR GET "${SSTP_COMMIT_TEXT}" tree sha)
    string(LENGTH "${SSTP_FETCH_TREE}" SSTP_FETCH_TREE_LENGTH)
    if(SSTP_ERR OR NOT SSTP_FETCH_TREE MATCHES "^[0-9a-f]+$"
       OR NOT SSTP_FETCH_TREE_LENGTH EQUAL 40)
      sstp_fail(SST_TREE_MISMATCH "commit object has no valid tree sha")
    endif()
    sstp_download("${SSTP_API}/git/trees/${SSTP_FETCH_TREE}?recursive=1"
      "${SSTP_DEST_ABS}/.tree.json.part")
    file(RENAME "${SSTP_DEST_ABS}/.tree.json.part" "${SSTP_DEST_ABS}/.tree.json")
    file(READ "${SSTP_DEST_ABS}/.tree.json" SSTP_TREE_TEXT)
  endif()

  string(JSON SSTP_COMMIT_SHA ERROR_VARIABLE SSTP_ERR GET "${SSTP_COMMIT_TEXT}" sha)
  if(SSTP_ERR OR NOT SSTP_COMMIT_SHA STREQUAL "${SSTP_PINNED_COMMIT}")
    sstp_fail(SST_TREE_MISMATCH "commit object does not name the pinned commit")
  endif()
  string(JSON SSTP_COMMIT_TREE ERROR_VARIABLE SSTP_ERR GET "${SSTP_COMMIT_TEXT}" tree sha)
  if(SSTP_ERR)
    sstp_fail(SST_TREE_MISMATCH "commit object has no tree sha")
  endif()
  string(JSON SSTP_ROOT_TREE ERROR_VARIABLE SSTP_ERR GET "${SSTP_TREE_TEXT}" sha)
  if(SSTP_ERR)
    sstp_fail(SST_TREE_MISMATCH "tree listing has no root sha")
  endif()
  if(NOT SSTP_COMMIT_TREE MATCHES "^[0-9a-f]+$" OR NOT SSTP_COMMIT_TREE STREQUAL SSTP_ROOT_TREE)
    sstp_fail(SST_TREE_MISMATCH
      "commit tree ${SSTP_COMMIT_TREE} differs from listing root ${SSTP_ROOT_TREE}")
  endif()
  string(JSON SSTP_TRUNCATED ERROR_VARIABLE SSTP_ERR GET "${SSTP_TREE_TEXT}" truncated)
  if(NOT SSTP_ERR AND SSTP_TRUNCATED)
    sstp_fail(SST_TREE_MISMATCH "tree listing is truncated")
  endif()

  # Per-opcode (sha, size) lookups. Remote text only selects a sha and size;
  # local names come from the validated opcode list.
  foreach(OP IN LISTS SSTP_OPCODES)
    string(REGEX MATCH
      "\"path\": *\"6502/v1/${OP}\\.json\"[^}]*\"sha\": *\"([0-9a-f]+)\"[^}]*\"size\": *([0-9]+)"
      SSTP_MATCH "${SSTP_TREE_TEXT}")
    set(SSTP_FOUND_SHA1 "${CMAKE_MATCH_1}")
    set(SSTP_FOUND_SIZE "${CMAKE_MATCH_2}")
    if("${SSTP_MATCH}" STREQUAL "" OR NOT SSTP_FOUND_SHA1 MATCHES "^[0-9a-f]+$")
      sstp_fail(SST_TREE_MISMATCH "tree listing has no entry for 6502/v1/${OP}.json")
    endif()
    set(SSTP_SHA1_${OP} "${SSTP_FOUND_SHA1}")
    set(SSTP_SIZE_${OP} "${SSTP_FOUND_SIZE}")
  endforeach()
  string(REGEX MATCH
    "\"path\": *\"LICENSE\"[^}]*\"sha\": *\"([0-9a-f]+)\""
    SSTP_LICENSE_MATCH "${SSTP_TREE_TEXT}")
  if("${SSTP_LICENSE_MATCH}" STREQUAL "")
    sstp_fail(SST_TREE_MISMATCH "tree listing has no LICENSE entry")
  endif()
  set(SSTP_LICENSE_SHA1 "${CMAKE_MATCH_1}")

  set(SSTP_MANIFEST "")
  string(APPEND SSTP_MANIFEST
    "# Full-archive digests recorded by scripts/sst-provision.cmake (record mode).\n"
    "set(TWX_SST_UPSTREAM \"${SSTP_UPSTREAM}\")\n"
    "set(TWX_SST_COMMIT \"${SSTP_PINNED_COMMIT}\")\n"
    "set(TWX_SST_TREE_SHA \"${SSTP_ROOT_TREE}\")\n")

  # License first, so a rights problem stops the run before the large files.
  set(SSTP_LICENSE_PATH "${SSTP_DEST_ABS}/LICENSE")
  sstp_download("${SSTP_RAW}/${SSTP_PINNED_COMMIT}/LICENSE" "${SSTP_LICENSE_PATH}.part")
  sstp_blob_sha1("${SSTP_LICENSE_PATH}.part" SSTP_GOT_SHA1)
  if(NOT SSTP_GOT_SHA1 STREQUAL SSTP_LICENSE_SHA1)
    file(REMOVE "${SSTP_LICENSE_PATH}.part")
    sstp_fail(SST_PROVISION_SHA1 "LICENSE blob digest ${SSTP_GOT_SHA1} differs from tree ${SSTP_LICENSE_SHA1}")
  endif()
  file(RENAME "${SSTP_LICENSE_PATH}.part" "${SSTP_LICENSE_PATH}")
  file(SHA256 "${SSTP_LICENSE_PATH}" SSTP_LICENSE_SHA256)
  string(APPEND SSTP_MANIFEST "set(TWX_SST_LICENSE_SHA256 \"${SSTP_LICENSE_SHA256}\")\n")
  string(APPEND SSTP_MANIFEST "set(TWX_SST_SUBSET_PER_OPCODE 32)\n")
  string(JOIN ";" SSTP_OPCODES_TEXT ${SSTP_OPCODES})
  string(APPEND SSTP_MANIFEST "set(TWX_SST_OPCODES \"${SSTP_OPCODES_TEXT}\")\n")

  set(SSTP_DONE 0)
  foreach(OP IN LISTS SSTP_OPCODES)
    set(SSTP_FILE "${SSTP_DEST_ABS}/${OP}.json")
    set(SSTP_REUSE FALSE)
    if(EXISTS "${SSTP_FILE}" AND NOT IS_SYMLINK "${SSTP_FILE}" AND NOT IS_DIRECTORY "${SSTP_FILE}")
      file(SIZE "${SSTP_FILE}" SSTP_HAVE_SIZE)
      if(SSTP_HAVE_SIZE EQUAL SSTP_SIZE_${OP})
        sstp_blob_sha1("${SSTP_FILE}" SSTP_HAVE_SHA1)
        if(SSTP_HAVE_SHA1 STREQUAL SSTP_SHA1_${OP})
          set(SSTP_REUSE TRUE)
        endif()
      endif()
    endif()
    if(NOT SSTP_REUSE)
      file(REMOVE "${SSTP_FILE}")
      set(SSTP_PART "${SSTP_FILE}.part")
      sstp_download("${SSTP_RAW}/${SSTP_PINNED_COMMIT}/6502/v1/${OP}.json" "${SSTP_PART}")
      file(SIZE "${SSTP_PART}" SSTP_GOT_SIZE)
      if(NOT SSTP_GOT_SIZE EQUAL SSTP_SIZE_${OP})
        file(REMOVE "${SSTP_PART}")
        sstp_fail(SST_PROVISION_SIZE
          "${OP}.json is ${SSTP_GOT_SIZE} bytes, tree says ${SSTP_SIZE_${OP}}")
      endif()
      sstp_blob_sha1("${SSTP_PART}" SSTP_GOT_SHA1)
      if(NOT SSTP_GOT_SHA1 STREQUAL SSTP_SHA1_${OP})
        file(REMOVE "${SSTP_PART}")
        sstp_fail(SST_PROVISION_SHA1
          "${OP}.json blob digest ${SSTP_GOT_SHA1} differs from tree ${SSTP_SHA1_${OP}}")
      endif()
      file(RENAME "${SSTP_PART}" "${SSTP_FILE}")
    endif()
    file(SHA256 "${SSTP_FILE}" SSTP_SHA256)
    string(APPEND SSTP_MANIFEST
      "set(TWX_SST_FULL_SIZE_${OP} ${SSTP_SIZE_${OP}})\n"
      "set(TWX_SST_FULL_SHA1_${OP} \"${SSTP_SHA1_${OP}}\")\n"
      "set(TWX_SST_FULL_SHA256_${OP} \"${SSTP_SHA256}\")\n")
    math(EXPR SSTP_DONE "${SSTP_DONE} + 1")
    message(STATUS "SST_RECORDED ${OP}.json size=${SSTP_SIZE_${OP}} (${SSTP_DONE})")
  endforeach()

  get_filename_component(SSTP_OUT_DIR "${TWX_SST_MANIFEST_OUT}" DIRECTORY)
  if(NOT "${SSTP_OUT_DIR}" STREQUAL "")
    file(MAKE_DIRECTORY "${SSTP_OUT_DIR}")
  endif()
  file(WRITE "${TWX_SST_MANIFEST_OUT}" "${SSTP_MANIFEST}")
  message(STATUS "SST_RECORD_OK files=${SSTP_DONE} commit=${SSTP_PINNED_COMMIT}")
else()
  # fetch mode: reproduce the archive from the committed manifest.
  if(NOT DEFINED TWX_SST_MANIFEST OR NOT EXISTS "${TWX_SST_MANIFEST}")
    sstp_fail(SST_MANIFEST_INVALID "TWX_SST_MANIFEST is required in fetch mode")
  endif()
  include("${TWX_SST_MANIFEST}")
  if(NOT DEFINED TWX_SST_COMMIT OR NOT TWX_SST_COMMIT MATCHES "^[0-9a-f]+$"
     OR NOT TWX_SST_COMMIT STREQUAL "${SSTP_PINNED_COMMIT}")
    sstp_fail(SST_MANIFEST_INVALID "manifest commit is not the pinned commit")
  endif()
  set(SSTP_OPCODES "${TWX_SST_OPCODES}")
  if(NOT "${SSTP_ONLY}" STREQUAL "")
    set(SSTP_OPCODES "${SSTP_ONLY}")
    foreach(OP IN LISTS SSTP_OPCODES)
      if(NOT OP IN_LIST TWX_SST_OPCODES)
        sstp_fail(SST_MANIFEST_INVALID "opcode ${OP} is not in the manifest")
      endif()
    endforeach()
  endif()
  sstp_validate_only("${SSTP_OPCODES}")

  sstp_guard_dest("${TWX_SST_DEST}" "${SSTP_PINNED_COMMIT}" SSTP_DEST_ABS)

  set(SSTP_LICENSE_PATH "${SSTP_DEST_ABS}/LICENSE")
  file(REMOVE "${SSTP_LICENSE_PATH}.part")
  file(DOWNLOAD "${SSTP_RAW}/${SSTP_PINNED_COMMIT}/LICENSE" "${SSTP_LICENSE_PATH}.part"
    TIMEOUT 600 INACTIVITY_TIMEOUT 60 TLS_VERIFY ON
    HTTPHEADER "User-Agent: ${SSTP_CLIENT}"
    EXPECTED_HASH SHA256=${TWX_SST_LICENSE_SHA256}
    STATUS SSTP_STATUS)
  list(GET SSTP_STATUS 0 SSTP_CODE)
  if(NOT SSTP_CODE EQUAL 0)
    file(REMOVE "${SSTP_LICENSE_PATH}.part")
    sstp_fail(SST_PROVISION_DOWNLOAD "LICENSE download or digest failed (${SSTP_STATUS})")
  endif()
  file(RENAME "${SSTP_LICENSE_PATH}.part" "${SSTP_LICENSE_PATH}")

  foreach(OP IN LISTS SSTP_OPCODES)
    set(SSTP_FILE "${SSTP_DEST_ABS}/${OP}.json")
    set(SSTP_PART "${SSTP_FILE}.part")
    file(REMOVE "${SSTP_PART}")
    file(DOWNLOAD "${SSTP_RAW}/${SSTP_PINNED_COMMIT}/6502/v1/${OP}.json" "${SSTP_PART}"
      TIMEOUT 600 INACTIVITY_TIMEOUT 60 TLS_VERIFY ON
      HTTPHEADER "User-Agent: ${SSTP_CLIENT}"
      EXPECTED_HASH SHA256=${TWX_SST_FULL_SHA256_${OP}}
      STATUS SSTP_STATUS)
    list(GET SSTP_STATUS 0 SSTP_CODE)
    if(NOT SSTP_CODE EQUAL 0)
      file(REMOVE "${SSTP_PART}")
      sstp_fail(SST_PROVISION_DOWNLOAD "${OP}.json download or digest failed (${SSTP_STATUS})")
    endif()
    file(SIZE "${SSTP_PART}" SSTP_GOT_SIZE)
    if(NOT SSTP_GOT_SIZE EQUAL TWX_SST_FULL_SIZE_${OP})
      file(REMOVE "${SSTP_PART}")
      sstp_fail(SST_PROVISION_SIZE "${OP}.json is ${SSTP_GOT_SIZE} bytes")
    endif()
    file(RENAME "${SSTP_PART}" "${SSTP_FILE}")
    message(STATUS "SST_FETCHED ${OP}.json")
  endforeach()
  message(STATUS "SST_FETCH_OK commit=${SSTP_PINNED_COMMIT}")
endif()
