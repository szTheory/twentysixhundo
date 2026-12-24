# Integer arithmetic lane for the public PAL profile record.
#
#   cmake -DTWX_PAL_DOC=<docs/pal-profile.md> \
#         [-DTWX_PAL_ARITHMETIC_CONTROL=wrong-clock|mixed-numerator|derivation-shortcut|all] \
#         [-DTWX_PAL_ARITHMETIC_WORK_DIR=<scratch directory>] \
#         -P tests/pal_arithmetic.cmake
#
# Every PAL figure is recomputed from the one color clock by integer assertion.
# The lane also reads the record and refuses a derivation shortcut or an NTSC
# literal that a PAL path must not reuse. Each failure is `CODE: detail` with
# the code first and no private path. The control variable substitutes one
# expected value or one scan input so its own family must fail; a control that
# still passes is reported as vacuous.
cmake_minimum_required(VERSION 3.21)

set(ARITH_CLOCK 3546894)
set(ARITH_DENOMINATOR 39015834)

# Code|expression|expected. `math(EXPR)` truncates, so every sample count uses
# the ceiling form (clocks times 8000 plus 591148, divided by 591149): a
# stop-silence literal must cover the frame, not truncate it.
set(ARITH_CASES
  "PAL_ARITHMETIC_DENOMINATOR|11 * 3546894|39015834"
  "PAL_ARITHMETIC_DENOMINATOR|591149 * 66|39015834"
  "PAL_ARITHMETIC_NUMERATOR|45473 * 78 - 3546894|0"
  "PAL_ARITHMETIC_NUMERATOR|591149 * 6 - 3546894|0"
  "PAL_ARITHMETIC_FRAME|45473 * 78|3546894"
  "PAL_ARITHMETIC_FRAME|912 * 78|71136"
  "PAL_ARITHMETIC_LINE|3546894 * 38 - 591149 * 228|0"
  "PAL_ARITHMETIC_CPU|3546894 / 3|1182298"
  "PAL_ARITHMETIC_CPU|1182298 * 3 - 3546894|0"
  "PAL_ARITHMETIC_SAMPLES|(262 * 228 * 8000 + 591148) / 591149|809"
  "PAL_ARITHMETIC_SAMPLES|(284 * 228 * 8000 + 591148) / 591149|877"
  "PAL_ARITHMETIC_SAMPLES|(312 * 228 * 8000 + 591148) / 591149|963"
  "PAL_ARITHMETIC_SAMPLES|(336 * 228 * 8000 + 591148) / 591149|1037"
  "PAL_ARITHMETIC_SAMPLES|(342 * 228 * 8000 + 591148) / 591149|1056"
  "PAL_ARITHMETIC_SAMPLES|(352 * 228 * 8000 + 591148) / 591149|1087"
  "PAL_ARITHMETIC_SAMPLES|(65536 * 8000 + 591148) / 591149|887"
  "PAL_ARITHMETIC_PITCH|1000 * 3546894 * 1000 / 3579545|990878"
  "PAL_ARITHMETIC_REJECTED|15625 * 228|3562500"
  "PAL_ARITHMETIC_REJECTED|15625 * 10000 / 312|500801"
)

# Forms the record must never carry: a product that derives a PAL figure from
# fifty hertz or from the broadcast line rate, and the three NTSC literals a
# PAL path must not reuse (the declared host pacing-and-audio rational, the
# frame denominator and the frame decimal).
set(ARITH_DERIVATION_FORMS
  "50 x 71136" "50 × 71136" "50x71136" "50*71136"
  "50 x 71,136" "50 × 71,136"
  "15625 x 228" "15625 × 228" "15625x228" "15625*228"
  "15,625 x 228" "15,625 × 228"
  "39375000/11"
  "59736"
  "59.922"
)

function(arith_fail CODE DETAIL)
  message(FATAL_ERROR "${CODE}: ${DETAIL}")
endfunction()

function(arith_run_cases CASES OUT)
  set(_failures "")
  foreach(_case IN LISTS CASES)
    string(REPLACE "|" ";" _parts "${_case}")
    list(GET _parts 0 _code)
    list(GET _parts 1 _expr)
    list(GET _parts 2 _expected)
    math(EXPR _got "${_expr}")
    if(NOT _got EQUAL "${_expected}")
      set(_failures
        "${_failures}${_code}: ${_expr} is ${_got}, expected ${_expected}\n")
    endif()
  endforeach()
  set(${OUT} "${_failures}" PARENT_SCOPE)
endfunction()

function(arith_scan TEXT OUT)
  set(_hits "")
  foreach(_form IN LISTS ARITH_DERIVATION_FORMS)
    string(FIND "${TEXT}" "${_form}" _at)
    if(NOT _at EQUAL -1)
      list(APPEND _hits "${_form}")
    endif()
  endforeach()
  set(${OUT} "${_hits}" PARENT_SCOPE)
endfunction()

if(NOT DEFINED TWX_PAL_DOC OR "${TWX_PAL_DOC}" STREQUAL "")
  arith_fail(PAL_ARITHMETIC_INPUT "TWX_PAL_DOC is required")
endif()
if(NOT EXISTS "${TWX_PAL_DOC}")
  arith_fail(PAL_ARITHMETIC_INPUT "TWX_PAL_DOC does not exist")
endif()
file(READ "${TWX_PAL_DOC}" ARITH_DOC)

# Scratch space for the control files. A given directory wins; otherwise the
# build directory is used, except in `cmake -P` mode from the source tree,
# where the build directory would be the source tree and a system temporary
# directory is used instead. This lane never writes inside the source tree.
set(ARITH_WORK_DIR_CREATED FALSE)
if(DEFINED TWX_PAL_ARITHMETIC_WORK_DIR AND
   NOT "${TWX_PAL_ARITHMETIC_WORK_DIR}" STREQUAL "")
  set(ARITH_WORK_DIR "${TWX_PAL_ARITHMETIC_WORK_DIR}")
elseif(NOT "${CMAKE_BINARY_DIR}" STREQUAL "${CMAKE_CURRENT_SOURCE_DIR}")
  set(ARITH_WORK_DIR "${CMAKE_BINARY_DIR}")
else()
  if(DEFINED ENV{TMPDIR} AND NOT "$ENV{TMPDIR}" STREQUAL "")
    set(_tmp_base "$ENV{TMPDIR}")
  else()
    set(_tmp_base "/tmp/")
  endif()
  string(RANDOM LENGTH 8 _suffix)
  set(ARITH_WORK_DIR "${_tmp_base}twx-pal-arithmetic-${_suffix}")
endif()

arith_run_cases("${ARITH_CASES}" ARITH_FAILURES)
if(NOT ARITH_FAILURES STREQUAL "")
  message(FATAL_ERROR "${ARITH_FAILURES}")
endif()

arith_scan("${ARITH_DOC}" ARITH_HITS)
if(NOT ARITH_HITS STREQUAL "")
  string(REPLACE ";" ", " _hits_text "${ARITH_HITS}")
  arith_fail(PAL_ARITHMETIC_DERIVATION
    "the record presents a derivation shortcut or an NTSC literal: ${_hits_text}")
endif()

if(DEFINED TWX_PAL_ARITHMETIC_CONTROL AND
   NOT "${TWX_PAL_ARITHMETIC_CONTROL}" STREQUAL "")
  if("${TWX_PAL_ARITHMETIC_CONTROL}" STREQUAL "all")
    set(_modes wrong-clock mixed-numerator derivation-shortcut)
  elseif("${TWX_PAL_ARITHMETIC_CONTROL}" STREQUAL "wrong-clock" OR
         "${TWX_PAL_ARITHMETIC_CONTROL}" STREQUAL "mixed-numerator" OR
         "${TWX_PAL_ARITHMETIC_CONTROL}" STREQUAL "derivation-shortcut")
    set(_modes "${TWX_PAL_ARITHMETIC_CONTROL}")
  else()
    arith_fail(PAL_ARITHMETIC_INPUT
      "unknown TWX_PAL_ARITHMETIC_CONTROL ${TWX_PAL_ARITHMETIC_CONTROL}")
  endif()
  foreach(_mode IN LISTS _modes)
    if("${_mode}" STREQUAL "wrong-clock")
      # The 895-numerator clock cannot produce the recorded denominator.
      set(_cases "PAL_ARITHMETIC_DENOMINATOR|11 * 3546895|${ARITH_DENOMINATOR}")
      arith_run_cases("${_cases}" _control_failures)
      if(_control_failures STREQUAL "")
        arith_fail(PAL_ARITHMETIC_CONTROL_VACUOUS
          "the wrong-clock substitution still passed the denominator family")
      endif()
    elseif("${_mode}" STREQUAL "mixed-numerator")
      # A 895-numerator denominator paired with the 894-numerator clock is the
      # mixed-master defect; the numerator and denominator families must
      # refuse it.
      set(_cases "PAL_ARITHMETIC_NUMERATOR|11 * ${ARITH_CLOCK} - 39015845|0")
      arith_run_cases("${_cases}" _control_failures)
      if(_control_failures STREQUAL "")
        arith_fail(PAL_ARITHMETIC_CONTROL_VACUOUS
          "the mixed-numerator substitution still passed the numerator family")
      endif()
    elseif("${_mode}" STREQUAL "derivation-shortcut")
      # Write each refused form into a scan target in turn and require the
      # derivation family to refuse it.
      if(NOT EXISTS "${ARITH_WORK_DIR}")
        file(MAKE_DIRECTORY "${ARITH_WORK_DIR}")
        set(ARITH_WORK_DIR_CREATED TRUE)
      endif()
      set(_index 0)
      foreach(_form IN LISTS ARITH_DERIVATION_FORMS)
        math(EXPR _index "${_index} + 1")
        set(_path "${ARITH_WORK_DIR}/pal-arithmetic-scan-${_index}.txt")
        file(WRITE "${_path}" "control line carrying ${_form}\n")
        file(READ "${_path}" _control_text)
        file(REMOVE "${_path}")
        arith_scan("${_control_text}" _control_hits)
        if(_control_hits STREQUAL "")
          arith_fail(PAL_ARITHMETIC_CONTROL_VACUOUS
            "the derivation-shortcut control form '${_form}' was not refused")
        endif()
      endforeach()
    endif()
  endforeach()
  if(ARITH_WORK_DIR_CREATED)
    file(REMOVE_RECURSE "${ARITH_WORK_DIR}")
  endif()
  if("${TWX_PAL_ARITHMETIC_CONTROL}" STREQUAL "all")
    message(STATUS "PAL_ARITHMETIC_CONTROLS_OK modes=3")
  else()
    message(STATUS "PAL_ARITHMETIC_CONTROL_OK mode=${TWX_PAL_ARITHMETIC_CONTROL}")
  endif()
  return()
endif()

message(STATUS "PAL_ARITHMETIC_OK")
