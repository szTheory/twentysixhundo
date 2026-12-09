cmake_minimum_required(VERSION 3.21)

# Structural verifier for the two-bank F8 game image.
#   -DTWX_F8GAME_IMAGE=<8192-byte image> -DTWX_F8GAME_SYMBOLS=<DASM symbol file>
# Each check is independent of every other check except the first: a wrong
# size ends the run, because the later checks read fixed offsets. A failed
# check prints a line of the form "F8GAME_LAYOUT: <kind> ..." and the script
# exits nonzero after every check has run. Image bytes are only read as hex
# text and compared; nothing from the image is ever evaluated.
# Kinds: size, vector, common, signature, stub, hotspot, filler, symbol.

# Image input: -DTWX_F8GAME_IMAGE=<binary image>, or, for the mutation controls
# that cannot write arbitrary bytes from CMake, -DTWX_F8GAME_IMAGE_HEX=<text
# file holding the image as lowercase hex digits>. Exactly one is given.
set(TWX_F8_REQUIRED TWX_F8GAME_SYMBOLS)
if(DEFINED TWX_F8GAME_IMAGE AND NOT "${TWX_F8GAME_IMAGE}" STREQUAL "")
  list(APPEND TWX_F8_REQUIRED TWX_F8GAME_IMAGE)
  set(TWX_F8_FORM binary)
elseif(DEFINED TWX_F8GAME_IMAGE_HEX AND NOT "${TWX_F8GAME_IMAGE_HEX}" STREQUAL "")
  list(APPEND TWX_F8_REQUIRED TWX_F8GAME_IMAGE_HEX)
  set(TWX_F8_FORM hex)
else()
  message(FATAL_ERROR "F8GAME_LAYOUT_INPUT: TWX_F8GAME_IMAGE or TWX_F8GAME_IMAGE_HEX is required")
endif()
foreach(TWX_F8_NAME IN LISTS TWX_F8_REQUIRED)
  if(NOT DEFINED ${TWX_F8_NAME} OR "${${TWX_F8_NAME}}" STREQUAL "")
    message(FATAL_ERROR "F8GAME_LAYOUT_INPUT: ${TWX_F8_NAME} is required")
  endif()
  if(NOT EXISTS "${${TWX_F8_NAME}}" OR IS_DIRECTORY "${${TWX_F8_NAME}}" OR
     IS_SYMLINK "${${TWX_F8_NAME}}")
    message(FATAL_ERROR "F8GAME_LAYOUT_INPUT: ${TWX_F8_NAME} is missing or not a regular file")
  endif()
endforeach()

set(TWX_F8_FAILURES "")
function(twx_f8_fail KIND DETAIL)
  set(TWX_F8_FAILURES "${TWX_F8_FAILURES}F8GAME_LAYOUT: ${KIND} ${DETAIL}\n"
    PARENT_SCOPE)
endfunction()

# 1. size (bounds every later read)
if(TWX_F8_FORM STREQUAL "binary")
  file(SIZE "${TWX_F8GAME_IMAGE}" TWX_F8_SIZE)
  if(NOT TWX_F8_SIZE EQUAL 8192)
    message(FATAL_ERROR "F8GAME_LAYOUT: size expected 8192 bytes, got ${TWX_F8_SIZE}")
  endif()
  file(READ "${TWX_F8GAME_IMAGE}" TWX_F8_HEX HEX)
else()
  file(SIZE "${TWX_F8GAME_IMAGE_HEX}" TWX_F8_TEXT_SIZE)
  if(TWX_F8_TEXT_SIZE GREATER 32768)
    message(FATAL_ERROR "F8GAME_LAYOUT: size hex text of ${TWX_F8_TEXT_SIZE} characters is oversized")
  endif()
  file(READ "${TWX_F8GAME_IMAGE_HEX}" TWX_F8_HEX)
  string(STRIP "${TWX_F8_HEX}" TWX_F8_HEX)
  string(LENGTH "${TWX_F8_HEX}" TWX_F8_TEXT_LENGTH)
  math(EXPR TWX_F8_SIZE "${TWX_F8_TEXT_LENGTH} / 2")
  if(NOT TWX_F8_SIZE EQUAL 8192 OR NOT "${TWX_F8_HEX}" MATCHES "^[0-9a-f]+$")
    message(FATAL_ERROR "F8GAME_LAYOUT: size expected 8192 bytes, got ${TWX_F8_SIZE}")
  endif()
endif()
string(LENGTH "${TWX_F8_HEX}" TWX_F8_HEX_LENGTH)
if(NOT TWX_F8_HEX_LENGTH EQUAL 16384)
  message(FATAL_ERROR "F8GAME_LAYOUT: size image read returned ${TWX_F8_HEX_LENGTH} hex digits")
endif()

# Byte at an absolute image offset, as two lowercase hex digits.
function(twx_f8_byte OUT OFFSET)
  math(EXPR TWX_F8_AT "${OFFSET} * 2")
  string(SUBSTRING "${TWX_F8_HEX}" ${TWX_F8_AT} 2 TWX_F8_VALUE)
  set(${OUT} "${TWX_F8_VALUE}" PARENT_SCOPE)
endfunction()

# 2. vector: the NMI, reset and IRQ vectors in each bank point to $F000 (00 F0,
# little endian) at bank offsets 0xFFA, 0xFFC and 0xFFE.
foreach(TWX_F8_BANK IN ITEMS 0 1)
  math(EXPR TWX_F8_BASE "${TWX_F8_BANK} * 4096")
  foreach(TWX_F8_VECTOR IN ITEMS 4090 4092 4094)
    math(EXPR TWX_F8_LOW_AT "${TWX_F8_BASE} + ${TWX_F8_VECTOR}")
    math(EXPR TWX_F8_HIGH_AT "${TWX_F8_LOW_AT} + 1")
    twx_f8_byte(TWX_F8_LOW ${TWX_F8_LOW_AT})
    twx_f8_byte(TWX_F8_HIGH ${TWX_F8_HIGH_AT})
    if(NOT TWX_F8_LOW STREQUAL "00" OR NOT TWX_F8_HIGH STREQUAL "f0")
      twx_f8_fail(vector "bank ${TWX_F8_BANK} offset ${TWX_F8_VECTOR} holds ${TWX_F8_LOW} ${TWX_F8_HIGH}, expected 00 f0")
    endif()
  endforeach()
endforeach()

# 3. common: bytes 0..255 of the two banks are identical.
string(SUBSTRING "${TWX_F8_HEX}" 0 512 TWX_F8_COMMON_0)
string(SUBSTRING "${TWX_F8_HEX}" 8192 512 TWX_F8_COMMON_1)
if(NOT TWX_F8_COMMON_0 STREQUAL TWX_F8_COMMON_1)
  twx_f8_fail(common "bytes 0..255 differ between bank 0 and bank 1")
endif()

# 4. signature: bank offset 0xFF7 holds B0 in bank 0 and B1 in bank 1.
twx_f8_byte(TWX_F8_SIG0 4087)
twx_f8_byte(TWX_F8_SIG1 8183)
if(NOT TWX_F8_SIG0 STREQUAL "b0" OR NOT TWX_F8_SIG1 STREQUAL "b1")
  twx_f8_fail(signature "bank signatures are ${TWX_F8_SIG0} and ${TWX_F8_SIG1}, expected b0 and b1")
endif()

# 5. stub: each entry that lives in one bank is a single RTS (0x60) in the
# other bank, and the real entries hold neither RTS nor the filler byte.
# Bank 1 offset 0x100 and bank 0 offsets 0x200 and 0x300 are stubs; bank 0
# offset 0x100 and bank 1 offsets 0x200 and 0x300 are the real entries.
foreach(TWX_F8_STUB IN ITEMS 4352 512 768)
  twx_f8_byte(TWX_F8_VALUE ${TWX_F8_STUB})
  if(NOT TWX_F8_VALUE STREQUAL "60")
    twx_f8_fail(stub "image offset ${TWX_F8_STUB} holds ${TWX_F8_VALUE}, expected the 60 stub")
  endif()
endforeach()
foreach(TWX_F8_ENTRY IN ITEMS 256 4608 4864)
  twx_f8_byte(TWX_F8_VALUE ${TWX_F8_ENTRY})
  if(TWX_F8_VALUE STREQUAL "60" OR TWX_F8_VALUE STREQUAL "ea")
    twx_f8_fail(stub "entry at image offset ${TWX_F8_ENTRY} holds ${TWX_F8_VALUE}, expected real code")
  endif()
endforeach()

# 6. hotspot: AD F8 1F and AD F9 1F occur only at the five recorded load sites
# of each bank. The recorded value is the operand low byte offset and byte.
set(TWX_F8_EXPECTED_SITES "81:f9,a1:f8,a7:f9,c1:f9,c7:f8")
foreach(TWX_F8_BANK IN ITEMS 0 1)
  math(EXPR TWX_F8_BASE "${TWX_F8_BANK} * 4096")
  set(TWX_F8_FOUND "")
  foreach(TWX_F8_I RANGE 0 4093)
    math(EXPR TWX_F8_AT "(${TWX_F8_BASE} + ${TWX_F8_I}) * 2")
    string(SUBSTRING "${TWX_F8_HEX}" ${TWX_F8_AT} 6 TWX_F8_TRIPLE)
    if(TWX_F8_TRIPLE STREQUAL "adf81f" OR TWX_F8_TRIPLE STREQUAL "adf91f")
      math(EXPR TWX_F8_OPERAND "${TWX_F8_I} + 1")
      string(SUBSTRING "${TWX_F8_TRIPLE}" 2 2 TWX_F8_LOW)
      math(EXPR TWX_F8_OPERAND_HEX "${TWX_F8_OPERAND}" OUTPUT_FORMAT HEXADECIMAL)
      string(REPLACE "0x" "" TWX_F8_OPERAND_HEX "${TWX_F8_OPERAND_HEX}")
      string(TOLOWER "${TWX_F8_OPERAND_HEX}" TWX_F8_OPERAND_HEX)
      if(NOT "${TWX_F8_FOUND}" STREQUAL "")
        string(APPEND TWX_F8_FOUND ",")
      endif()
      string(APPEND TWX_F8_FOUND "${TWX_F8_OPERAND_HEX}:${TWX_F8_LOW}")
    endif()
  endforeach()
  if(NOT TWX_F8_FOUND STREQUAL TWX_F8_EXPECTED_SITES)
    twx_f8_fail(hotspot "bank ${TWX_F8_BANK} hotspot loads are [${TWX_F8_FOUND}], expected [${TWX_F8_EXPECTED_SITES}]")
  endif()
endforeach()

# 7. filler: the hotspot bytes at 0xFF8 and 0xFF9 of each bank are $EA.
foreach(TWX_F8_FILL IN ITEMS 4088 4089 8184 8185)
  twx_f8_byte(TWX_F8_VALUE ${TWX_F8_FILL})
  if(NOT TWX_F8_VALUE STREQUAL "ea")
    twx_f8_fail(filler "image offset ${TWX_F8_FILL} holds ${TWX_F8_VALUE}, expected ea")
  endif()
endforeach()

# 8. symbol: exact field matching on the DASM symbol list (name, then address).
set(TWX_F8_SYMBOL_EXPECTED
  "Reset:f000" "Frame:f040" "CallKernel:f080" "CallLogic:f0a0"
  "CallPick:f0c0" "Logic:f100" "Kernel:f200" "PickTarget:f300")
file(STRINGS "${TWX_F8GAME_SYMBOLS}" TWX_F8_SYMBOL_LINES LIMIT_COUNT 4096)
set(TWX_F8_SYMBOL_NAMES "")
set(TWX_F8_SYMBOL_ADDRESSES "")
foreach(TWX_F8_LINE IN LISTS TWX_F8_SYMBOL_LINES)
  if(TWX_F8_LINE MATCHES "^([A-Za-z0-9_.]+) +([0-9a-f]+)( |$)")
    list(APPEND TWX_F8_SYMBOL_NAMES "${CMAKE_MATCH_1}")
    list(APPEND TWX_F8_SYMBOL_ADDRESSES "${CMAKE_MATCH_2}")
  endif()
endforeach()
foreach(TWX_F8_PAIR IN LISTS TWX_F8_SYMBOL_EXPECTED)
  string(REPLACE ":" ";" TWX_F8_PARTS "${TWX_F8_PAIR}")
  list(GET TWX_F8_PARTS 0 TWX_F8_NAME)
  list(GET TWX_F8_PARTS 1 TWX_F8_ADDRESS)
  set(TWX_F8_ACTUAL "")
  set(TWX_F8_INDEX 0)
  foreach(TWX_F8_CANDIDATE IN LISTS TWX_F8_SYMBOL_NAMES)
    if(TWX_F8_CANDIDATE STREQUAL TWX_F8_NAME)
      list(GET TWX_F8_SYMBOL_ADDRESSES ${TWX_F8_INDEX} TWX_F8_ACTUAL)
    endif()
    math(EXPR TWX_F8_INDEX "${TWX_F8_INDEX} + 1")
  endforeach()
  if(NOT TWX_F8_ACTUAL STREQUAL TWX_F8_ADDRESS)
    twx_f8_fail(symbol "${TWX_F8_NAME} is at '${TWX_F8_ACTUAL}', expected ${TWX_F8_ADDRESS}")
  endif()
endforeach()

if(NOT "${TWX_F8_FAILURES}" STREQUAL "")
  message(FATAL_ERROR "${TWX_F8_FAILURES}")
endif()
message(STATUS "F8GAME_LAYOUT_OK: 8192 bytes, 2 banks, 8 checks")
