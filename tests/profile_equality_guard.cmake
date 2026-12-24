# Textual guard for the Phase 57 profile-equality refactor.
#
#   cmake -DTWX_SRC_DIR=<project>/src \
#         [-DTWX_PROFILE_EQUALITY_CONTROL=equality|missing-site|all] \
#         [-DTWX_PROFILE_EQUALITY_WORK_DIR=<scratch directory>] \
#         -P tests/profile_equality_guard.cmake
#
# Every `src/*.c` file is scanned for two families of profile-equality
# comparison: an operand compared against a named profile enumerator and the
# reverse form with the enumerator first. Both counts must be zero. The same
# scan counts `TWX_PROFILE_CAP_` tests per file and compares them against a
# pinned path:count allowlist (machine.c:1, tia.c:4, snapshot.c:8, every other
# file zero, total 13). `src/profile.c` is excluded from the flag count because
# it defines the table and the accessor. Comment spans (`//...` and `/*...*/`,
# inline or multiline) are stripped before counting so a comment naming the flag
# cannot inflate a count, while real code that shares a line with a comment is
# still scanned.
#
# The allowlist pins a path and a count only, never a line number: a site may
# move without weakening the guard. Each failure is `CODE: detail` with the code
# first and no private path. The control variable substitutes a violating input
# in scratch space and requires this guard's own scan to reject it; a control
# that still passes is reported as vacuous.
cmake_minimum_required(VERSION 3.21)

# Pinned allowlist: <basename>:<capability-flag tests>. Pinned path and count,
# never a line number.
set(EQUALITY_CAP_ALLOWLIST
  "machine.c:1"
  "tia.c:4"
  "snapshot.c:8")
set(EQUALITY_CAP_TOTAL 13)
set(EQUALITY_PROFILE_EXCLUDED "profile.c")

# Named profile enumerators. The names are listed explicitly so a capability
# token or a wire token can never be mistaken for an identity enumerator.
set(EQUALITY_ENUMERATORS
  "NTSC_DIAGNOSTIC"
  "NTSC_COLOR"
  "PAL_COLOR")
set(_enum_alternation "TWX_PROFILE_(NTSC_DIAGNOSTIC|NTSC_COLOR|PAL_COLOR)")

# Two forms are counted: a comparison operator immediately followed by an
# enumerator (the enumerator is the right operand) and an enumerator immediately
# followed by a comparison operator (the enumerator is the left operand). This
# anchors on the operator instead of spelling an operand token, so a
# parenthesized, call-form or member-access operand such as `(profile) == ...`,
# `twx_profile_capabilities(x) == ...` or `machine->profile_id == ...` is caught
# however it is written. The `!=` inverse is included: a new enumerator silently
# routed into the Diagnostic branch is the dangerous case.
set(EQUALITY_FORWARD
  "(^|[^A-Za-z0-9_])(==|!=)[ \t\n]*${_enum_alternation}([^A-Za-z0-9_]|$)")
set(EQUALITY_REVERSE
  "(^|[^A-Za-z0-9_])${_enum_alternation}[ \t\n]*(==|!=)")

function(equality_fail CODE DETAIL)
  message(FATAL_ERROR "${CODE}: ${DETAIL}")
endfunction()

# Remove true comment spans: `/* ... */` blocks (including multiline and inline,
# preserving any code after the closing `*/`) and `// ...` runs to end-of-line. A
# line whose first non-space character is `*` is a comment only when it sits
# inside an open block comment, which the span removal already covers; real code
# such as `*wire = row->wire;` is preserved and scanned.
function(equality_strip_comments TEXT OUT)
  string(REGEX REPLACE "/\\*([^*]|\\*+[^*/])*\\*/" "" _stripped "${TEXT}")
  string(REGEX REPLACE "//[^\n]*" "" _stripped "${_stripped}")
  set(${OUT} "${_stripped}" PARENT_SCOPE)
endfunction()

function(equality_count_forward TEXT OUT)
  string(REGEX MATCHALL "${EQUALITY_FORWARD}" _hits "${TEXT}")
  list(LENGTH _hits _count)
  set(${OUT} "${_count}" PARENT_SCOPE)
endfunction()

function(equality_count_reverse TEXT OUT)
  string(REGEX MATCHALL "${EQUALITY_REVERSE}" _hits "${TEXT}")
  list(LENGTH _hits _count)
  set(${OUT} "${_count}" PARENT_SCOPE)
endfunction()

function(equality_count_capabilities TEXT OUT)
  string(REGEX MATCHALL "TWX_PROFILE_CAP_" _hits "${TEXT}")
  list(LENGTH _hits _count)
  set(${OUT} "${_count}" PARENT_SCOPE)
endfunction()

# Expected capability count for a basename, 0 when the file is absent from the
# allowlist.
function(equality_expected_capabilities BASENAME OUT)
  set(_expected 0)
  foreach(_entry IN LISTS EQUALITY_CAP_ALLOWLIST)
    string(REPLACE ":" ";" _parts "${_entry}")
    list(GET _parts 0 _name)
    list(GET _parts 1 _count)
    if(_name STREQUAL "${BASENAME}")
      set(_expected "${_count}")
    endif()
  endforeach()
  set(${OUT} "${_expected}" PARENT_SCOPE)
endfunction()

# Scan a source directory. Sets the equality total, the capability total and a
# `;`-joined diagnostic list (empty on success). Fails closed on an empty glob.
function(equality_scan_dir SRC_DIR OUT_EQUALITY OUT_CAPABILITIES OUT_DIAGNOSTICS)
  file(GLOB _sources "${SRC_DIR}/*.c")
  if(_sources STREQUAL "")
    set(${OUT_EQUALITY} 0 PARENT_SCOPE)
    set(${OUT_CAPABILITIES} 0 PARENT_SCOPE)
    set(${OUT_DIAGNOSTICS} "EQUALITY_SCAN_EMPTY: no src/*.c file under the scan root" PARENT_SCOPE)
    return()
  endif()

  set(_equality_total 0)
  set(_capability_total 0)
  set(_diagnostics "")

  foreach(_path IN LISTS _sources)
    get_filename_component(_basename "${_path}" NAME)
    file(READ "${_path}" _raw)
    equality_strip_comments("${_raw}" _text)

    equality_count_forward("${_text}" _forward)
    equality_count_reverse("${_text}" _reverse)
    math(EXPR _sites "${_forward} + ${_reverse}")
    if(_sites GREATER 0)
      math(EXPR _equality_total "${_equality_total} + ${_sites}")
      list(APPEND _diagnostics
        "EQUALITY_SITE: ${_basename} has ${_sites} profile-equality comparison(s)")
    endif()

    if(NOT _basename STREQUAL "${EQUALITY_PROFILE_EXCLUDED}")
      equality_count_capabilities("${_text}" _capabilities)
      math(EXPR _capability_total "${_capability_total} + ${_capabilities}")
      equality_expected_capabilities("${_basename}" _expected)
      if(NOT _capabilities EQUAL "${_expected}")
        list(APPEND _diagnostics
          "CAPABILITY_COUNT: ${_basename} has ${_capabilities}, expected ${_expected}")
      endif()
    endif()
  endforeach()

  if(NOT _capability_total EQUAL "${EQUALITY_CAP_TOTAL}")
    list(APPEND _diagnostics
      "CAPABILITY_TOTAL: has ${_capability_total}, expected ${EQUALITY_CAP_TOTAL}")
  endif()

  set(${OUT_EQUALITY} "${_equality_total}" PARENT_SCOPE)
  set(${OUT_CAPABILITIES} "${_capability_total}" PARENT_SCOPE)
  set(${OUT_DIAGNOSTICS} "${_diagnostics}" PARENT_SCOPE)
endfunction()

if(NOT DEFINED TWX_SRC_DIR OR "${TWX_SRC_DIR}" STREQUAL "")
  equality_fail(PROFILE_EQUALITY_GUARD_INPUT "TWX_SRC_DIR is required")
endif()
if(NOT EXISTS "${TWX_SRC_DIR}")
  equality_fail(PROFILE_EQUALITY_GUARD_INPUT "TWX_SRC_DIR does not exist")
endif()

# Scratch space for the control files. A given directory wins; otherwise the
# build directory is used, except in `cmake -P` mode from the source tree,
# where the build directory would be the source tree and a system temporary
# directory is used instead. This lane never writes inside the source tree.
set(EQUALITY_WORK_DIR_CREATED FALSE)
if(DEFINED TWX_PROFILE_EQUALITY_WORK_DIR AND
   NOT "${TWX_PROFILE_EQUALITY_WORK_DIR}" STREQUAL "")
  set(EQUALITY_WORK_DIR "${TWX_PROFILE_EQUALITY_WORK_DIR}")
elseif(NOT "${CMAKE_BINARY_DIR}" STREQUAL "${CMAKE_CURRENT_SOURCE_DIR}")
  set(EQUALITY_WORK_DIR "${CMAKE_BINARY_DIR}")
else()
  if(DEFINED ENV{TMPDIR} AND NOT "$ENV{TMPDIR}" STREQUAL "")
    set(_tmp_base "$ENV{TMPDIR}")
  else()
    set(_tmp_base "/tmp/")
  endif()
  string(RANDOM LENGTH 8 _suffix)
  set(EQUALITY_WORK_DIR "${_tmp_base}twx-profile-equality-${_suffix}")
endif()

if(DEFINED TWX_PROFILE_EQUALITY_CONTROL AND
   NOT "${TWX_PROFILE_EQUALITY_CONTROL}" STREQUAL "")
  if("${TWX_PROFILE_EQUALITY_CONTROL}" STREQUAL "all")
    set(_modes equality missing-site code-after-comment parenthesized-operand wrapped-operand)
  elseif("${TWX_PROFILE_EQUALITY_CONTROL}" STREQUAL "equality" OR
         "${TWX_PROFILE_EQUALITY_CONTROL}" STREQUAL "missing-site" OR
         "${TWX_PROFILE_EQUALITY_CONTROL}" STREQUAL "code-after-comment" OR
         "${TWX_PROFILE_EQUALITY_CONTROL}" STREQUAL "parenthesized-operand" OR
         "${TWX_PROFILE_EQUALITY_CONTROL}" STREQUAL "wrapped-operand")
    set(_modes "${TWX_PROFILE_EQUALITY_CONTROL}")
  else()
    equality_fail(PROFILE_EQUALITY_GUARD_INPUT
      "unknown TWX_PROFILE_EQUALITY_CONTROL ${TWX_PROFILE_EQUALITY_CONTROL}")
  endif()

  if(NOT EXISTS "${EQUALITY_WORK_DIR}")
    file(MAKE_DIRECTORY "${EQUALITY_WORK_DIR}")
    set(EQUALITY_WORK_DIR_CREATED TRUE)
  endif()

  foreach(_mode IN LISTS _modes)
    if("${_mode}" STREQUAL "equality")
      # One operand-first comparison and one enumerator-first comparison must
      # both be detected by the guard's own scan.
      set(_case_dir "${EQUALITY_WORK_DIR}/control-equality")
      file(MAKE_DIRECTORY "${_case_dir}")
      file(WRITE "${_case_dir}/planted.c"
        "static void planted_equality(unsigned profile)\n{\n    if (profile == TWX_PROFILE_NTSC_COLOR) {\n        return;\n    }\n    if (TWX_PROFILE_PAL_COLOR != profile) {\n        return;\n    }\n}\n")
      file(READ "${_case_dir}/planted.c" _raw)
      equality_strip_comments("${_raw}" _text)
      equality_count_forward("${_text}" _forward)
      equality_count_reverse("${_text}" _reverse)
      if(_forward EQUAL 0)
        equality_fail(PROFILE_EQUALITY_GUARD_CONTROL_VACUOUS
          "the operand-first planted equality was not detected")
      endif()
      if(_reverse EQUAL 0)
        equality_fail(PROFILE_EQUALITY_GUARD_CONTROL_VACUOUS
          "the enumerator-first planted equality was not detected")
      endif()
    elseif("${_mode}" STREQUAL "missing-site")
      # A synthetic source with a comment naming the flag plus 12 code sites
      # must count 12, and the allowlist comparison must reject the file.
      set(_case_dir "${EQUALITY_WORK_DIR}/control-missing-site")
      file(MAKE_DIRECTORY "${_case_dir}")
      set(_body "")
      math(EXPR _last 11)
      foreach(_index RANGE 0 ${_last})
        string(APPEND _body
          "static int site_${_index}(unsigned caps)\n{\n    return (caps & TWX_PROFILE_CAP_COLOR_OBJECTS) != 0u;\n}\n")
      endforeach()
      file(WRITE "${_case_dir}/machine.c"
        "/* TWX_PROFILE_CAP_COLOR_OBJECTS named only in a comment */\n${_body}")
      file(READ "${_case_dir}/machine.c" _raw)
      equality_strip_comments("${_raw}" _text)
      equality_count_capabilities("${_text}" _counted)
      if(NOT _counted EQUAL 12)
        equality_fail(PROFILE_EQUALITY_GUARD_CONTROL_VACUOUS
          "the comment-naming source counted ${_counted}, expected 12")
      endif()
      equality_scan_dir("${_case_dir}" _eq _caps _diag)
      if(_diag STREQUAL "")
        equality_fail(PROFILE_EQUALITY_GUARD_CONTROL_VACUOUS
          "the missing-site source still passed the allowlist")
      endif()
    elseif("${_mode}" STREQUAL "code-after-comment")
      # Real code sharing a line with a leading block comment must still be
      # scanned: `/* note */ if (profile == ...)` is not a comment-only line.
      set(_case_dir "${EQUALITY_WORK_DIR}/control-code-after-comment")
      file(MAKE_DIRECTORY "${_case_dir}")
      file(WRITE "${_case_dir}/planted.c"
        "static void planted_code_after_comment(unsigned profile)\n{\n    /* leading note */ if (profile == TWX_PROFILE_NTSC_COLOR) {\n        return;\n    }\n}\n")
      file(READ "${_case_dir}/planted.c" _raw)
      equality_strip_comments("${_raw}" _text)
      equality_count_forward("${_text}" _forward)
      if(_forward EQUAL 0)
        equality_fail(PROFILE_EQUALITY_GUARD_CONTROL_VACUOUS
          "the code-after-comment equality was not detected")
      endif()
    elseif("${_mode}" STREQUAL "parenthesized-operand")
      # A parenthesized or call-form operand must be caught in both directions.
      set(_case_dir "${EQUALITY_WORK_DIR}/control-parenthesized-operand")
      file(MAKE_DIRECTORY "${_case_dir}")
      file(WRITE "${_case_dir}/planted.c"
        "static void planted_parenthesized(unsigned profile, unsigned x)\n{\n    if ((profile) == TWX_PROFILE_NTSC_COLOR) {\n        return;\n    }\n    if (twx_profile_capabilities(x) == TWX_PROFILE_PAL_COLOR) {\n        return;\n    }\n    if (TWX_PROFILE_NTSC_COLOR != (profile)) {\n        return;\n    }\n}\n")
      file(READ "${_case_dir}/planted.c" _raw)
      equality_strip_comments("${_raw}" _text)
      equality_count_forward("${_text}" _forward)
      equality_count_reverse("${_text}" _reverse)
      if(_forward LESS 2)
        equality_fail(PROFILE_EQUALITY_GUARD_CONTROL_VACUOUS
          "the parenthesized/call operand-first equalities were not detected (${_forward})")
      endif()
      if(_reverse EQUAL 0)
        equality_fail(PROFILE_EQUALITY_GUARD_CONTROL_VACUOUS
          "the parenthesized enumerator-first equality was not detected")
      endif()
    elseif("${_mode}" STREQUAL "wrapped-operand")
      # A comparison whose operator and enumerator sit on different lines must
      # still be caught. `[ \t]*` alone does not cross a newline, and CMake's
      # `[[:space:]]` does not match `\n` either, so only an explicit `[ \t\n]`
      # character class covers the wrapped form.
      set(_case_dir "${EQUALITY_WORK_DIR}/control-wrapped-operand")
      file(MAKE_DIRECTORY "${_case_dir}")
      file(WRITE "${_case_dir}/planted.c"
        "static int planted_wrapped_forward(twx_profile_id profile)\n{\n    if (profile ==\n        TWX_PROFILE_NTSC_COLOR) {\n        return 1;\n    }\n    return 0;\n}\nstatic int planted_wrapped_reverse(twx_profile_id profile)\n{\n    if (TWX_PROFILE_PAL_COLOR\n        != profile) {\n        return 1;\n    }\n    return 0;\n}\n")
      file(READ "${_case_dir}/planted.c" _raw)
      equality_strip_comments("${_raw}" _text)
      equality_count_forward("${_text}" _forward)
      equality_count_reverse("${_text}" _reverse)
      if(_forward EQUAL 0)
        equality_fail(PROFILE_EQUALITY_GUARD_CONTROL_VACUOUS
          "the line-wrapped operand-first equality was not detected")
      endif()
      if(_reverse EQUAL 0)
        equality_fail(PROFILE_EQUALITY_GUARD_CONTROL_VACUOUS
          "the line-wrapped enumerator-first equality was not detected")
      endif()
    endif()
  endforeach()

  if(EQUALITY_WORK_DIR_CREATED)
    file(REMOVE_RECURSE "${EQUALITY_WORK_DIR}")
  endif()
  list(LENGTH _modes _mode_count)
  message(STATUS "PROFILE_EQUALITY_GUARD_CONTROLS_PASS: modes=${_mode_count}")
  return()
endif()

equality_scan_dir("${TWX_SRC_DIR}" EQUALITY_SITES EQUALITY_CAPABILITY_SITES
  EQUALITY_DIAGNOSTICS)
if(NOT EQUALITY_DIAGNOSTICS STREQUAL "")
  string(REPLACE ";" "; " _diagnostics_text "${EQUALITY_DIAGNOSTICS}")
  equality_fail(PROFILE_EQUALITY_GUARD_FAIL "${_diagnostics_text}")
endif()

message(STATUS
  "PROFILE_EQUALITY_GUARD_PASS: equality_sites=${EQUALITY_SITES} capability_sites=${EQUALITY_CAPABILITY_SITES}")
