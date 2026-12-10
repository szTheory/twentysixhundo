# Verify the owner human-observation attestation.
#
#   cmake -DTWX_OBSERVATION_DOC=docs/human-observation-v0.7.md \
#         [-DTWX_OBSERVATION_CONTROL=<mode>] \
#         -P scripts/verify-human-observation.cmake
#
# The committed template starts as `pending_human_observation`. The owner fills
# the identity values and checklist outcomes, then changes the status to
# `human_observed`. The forbidden `passed` value is never accepted.
#
# Controls mutate only the in-memory text so the real document is never edited:
#   passed, missing-field, absolute-path, missing-limits,
#   human-observed-pending-row, human-observed-placeholder-driver,
#   human-observed-placeholder-date
#
# Every failure is `CODE: detail` with the OWNER_OBSERVATION_* code first.
cmake_minimum_required(VERSION 3.21)

function(obs_fail CODE DETAIL)
  message(FATAL_ERROR "${CODE}: ${DETAIL}")
endfunction()

foreach(_need TWX_OBSERVATION_DOC)
  if(NOT DEFINED ${_need} OR "${${_need}}" STREQUAL "")
    obs_fail(OWNER_OBSERVATION_INPUT "${_need} is required")
  endif()
  if(NOT EXISTS "${${_need}}" OR IS_DIRECTORY "${${_need}}" OR IS_SYMLINK "${${_need}}")
    obs_fail(OWNER_OBSERVATION_INPUT "${_need} must name an existing regular file")
  endif()
endforeach()

set(OBS_CHECKLIST_TOKENS
  "window" "title" "start" "movement" "readout" "collection"
  "completion" "audio cue" "pause/focus" "reset" "exit")
set(OBS_LIMIT_TOKENS
  "hardware" "other-platform" "performance" "independent-oracle")

# Return the cell at INDEX after the leading `| LABEL |` cells of a table row.
# INDEX 0 is the value cell, INDEX 1 is the next cell.
function(obs_row_value_at TEXT LABEL INDEX OUT_VAR)
  set(RESULT "")
  string(REPLACE "\r\n" "\n" TEXT "${TEXT}")
  string(REPLACE "\n" ";" LINES "${TEXT}")
  set(PREFIX "| ${LABEL} |")
  foreach(LINE IN LISTS LINES)
    string(STRIP "${LINE}" STRIPPED)
    string(FIND "${STRIPPED}" "${PREFIX}" PREFIX_POSITION)
    if(PREFIX_POSITION EQUAL 0)
      string(LENGTH "${PREFIX}" PREFIX_LENGTH)
      string(SUBSTRING "${STRIPPED}" ${PREFIX_LENGTH} -1 REST)
      set(CELL_INDEX 0)
      while(TRUE)
        string(FIND "${REST}" "|" BAR_POSITION)
        if(BAR_POSITION EQUAL -1)
          break()
        endif()
        string(SUBSTRING "${REST}" 0 ${BAR_POSITION} CELL)
        string(STRIP "${CELL}" CELL)
        if(CELL_INDEX EQUAL ${INDEX})
          set(RESULT "${CELL}")
          break()
        endif()
        math(EXPR NEXT_START "${BAR_POSITION} + 1")
        string(SUBSTRING "${REST}" ${NEXT_START} -1 REST)
        math(EXPR CELL_INDEX "${CELL_INDEX} + 1")
      endwhile()
      break()
    endif()
  endforeach()
  set(${OUT_VAR} "${RESULT}" PARENT_SCOPE)
endfunction()

function(obs_replace_first INPUT NEEDLE REPLACEMENT OUT_VAR)
  string(FIND "${INPUT}" "${NEEDLE}" POSITION)
  if(POSITION EQUAL -1)
    set(${OUT_VAR} "${INPUT}" PARENT_SCOPE)
    return()
  endif()
  string(LENGTH "${NEEDLE}" NEEDLE_LENGTH)
  string(SUBSTRING "${INPUT}" 0 ${POSITION} BEFORE)
  math(EXPR AFTER_START "${POSITION} + ${NEEDLE_LENGTH}")
  string(SUBSTRING "${INPUT}" ${AFTER_START} -1 AFTER)
  set(${OUT_VAR} "${BEFORE}${REPLACEMENT}${AFTER}" PARENT_SCOPE)
endfunction()

function(obs_require_hex VALUE EXPECTED_LENGTH LABEL CODE)
  string(REPLACE "`" "" VALUE "${VALUE}")
  string(STRIP "${VALUE}" VALUE)
  string(LENGTH "${VALUE}" ACTUAL_LENGTH)
  if(NOT ACTUAL_LENGTH EQUAL ${EXPECTED_LENGTH} OR
     NOT "${VALUE}" MATCHES "^[0-9a-f]+$")
    obs_fail(${CODE} "${LABEL} must be ${EXPECTED_LENGTH} lowercase hex characters")
  endif()
endfunction()

# Build a valid synthetic human_observed document independent of the committed
# file's current state. The caller then breaks exactly one aspect to prove the
# strict checks are real. Controls never edit the committed document.
function(obs_synthetic_document OUT_VAR)
  set(SYNTHETIC_HASH
    "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef")
  set(TEXT "---\nstatus: human_observed\n---\n\n")
  string(APPEND TEXT "## Identity\n\n| Field | Value |\n|---|---|\n")
  string(APPEND TEXT "| Observation date (UTC) | 2026-12-10 |\n")
  string(APPEND TEXT "| Source commit | `0123456789abcdef0123456789abcdef01234567` |\n")
  string(APPEND TEXT "| Host SHA-256 | `${SYNTHETIC_HASH}` |\n")
  string(APPEND TEXT "| Beacon Relay F6 image SHA-256 | `${SYNTHETIC_HASH}` |\n")
  string(APPEND TEXT "| Beacon Relay F4 image SHA-256 | `${SYNTHETIC_HASH}` |\n")
  string(APPEND TEXT "| Observed video driver | `cocoa` |\n")
  string(APPEND TEXT "| Observed audio driver | `coreaudio` |\n\n")
  string(APPEND TEXT "## Observation checklist\n\n")
  string(APPEND TEXT "| Check | What to observe | Result |\n|---|---|---|\n")
  string(APPEND TEXT "| window | Window opens | observed (owner) |\n")
  string(APPEND TEXT "| title | Title shows the game | observed (owner) |\n")
  string(APPEND TEXT "| start | Start begins play | observed (owner) |\n")
  string(APPEND TEXT "| movement | Movement moves | observed (owner) |\n")
  string(APPEND TEXT "| readout | Readout shows n/N | automated (lane) |\n")
  string(APPEND TEXT "| collection | Collection advances | automated (lane) |\n")
  string(APPEND TEXT "| completion | Completion finishes | automated (lane) |\n")
  string(APPEND TEXT "| audio cue | audio cue is audible | automated (lane) |\n")
  string(APPEND TEXT "| pause/focus | Pause/focus pauses | automated (lane) |\n")
  string(APPEND TEXT "| reset | Reset returns | automated (lane) |\n")
  string(APPEND TEXT "| exit | Exit returns | observed (owner) + automated (lane) |\n\n")
  string(APPEND TEXT "## Evidence limits\n\n")
  string(APPEND TEXT "Not hardware proof, not other-platform proof, not a performance claim and not independent-oracle proof.\n")
  set(${OUT_VAR} "${TEXT}" PARENT_SCOPE)
endfunction()

file(READ "${TWX_OBSERVATION_DOC}" OBS_TEXT)

if(DEFINED TWX_OBSERVATION_CONTROL AND NOT "${TWX_OBSERVATION_CONTROL}" STREQUAL "")
  set(CONTROL "${TWX_OBSERVATION_CONTROL}")
  obs_synthetic_document(OBS_TEXT)
  if(CONTROL STREQUAL "passed")
    string(REPLACE "status: human_observed"
      "status: passed" OBS_TEXT "${OBS_TEXT}")
  elseif(CONTROL STREQUAL "missing-field")
    string(REPLACE "audio cue" "audio" OBS_TEXT "${OBS_TEXT}")
  elseif(CONTROL STREQUAL "absolute-path")
    string(APPEND OBS_TEXT "\n/Users/example/private/capture.png\n")
  elseif(CONTROL STREQUAL "missing-limits")
    string(REPLACE "independent-oracle" "independent" OBS_TEXT "${OBS_TEXT}")
  elseif(CONTROL STREQUAL "human-observed-pending-row")
    obs_replace_first("${OBS_TEXT}" "| observed (owner) |" "| pending |" OBS_TEXT)
  elseif(CONTROL STREQUAL "human-observed-placeholder-driver")
    string(REPLACE "| Observed video driver | `cocoa` |"
      "| Observed video driver | `<name>` |" OBS_TEXT "${OBS_TEXT}")
  elseif(CONTROL STREQUAL "human-observed-placeholder-date")
    string(REPLACE "| Observation date (UTC) | 2026-12-10 |"
      "| Observation date (UTC) | YYYY-MM-DD |" OBS_TEXT "${OBS_TEXT}")
  else()
    obs_fail(OWNER_OBSERVATION_INPUT "unknown TWX_OBSERVATION_CONTROL ${CONTROL}")
  endif()
endif()

# Status vocabulary: exactly the two allowed values; `passed` is forbidden.
string(REGEX MATCH "status: ([A-Za-z_]+)" OBS_STATUS_MATCH "${OBS_TEXT}")
set(OBS_STATUS "${CMAKE_MATCH_1}")
if(OBS_STATUS STREQUAL "passed")
  obs_fail(OWNER_OBSERVATION_STATUS "passed is forbidden for the human result")
elseif(NOT OBS_STATUS STREQUAL "pending_human_observation" AND
       NOT OBS_STATUS STREQUAL "human_observed")
  obs_fail(OWNER_OBSERVATION_STATUS
    "status must be pending_human_observation or human_observed")
endif()

foreach(TOKEN IN LISTS OBS_CHECKLIST_TOKENS)
  string(FIND "${OBS_TEXT}" "${TOKEN}" TOKEN_POSITION)
  if(TOKEN_POSITION EQUAL -1)
    obs_fail(OWNER_OBSERVATION_FIELD "missing checklist token '${TOKEN}'")
  endif()
endforeach()

foreach(LIMIT IN LISTS OBS_LIMIT_TOKENS)
  string(FIND "${OBS_TEXT}" "${LIMIT}" LIMIT_POSITION)
  if(LIMIT_POSITION EQUAL -1)
    obs_fail(OWNER_OBSERVATION_LIMIT "missing evidence limit '${LIMIT}'")
  endif()
endforeach()

foreach(PATH_MARKER IN ITEMS "/Users/" "/private/" "/home/" "C:\\" "~/" "file://")
  string(FIND "${OBS_TEXT}" "${PATH_MARKER}" PATH_POSITION)
  if(NOT PATH_POSITION EQUAL -1)
    obs_fail(OWNER_OBSERVATION_PATH
      "private or absolute path marker '${PATH_MARKER}' is present")
  endif()
endforeach()

if(OBS_STATUS STREQUAL "human_observed")
  obs_row_value_at("${OBS_TEXT}" "Observation date (UTC)" 0 OBS_DATE)
  if(NOT OBS_DATE MATCHES
      "^[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]$")
    obs_fail(OWNER_OBSERVATION_HASH
      "observation date must be a real YYYY-MM-DD value, not a placeholder")
  endif()
  string(SUBSTRING "${OBS_DATE}" 0 4 OBS_YEAR)
  string(SUBSTRING "${OBS_DATE}" 5 2 OBS_MONTH)
  string(SUBSTRING "${OBS_DATE}" 8 2 OBS_DAY)
  # Strip leading zeros so the numeric comparisons read decimal values.
  string(REGEX REPLACE "^0+" "" OBS_MONTH_NUM "${OBS_MONTH}")
  string(REGEX REPLACE "^0+" "" OBS_DAY_NUM "${OBS_DAY}")
  if("${OBS_MONTH_NUM}" STREQUAL "")
    set(OBS_MONTH_NUM 0)
  endif()
  if("${OBS_DAY_NUM}" STREQUAL "")
    set(OBS_DAY_NUM 0)
  endif()
  if(OBS_MONTH_NUM LESS 1 OR OBS_MONTH_NUM GREATER 12 OR
     OBS_DAY_NUM LESS 1)
    obs_fail(OWNER_OBSERVATION_HASH "observation date is out of range")
  endif()
  # Validate the day against the month, including leap-year February, so an
  # impossible date such as 2026-02-31 cannot pass as a real observation date.
  set(OBS_DAYS_IN_MONTH 31 28 31 30 31 30 31 31 30 31 30 31)
  math(EXPR OBS_MONTH_INDEX "${OBS_MONTH_NUM} - 1")
  list(GET OBS_DAYS_IN_MONTH ${OBS_MONTH_INDEX} OBS_MAX_DAY)
  if(OBS_MONTH_NUM EQUAL 2)
    math(EXPR OBS_LEAP4 "${OBS_YEAR} % 4")
    math(EXPR OBS_LEAP100 "${OBS_YEAR} % 100")
    math(EXPR OBS_LEAP400 "${OBS_YEAR} % 400")
    set(OBS_LEAP_YEAR FALSE)
    if(OBS_LEAP4 EQUAL 0)
      if(NOT OBS_LEAP100 EQUAL 0 OR OBS_LEAP400 EQUAL 0)
        set(OBS_LEAP_YEAR TRUE)
      endif()
    endif()
    if(OBS_LEAP_YEAR)
      set(OBS_MAX_DAY 29)
    endif()
  endif()
  if(OBS_DAY_NUM GREATER OBS_MAX_DAY)
    obs_fail(OWNER_OBSERVATION_HASH "observation date is out of range")
  endif()

  obs_row_value_at("${OBS_TEXT}" "Source commit" 0 OBS_COMMIT)
  obs_require_hex("${OBS_COMMIT}" 40 "source commit" OWNER_OBSERVATION_HASH)
  foreach(HASH_LABEL IN ITEMS
      "Host SHA-256" "Beacon Relay F6 image SHA-256" "Beacon Relay F4 image SHA-256")
    obs_row_value_at("${OBS_TEXT}" "${HASH_LABEL}" 0 OBS_HASH)
    obs_require_hex("${OBS_HASH}" 64 "${HASH_LABEL}" OWNER_OBSERVATION_HASH)
  endforeach()

  foreach(TOKEN IN LISTS OBS_CHECKLIST_TOKENS)
    obs_row_value_at("${OBS_TEXT}" "${TOKEN}" 1 OBS_RESULT)
    if(NOT OBS_RESULT MATCHES "^(observed|automated)")
      obs_fail(OWNER_OBSERVATION_FIELD
        "checklist row '${TOKEN}' must be observed or automated, not '${OBS_RESULT}'")
    endif()
  endforeach()
  # The real window, title, start and movement are the irreducible human core;
  # mechanical rows may carry named automated evidence instead.
  foreach(CORE IN ITEMS window title start movement)
    obs_row_value_at("${OBS_TEXT}" "${CORE}" 1 OBS_RESULT)
    if(NOT OBS_RESULT MATCHES "^observed")
      obs_fail(OWNER_OBSERVATION_FIELD
        "core checklist row '${CORE}' must be owner-observed")
    endif()
  endforeach()

  obs_row_value_at("${OBS_TEXT}" "Observed video driver" 0 OBS_VIDEO_DRIVER)
  obs_row_value_at("${OBS_TEXT}" "Observed audio driver" 0 OBS_AUDIO_DRIVER)
  foreach(DRIVER IN ITEMS "${OBS_VIDEO_DRIVER}" "${OBS_AUDIO_DRIVER}")
    string(REPLACE "`" "" DRIVER "${DRIVER}")
    string(STRIP "${DRIVER}" DRIVER)
    string(TOLOWER "${DRIVER}" DRIVER_LOWER)
    if(DRIVER STREQUAL "" OR DRIVER MATCHES "<[^>]*>" OR
       DRIVER_LOWER STREQUAL "dummy")
      obs_fail(OWNER_OBSERVATION_DRIVER
        "observed drivers must be real names, not placeholders or dummy")
    endif()
  endforeach()
endif()

message(STATUS "OWNER_OBSERVATION_OK: status=${OBS_STATUS}")
