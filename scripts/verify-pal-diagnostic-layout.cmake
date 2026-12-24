cmake_minimum_required(VERSION 3.21)

# Structural verifier for the project-authored PAL diagnostic image.
#   -DTWX_PAL_DIAG_IMAGE=<4096-byte image> -DTWX_PAL_DIAG_SYMBOLS=<DASM symbol file>
# or, for the mutation controls that cannot write arbitrary bytes from CMake,
#   -DTWX_PAL_DIAG_IMAGE_HEX=<text file holding the image as lowercase hex digits>
# Exactly one image form is given.
#
# Each check is independent of every other check except the first: a wrong size
# ends the run, because every later check reads fixed offsets. A failed check
# prints a line of the form "PAL_DIAGNOSTIC_LAYOUT: <kind> ..." and the script
# exits nonzero after every check has run. Image bytes are only read as hex text
# and compared; nothing from the image is ever evaluated.
# Kinds: size, vector, fill, color-table, vsync-widths, variant-table,
#        samples-table, region-markers, symbol.

# Image input: binary image or hex text, never both.
set(TWX_PAL_REQUIRED TWX_PAL_DIAG_SYMBOLS)
if(DEFINED TWX_PAL_DIAG_IMAGE AND NOT "${TWX_PAL_DIAG_IMAGE}" STREQUAL "")
  list(APPEND TWX_PAL_REQUIRED TWX_PAL_DIAG_IMAGE)
  set(TWX_PAL_FORM binary)
elseif(DEFINED TWX_PAL_DIAG_IMAGE_HEX AND NOT "${TWX_PAL_DIAG_IMAGE_HEX}" STREQUAL "")
  list(APPEND TWX_PAL_REQUIRED TWX_PAL_DIAG_IMAGE_HEX)
  set(TWX_PAL_FORM hex)
else()
  message(FATAL_ERROR "PAL_DIAGNOSTIC_LAYOUT_INPUT: TWX_PAL_DIAG_IMAGE or TWX_PAL_DIAG_IMAGE_HEX is required")
endif()
foreach(TWX_PAL_NAME IN LISTS TWX_PAL_REQUIRED)
  if(NOT DEFINED ${TWX_PAL_NAME} OR "${${TWX_PAL_NAME}}" STREQUAL "")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_LAYOUT_INPUT: ${TWX_PAL_NAME} is required")
  endif()
  if(NOT EXISTS "${${TWX_PAL_NAME}}" OR IS_DIRECTORY "${${TWX_PAL_NAME}}" OR
     IS_SYMLINK "${${TWX_PAL_NAME}}")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_LAYOUT_INPUT: ${TWX_PAL_NAME} is missing or not a regular file")
  endif()
endforeach()

# 1. size (bounds every later read; a wrong size ends the run)
if(TWX_PAL_FORM STREQUAL "binary")
  file(SIZE "${TWX_PAL_DIAG_IMAGE}" TWX_PAL_SIZE)
  if(NOT TWX_PAL_SIZE EQUAL 4096)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_LAYOUT: size expected 4096 bytes, got ${TWX_PAL_SIZE}")
  endif()
  file(READ "${TWX_PAL_DIAG_IMAGE}" TWX_PAL_HEX HEX)
else()
  file(SIZE "${TWX_PAL_DIAG_IMAGE_HEX}" TWX_PAL_TEXT_SIZE)
  if(TWX_PAL_TEXT_SIZE GREATER 16384)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_LAYOUT: size hex text of ${TWX_PAL_TEXT_SIZE} characters is oversized")
  endif()
  file(READ "${TWX_PAL_DIAG_IMAGE_HEX}" TWX_PAL_HEX)
  string(STRIP "${TWX_PAL_HEX}" TWX_PAL_HEX)
  string(LENGTH "${TWX_PAL_HEX}" TWX_PAL_TEXT_LENGTH)
  math(EXPR TWX_PAL_SIZE "${TWX_PAL_TEXT_LENGTH} / 2")
  if(NOT TWX_PAL_SIZE EQUAL 4096 OR NOT "${TWX_PAL_HEX}" MATCHES "^[0-9a-f]+$")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_LAYOUT: size expected 4096 bytes, got ${TWX_PAL_SIZE}")
  endif()
endif()
string(TOLOWER "${TWX_PAL_HEX}" TWX_PAL_HEX)
string(LENGTH "${TWX_PAL_HEX}" TWX_PAL_HEX_LENGTH)
if(NOT TWX_PAL_HEX_LENGTH EQUAL 8192)
  message(FATAL_ERROR "PAL_DIAGNOSTIC_LAYOUT: size image read returned ${TWX_PAL_HEX_LENGTH} hex digits")
endif()

# The symbol file is read with CR stripped: DASM writes CRLF on Windows.
file(READ "${TWX_PAL_DIAG_SYMBOLS}" TWX_PAL_SYMBOL_TEXT)
string(REPLACE "\r" "" TWX_PAL_SYMBOL_TEXT "${TWX_PAL_SYMBOL_TEXT}")
string(REPLACE "\n" ";" TWX_PAL_SYMBOL_LINES "${TWX_PAL_SYMBOL_TEXT}")
set(TWX_PAL_SYMBOL_NAMES "")
set(TWX_PAL_SYMBOL_ADDRESSES "")
foreach(TWX_PAL_LINE IN LISTS TWX_PAL_SYMBOL_LINES)
  if(TWX_PAL_LINE MATCHES "^([A-Za-z0-9_.]+) +([0-9a-fA-F]+)( |$)")
    list(APPEND TWX_PAL_SYMBOL_NAMES "${CMAKE_MATCH_1}")
    list(APPEND TWX_PAL_SYMBOL_ADDRESSES "${CMAKE_MATCH_2}")
  endif()
endforeach()

set(TWX_PAL_FAILURES "")
# Optional: the frozen expectations header. When given, the image's authored
# tables must equal the header's tables, so a header edited together with its own
# defines cannot pass while the image keeps the old values.
set(TWX_PAL_HEADER_TEXT "")
if(DEFINED TWX_PAL_DIAG_EXPECTATIONS AND NOT "${TWX_PAL_DIAG_EXPECTATIONS}" STREQUAL "")
  if(NOT EXISTS "${TWX_PAL_DIAG_EXPECTATIONS}" OR IS_DIRECTORY "${TWX_PAL_DIAG_EXPECTATIONS}" OR
     IS_SYMLINK "${TWX_PAL_DIAG_EXPECTATIONS}")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_LAYOUT_INPUT: TWX_PAL_DIAG_EXPECTATIONS is missing or not a regular file")
  endif()
  file(READ "${TWX_PAL_DIAG_EXPECTATIONS}" TWX_PAL_HEADER_TEXT)
endif()
function(twx_pal_fail KIND DETAIL)
  set(TWX_PAL_FAILURES "${TWX_PAL_FAILURES}PAL_DIAGNOSTIC_LAYOUT: ${KIND} ${DETAIL}\n"
    PARENT_SCOPE)
endfunction()

# Byte at an absolute image offset, as two lowercase hex digits.
function(twx_pal_byte OUT OFFSET)
  math(EXPR TWX_PAL_AT "${OFFSET} * 2")
  string(SUBSTRING "${TWX_PAL_HEX}" ${TWX_PAL_AT} 2 TWX_PAL_VALUE)
  set(${OUT} "${TWX_PAL_VALUE}" PARENT_SCOPE)
endfunction()

# A value as two lowercase hex digits.
function(twx_pal_hexbyte OUT VALUE)
  math(EXPR TWX_PAL_H "${VALUE}" OUTPUT_FORMAT HEXADECIMAL)
  string(REPLACE "0x" "" TWX_PAL_H "${TWX_PAL_H}")
  string(LENGTH "${TWX_PAL_H}" TWX_PAL_HLEN)
  if(TWX_PAL_HLEN EQUAL 1)
    set(TWX_PAL_H "0${TWX_PAL_H}")
  endif()
  string(TOLOWER "${TWX_PAL_H}" TWX_PAL_H)
  set(${OUT} "${TWX_PAL_H}" PARENT_SCOPE)
endfunction()

# Address of a named symbol, or empty when the symbol is absent.
function(twx_pal_symbol OUT NAME)
  set(TWX_PAL_IDX 0)
  set(TWX_PAL_FOUND "")
  foreach(TWX_PAL_CAND IN LISTS TWX_PAL_SYMBOL_NAMES)
    if(TWX_PAL_CAND STREQUAL "${NAME}")
      list(GET TWX_PAL_SYMBOL_ADDRESSES ${TWX_PAL_IDX} TWX_PAL_FOUND)
    endif()
    math(EXPR TWX_PAL_IDX "${TWX_PAL_IDX} + 1")
  endforeach()
  set(${OUT} "${TWX_PAL_FOUND}" PARENT_SCOPE)
endfunction()

# Image offset of a named symbol, or empty when the symbol is absent.
function(twx_pal_offset OUT NAME)
  twx_pal_symbol(TWX_PAL_ADDR "${NAME}")
  if("${TWX_PAL_ADDR}" STREQUAL "")
    set(${OUT} "" PARENT_SCOPE)
    return()
  endif()
  math(EXPR TWX_PAL_OFF "0x${TWX_PAL_ADDR} - 0xF000")
  set(${OUT} "${TWX_PAL_OFF}" PARENT_SCOPE)
endfunction()

# Parse the initializer of `static const <type> <NAME>[..] = { ... };` from the
# frozen expectations header into a list of integer values.
function(twx_pal_header_array TEXT NAME OUT)
  string(REGEX MATCH "${NAME}[^=]*=[ \t\r\n]*\\{([^}]*)\\}" _match "${TEXT}")
  if(_match STREQUAL "")
    set(${OUT} "" PARENT_SCOPE)
    return()
  endif()
  set(_body "${CMAKE_MATCH_1}")
  string(REPLACE "\n" " " _body "${_body}")
  string(REPLACE "\r" " " _body "${_body}")
  string(REPLACE "," ";" _items "${_body}")
  set(_values "")
  foreach(_item IN LISTS _items)
    string(STRIP "${_item}" _item)
    string(REGEX REPLACE "[uU]$" "" _item "${_item}")
    if(NOT _item STREQUAL "")
      list(APPEND _values "${_item}")
    endif()
  endforeach()
  set(${OUT} "${_values}" PARENT_SCOPE)
endfunction()

# A header table as the hex string the image should hold at its offset.
function(twx_pal_header_hex TEXT NAME WIDTH OUT)
  twx_pal_header_array("${TEXT}" "${NAME}" _values)
  set(_hex "")
  foreach(_v IN LISTS _values)
    if(WIDTH EQUAL 2)
      math(EXPR _lo "${_v} % 256")
      math(EXPR _hi "(${_v} / 256) % 256")
      twx_pal_hexbyte(_lohex ${_lo})
      twx_pal_hexbyte(_hihex ${_hi})
      string(APPEND _hex "${_lohex}${_hihex}")
    else()
      twx_pal_hexbyte(_bhex ${_v})
      string(APPEND _hex "${_bhex}")
    endif()
  endforeach()
  set(${OUT} "${_hex}" PARENT_SCOPE)
endfunction()

# Image bytes at an offset, as lowercase hex.
function(twx_pal_image_slice OFFSET LENGTH OUT)
  math(EXPR _at "${OFFSET} * 2")
  math(EXPR _n "${LENGTH} * 2")
  string(SUBSTRING "${TWX_PAL_HEX}" ${_at} ${_n} _slice)
  set(${OUT} "${_slice}" PARENT_SCOPE)
endfunction()

# Control mode: mutate the pinned image or symbol file one way per kind and
# require exactly that kind to fire. The subprocess re-runs this same script.
if(DEFINED TWX_PAL_DIAG_LAYOUT_CONTROL AND NOT "${TWX_PAL_DIAG_LAYOUT_CONTROL}" STREQUAL "")
  if(NOT TWX_PAL_DIAG_LAYOUT_CONTROL STREQUAL "all")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_LAYOUT_INPUT: unknown TWX_PAL_DIAG_LAYOUT_CONTROL=${TWX_PAL_DIAG_LAYOUT_CONTROL}")
  endif()
  if(NOT DEFINED TWX_PAL_DIAG_LAYOUT_WORK_DIR OR "${TWX_PAL_DIAG_LAYOUT_WORK_DIR}" STREQUAL "")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_LAYOUT_INPUT: TWX_PAL_DIAG_LAYOUT_WORK_DIR is required")
  endif()
  if(EXISTS "${TWX_PAL_DIAG_LAYOUT_WORK_DIR}" OR IS_SYMLINK "${TWX_PAL_DIAG_LAYOUT_WORK_DIR}")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_LAYOUT_INPUT: the control work directory must be new and uniquely owned")
  endif()
  if(NOT DEFINED TWX_PAL_DIAG_EXPECTATIONS OR "${TWX_PAL_DIAG_EXPECTATIONS}" STREQUAL "")
    message(FATAL_ERROR "PAL_DIAGNOSTIC_LAYOUT_INPUT: TWX_PAL_DIAG_EXPECTATIONS is required for the control suite")
  endif()
  file(MAKE_DIRECTORY "${TWX_PAL_DIAG_LAYOUT_WORK_DIR}")

  set(TWX_PAL_LAYOUT_WORK "${TWX_PAL_DIAG_LAYOUT_WORK_DIR}")
  set(TWX_PAL_LAYOUT_KINDS
    size vector fill color-table vsync-widths variant-table samples-table
    region-markers audio-schedule header-tables symbol)

  function(twx_pal_set_byte HEX OFFSET EXPECTED VALUE OUT)
    math(EXPR TWX_PAL_AT "${OFFSET} * 2")
    math(EXPR TWX_PAL_AFTER "${TWX_PAL_AT} + 2")
    string(LENGTH "${HEX}" TWX_PAL_LEN)
    math(EXPR TWX_PAL_REMAIN "${TWX_PAL_LEN} - ${TWX_PAL_AFTER}")
    string(SUBSTRING "${HEX}" 0 ${TWX_PAL_AT} TWX_PAL_PREFIX)
    string(SUBSTRING "${HEX}" ${TWX_PAL_AT} 2 TWX_PAL_ORIGINAL)
    string(SUBSTRING "${HEX}" ${TWX_PAL_AFTER} ${TWX_PAL_REMAIN} TWX_PAL_SUFFIX)
    if(NOT TWX_PAL_ORIGINAL STREQUAL EXPECTED OR TWX_PAL_ORIGINAL STREQUAL VALUE)
      message(FATAL_ERROR
        "PAL_DIAGNOSTIC_LAYOUT_CONTROL_VACUOUS: offset ${OFFSET} holds ${TWX_PAL_ORIGINAL}, expected ${EXPECTED} and a different replacement ${VALUE}")
    endif()
    set(${OUT} "${TWX_PAL_PREFIX}${VALUE}${TWX_PAL_SUFFIX}" PARENT_SCOPE)
  endfunction()

  # Runs the verifier on a hex image and a symbol file and requires exactly one
  # kind in the log. Any other kind, or an accepted image, is a vacuous control.
  function(twx_pal_expect_layout NAME KIND HEX SYMBOLS HEADER)
    set(TWX_PAL_CASE_DIR "${TWX_PAL_LAYOUT_WORK}/${NAME}")
    file(MAKE_DIRECTORY "${TWX_PAL_CASE_DIR}")
    file(WRITE "${TWX_PAL_CASE_DIR}/image.hex" "${HEX}")
    set(TWX_PAL_CASE_COMMAND "${CMAKE_COMMAND}"
      "-DTWX_PAL_DIAG_IMAGE_HEX=${TWX_PAL_CASE_DIR}/image.hex"
      "-DTWX_PAL_DIAG_SYMBOLS=${SYMBOLS}")
    if(NOT "${HEADER}" STREQUAL "")
      list(APPEND TWX_PAL_CASE_COMMAND "-DTWX_PAL_DIAG_EXPECTATIONS=${HEADER}")
    endif()
    list(APPEND TWX_PAL_CASE_COMMAND -P "${CMAKE_CURRENT_LIST_FILE}")
    execute_process(
      COMMAND ${TWX_PAL_CASE_COMMAND}
      TIMEOUT 60
      RESULT_VARIABLE TWX_PAL_CASE_RESULT
      OUTPUT_VARIABLE TWX_PAL_CASE_OUTPUT
      ERROR_VARIABLE TWX_PAL_CASE_ERROR)
    set(TWX_PAL_CASE_LOG "${TWX_PAL_CASE_OUTPUT}${TWX_PAL_CASE_ERROR}")
    if("${TWX_PAL_CASE_RESULT}" STREQUAL "0")
      message(FATAL_ERROR
        "PAL_DIAGNOSTIC_LAYOUT_CONTROL_VACUOUS: control ${NAME} was accepted: ${TWX_PAL_CASE_LOG}")
    endif()
    foreach(TWX_PAL_OTHER IN LISTS TWX_PAL_LAYOUT_KINDS)
      string(FIND "${TWX_PAL_CASE_LOG}" "PAL_DIAGNOSTIC_LAYOUT: ${TWX_PAL_OTHER} " TWX_PAL_POSITION)
      if(TWX_PAL_OTHER STREQUAL KIND AND TWX_PAL_POSITION EQUAL -1)
        message(FATAL_ERROR
          "PAL_DIAGNOSTIC_LAYOUT_CONTROL_VACUOUS: control ${NAME} did not print kind ${KIND}: ${TWX_PAL_CASE_LOG}")
      elseif(NOT TWX_PAL_OTHER STREQUAL KIND AND NOT TWX_PAL_POSITION EQUAL -1)
        message(FATAL_ERROR
          "PAL_DIAGNOSTIC_LAYOUT_CONTROL_VACUOUS: control ${NAME} expected only ${KIND} but also printed ${TWX_PAL_OTHER}: ${TWX_PAL_CASE_LOG}")
      endif()
    endforeach()
    message(STATUS "PAL_DIAGNOSTIC_LAYOUT_CONTROL_REJECTED: ${NAME} (${KIND})")
  endfunction()

  twx_pal_offset(TWX_PAL_CE CODE_END)
  twx_pal_offset(TWX_PAL_CT COLOR_TABLE)
  twx_pal_offset(TWX_PAL_VS VSYNC_WIDTHS)
  twx_pal_offset(TWX_PAL_FV FRAME_VARIANTS)
  twx_pal_offset(TWX_PAL_VSAMP VARIANT_SAMPLES)
  twx_pal_offset(TWX_PAL_RM REGION_MARKERS)
  twx_pal_offset(TWX_PAL_AS AUDIO_SCHEDULE)
  foreach(TWX_PAL_REQ IN ITEMS TWX_PAL_CE TWX_PAL_CT TWX_PAL_VS TWX_PAL_FV TWX_PAL_VSAMP TWX_PAL_RM TWX_PAL_AS)
    if("${${TWX_PAL_REQ}}" STREQUAL "")
      message(FATAL_ERROR "PAL_DIAGNOSTIC_LAYOUT_INPUT: the symbol file lacks a region needed by the controls")
    endif()
  endforeach()

  # size: truncate one byte.
  string(LENGTH "${TWX_PAL_HEX}" TWX_PAL_HEX_LEN)
  math(EXPR TWX_PAL_TRUNC_LEN "${TWX_PAL_HEX_LEN} - 2")
  string(SUBSTRING "${TWX_PAL_HEX}" 0 ${TWX_PAL_TRUNC_LEN} TWX_PAL_TRUNCATED)
  twx_pal_expect_layout(size size "${TWX_PAL_TRUNCATED}" "${TWX_PAL_DIAG_SYMBOLS}" "")

  # vector: one vector byte.
  twx_pal_set_byte("${TWX_PAL_HEX}" 4090 00 01 TWX_PAL_MUTATED)
  twx_pal_expect_layout(vector vector "${TWX_PAL_MUTATED}" "${TWX_PAL_DIAG_SYMBOLS}" "")

  # fill: the first fill byte after the code region.
  twx_pal_set_byte("${TWX_PAL_HEX}" ${TWX_PAL_CE} ea 00 TWX_PAL_MUTATED)
  twx_pal_expect_layout(fill fill "${TWX_PAL_MUTATED}" "${TWX_PAL_DIAG_SYMBOLS}" "")

  # color-table: the first colour entry.
  twx_pal_set_byte("${TWX_PAL_HEX}" ${TWX_PAL_CT} 00 ff TWX_PAL_MUTATED)
  twx_pal_expect_layout(color-table color-table "${TWX_PAL_MUTATED}" "${TWX_PAL_DIAG_SYMBOLS}" "")

  # vsync-widths: swap the first two widths.
  twx_pal_set_byte("${TWX_PAL_HEX}" ${TWX_PAL_VS} 01 02 TWX_PAL_SWAP)
  math(EXPR TWX_PAL_VS1 "${TWX_PAL_VS} + 1")
  twx_pal_set_byte("${TWX_PAL_SWAP}" ${TWX_PAL_VS1} 02 01 TWX_PAL_MUTATED)
  twx_pal_expect_layout(vsync-widths vsync-widths "${TWX_PAL_MUTATED}" "${TWX_PAL_DIAG_SYMBOLS}" "")

  # variant-table: one line count.
  twx_pal_set_byte("${TWX_PAL_HEX}" ${TWX_PAL_FV} 1c 1d TWX_PAL_MUTATED)
  twx_pal_expect_layout(variant-table variant-table "${TWX_PAL_MUTATED}" "${TWX_PAL_DIAG_SYMBOLS}" "")

  # samples-table: one sample count.
  twx_pal_set_byte("${TWX_PAL_HEX}" ${TWX_PAL_VSAMP} 6d 6e TWX_PAL_MUTATED)
  twx_pal_expect_layout(samples-table samples-table "${TWX_PAL_MUTATED}" "${TWX_PAL_DIAG_SYMBOLS}" "")

  # region-markers: duplicate the first marker into the second slot.
  math(EXPR TWX_PAL_RM1 "${TWX_PAL_RM} + 1")
  twx_pal_set_byte("${TWX_PAL_HEX}" ${TWX_PAL_RM1} 02 01 TWX_PAL_MUTATED)
  twx_pal_expect_layout(region-markers region-markers "${TWX_PAL_MUTATED}" "${TWX_PAL_DIAG_SYMBOLS}" "")

  # audio-schedule: the first authored schedule byte.
  twx_pal_set_byte("${TWX_PAL_HEX}" ${TWX_PAL_AS} 00 01 TWX_PAL_MUTATED)
  twx_pal_expect_layout(audio-schedule audio-schedule "${TWX_PAL_MUTATED}" "${TWX_PAL_DIAG_SYMBOLS}" "")

  # header-tables: a header table edited with its own define, image unchanged.
  file(READ "${TWX_PAL_DIAG_EXPECTATIONS}" TWX_PAL_HEADER_ORIGINAL)
  string(REPLACE "284u, 312u" "285u, 312u" TWX_PAL_HEADER_MUTATED "${TWX_PAL_HEADER_ORIGINAL}")
  if(TWX_PAL_HEADER_MUTATED STREQUAL TWX_PAL_HEADER_ORIGINAL)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_LAYOUT_CONTROL_VACUOUS: the line-count table row was not found")
  endif()
  set(TWX_PAL_HEADER_MUTATED_PATH "${TWX_PAL_LAYOUT_WORK}/header-mutated.h")
  file(WRITE "${TWX_PAL_HEADER_MUTATED_PATH}" "${TWX_PAL_HEADER_MUTATED}")
  twx_pal_expect_layout(header-tables header-tables "${TWX_PAL_HEX}" "${TWX_PAL_DIAG_SYMBOLS}" "${TWX_PAL_HEADER_MUTATED_PATH}")

  # symbol: move one checked symbol outside the image. Frame is a checked
  # interior label used by no other check, so only the symbol kind fires.
  set(TWX_PAL_MUTATED_SYMBOLS "${TWX_PAL_LAYOUT_WORK}/symbol/pal_diagnostic.sym")
  file(MAKE_DIRECTORY "${TWX_PAL_LAYOUT_WORK}/symbol")
  string(REGEX REPLACE "\nFrame[ ]+f011" "\nFrame 0011" TWX_PAL_SYM_MUTATED "${TWX_PAL_SYMBOL_TEXT}")
  if(TWX_PAL_SYM_MUTATED STREQUAL TWX_PAL_SYMBOL_TEXT)
    message(FATAL_ERROR "PAL_DIAGNOSTIC_LAYOUT_CONTROL_VACUOUS: the Frame symbol row was not found")
  endif()
  file(WRITE "${TWX_PAL_MUTATED_SYMBOLS}" "${TWX_PAL_SYM_MUTATED}")
  twx_pal_expect_layout(symbol symbol "${TWX_PAL_HEX}" "${TWX_PAL_MUTATED_SYMBOLS}" "${TWX_PAL_DIAG_EXPECTATIONS}")

  file(REMOVE_RECURSE "${TWX_PAL_DIAG_LAYOUT_WORK_DIR}")
  message(STATUS "PAL_DIAGNOSTIC_LAYOUT_CONTROLS_OK kinds=11")
  return()
endif()

# 2. vector: the NMI, reset and IRQ vectors point at the reset entry.
twx_pal_symbol(TWX_PAL_RESET Reset)
if(NOT "${TWX_PAL_RESET}" STREQUAL "")
  math(EXPR TWX_PAL_RESET_VALUE "0x${TWX_PAL_RESET}")
  math(EXPR TWX_PAL_RESET_LOW "${TWX_PAL_RESET_VALUE} % 256")
  math(EXPR TWX_PAL_RESET_HIGH "(${TWX_PAL_RESET_VALUE} / 256) % 256")
  twx_pal_hexbyte(TWX_PAL_RESET_LOW_HEX ${TWX_PAL_RESET_LOW})
  twx_pal_hexbyte(TWX_PAL_RESET_HIGH_HEX ${TWX_PAL_RESET_HIGH})
  foreach(TWX_PAL_VECTOR IN ITEMS 4090 4092 4094)
    twx_pal_byte(TWX_PAL_LO ${TWX_PAL_VECTOR})
    math(EXPR TWX_PAL_HI_AT "${TWX_PAL_VECTOR} + 1")
    twx_pal_byte(TWX_PAL_HI ${TWX_PAL_HI_AT})
    if(NOT TWX_PAL_LO STREQUAL TWX_PAL_RESET_LOW_HEX OR
       NOT TWX_PAL_HI STREQUAL TWX_PAL_RESET_HIGH_HEX)
      twx_pal_fail(vector "offset ${TWX_PAL_VECTOR} holds ${TWX_PAL_LO} ${TWX_PAL_HI}, expected ${TWX_PAL_RESET_LOW_HEX} ${TWX_PAL_RESET_HIGH_HEX}")
    endif()
  endforeach()
endif()

# 3. fill: every byte outside the symbol-derived region map is $EA.
set(TWX_PAL_INTERVALS "")
foreach(TWX_PAL_PAIR IN ITEMS
    "Reset:CODE_END" "COLOR_TABLE:COLOR_TABLE_END" "VSYNC_WIDTHS:VSYNC_WIDTHS_END"
    "FRAME_VARIANTS:FRAME_VARIANTS_END" "VARIANT_SAMPLES:VARIANT_SAMPLES_END"
    "AUDIO_SCHEDULE:AUDIO_SCHEDULE_END" "REGION_MARKERS:REGION_MARKERS_END")
  string(REPLACE ":" ";" TWX_PAL_PARTS "${TWX_PAL_PAIR}")
  list(GET TWX_PAL_PARTS 0 TWX_PAL_START_NAME)
  list(GET TWX_PAL_PARTS 1 TWX_PAL_END_NAME)
  twx_pal_offset(TWX_PAL_START "${TWX_PAL_START_NAME}")
  twx_pal_offset(TWX_PAL_END "${TWX_PAL_END_NAME}")
  if(NOT "${TWX_PAL_START}" STREQUAL "" AND NOT "${TWX_PAL_END}" STREQUAL "")
    list(APPEND TWX_PAL_INTERVALS "${TWX_PAL_START}:${TWX_PAL_END}")
  endif()
endforeach()
list(APPEND TWX_PAL_INTERVALS "4090:4096")
set(TWX_PAL_IV_A "")
set(TWX_PAL_IV_B "")
foreach(TWX_PAL_INTERVAL IN LISTS TWX_PAL_INTERVALS)
  string(REPLACE ":" ";" TWX_PAL_AB "${TWX_PAL_INTERVAL}")
  list(GET TWX_PAL_AB 0 TWX_PAL_A)
  list(GET TWX_PAL_AB 1 TWX_PAL_B)
  list(APPEND TWX_PAL_IV_A "${TWX_PAL_A}")
  list(APPEND TWX_PAL_IV_B "${TWX_PAL_B}")
endforeach()
# The byte at CODE_END is the first fill byte after the code region.
twx_pal_offset(TWX_PAL_CODE_END CODE_END)
if(NOT "${TWX_PAL_CODE_END}" STREQUAL "")
  twx_pal_byte(TWX_PAL_CODE_END_BYTE ${TWX_PAL_CODE_END})
  if(NOT TWX_PAL_CODE_END_BYTE STREQUAL "ea")
    twx_pal_fail(fill "the byte at CODE_END (offset ${TWX_PAL_CODE_END}) is ${TWX_PAL_CODE_END_BYTE}, expected ea")
  endif()
endif()
set(TWX_PAL_FILL_COUNT 0)
set(TWX_PAL_FILL_SAMPLE "")
foreach(TWX_PAL_OFFSET RANGE 0 4095)
  set(TWX_PAL_COVERED FALSE)
  set(TWX_PAL_IV_IDX 0)
  foreach(TWX_PAL_A IN LISTS TWX_PAL_IV_A)
    list(GET TWX_PAL_IV_B ${TWX_PAL_IV_IDX} TWX_PAL_B)
    if(TWX_PAL_OFFSET GREATER_EQUAL TWX_PAL_A AND TWX_PAL_OFFSET LESS TWX_PAL_B)
      set(TWX_PAL_COVERED TRUE)
    endif()
    math(EXPR TWX_PAL_IV_IDX "${TWX_PAL_IV_IDX} + 1")
  endforeach()
  if(NOT TWX_PAL_COVERED)
    twx_pal_byte(TWX_PAL_FILL_BYTE ${TWX_PAL_OFFSET})
    if(NOT TWX_PAL_FILL_BYTE STREQUAL "ea")
      math(EXPR TWX_PAL_FILL_COUNT "${TWX_PAL_FILL_COUNT} + 1")
      string(LENGTH "${TWX_PAL_FILL_SAMPLE}" TWX_PAL_SAMPLE_LEN)
      if(TWX_PAL_SAMPLE_LEN LESS 80)
        string(APPEND TWX_PAL_FILL_SAMPLE " ${TWX_PAL_OFFSET}:${TWX_PAL_FILL_BYTE}")
      endif()
    endif()
  endif()
endforeach()
if(TWX_PAL_FILL_COUNT GREATER 0)
  twx_pal_fail(fill "${TWX_PAL_FILL_COUNT} bytes outside the region map are not ea:${TWX_PAL_FILL_SAMPLE}")
endif()

# 4. color-table: 128 bytes, byte i equals i.
twx_pal_offset(TWX_PAL_CT COLOR_TABLE)
twx_pal_offset(TWX_PAL_CT_END COLOR_TABLE_END)
if(NOT "${TWX_PAL_CT}" STREQUAL "" AND NOT "${TWX_PAL_CT_END}" STREQUAL "")
  math(EXPR TWX_PAL_CT_LEN "${TWX_PAL_CT_END} - ${TWX_PAL_CT}")
  if(NOT TWX_PAL_CT_LEN EQUAL 128)
    twx_pal_fail(color-table "the colour table spans ${TWX_PAL_CT_LEN} bytes, expected 128")
  else()
    set(TWX_PAL_CT_BAD "")
    foreach(TWX_PAL_I RANGE 0 127)
      math(EXPR TWX_PAL_CT_AT "${TWX_PAL_CT} + ${TWX_PAL_I}")
      twx_pal_byte(TWX_PAL_CT_BYTE ${TWX_PAL_CT_AT})
      twx_pal_hexbyte(TWX_PAL_CT_EXPECTED ${TWX_PAL_I})
      if(NOT TWX_PAL_CT_BYTE STREQUAL TWX_PAL_CT_EXPECTED)
        set(TWX_PAL_CT_BAD "entry ${TWX_PAL_I} at offset ${TWX_PAL_CT_AT} holds ${TWX_PAL_CT_BYTE}, expected ${TWX_PAL_CT_EXPECTED}")
        break()
      endif()
    endforeach()
    if(NOT "${TWX_PAL_CT_BAD}" STREQUAL "")
      twx_pal_fail(color-table "${TWX_PAL_CT_BAD}")
    endif()
  endif()
endif()

# 5. vsync-widths: the four bytes are 1, 2, 3, 4.
twx_pal_offset(TWX_PAL_VS VSYNC_WIDTHS)
twx_pal_offset(TWX_PAL_VS_END VSYNC_WIDTHS_END)
if(NOT "${TWX_PAL_VS}" STREQUAL "" AND NOT "${TWX_PAL_VS_END}" STREQUAL "")
  math(EXPR TWX_PAL_VS_LEN "${TWX_PAL_VS_END} - ${TWX_PAL_VS}")
  if(NOT TWX_PAL_VS_LEN EQUAL 4)
    twx_pal_fail(vsync-widths "the width table spans ${TWX_PAL_VS_LEN} bytes, expected 4")
  else()
    set(TWX_PAL_VS_BAD "")
    foreach(TWX_PAL_I RANGE 0 3)
      math(EXPR TWX_PAL_VS_AT "${TWX_PAL_VS} + ${TWX_PAL_I}")
      twx_pal_byte(TWX_PAL_VS_BYTE ${TWX_PAL_VS_AT})
      math(EXPR TWX_PAL_VS_VALUE "${TWX_PAL_I} + 1")
      twx_pal_hexbyte(TWX_PAL_VS_EXPECTED ${TWX_PAL_VS_VALUE})
      if(NOT TWX_PAL_VS_BYTE STREQUAL TWX_PAL_VS_EXPECTED)
        set(TWX_PAL_VS_BAD "entry ${TWX_PAL_I} at offset ${TWX_PAL_VS_AT} holds ${TWX_PAL_VS_BYTE}, expected ${TWX_PAL_VS_EXPECTED}")
      endif()
    endforeach()
    if(NOT "${TWX_PAL_VS_BAD}" STREQUAL "")
      twx_pal_fail(vsync-widths "${TWX_PAL_VS_BAD}")
    endif()
  endif()
endif()

# 6. variant-table: the four line counts are 284, 312, 336 and 342.
twx_pal_offset(TWX_PAL_FV FRAME_VARIANTS)
twx_pal_offset(TWX_PAL_FV_END FRAME_VARIANTS_END)
if(NOT "${TWX_PAL_FV}" STREQUAL "" AND NOT "${TWX_PAL_FV_END}" STREQUAL "")
  math(EXPR TWX_PAL_FV_LEN "${TWX_PAL_FV_END} - ${TWX_PAL_FV}")
  if(NOT TWX_PAL_FV_LEN EQUAL 8)
    twx_pal_fail(variant-table "the variant table spans ${TWX_PAL_FV_LEN} bytes, expected 8")
  else()
    set(TWX_PAL_FV_BAD "")
    set(TWX_PAL_I 0)
    foreach(TWX_PAL_W IN ITEMS 284 312 336 342)
      math(EXPR TWX_PAL_FV_AT "${TWX_PAL_FV} + (${TWX_PAL_I} * 2)")
      twx_pal_byte(TWX_PAL_FV_LO ${TWX_PAL_FV_AT})
      math(EXPR TWX_PAL_FV_HI_AT "${TWX_PAL_FV_AT} + 1")
      twx_pal_byte(TWX_PAL_FV_HI ${TWX_PAL_FV_HI_AT})
      math(EXPR TWX_PAL_W_LO "${TWX_PAL_W} % 256")
      math(EXPR TWX_PAL_W_HI "(${TWX_PAL_W} / 256) % 256")
      twx_pal_hexbyte(TWX_PAL_W_LO_HEX ${TWX_PAL_W_LO})
      twx_pal_hexbyte(TWX_PAL_W_HI_HEX ${TWX_PAL_W_HI})
      if(NOT TWX_PAL_FV_LO STREQUAL TWX_PAL_W_LO_HEX OR NOT TWX_PAL_FV_HI STREQUAL TWX_PAL_W_HI_HEX)
        set(TWX_PAL_FV_BAD "entry ${TWX_PAL_I} at offset ${TWX_PAL_FV_AT} holds ${TWX_PAL_FV_LO} ${TWX_PAL_FV_HI}, expected ${TWX_PAL_W_LO_HEX} ${TWX_PAL_W_HI_HEX}")
      endif()
      math(EXPR TWX_PAL_I "${TWX_PAL_I} + 1")
    endforeach()
    if(NOT "${TWX_PAL_FV_BAD}" STREQUAL "")
      twx_pal_fail(variant-table "${TWX_PAL_FV_BAD}")
    endif()
  endif()
endif()

# 7. samples-table: the four counts are 877, 963, 1037 and 1056.
twx_pal_offset(TWX_PAL_VSAMP VARIANT_SAMPLES)
twx_pal_offset(TWX_PAL_VSAMP_END VARIANT_SAMPLES_END)
if(NOT "${TWX_PAL_VSAMP}" STREQUAL "" AND NOT "${TWX_PAL_VSAMP_END}" STREQUAL "")
  math(EXPR TWX_PAL_VSAMP_LEN "${TWX_PAL_VSAMP_END} - ${TWX_PAL_VSAMP}")
  if(NOT TWX_PAL_VSAMP_LEN EQUAL 8)
    twx_pal_fail(samples-table "the sample table spans ${TWX_PAL_VSAMP_LEN} bytes, expected 8")
  else()
    set(TWX_PAL_VSAMP_BAD "")
    set(TWX_PAL_I 0)
    foreach(TWX_PAL_W IN ITEMS 877 963 1037 1056)
      math(EXPR TWX_PAL_VSAMP_AT "${TWX_PAL_VSAMP} + (${TWX_PAL_I} * 2)")
      twx_pal_byte(TWX_PAL_VSAMP_LO ${TWX_PAL_VSAMP_AT})
      math(EXPR TWX_PAL_VSAMP_HI_AT "${TWX_PAL_VSAMP_AT} + 1")
      twx_pal_byte(TWX_PAL_VSAMP_HI ${TWX_PAL_VSAMP_HI_AT})
      math(EXPR TWX_PAL_W_LO "${TWX_PAL_W} % 256")
      math(EXPR TWX_PAL_W_HI "(${TWX_PAL_W} / 256) % 256")
      twx_pal_hexbyte(TWX_PAL_W_LO_HEX ${TWX_PAL_W_LO})
      twx_pal_hexbyte(TWX_PAL_W_HI_HEX ${TWX_PAL_W_HI})
      if(NOT TWX_PAL_VSAMP_LO STREQUAL TWX_PAL_W_LO_HEX OR NOT TWX_PAL_VSAMP_HI STREQUAL TWX_PAL_W_HI_HEX)
        set(TWX_PAL_VSAMP_BAD "entry ${TWX_PAL_I} at offset ${TWX_PAL_VSAMP_AT} holds ${TWX_PAL_VSAMP_LO} ${TWX_PAL_VSAMP_HI}, expected ${TWX_PAL_W_LO_HEX} ${TWX_PAL_W_HI_HEX}")
      endif()
      math(EXPR TWX_PAL_I "${TWX_PAL_I} + 1")
    endforeach()
    if(NOT "${TWX_PAL_VSAMP_BAD}" STREQUAL "")
      twx_pal_fail(samples-table "${TWX_PAL_VSAMP_BAD}")
    endif()
  endif()
endif()

# 8. region-markers: the four authored markers are exactly 1, 2, 3, 4.
twx_pal_offset(TWX_PAL_RM REGION_MARKERS)
twx_pal_offset(TWX_PAL_RM_END REGION_MARKERS_END)
if(NOT "${TWX_PAL_RM}" STREQUAL "" AND NOT "${TWX_PAL_RM_END}" STREQUAL "")
  math(EXPR TWX_PAL_RM_LEN "${TWX_PAL_RM_END} - ${TWX_PAL_RM}")
  if(NOT TWX_PAL_RM_LEN EQUAL 4)
    twx_pal_fail(region-markers "the marker table spans ${TWX_PAL_RM_LEN} bytes, expected 4")
  else()
    set(TWX_PAL_MARKS "")
    foreach(TWX_PAL_I RANGE 0 3)
      math(EXPR TWX_PAL_RM_AT "${TWX_PAL_RM} + ${TWX_PAL_I}")
      twx_pal_byte(TWX_PAL_MARK ${TWX_PAL_RM_AT})
      list(APPEND TWX_PAL_MARKS "${TWX_PAL_MARK}")
      if(TWX_PAL_RM_AT GREATER_EQUAL 4096)
        twx_pal_fail(region-markers "marker ${TWX_PAL_I} at offset ${TWX_PAL_RM_AT} is outside the image")
      endif()
    endforeach()
    set(TWX_PAL_MARKS_RAW "${TWX_PAL_MARKS}")
    list(LENGTH TWX_PAL_MARKS TWX_PAL_MARK_COUNT)
    list(REMOVE_DUPLICATES TWX_PAL_MARKS)
    list(LENGTH TWX_PAL_MARKS TWX_PAL_MARK_UNIQUE)
    if(NOT TWX_PAL_MARK_UNIQUE EQUAL TWX_PAL_MARK_COUNT)
      twx_pal_fail(region-markers "the four markers are not distinct")
    endif()
    if(NOT "${TWX_PAL_MARKS_RAW}" STREQUAL "01;02;03;04")
      twx_pal_fail(region-markers "the four markers are ${TWX_PAL_MARKS_RAW}, expected 01;02;03;04")
    endif()
  endif()
endif()

# 9. audio-schedule: the six authored schedule bytes.
twx_pal_offset(TWX_PAL_AS AUDIO_SCHEDULE)
twx_pal_offset(TWX_PAL_AS_END AUDIO_SCHEDULE_END)
if(NOT "${TWX_PAL_AS}" STREQUAL "" AND NOT "${TWX_PAL_AS_END}" STREQUAL "")
  math(EXPR TWX_PAL_AS_LEN "${TWX_PAL_AS_END} - ${TWX_PAL_AS}")
  if(NOT TWX_PAL_AS_LEN EQUAL 6)
    twx_pal_fail(audio-schedule "the audio schedule spans ${TWX_PAL_AS_LEN} bytes, expected 6")
  else()
    twx_pal_image_slice(${TWX_PAL_AS} 6 TWX_PAL_AS_SLICE)
    if(NOT TWX_PAL_AS_SLICE STREQUAL "00044c089800")
      twx_pal_fail(audio-schedule "the schedule is ${TWX_PAL_AS_SLICE}, expected 00044c089800")
    endif()
  endif()
endif()

# 10. header-tables: the frozen header's authored tables equal the image's
# tables, so a header edited together with its own defines cannot pass while the
# image keeps the old values.
if(NOT "${TWX_PAL_HEADER_TEXT}" STREQUAL "")
  foreach(TWX_PAL_HP IN ITEMS
      "twx_pal_diag_vsync_widths|${TWX_PAL_VS}|4|1"
      "twx_pal_diag_line_counts|${TWX_PAL_FV}|8|2"
      "twx_pal_diag_frame_samples|${TWX_PAL_VSAMP}|8|2"
      "twx_pal_diag_region_markers|${TWX_PAL_RM}|4|1"
      "twx_pal_diag_color_codes|${TWX_PAL_CT}|128|1")
    string(REPLACE "|" ";" TWX_PAL_HP_FIELDS "${TWX_PAL_HP}")
    list(GET TWX_PAL_HP_FIELDS 0 TWX_PAL_HP_NAME)
    list(GET TWX_PAL_HP_FIELDS 1 TWX_PAL_HP_OFFSET)
    list(GET TWX_PAL_HP_FIELDS 2 TWX_PAL_HP_BYTES)
    list(GET TWX_PAL_HP_FIELDS 3 TWX_PAL_HP_WIDTH)
    if("${TWX_PAL_HP_OFFSET}" STREQUAL "")
      continue()
    endif()
    twx_pal_header_hex("${TWX_PAL_HEADER_TEXT}" "${TWX_PAL_HP_NAME}"
      ${TWX_PAL_HP_WIDTH} TWX_PAL_HP_HEX)
    twx_pal_image_slice(${TWX_PAL_HP_OFFSET} ${TWX_PAL_HP_BYTES} TWX_PAL_HP_SLICE)
    if(NOT TWX_PAL_HP_HEX STREQUAL TWX_PAL_HP_SLICE)
      twx_pal_fail(header-tables "${TWX_PAL_HP_NAME} is ${TWX_PAL_HP_SLICE} in the image, expected ${TWX_PAL_HP_HEX} from the header")
    endif()
  endforeach()
endif()

# 11. symbol: every checked address is inside the image; Reset is $F000.
set(TWX_PAL_CHECKED_SYMBOLS
  Reset Frame CODE_END
  COLOR_TABLE COLOR_TABLE_END
  VSYNC_WIDTHS VSYNC_WIDTHS_END
  FRAME_VARIANTS FRAME_VARIANTS_END
  VARIANT_SAMPLES VARIANT_SAMPLES_END
  AUDIO_SCHEDULE AUDIO_SCHEDULE_END
  REGION_MARKERS REGION_MARKERS_END)
foreach(TWX_PAL_NAME IN LISTS TWX_PAL_CHECKED_SYMBOLS)
  twx_pal_symbol(TWX_PAL_SYMBOL_ADDRESS "${TWX_PAL_NAME}")
  if("${TWX_PAL_SYMBOL_ADDRESS}" STREQUAL "")
    twx_pal_fail(symbol "${TWX_PAL_NAME} is missing from the symbol file")
    continue()
  endif()
  math(EXPR TWX_PAL_SYMBOL_VALUE "0x${TWX_PAL_SYMBOL_ADDRESS}")
  if(TWX_PAL_SYMBOL_VALUE LESS 0xF000 OR TWX_PAL_SYMBOL_VALUE GREATER 0xFFFF)
    twx_pal_fail(symbol "${TWX_PAL_NAME} address ${TWX_PAL_SYMBOL_ADDRESS} is outside the image")
  endif()
endforeach()
twx_pal_symbol(TWX_PAL_RESET_ADDRESS Reset)
if(NOT TWX_PAL_RESET_ADDRESS STREQUAL "f000")
  twx_pal_fail(symbol "Reset is at '${TWX_PAL_RESET_ADDRESS}', expected f000")
endif()

if(NOT "${TWX_PAL_FAILURES}" STREQUAL "")
  message(FATAL_ERROR "${TWX_PAL_FAILURES}")
endif()
message(STATUS "PAL_DIAGNOSTIC_LAYOUT_OK: 4096 bytes, 11 checks")
