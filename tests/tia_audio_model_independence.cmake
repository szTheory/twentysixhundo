cmake_minimum_required(VERSION 3.21)

if(NOT DEFINED TWX_TIA_AUDIO_BASELINE OR
   NOT DEFINED TWX_TIA_AUDIO_MODEL_COMMIT OR
   "${TWX_TIA_AUDIO_BASELINE}" STREQUAL "" OR
   "${TWX_TIA_AUDIO_MODEL_COMMIT}" STREQUAL "")
  message(FATAL_ERROR
    "TIA_AUDIO_MODEL_INDEPENDENCE_FAIL: baseline and model commit are required")
endif()

# A gate over an empty range is not evidence of independence.
if("${TWX_TIA_AUDIO_BASELINE}" STREQUAL "${TWX_TIA_AUDIO_MODEL_COMMIT}")
  message(FATAL_ERROR
    "TIA_AUDIO_MODEL_INDEPENDENCE_FAIL: baseline equals model commit")
endif()

execute_process(
  COMMAND git diff --name-only
    "${TWX_TIA_AUDIO_BASELINE}..${TWX_TIA_AUDIO_MODEL_COMMIT}"
  WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/.."
  OUTPUT_VARIABLE TWX_TIA_AUDIO_CHANGED
  ERROR_VARIABLE TWX_TIA_AUDIO_GIT_ERROR
  RESULT_VARIABLE TWX_TIA_AUDIO_GIT_RESULT)

if(NOT TWX_TIA_AUDIO_GIT_RESULT EQUAL 0)
  message(FATAL_ERROR
    "TIA_AUDIO_MODEL_INDEPENDENCE_FAIL: git diff failed: ${TWX_TIA_AUDIO_GIT_ERROR}")
endif()

string(REPLACE "\r\n" "\n" TWX_TIA_AUDIO_CHANGED "${TWX_TIA_AUDIO_CHANGED}")
string(STRIP "${TWX_TIA_AUDIO_CHANGED}" TWX_TIA_AUDIO_CHANGED_STRIPPED)
if("${TWX_TIA_AUDIO_CHANGED_STRIPPED}" STREQUAL "")
  message(FATAL_ERROR
    "TIA_AUDIO_MODEL_INDEPENDENCE_FAIL: empty change set between baseline and model commit")
endif()

string(REPLACE "\n" ";" TWX_TIA_AUDIO_CHANGED_LIST "${TWX_TIA_AUDIO_CHANGED}")
foreach(TWX_TIA_AUDIO_PATH IN LISTS TWX_TIA_AUDIO_CHANGED_LIST)
  if(TWX_TIA_AUDIO_PATH MATCHES "^src/" OR
     TWX_TIA_AUDIO_PATH MATCHES "^include/")
    message(FATAL_ERROR
      "TIA_AUDIO_MODEL_INDEPENDENCE_FAIL: project path in model commit: ${TWX_TIA_AUDIO_PATH}")
  endif()
endforeach()

# The model commit range alone cannot prove a later header edit did not add a
# project include, so inspect the frozen headers themselves. Only the
# #include directives are checked; prose may mention src/tia.c.
set(TWX_TIA_AUDIO_HEADERS
  "${CMAKE_CURRENT_LIST_DIR}/fixtures/tia_audio_model.h"
  "${CMAKE_CURRENT_LIST_DIR}/fixtures/tia_audio_scenarios.h"
  "${CMAKE_CURRENT_LIST_DIR}/fixtures/tia_audio_anchors.h")
foreach(TWX_TIA_AUDIO_HEADER IN LISTS TWX_TIA_AUDIO_HEADERS)
  file(READ "${TWX_TIA_AUDIO_HEADER}" TWX_TIA_AUDIO_HEADER_TEXT)
  string(REPLACE "\r\n" "\n" TWX_TIA_AUDIO_HEADER_TEXT
    "${TWX_TIA_AUDIO_HEADER_TEXT}")
  string(REPLACE "\n" ";" TWX_TIA_AUDIO_HEADER_LINES
    "${TWX_TIA_AUDIO_HEADER_TEXT}")
  foreach(TWX_TIA_AUDIO_LINE IN LISTS TWX_TIA_AUDIO_HEADER_LINES)
    if(TWX_TIA_AUDIO_LINE MATCHES "^[ \t]*#include")
      if(TWX_TIA_AUDIO_LINE MATCHES "src/" OR
         TWX_TIA_AUDIO_LINE MATCHES "include/" OR
         TWX_TIA_AUDIO_LINE MATCHES "\\.\\.")
        message(FATAL_ERROR
          "TIA_AUDIO_MODEL_INDEPENDENCE_FAIL: project include in "
          "${TWX_TIA_AUDIO_HEADER}: ${TWX_TIA_AUDIO_LINE}")
      endif()
    endif()
  endforeach()
endforeach()

message(STATUS "TIA_AUDIO_MODEL_INDEPENDENCE_PASS")
