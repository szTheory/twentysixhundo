# Check that the public PAL profile record carries every figure later phases
# consume, exactly one evidence class per table row, and no private path.
#
#   cmake -DTWX_PAL_DOC=<docs/pal-profile.md> \
#         [-DTWX_PAL_DOC_CONTROL=wrong-clock|wrong-frame|wrong-limit|wrong-class|all] \
#         -P scripts/pal-doc-check.cmake
#
# Each failure is `CODE: detail` with the code first and no private path. A
# control substitutes one required literal so the real record must then fail; a
# control whose substituted list still passes is reported as vacuous.
cmake_minimum_required(VERSION 3.21)

set(PAL_DOC_CLASSES
  "derived-from-standard"
  "vendor-nominal"
  "observed-in-admitted-fixture"
  "prior-art"
)

# Every entry is a literal the record must contain. The list is the timing
# subset: the section headings, the four class names and the root literals.
set(PAL_DOC_REQUIRED
  "## Scope and evidence classes"
  "## Evidence-class table"
  "## Timing derivation"
  "derived-from-standard"
  "vendor-nominal"
  "observed-in-admitted-fixture"
  "prior-art"
  "3546894"
  "591149/38"
  "45473/912"
  "1182298"
  "39015834"
  "3562500"
  "50.08"
  "0.44"
  # Audio-resampler decision.
  "## Audio-resampler decision"
  "528000"
  "11 x 3546894"
  "8000/591149"
  "48000"
  "0.990878"
  "990.878"
  "1,152"
  # Snapshot-format decision.
  "## Snapshot-format decision"
  "version 6"
  "version 7"
  "version 8"
  "version 9"
  "562"
  "692"
  "byte-identically"
  "TWX_SNAPSHOT_FORMAT_VERSION_PAL"
  "TWX_INVALID_SNAPSHOT"
  # Presentation decision.
  "## Presentation decision"
  "160x228"
  "4/3"
  "19/10"
  "104/57"
  "416/285"
  "blank fill"
  "262"
  "80256"
  "single declaration site"
  # VSYNC boundary rule.
  "## VSYNC boundary rule"
  "edge-based"
  # Region vocabulary.
  "## Region vocabulary"
  "ntsc"
  "pal"
  # Limits.
  "## Limits"
  "SECAM"
  "secam"
  "palette model fit"
  "CO11903"
  "CO12296"
)

function(pal_doc_fail CODE DETAIL)
  message(FATAL_ERROR "${CODE}: ${DETAIL}")
endfunction()

function(pal_doc_missing_phrases TEXT PHRASES OUT)
  set(_missing "")
  foreach(_phrase IN LISTS PHRASES)
    string(FIND "${TEXT}" "${_phrase}" _at)
    if(_at EQUAL -1)
      list(APPEND _missing "${_phrase}")
    endif()
  endforeach()
  set(${OUT} "${_missing}" PARENT_SCOPE)
endfunction()

# Every row of the evidence-class table must name exactly one class in its
# Evidence class cell and carry a non-empty Cited basis cell. The Cited basis
# cell is free prose and is not counted, so a secondary support written there
# can never become a second class token.
#
# The table is located by its header row and each physical line is split on
# '|' with string(FIND). The text is deliberately not converted from newlines
# to semicolons: a CMake list is semicolon-delimited, so that conversion (and a
# list-based cell split) silently truncated any row whose Cited basis cell
# contained a semicolon and then skipped it instead of checking it. Walking the
# cells by index keeps a semicolon inside a cell opaque.
function(pal_doc_bad_class_rows TEXT OUT)
  string(REPLACE "\r\n" "\n" TEXT "${TEXT}")
  set(_bad "")
  set(_rows 0)
  set(_in_table FALSE)
  set(_rest "${TEXT}")
  set(_last FALSE)
  while(NOT _last)
    string(FIND "${_rest}" "\n" _nl)
    if(_nl EQUAL -1)
      set(_line "${_rest}")
      set(_last TRUE)
    else()
      string(SUBSTRING "${_rest}" 0 ${_nl} _line)
      math(EXPR _after "${_nl} + 1")
      string(SUBSTRING "${_rest}" ${_after} -1 _rest)
    endif()

    if(NOT _in_table)
      if(_line MATCHES "^[ \t]*\\|" AND
         _line MATCHES "Figure" AND
         _line MATCHES "Evidence class")
        set(_in_table TRUE)
      endif()
      continue()
    endif()

    # The table ends at the first line that is not a pipe-prefixed row.
    if(NOT _line MATCHES "^[ \t]*\\|")
      set(_in_table FALSE)
      continue()
    endif()

    # The header separator row carries only dashes, colons and spaces.
    if(_line MATCHES "^[|: \t-]+$")
      continue()
    endif()

    # Walk the cells by index and never store them in a CMake list: a cell may
    # contain a semicolon, which a list would treat as a separator.
    set(_cell_index 0)
    set(_class_cell "")
    set(_basis_cell "")
    set(_cell_rest "${_line}")
    set(_more TRUE)
    while(_more)
      string(FIND "${_cell_rest}" "|" _bar)
      if(_bar EQUAL -1)
        set(_cell "${_cell_rest}")
        set(_more FALSE)
      else()
        string(SUBSTRING "${_cell_rest}" 0 ${_bar} _cell)
        math(EXPR _cell_after "${_bar} + 1")
        string(SUBSTRING "${_cell_rest}" ${_cell_after} -1 _cell_rest)
      endif()
      if(_cell_index EQUAL 4)
        set(_class_cell "${_cell}")
      elseif(_cell_index EQUAL 5)
        set(_basis_cell "${_cell}")
      endif()
      math(EXPR _cell_index "${_cell_index} + 1")
    endwhile()

    math(EXPR _rows "${_rows} + 1")
    if(_cell_index LESS 7)
      list(APPEND _bad
        "row ${_rows} has ${_cell_index} cells, expected at least 7")
      continue()
    endif()

    set(_classes 0)
    foreach(_class IN LISTS PAL_DOC_CLASSES)
      string(FIND "${_class_cell}" "${_class}" _found)
      if(NOT _found EQUAL -1)
        math(EXPR _classes "${_classes} + 1")
      endif()
    endforeach()

    string(STRIP "${_class_cell}" _class_shown)
    string(STRIP "${_basis_cell}" _basis_shown)
    string(REPLACE ";" "," _class_shown "${_class_shown}")
    string(REPLACE ";" "," _basis_shown "${_basis_shown}")
    if(NOT _classes EQUAL 1)
      list(APPEND _bad
        "row ${_rows} names ${_classes} evidence classes: '${_class_shown}'")
    endif()
    if(_basis_shown STREQUAL "")
      list(APPEND _bad
        "row ${_rows} has an empty Cited-basis cell: '${_class_shown}'")
    endif()
  endwhile()
  if(_rows EQUAL 0)
    set(_bad "no evidence-class table rows were found")
  endif()
  set(${OUT} "${_bad}" PARENT_SCOPE)
endfunction()

if(NOT DEFINED TWX_PAL_DOC OR "${TWX_PAL_DOC}" STREQUAL "")
  pal_doc_fail(PAL_DOC_INPUT "TWX_PAL_DOC is required")
endif()
if(NOT EXISTS "${TWX_PAL_DOC}")
  pal_doc_fail(PAL_DOC_INPUT "TWX_PAL_DOC does not exist")
endif()
file(SIZE "${TWX_PAL_DOC}" _doc_size)
if(_doc_size EQUAL 0)
  pal_doc_fail(PAL_DOC_INPUT "TWX_PAL_DOC is empty")
endif()
file(READ "${TWX_PAL_DOC}" _doc)

if(_doc MATCHES "/Users/|/private/|/home/[^ /]+|[A-Za-z]:\\\\Users")
  pal_doc_fail(PAL_DOC_PRIVATE_PATH "the record contains a private machine path")
endif()
string(FIND "${_doc}" ".planning/" _planning_at)
if(NOT _planning_at EQUAL -1)
  pal_doc_fail(PAL_DOC_PRIVATE_PATH
    "the record names a planning-directory locator")
endif()
string(FIND "${_doc}" "build/" _build_at)
if(NOT _build_at EQUAL -1)
  pal_doc_fail(PAL_DOC_PRIVATE_PATH "the record names a build-directory path")
endif()

pal_doc_missing_phrases("${_doc}" "${PAL_DOC_REQUIRED}" _missing)
if(NOT _missing STREQUAL "")
  string(REPLACE ";" ", " _missing_text "${_missing}")
  pal_doc_fail(PAL_DOC_MISSING "the record lacks: ${_missing_text}")
endif()

pal_doc_bad_class_rows("${_doc}" _bad_rows)
if(NOT _bad_rows STREQUAL "")
  string(REPLACE ";" "\n" _bad_text "${_bad_rows}")
  pal_doc_fail(PAL_DOC_EVIDENCE_CLASS "${_bad_text}")
endif()

if(DEFINED TWX_PAL_DOC_CONTROL AND NOT "${TWX_PAL_DOC_CONTROL}" STREQUAL "")
  if("${TWX_PAL_DOC_CONTROL}" STREQUAL "all")
    set(_modes wrong-clock wrong-frame wrong-limit wrong-class)
  elseif("${TWX_PAL_DOC_CONTROL}" STREQUAL "wrong-clock" OR
         "${TWX_PAL_DOC_CONTROL}" STREQUAL "wrong-frame" OR
         "${TWX_PAL_DOC_CONTROL}" STREQUAL "wrong-limit" OR
         "${TWX_PAL_DOC_CONTROL}" STREQUAL "wrong-class")
    set(_modes "${TWX_PAL_DOC_CONTROL}")
  else()
    pal_doc_fail(PAL_DOC_INPUT
      "unknown TWX_PAL_DOC_CONTROL ${TWX_PAL_DOC_CONTROL}")
  endif()
  foreach(_mode IN LISTS _modes)
    if(_mode STREQUAL "wrong-class")
      # The Color clock row is the semicolon-bearing row the old parser
      # silently skipped. Mutating its Evidence class cell to two classes must
      # make the row check fail; a mutation that cannot be applied, or one the
      # check still accepts, is vacuous.
      string(REPLACE
        "| Color clock | 3546894 | 3,546,894 Hz | vendor-nominal |"
        "| Color clock | 3546894 | 3,546,894 Hz | vendor-nominal derived-from-standard |"
        _control_doc "${_doc}")
      if(_control_doc STREQUAL _doc)
        pal_doc_fail(PAL_DOC_CONTROL_VACUOUS
          "the wrong-class substitution did not match the real record")
      endif()
      pal_doc_bad_class_rows("${_control_doc}" _control_bad)
      if(_control_bad STREQUAL "")
        pal_doc_fail(PAL_DOC_CONTROL_VACUOUS
          "the wrong-class substitution still passes the real record")
      endif()
      continue()
    endif()
    set(_substituted ${PAL_DOC_REQUIRED})
    if(_mode STREQUAL "wrong-clock")
      list(TRANSFORM _substituted REPLACE "^3546894$" "3546895")
    elseif(_mode STREQUAL "wrong-frame")
      list(TRANSFORM _substituted REPLACE "^45473/912$" "45473/913")
    elseif(_mode STREQUAL "wrong-limit")
      list(APPEND _substituted "SECAM is modelled by this profile")
    endif()
    pal_doc_missing_phrases("${_doc}" "${_substituted}" _control_missing)
    if(_control_missing STREQUAL "")
      pal_doc_fail(PAL_DOC_CONTROL_VACUOUS
        "the ${_mode} substitution still passes the real record")
    endif()
  endforeach()
  message(STATUS "PAL_DOC_CONTROLS_OK modes=4")
  return()
endif()

message(STATUS "PAL_DOC_OK")
