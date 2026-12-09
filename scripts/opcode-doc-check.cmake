# Check that the documented opcode lists match the independent expected list.
#
#   cmake -DTWX_OPCODE_HEADER=<tests/oracle/sst_expected_opcodes.h> \
#         -DTWX_OPCODE_HARDWARE_DOC=<docs/hardware-timing.md> \
#         [-DTWX_OPCODE_API_DOC=<docs/native-api.md>] \
#         [-DTWX_OPCODE_PRINT=ON] \
#         [-DTWX_OPCODE_CONTROL=drop-supported|drop-refused|wrong-count] \
#         -P scripts/opcode-doc-check.cmake
#
# The expected lists are derived from the header's {0xNN, entries. The control
# variable mutates only the expected strings, so the real documents must then
# fail. Each failure is `CODE: detail` with the code first.
cmake_minimum_required(VERSION 3.21)

function(opdoc_fail CODE DETAIL)
  message(FATAL_ERROR "${CODE}: ${DETAIL}")
endfunction()

foreach(_need TWX_OPCODE_HEADER TWX_OPCODE_HARDWARE_DOC)
  if(NOT DEFINED ${_need} OR "${${_need}}" STREQUAL "")
    opdoc_fail(OPCODE_DOC_INPUT "${_need} is required")
  endif()
  if(NOT EXISTS "${${_need}}")
    opdoc_fail(OPCODE_DOC_INPUT "${_need} does not exist")
  endif()
endforeach()

file(READ "${TWX_OPCODE_HEADER}" _header)
string(REGEX MATCHALL "\\{0x[0-9a-fA-F][0-9a-fA-F]," _entries "${_header}")
set(_supported "")
foreach(_entry IN LISTS _entries)
  string(SUBSTRING "${_entry}" 3 2 _byte)
  string(TOLOWER "${_byte}" _byte)
  if(_byte IN_LIST _supported)
    opdoc_fail(OPCODE_DOC_COUNT "duplicate opcode byte ${_byte} in the expected list")
  endif()
  list(APPEND _supported "${_byte}")
endforeach()
list(LENGTH _supported _supported_count)
if(NOT _supported_count EQUAL 151)
  opdoc_fail(OPCODE_DOC_COUNT "expected list has ${_supported_count} entries, not 151")
endif()
list(SORT _supported)

set(_refused "")
foreach(_value RANGE 0 255)
  math(EXPR _hi "${_value} / 16")
  math(EXPR _lo "${_value} % 16")
  string(SUBSTRING "0123456789abcdef" ${_hi} 1 _h)
  string(SUBSTRING "0123456789abcdef" ${_lo} 1 _l)
  set(_byte "${_h}${_l}")
  if(NOT _byte IN_LIST _supported)
    list(APPEND _refused "${_byte}")
  endif()
endforeach()
list(LENGTH _refused _refused_count)
if(NOT _refused_count EQUAL 105)
  opdoc_fail(OPCODE_DOC_COUNT "complement has ${_refused_count} entries, not 105")
endif()

set(_claim_supported "${_supported_count}")
set(_claim_refused "${_refused_count}")
set(_exp_supported "${_supported}")
set(_exp_refused "${_refused}")
if(DEFINED TWX_OPCODE_CONTROL AND NOT "${TWX_OPCODE_CONTROL}" STREQUAL "")
  if("${TWX_OPCODE_CONTROL}" STREQUAL "drop-supported")
    list(REMOVE_AT _exp_supported 0)
  elseif("${TWX_OPCODE_CONTROL}" STREQUAL "drop-refused")
    list(REMOVE_AT _exp_refused 0)
  elseif("${TWX_OPCODE_CONTROL}" STREQUAL "wrong-count")
    set(_claim_supported 150)
  else()
    opdoc_fail(OPCODE_DOC_INPUT "unknown TWX_OPCODE_CONTROL ${TWX_OPCODE_CONTROL}")
  endif()
endif()

string(REPLACE ";" " " _supported_text "${_exp_supported}")
string(REPLACE ";" " " _refused_text "${_exp_refused}")
set(_supported_line "Supported documented opcode bytes (${_claim_supported}): ${_supported_text}")
set(_refused_line "Refused opcode bytes (${_claim_refused}): ${_refused_text}")

if(TWX_OPCODE_PRINT)
  message(STATUS "${_supported_line}")
  message(STATUS "${_refused_line}")
  return()
endif()

function(opdoc_check_private PATH)
  file(READ "${PATH}" _text)
  if(_text MATCHES "/Users/|/home/[a-z]|[A-Za-z]:\\\\Users")
    opdoc_fail(OPCODE_DOC_PRIVATE_PATH "${PATH} contains a home-directory style path")
  endif()
endfunction()

file(READ "${TWX_OPCODE_HARDWARE_DOC}" _hw)
opdoc_check_private("${TWX_OPCODE_HARDWARE_DOC}")
set(_hw_lines "\n${_hw}\n")
string(FIND "${_hw_lines}" "\n${_supported_line}\n" _at)
if(_at EQUAL -1)
  opdoc_fail(OPCODE_DOC_DRIFT "supported list in the hardware document differs from the expected list")
endif()
string(FIND "${_hw_lines}" "\n${_refused_line}\n" _at)
if(_at EQUAL -1)
  opdoc_fail(OPCODE_DOC_DRIFT "refused list in the hardware document differs from the expected list")
endif()

if(DEFINED TWX_OPCODE_API_DOC AND NOT "${TWX_OPCODE_API_DOC}" STREQUAL "")
  if(NOT EXISTS "${TWX_OPCODE_API_DOC}")
    opdoc_fail(OPCODE_DOC_INPUT "TWX_OPCODE_API_DOC does not exist")
  endif()
  opdoc_check_private("${TWX_OPCODE_API_DOC}")
  file(READ "${TWX_OPCODE_API_DOC}" _api)
  string(REGEX REPLACE "[ \t\r\n]+" " " _api "${_api}")
  foreach(_sentence
      "The CPU executes ${_claim_supported} documented NMOS opcode bytes"
      "refuses the other ${_claim_refused} opcode bytes"
      "TWX_STOP_UNSUPPORTED_EXECUTION"
      "$02")
    string(FIND "${_api}" "${_sentence}" _at)
    if(_at EQUAL -1)
      opdoc_fail(OPCODE_DOC_DRIFT "API document lacks: ${_sentence}")
    endif()
  endforeach()
endif()

message(STATUS "OPCODE_DOC_OK supported=${_supported_count} refused=${_refused_count}")
