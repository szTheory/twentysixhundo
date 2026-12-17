# Check that the documented 128-entry palette matches the independent header.
#
#   cmake -DTWX_PALETTE_HEADER=<tests/fixtures/palette_expectations.h> \
#         -DTWX_PALETTE_DOC=<docs/video-presentation.md> \
#         [-DTWX_PALETTE_CONTROL=drop-entry|wrong-count|mutate-rgb] \
#         -P scripts/palette-doc-check.cmake
#
# The expected entries are derived from the header's {code, 0xrrggbb} rows. The
# control variable mutates only the expected side, so the real document must
# then fail. Each failure is `CODE: detail` with the code first.
cmake_minimum_required(VERSION 3.21)

function(palette_doc_fail CODE DETAIL)
  message(FATAL_ERROR "${CODE}: ${DETAIL}")
endfunction()

foreach(_need TWX_PALETTE_HEADER TWX_PALETTE_DOC)
  if(NOT DEFINED ${_need} OR "${${_need}}" STREQUAL "")
    palette_doc_fail(PALETTE_DOC_INPUT "${_need} is required")
  endif()
  if(NOT EXISTS "${${_need}}")
    palette_doc_fail(PALETTE_DOC_INPUT "${_need} does not exist")
  endif()
endforeach()

file(READ "${TWX_PALETTE_HEADER}" _header)
string(REGEX MATCHALL
  "\\{[ \t]*[0-9]+u?[ \t]*,[ \t]*0x[0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F]u?[ \t]*\\}"
  _entries "${_header}")
list(LENGTH _entries _entry_count)
if(NOT _entry_count EQUAL 128)
  palette_doc_fail(PALETTE_DOC_COUNT
    "expected header has ${_entry_count} entries, not 128")
endif()

set(_codes "")
set(_expected_lines "")
foreach(_entry IN LISTS _entries)
  string(REGEX REPLACE
    "^\\{[ \t]*([0-9]+)u?[ \t]*,[ \t]*0x([0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F][0-9a-fA-F])u?[ \t]*\\}$"
    "\\1;\\2" _fields "${_entry}")
  list(LENGTH _fields _field_count)
  if(NOT _field_count EQUAL 2)
    palette_doc_fail(PALETTE_DOC_INPUT "malformed expected entry ${_entry}")
  endif()
  list(GET _fields 0 _code)
  list(GET _fields 1 _rgb)
  string(TOLOWER "${_rgb}" _rgb)
  string(SUBSTRING "${_rgb}" 2 6 _rgb)
  if(_code IN_LIST _codes)
    palette_doc_fail(PALETTE_DOC_COUNT
      "duplicate code ${_code} in the expected header")
  endif()
  list(APPEND _codes "${_code}")
  math(EXPR _hue "${_code} / 8")
  math(EXPR _luma "${_code} % 8")
  set(_code3 "${_code}")
  if(_code LESS 10)
    set(_code3 "00${_code}")
  elseif(_code LESS 100)
    set(_code3 "0${_code}")
  endif()
  set(_hue2 "${_hue}")
  if(_hue LESS 10)
    set(_hue2 "0${_hue}")
  endif()
  list(APPEND _expected_lines
    "code ${_code3} hue ${_hue2} luma ${_luma} rgb ${_rgb}")
endforeach()
list(LENGTH _expected_lines _expected_count)
set(_claim_count "${_expected_count}")

if(DEFINED TWX_PALETTE_CONTROL AND NOT "${TWX_PALETTE_CONTROL}" STREQUAL "")
  if("${TWX_PALETTE_CONTROL}" STREQUAL "drop-entry")
    list(REMOVE_AT _expected_lines 64)
  elseif("${TWX_PALETTE_CONTROL}" STREQUAL "wrong-count")
    math(EXPR _claim_count "${_claim_count} - 1")
  elseif("${TWX_PALETTE_CONTROL}" STREQUAL "mutate-rgb")
    list(GET _expected_lines 42 _line42)
    string(REGEX REPLACE "rgb [0-9a-f]+" "rgb 000001" _line42 "${_line42}")
    list(REMOVE_AT _expected_lines 42)
    list(INSERT _expected_lines 42 "${_line42}")
  else()
    palette_doc_fail(PALETTE_DOC_INPUT
      "unknown TWX_PALETTE_CONTROL ${TWX_PALETTE_CONTROL}")
  endif()
endif()

file(READ "${TWX_PALETTE_DOC}" _doc)
if(_doc MATCHES "/Users/|/private/|/home/[^ /]+|[A-Za-z]:\\\\Users")
  palette_doc_fail(PALETTE_DOC_PRIVATE_PATH
    "${TWX_PALETTE_DOC} contains a private machine path")
endif()
string(FIND "${_doc}" ".planning/" _planning_at)
if(NOT _planning_at EQUAL -1)
  palette_doc_fail(PALETTE_DOC_PRIVATE_PATH
    "${TWX_PALETTE_DOC} names a planning-directory locator")
endif()

# The documented table must contain the expected canonical block verbatim. A
# dropped middle entry breaks contiguity, so the control fails closed.
string(REPLACE ";" "\n" _expected_block "${_expected_lines}")
set(_doc_lines "\n${_doc}\n")
string(FIND "${_doc_lines}" "\n${_expected_block}\n" _block_at)
if(_block_at EQUAL -1)
  palette_doc_fail(PALETTE_DOC_DRIFT
    "documented palette block differs from the expected header")
endif()

string(REGEX MATCHALL
  "code [0-9][0-9][0-9] hue [0-9][0-9] luma [0-9] rgb [0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]"
  _doc_entries "${_doc}")
list(LENGTH _doc_entries _doc_count)
if(NOT _doc_count EQUAL _claim_count)
  palette_doc_fail(PALETTE_DOC_COUNT
    "documented table has ${_doc_count} entries, not ${_claim_count}")
endif()

message(STATUS "PALETTE_DOC_OK entries=128")
