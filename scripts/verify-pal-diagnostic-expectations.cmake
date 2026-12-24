cmake_minimum_required(VERSION 3.21)

# Structural and arithmetic verifier for the frozen PAL diagnostic contract.
#
#   cmake -DTWX_PAL_DIAG_EXPECTATIONS=<pal_diagnostic_expectations.h> \
#         [-DTWX_PAL_DIAG_EXPECTATIONS_CONTROL=forbidden-literal|geometry|absolute|all] \
#         [-DTWX_PAL_DIAG_EXPECTATIONS_WORK_DIR=<scratch directory>] \
#         -P scripts/verify-pal-diagnostic-expectations.cmake
#
# The verifier runs before any guest source exists. It parses the header's
# numeric defines and authored tables, recomputes every identity by integer
# arithmetic, pins the absolute PAL values (so a self-consistent but wrong
# partition cannot pass), and refuses an NTSC literal that a PAL contract must
# not carry. Each failure is `CODE: detail` with the code first and no private
# path.
#
# A control writes one temporary copy of the header under the work directory
# with a forbidden literal injected, one geometry value mutated, or one absolute
# value mutated (with a compensating value so the sum identities still hold),
# and requires the real checks to refuse it. A control that still passes is
# reported as vacuous. `all` runs seven literal controls, one geometry control
# and one absolute-value control.

function(pal_expect_fail CODE DETAIL)
  message(FATAL_ERROR "${CODE}: ${DETAIL}")
endfunction()

# Extract `#define TWX_PAL_DIAG_<NAME> <digits>u` into <NAME>. A missing define
# records its family and marks the family set incomplete so later arithmetic is
# skipped instead of reporting a cascade of empty-operand errors.
macro(pal_expect_number NAME FAMILY)
  string(REGEX MATCH
    "#define[ \t]+TWX_PAL_DIAG_${NAME}[ \t]+([0-9]+)u" _pal_match "${_pal_text}")
  if(_pal_match STREQUAL "")
    list(APPEND _pal_failures "${FAMILY}: TWX_PAL_DIAG_${NAME} is missing")
    set(_pal_complete FALSE)
    set(${NAME} 0)
  else()
    set(${NAME} "${CMAKE_MATCH_1}")
  endif()
endmacro()

# Compare an integer expression to an expected literal, when every operand was
# found. The expression is written in CMake's math(EXPR) syntax.
macro(pal_expect_equal EXPR EXPECTED CODE)
  if(_pal_complete)
    math(EXPR _pal_got "${EXPR}")
    if(NOT _pal_got EQUAL "${EXPECTED}")
      list(APPEND _pal_failures
        "${CODE}: ${EXPR} is ${_pal_got}, expected ${EXPECTED}")
    endif()
  endif()
endmacro()

# Parse the initializer of `static const <type> <NAME>[..] = { ... };` into a
# list of integer values. A missing table returns an empty list.
function(pal_expect_array TEXT NAME OUT)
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

# Compare one authored table against an expected list, appending one failure per
# mismatch. A wrong length is reported once and the values are not compared.
function(pal_expect_table TEXT NAME EXPECTED CODE OUT)
  set(_failures "")
  pal_expect_array("${TEXT}" "${NAME}" _values)
  list(LENGTH _values _length)
  list(LENGTH EXPECTED _expected_length)
  if(NOT _length EQUAL _expected_length)
    list(APPEND _failures
      "${CODE}: ${NAME} has ${_length} entries, expected ${_expected_length}")
  else()
    set(_index 0)
    foreach(_want IN LISTS EXPECTED)
      list(GET _values ${_index} _got)
      if(NOT _got EQUAL _want)
        list(APPEND _failures
          "${CODE}: ${NAME} entry ${_index} is ${_got}, expected ${_want}")
      endif()
      math(EXPR _index "${_index} + 1")
    endforeach()
  endif()
  set(${OUT} "${_failures}" PARENT_SCOPE)
endfunction()

set(PAL_EXPECT_FORBIDDEN
  "192" "presentation.h" "59736" "3579545" "39375000" "15625" "59.922")

function(pal_expect_scan TEXT OUT)
  set(_hits "")
  foreach(_literal IN LISTS PAL_EXPECT_FORBIDDEN)
    string(FIND "${TEXT}" "${_literal}" _at)
    if(NOT _at EQUAL -1)
      list(APPEND _hits "${_literal}")
    endif()
  endforeach()
  set(${OUT} "${_hits}" PARENT_SCOPE)
endfunction()

# Recompute every family from the parsed defines and tables. Returns a list of
# `CODE: detail` failures; the caller decides whether they are fatal.
function(pal_expect_families TEXT OUT)
  set(_pal_text "${TEXT}")
  set(_pal_failures "")
  set(_pal_complete TRUE)

  # Geometry.
  pal_expect_number(FRAME_LINES PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_number(VSYNC_LINES PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_number(VBLANK_LINES PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_number(VISIBLE_LINES PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_number(OVERSCAN_LINES PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_number(LINE_CLOCKS PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_number(FRAME_CLOCKS PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_number(HBLANK_CLOCKS PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_number(PICTURE_CLOCKS PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_number(CPU_CLOCK PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_number(INPUT_SAMPLES_PER_LINE PAL_DIAGNOSTIC_EXPECTATIONS_INPUT)
  pal_expect_number(INPUT_SAMPLES_PER_FRAME PAL_DIAGNOSTIC_EXPECTATIONS_INPUT)
  pal_expect_equal("${VSYNC_LINES} + ${VBLANK_LINES} + ${VISIBLE_LINES} + ${OVERSCAN_LINES}"
    "${FRAME_LINES}" PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_equal("${LINE_CLOCKS} * ${FRAME_LINES}"
    "${FRAME_CLOCKS}" PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_equal("${HBLANK_CLOCKS} + ${PICTURE_CLOCKS}"
    "${LINE_CLOCKS}" PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_equal("${INPUT_SAMPLES_PER_LINE} * ${VISIBLE_LINES}"
    "${INPUT_SAMPLES_PER_FRAME}" PAL_DIAGNOSTIC_EXPECTATIONS_INPUT)
  # Absolute PAL values. The sum identities above admit a self-consistent but
  # wrong partition (for example 4/44/228/36, or a 60/168 line split), so the
  # authored values are pinned directly as well.
  pal_expect_equal("${FRAME_LINES}" "312" PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_equal("${VSYNC_LINES}" "3" PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_equal("${VBLANK_LINES}" "45" PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_equal("${VISIBLE_LINES}" "228" PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_equal("${OVERSCAN_LINES}" "36" PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_equal("${LINE_CLOCKS}" "228" PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_equal("${HBLANK_CLOCKS}" "68" PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_equal("${PICTURE_CLOCKS}" "160" PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)
  pal_expect_equal("${CPU_CLOCK}" "1182298" PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY)

  # Sweep and no-sync bound.
  pal_expect_number(SWEEP_MIN_LINES PAL_DIAGNOSTIC_EXPECTATIONS_SWEEP)
  pal_expect_number(SWEEP_MAX_LINES PAL_DIAGNOSTIC_EXPECTATIONS_SWEEP)
  pal_expect_number(NO_SYNC_BOUND_LINES PAL_DIAGNOSTIC_EXPECTATIONS_SWEEP)
  pal_expect_number(NO_SYNC_BOUND_CLOCKS PAL_DIAGNOSTIC_EXPECTATIONS_SWEEP)
  pal_expect_equal("${NO_SYNC_BOUND_LINES} * ${LINE_CLOCKS}"
    "${NO_SYNC_BOUND_CLOCKS}" PAL_DIAGNOSTIC_EXPECTATIONS_SWEEP)
  pal_expect_equal("${NO_SYNC_BOUND_LINES}" "352" PAL_DIAGNOSTIC_EXPECTATIONS_SWEEP)
  pal_expect_equal("${SWEEP_MIN_LINES}" "284" PAL_DIAGNOSTIC_EXPECTATIONS_SWEEP)
  pal_expect_equal("${SWEEP_MAX_LINES}" "342" PAL_DIAGNOSTIC_EXPECTATIONS_SWEEP)
  if(_pal_complete AND NOT NO_SYNC_BOUND_LINES GREATER_EQUAL SWEEP_MAX_LINES)
    list(APPEND _pal_failures
      "PAL_DIAGNOSTIC_EXPECTATIONS_SWEEP: the no-sync bound ${NO_SYNC_BOUND_LINES} is below the sweep maximum ${SWEEP_MAX_LINES}")
  endif()
  if(_pal_complete AND NOT SWEEP_MIN_LINES LESS SWEEP_MAX_LINES)
    list(APPEND _pal_failures
      "PAL_DIAGNOSTIC_EXPECTATIONS_SWEEP: the sweep minimum is not below its maximum")
  endif()

  # Audio schedule.
  pal_expect_number(COLOR_CLOCK PAL_DIAGNOSTIC_EXPECTATIONS_AUDIO)
  pal_expect_number(AUDIO_STEP PAL_DIAGNOSTIC_EXPECTATIONS_AUDIO)
  pal_expect_number(AUDIO_DENOMINATOR PAL_DIAGNOSTIC_EXPECTATIONS_AUDIO)
  pal_expect_number(AUDIO_RATIO_NUMERATOR PAL_DIAGNOSTIC_EXPECTATIONS_AUDIO)
  pal_expect_number(AUDIO_RATIO_DENOMINATOR PAL_DIAGNOSTIC_EXPECTATIONS_AUDIO)
  pal_expect_number(FRAME_SAMPLES PAL_DIAGNOSTIC_EXPECTATIONS_AUDIO)
  pal_expect_number(CALL_SCRATCH_CLOCKS PAL_DIAGNOSTIC_EXPECTATIONS_AUDIO)
  pal_expect_number(CALL_SCRATCH_SAMPLES PAL_DIAGNOSTIC_EXPECTATIONS_AUDIO)
  pal_expect_equal("11 * ${COLOR_CLOCK}"
    "${AUDIO_DENOMINATOR}" PAL_DIAGNOSTIC_EXPECTATIONS_AUDIO)
  pal_expect_equal("${AUDIO_RATIO_DENOMINATOR} * 6"
    "${COLOR_CLOCK}" PAL_DIAGNOSTIC_EXPECTATIONS_AUDIO)
  pal_expect_equal("${AUDIO_RATIO_NUMERATOR} * 66"
    "${AUDIO_STEP}" PAL_DIAGNOSTIC_EXPECTATIONS_AUDIO)
  pal_expect_equal("${AUDIO_RATIO_DENOMINATOR} * 66"
    "${AUDIO_DENOMINATOR}" PAL_DIAGNOSTIC_EXPECTATIONS_AUDIO)
  pal_expect_equal("(${FRAME_CLOCKS} * ${AUDIO_RATIO_NUMERATOR} + ${AUDIO_RATIO_DENOMINATOR} - 1) / ${AUDIO_RATIO_DENOMINATOR}"
    "${FRAME_SAMPLES}" PAL_DIAGNOSTIC_EXPECTATIONS_AUDIO)
  pal_expect_equal("(${CALL_SCRATCH_CLOCKS} * ${AUDIO_RATIO_NUMERATOR} + ${AUDIO_RATIO_DENOMINATOR} - 1) / ${AUDIO_RATIO_DENOMINATOR}"
    "${CALL_SCRATCH_SAMPLES}" PAL_DIAGNOSTIC_EXPECTATIONS_AUDIO)

  # RIOT timer.
  pal_expect_number(RIOT_CPU_CLOCKS PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)
  pal_expect_number(RIOT_PRESCALER PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)
  pal_expect_number(RIOT_TIMER_TICKS PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)
  pal_expect_number(RIOT_TIMER_REMAINDER_CLOCKS PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)
  pal_expect_number(RIOT_UNDERFLOW_CLOCKS PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)
  pal_expect_number(RIOT_UNDERFLOW_REMAINDER_CLOCKS PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)
  pal_expect_number(RIOT_FIRST_LOAD PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)
  pal_expect_number(RIOT_SECOND_LOAD PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)
  pal_expect_equal("${FRAME_CLOCKS} / 3"
    "${RIOT_CPU_CLOCKS}" PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)
  pal_expect_equal("${RIOT_CPU_CLOCKS}" "23712" PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)
  pal_expect_equal("${RIOT_CPU_CLOCKS} / ${RIOT_PRESCALER}"
    "${RIOT_TIMER_TICKS}" PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)
  pal_expect_equal("${RIOT_CPU_CLOCKS} - ${RIOT_TIMER_TICKS} * ${RIOT_PRESCALER}"
    "${RIOT_TIMER_REMAINDER_CLOCKS}" PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)
  pal_expect_equal("1 + ${RIOT_TIMER_TICKS} * ${RIOT_PRESCALER}"
    "${RIOT_UNDERFLOW_CLOCKS}" PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)
  pal_expect_equal("${RIOT_CPU_CLOCKS} - ${RIOT_UNDERFLOW_CLOCKS}"
    "${RIOT_UNDERFLOW_REMAINDER_CLOCKS}" PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)
  pal_expect_equal("${RIOT_UNDERFLOW_REMAINDER_CLOCKS} + 1"
    "${RIOT_TIMER_REMAINDER_CLOCKS}" PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)
  pal_expect_equal("${RIOT_FIRST_LOAD} + ${RIOT_SECOND_LOAD}"
    "${RIOT_TIMER_TICKS}" PAL_DIAGNOSTIC_EXPECTATIONS_RIOT)

  # Colours and the VSYNC width table.
  pal_expect_number(COLOR_CODES PAL_DIAGNOSTIC_EXPECTATIONS_COLORS)
  pal_expect_number(VSYNC_WIDTH_COUNT PAL_DIAGNOSTIC_EXPECTATIONS_COLORS)
  pal_expect_number(VARIANT_COUNT PAL_DIAGNOSTIC_EXPECTATIONS_COLORS)
  pal_expect_number(REGION_COUNT PAL_DIAGNOSTIC_EXPECTATIONS_COLORS)
  if(_pal_complete)
    if(NOT COLOR_CODES EQUAL 128)
      list(APPEND _pal_failures
        "PAL_DIAGNOSTIC_EXPECTATIONS_COLORS: the colour code count is ${COLOR_CODES}, expected 128")
    endif()
    set(_expect_colors "")
    math(EXPR _color_index "0")
    while(_color_index LESS 128)
      list(APPEND _expect_colors "${_color_index}")
      math(EXPR _color_index "${_color_index} + 1")
    endwhile()
    pal_expect_table("${TEXT}" twx_pal_diag_color_codes
      "${_expect_colors}" PAL_DIAGNOSTIC_EXPECTATIONS_COLORS _table_failures)
    list(APPEND _pal_failures ${_table_failures})
    pal_expect_table("${TEXT}" twx_pal_diag_vsync_widths
      "1;2;3;4" PAL_DIAGNOSTIC_EXPECTATIONS_COLORS _table_failures)
    list(APPEND _pal_failures ${_table_failures})
  endif()

  # Sweep tables.
  if(_pal_complete)
    set(_expect_lines "${SWEEP_MIN_LINES};312;336;${SWEEP_MAX_LINES}")
    pal_expect_table("${TEXT}" twx_pal_diag_line_counts
      "${_expect_lines}" PAL_DIAGNOSTIC_EXPECTATIONS_SWEEP _table_failures)
    list(APPEND _pal_failures ${_table_failures})
    set(_expect_samples "")
    foreach(_lines IN LISTS _expect_lines)
      math(EXPR _samples
        "(${_lines} * ${LINE_CLOCKS} * ${AUDIO_RATIO_NUMERATOR} + ${AUDIO_RATIO_DENOMINATOR} - 1) / ${AUDIO_RATIO_DENOMINATOR}")
      list(APPEND _expect_samples "${_samples}")
    endforeach()
    pal_expect_table("${TEXT}" twx_pal_diag_frame_samples
      "${_expect_samples}" PAL_DIAGNOSTIC_EXPECTATIONS_AUDIO _table_failures)
    list(APPEND _pal_failures ${_table_failures})
  endif()

  # Region markers.
  pal_expect_number(REGION_VSYNC PAL_DIAGNOSTIC_EXPECTATIONS_COLORS)
  pal_expect_number(REGION_VBLANK PAL_DIAGNOSTIC_EXPECTATIONS_COLORS)
  pal_expect_number(REGION_KERNEL PAL_DIAGNOSTIC_EXPECTATIONS_COLORS)
  pal_expect_number(REGION_OVERSCAN PAL_DIAGNOSTIC_EXPECTATIONS_COLORS)
  if(_pal_complete)
    pal_expect_table("${TEXT}" twx_pal_diag_region_markers
      "${REGION_VSYNC};${REGION_VBLANK};${REGION_KERNEL};${REGION_OVERSCAN}"
      PAL_DIAGNOSTIC_EXPECTATIONS_COLORS _table_failures)
    list(APPEND _pal_failures ${_table_failures})
  endif()

  # Snapshot wire expectations.
  pal_expect_number(SNAPSHOT_EXTENT PAL_DIAGNOSTIC_EXPECTATIONS_SNAPSHOT)
  pal_expect_number(SNAPSHOT_VERSION_NTSC PAL_DIAGNOSTIC_EXPECTATIONS_SNAPSHOT)
  pal_expect_number(SNAPSHOT_VERSION_PAL PAL_DIAGNOSTIC_EXPECTATIONS_SNAPSHOT)
  pal_expect_number(SNAPSHOT_PROFILE_WIRE_PAL PAL_DIAGNOSTIC_EXPECTATIONS_SNAPSHOT)
  pal_expect_equal("${SNAPSHOT_EXTENT}" "562" PAL_DIAGNOSTIC_EXPECTATIONS_SNAPSHOT)
  pal_expect_equal("${SNAPSHOT_VERSION_NTSC}" "6" PAL_DIAGNOSTIC_EXPECTATIONS_SNAPSHOT)
  pal_expect_equal("${SNAPSHOT_VERSION_PAL}" "7" PAL_DIAGNOSTIC_EXPECTATIONS_SNAPSHOT)
  pal_expect_equal("${SNAPSHOT_PROFILE_WIRE_PAL}" "2" PAL_DIAGNOSTIC_EXPECTATIONS_SNAPSHOT)
  foreach(_name IN ITEMS TWX_PAL_DIAG_SNAPSHOT_REFUSAL
      TWX_PAL_DIAG_REFUSAL_V6_PAL_WIRE TWX_PAL_DIAG_REFUSAL_V7_NTSC_WIRE)
    string(REGEX MATCH "#define[ \t]+${_name}[ \t]+\"([^\"]*)\"" _match "${TEXT}")
    if(_match STREQUAL "")
      list(APPEND _pal_failures
        "PAL_DIAGNOSTIC_EXPECTATIONS_SNAPSHOT: ${_name} is missing")
    elseif(NOT CMAKE_MATCH_1 STREQUAL "TWX_INVALID_SNAPSHOT")
      list(APPEND _pal_failures
        "PAL_DIAGNOSTIC_EXPECTATIONS_SNAPSHOT: ${_name} is '${CMAKE_MATCH_1}', expected TWX_INVALID_SNAPSHOT")
    endif()
  endforeach()

  set(${OUT} "${_pal_failures}" PARENT_SCOPE)
endfunction()

if(NOT DEFINED TWX_PAL_DIAG_EXPECTATIONS OR
   "${TWX_PAL_DIAG_EXPECTATIONS}" STREQUAL "")
  pal_expect_fail(PAL_DIAGNOSTIC_EXPECTATIONS_INPUT
    "TWX_PAL_DIAG_EXPECTATIONS is required")
endif()
if(NOT EXISTS "${TWX_PAL_DIAG_EXPECTATIONS}" OR
   IS_DIRECTORY "${TWX_PAL_DIAG_EXPECTATIONS}")
  pal_expect_fail(PAL_DIAGNOSTIC_EXPECTATIONS_INPUT
    "TWX_PAL_DIAG_EXPECTATIONS is missing or not a regular file")
endif()
file(READ "${TWX_PAL_DIAG_EXPECTATIONS}" TWX_PAL_EXPECT_HEADER)

pal_expect_families("${TWX_PAL_EXPECT_HEADER}" TWX_PAL_EXPECT_FAILURES)
if(NOT TWX_PAL_EXPECT_FAILURES STREQUAL "")
  string(REPLACE ";" "\n" TWX_PAL_EXPECT_FAILURE_TEXT "${TWX_PAL_EXPECT_FAILURES}")
  message(FATAL_ERROR "${TWX_PAL_EXPECT_FAILURE_TEXT}")
endif()

pal_expect_scan("${TWX_PAL_EXPECT_HEADER}" TWX_PAL_EXPECT_HITS)
if(NOT TWX_PAL_EXPECT_HITS STREQUAL "")
  string(REPLACE ";" ", " TWX_PAL_EXPECT_HIT_TEXT "${TWX_PAL_EXPECT_HITS}")
  pal_expect_fail(PAL_DIAGNOSTIC_EXPECTATIONS_FORBIDDEN_LITERAL
    "the header carries ${TWX_PAL_EXPECT_HIT_TEXT}")
endif()

if(DEFINED TWX_PAL_DIAG_EXPECTATIONS_CONTROL AND
   NOT "${TWX_PAL_DIAG_EXPECTATIONS_CONTROL}" STREQUAL "")
  if("${TWX_PAL_DIAG_EXPECTATIONS_CONTROL}" STREQUAL "all")
    set(TWX_PAL_EXPECT_MODES forbidden-literal geometry absolute)
  elseif("${TWX_PAL_DIAG_EXPECTATIONS_CONTROL}" STREQUAL "forbidden-literal" OR
         "${TWX_PAL_DIAG_EXPECTATIONS_CONTROL}" STREQUAL "geometry" OR
         "${TWX_PAL_DIAG_EXPECTATIONS_CONTROL}" STREQUAL "absolute")
    set(TWX_PAL_EXPECT_MODES "${TWX_PAL_DIAG_EXPECTATIONS_CONTROL}")
  else()
    pal_expect_fail(PAL_DIAGNOSTIC_EXPECTATIONS_INPUT
      "unknown TWX_PAL_DIAG_EXPECTATIONS_CONTROL ${TWX_PAL_DIAG_EXPECTATIONS_CONTROL}")
  endif()
  set(TWX_PAL_EXPECT_WORK_CREATED FALSE)
  if(DEFINED TWX_PAL_DIAG_EXPECTATIONS_WORK_DIR AND
     NOT "${TWX_PAL_DIAG_EXPECTATIONS_WORK_DIR}" STREQUAL "")
    set(TWX_PAL_EXPECT_WORK_DIR "${TWX_PAL_DIAG_EXPECTATIONS_WORK_DIR}")
  else()
    string(RANDOM LENGTH 8 TWX_PAL_EXPECT_SUFFIX)
    set(TWX_PAL_EXPECT_WORK_DIR
      "${CMAKE_CURRENT_BINARY_DIR}/pal-diag-expectations-${TWX_PAL_EXPECT_SUFFIX}")
  endif()
  if(NOT EXISTS "${TWX_PAL_EXPECT_WORK_DIR}")
    file(MAKE_DIRECTORY "${TWX_PAL_EXPECT_WORK_DIR}")
    set(TWX_PAL_EXPECT_WORK_CREATED TRUE)
  endif()
  foreach(TWX_PAL_EXPECT_MODE IN LISTS TWX_PAL_EXPECT_MODES)
    if(TWX_PAL_EXPECT_MODE STREQUAL "forbidden-literal")
      set(TWX_PAL_EXPECT_INDEX 0)
      foreach(TWX_PAL_EXPECT_LITERAL IN LISTS PAL_EXPECT_FORBIDDEN)
        math(EXPR TWX_PAL_EXPECT_INDEX "${TWX_PAL_EXPECT_INDEX} + 1")
        set(TWX_PAL_EXPECT_PATH
          "${TWX_PAL_EXPECT_WORK_DIR}/control-literal-${TWX_PAL_EXPECT_INDEX}.h")
        file(WRITE "${TWX_PAL_EXPECT_PATH}"
          "${TWX_PAL_EXPECT_HEADER}\n/* control literal ${TWX_PAL_EXPECT_INDEX}: ${TWX_PAL_EXPECT_LITERAL} */\n")
        file(READ "${TWX_PAL_EXPECT_PATH}" TWX_PAL_EXPECT_CONTROL_TEXT)
        file(REMOVE "${TWX_PAL_EXPECT_PATH}")
        pal_expect_scan("${TWX_PAL_EXPECT_CONTROL_TEXT}" TWX_PAL_EXPECT_CONTROL_HITS)
        string(FIND "${TWX_PAL_EXPECT_CONTROL_HITS}" "${TWX_PAL_EXPECT_LITERAL}"
          TWX_PAL_EXPECT_FOUND)
        if(TWX_PAL_EXPECT_FOUND EQUAL -1)
          pal_expect_fail(PAL_DIAGNOSTIC_EXPECTATIONS_CONTROL_VACUOUS
            "the forbidden-literal control '${TWX_PAL_EXPECT_LITERAL}' was not refused")
        endif()
      endforeach()
    elseif(TWX_PAL_EXPECT_MODE STREQUAL "geometry")
      string(REPLACE
        "#define TWX_PAL_DIAG_FRAME_LINES 312u"
        "#define TWX_PAL_DIAG_FRAME_LINES 313u"
        TWX_PAL_EXPECT_MUTATED "${TWX_PAL_EXPECT_HEADER}")
      if(TWX_PAL_EXPECT_MUTATED STREQUAL TWX_PAL_EXPECT_HEADER)
        pal_expect_fail(PAL_DIAGNOSTIC_EXPECTATIONS_CONTROL_VACUOUS
          "the geometry mutation did not change the header")
      endif()
      set(TWX_PAL_EXPECT_PATH "${TWX_PAL_EXPECT_WORK_DIR}/control-geometry.h")
      file(WRITE "${TWX_PAL_EXPECT_PATH}" "${TWX_PAL_EXPECT_MUTATED}")
      file(READ "${TWX_PAL_EXPECT_PATH}" TWX_PAL_EXPECT_CONTROL_TEXT)
      file(REMOVE "${TWX_PAL_EXPECT_PATH}")
      pal_expect_families("${TWX_PAL_EXPECT_CONTROL_TEXT}" TWX_PAL_EXPECT_CONTROL_FAILURES)
      if(TWX_PAL_EXPECT_CONTROL_FAILURES STREQUAL "")
        pal_expect_fail(PAL_DIAGNOSTIC_EXPECTATIONS_CONTROL_VACUOUS
          "the geometry mutation still passed every family")
      endif()
      string(FIND "${TWX_PAL_EXPECT_CONTROL_FAILURES}"
        "PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY" TWX_PAL_EXPECT_FOUND)
      if(TWX_PAL_EXPECT_FOUND EQUAL -1)
        pal_expect_fail(PAL_DIAGNOSTIC_EXPECTATIONS_CONTROL_VACUOUS
          "the geometry mutation did not trip the geometry family")
      endif()
      foreach(TWX_PAL_EXPECT_CONTROL_FAILURE IN LISTS TWX_PAL_EXPECT_CONTROL_FAILURES)
        if(NOT TWX_PAL_EXPECT_CONTROL_FAILURE MATCHES "^PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY: ")
          pal_expect_fail(PAL_DIAGNOSTIC_EXPECTATIONS_CONTROL_VACUOUS
            "the geometry mutation also failed outside the geometry family: ${TWX_PAL_EXPECT_CONTROL_FAILURE}")
        endif()
      endforeach()
    elseif(TWX_PAL_EXPECT_MODE STREQUAL "absolute")
      # Keep the 3 + 45 + 228 + 36 sum intact (4 + 44 + 228 + 36 = 312) so only
      # the absolute pins can catch the mutation.
      string(REPLACE
        "#define TWX_PAL_DIAG_VSYNC_LINES 3u"
        "#define TWX_PAL_DIAG_VSYNC_LINES 4u"
        TWX_PAL_EXPECT_MUTATED "${TWX_PAL_EXPECT_HEADER}")
      string(REPLACE
        "#define TWX_PAL_DIAG_VBLANK_LINES 45u"
        "#define TWX_PAL_DIAG_VBLANK_LINES 44u"
        TWX_PAL_EXPECT_MUTATED "${TWX_PAL_EXPECT_MUTATED}")
      if(TWX_PAL_EXPECT_MUTATED STREQUAL TWX_PAL_EXPECT_HEADER)
        pal_expect_fail(PAL_DIAGNOSTIC_EXPECTATIONS_CONTROL_VACUOUS
          "the absolute mutation did not change the header")
      endif()
      set(TWX_PAL_EXPECT_PATH "${TWX_PAL_EXPECT_WORK_DIR}/control-absolute.h")
      file(WRITE "${TWX_PAL_EXPECT_PATH}" "${TWX_PAL_EXPECT_MUTATED}")
      file(READ "${TWX_PAL_EXPECT_PATH}" TWX_PAL_EXPECT_CONTROL_TEXT)
      file(REMOVE "${TWX_PAL_EXPECT_PATH}")
      pal_expect_families("${TWX_PAL_EXPECT_CONTROL_TEXT}" TWX_PAL_EXPECT_CONTROL_FAILURES)
      if(TWX_PAL_EXPECT_CONTROL_FAILURES STREQUAL "")
        pal_expect_fail(PAL_DIAGNOSTIC_EXPECTATIONS_CONTROL_VACUOUS
          "the absolute mutation still passed every family")
      endif()
      string(FIND "${TWX_PAL_EXPECT_CONTROL_FAILURES}"
        "PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY" TWX_PAL_EXPECT_FOUND)
      if(TWX_PAL_EXPECT_FOUND EQUAL -1)
        pal_expect_fail(PAL_DIAGNOSTIC_EXPECTATIONS_CONTROL_VACUOUS
          "the absolute mutation did not trip the geometry family")
      endif()
      foreach(TWX_PAL_EXPECT_CONTROL_FAILURE IN LISTS TWX_PAL_EXPECT_CONTROL_FAILURES)
        if(NOT TWX_PAL_EXPECT_CONTROL_FAILURE MATCHES "^PAL_DIAGNOSTIC_EXPECTATIONS_GEOMETRY: ")
          pal_expect_fail(PAL_DIAGNOSTIC_EXPECTATIONS_CONTROL_VACUOUS
            "the absolute mutation also failed outside the geometry family: ${TWX_PAL_EXPECT_CONTROL_FAILURE}")
        endif()
      endforeach()
    endif()
  endforeach()
  if(TWX_PAL_EXPECT_WORK_CREATED)
    file(REMOVE_RECURSE "${TWX_PAL_EXPECT_WORK_DIR}")
  endif()
  if("${TWX_PAL_DIAG_EXPECTATIONS_CONTROL}" STREQUAL "all")
    message(STATUS "PAL_DIAGNOSTIC_EXPECTATIONS_CONTROLS_OK modes=9")
  else()
    message(STATUS "PAL_DIAGNOSTIC_EXPECTATIONS_CONTROL_OK mode=${TWX_PAL_DIAG_EXPECTATIONS_CONTROL}")
  endif()
  return()
endif()

message(STATUS "PAL_DIAGNOSTIC_EXPECTATIONS_OK")
