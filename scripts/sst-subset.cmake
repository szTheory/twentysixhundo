# Generate the committed stratified subset from a provisioned full archive.
# On request only; the canonical check never runs this.
#
#   cmake -DTWX_SST_ARCHIVE=<provisioned dir> -DTWX_SST_MANIFEST_IN=<record manifest> \
#         -DTWX_SST_MANIFEST_OUT=<manifest.cmake> -DTWX_SST_VECTOR_OUT=<dir> \
#         -DTWX_SST_SUBSET_TOOL=<sst_subset executable> [-DTWX_SST_ONLY=ea] \
#         -P scripts/sst-subset.cmake
cmake_minimum_required(VERSION 3.21)

function(sstp_fail CODE DETAIL)
  message(FATAL_ERROR "${CODE}: ${DETAIL}")
endfunction()

foreach(REQUIRED IN ITEMS TWX_SST_ARCHIVE TWX_SST_MANIFEST_IN TWX_SST_MANIFEST_OUT
    TWX_SST_VECTOR_OUT TWX_SST_SUBSET_TOOL)
  if(NOT DEFINED ${REQUIRED} OR "${${REQUIRED}}" STREQUAL "")
    sstp_fail(SST_MANIFEST_INVALID "${REQUIRED} is required")
  endif()
endforeach()
foreach(PATH_VAR IN ITEMS TWX_SST_MANIFEST_IN TWX_SST_SUBSET_TOOL)
  if(NOT EXISTS "${${PATH_VAR}}" OR IS_DIRECTORY "${${PATH_VAR}}")
    sstp_fail(SST_MANIFEST_INVALID "${PATH_VAR} does not name a file")
  endif()
endforeach()
if(NOT IS_DIRECTORY "${TWX_SST_ARCHIVE}" OR IS_SYMLINK "${TWX_SST_ARCHIVE}")
  sstp_fail(SST_ARCHIVE_MISSING "archive directory is missing or a symlink")
endif()

include("${TWX_SST_MANIFEST_IN}")
if(NOT DEFINED TWX_SST_OPCODES OR "${TWX_SST_OPCODES}" STREQUAL "")
  sstp_fail(SST_MANIFEST_INVALID "manifest has no opcode list")
endif()
foreach(OP IN LISTS TWX_SST_OPCODES)
  if(NOT OP MATCHES "^[0-9a-f][0-9a-f]$")
    sstp_fail(SST_MANIFEST_INVALID "opcode element '${OP}' is not two lowercase hex digits")
  endif()
endforeach()
if(DEFINED TWX_SST_ONLY AND NOT "${TWX_SST_ONLY}" STREQUAL "")
  foreach(OP IN LISTS TWX_SST_ONLY)
    if(NOT OP MATCHES "^[0-9a-f][0-9a-f]$")
      sstp_fail(SST_MANIFEST_INVALID "opcode element '${OP}' is not two lowercase hex digits")
    endif()
  endforeach()
  set(SORTED_ONLY "${TWX_SST_ONLY}")
  set(SORTED_ALL "${TWX_SST_OPCODES}")
  list(SORT SORTED_ONLY)
  list(SORT SORTED_ALL)
  if(NOT SORTED_ONLY STREQUAL SORTED_ALL)
    sstp_fail(SST_MANIFEST_INVALID
      "TWX_SST_ONLY must equal the manifest opcode set when generating a subset")
  endif()
endif()

file(READ "${TWX_SST_MANIFEST_IN}" MANIFEST_TEXT)
set(WORK "${TWX_SST_ARCHIVE}/.twx-work")
file(MAKE_DIRECTORY "${WORK}" "${TWX_SST_VECTOR_OUT}")
set(OUT_TEXT "${MANIFEST_TEXT}")
string(APPEND OUT_TEXT "\n# Stratified subset recorded by scripts/sst-subset.cmake.\n")

foreach(OP IN LISTS TWX_SST_OPCODES)
  set(IN_FILE "${TWX_SST_ARCHIVE}/${OP}.json")
  if(NOT EXISTS "${IN_FILE}" OR IS_SYMLINK "${IN_FILE}" OR IS_DIRECTORY "${IN_FILE}")
    sstp_fail(SST_ARCHIVE_MISSING "${OP}.json is missing from the archive")
  endif()
  set(OUT_FILE "${TWX_SST_VECTOR_OUT}/${OP}.json")
  set(LINES_FILE "${WORK}/${OP}.lines")
  execute_process(
    COMMAND "${TWX_SST_SUBSET_TOOL}" select "${IN_FILE}" "${OUT_FILE}" "${LINES_FILE}"
    RESULT_VARIABLE RESULT ERROR_VARIABLE ERROR_TEXT TIMEOUT 120)
  if(NOT RESULT EQUAL 0)
    sstp_fail(SST_SUBSET_FAILED "select failed for ${OP}: ${ERROR_TEXT}")
  endif()
  execute_process(
    COMMAND "${TWX_SST_SUBSET_TOOL}" audit "${OUT_FILE}" "${OP}"
    RESULT_VARIABLE RESULT ERROR_VARIABLE ERROR_TEXT TIMEOUT 60)
  if(NOT RESULT EQUAL 0)
    sstp_fail(SST_SUBSET_FAILED "audit failed for ${OP}: ${ERROR_TEXT}")
  endif()
  file(STRINGS "${LINES_FILE}" LINE_NUMBERS)
  list(LENGTH LINE_NUMBERS LINE_COUNT)
  if(NOT LINE_COUNT EQUAL 32)
    sstp_fail(SST_SUBSET_FAILED "${OP} selected ${LINE_COUNT} lines")
  endif()
  string(JOIN "," LINE_TEXT ${LINE_NUMBERS})
  file(SIZE "${OUT_FILE}" SUBSET_BYTES)
  file(SHA256 "${OUT_FILE}" SUBSET_SHA256)
  string(APPEND OUT_TEXT
    "set(TWX_SST_SUBSET_BYTES_${OP} ${SUBSET_BYTES})\n"
    "set(TWX_SST_SUBSET_SHA256_${OP} \"${SUBSET_SHA256}\")\n"
    "set(TWX_SST_SUBSET_LINES_${OP} \"${LINE_TEXT}\")\n")
endforeach()

get_filename_component(OUT_DIR "${TWX_SST_MANIFEST_OUT}" DIRECTORY)
if(NOT "${OUT_DIR}" STREQUAL "")
  file(MAKE_DIRECTORY "${OUT_DIR}")
endif()
file(WRITE "${TWX_SST_MANIFEST_OUT}" "${OUT_TEXT}")
list(LENGTH TWX_SST_OPCODES OPCODE_COUNT)
message(STATUS "SST_SUBSET_OK opcodes=${OPCODE_COUNT}")
