cmake_minimum_required(VERSION 3.21)

if(NOT DEFINED TWX_TIA_OBJECT_BASELINE OR
   NOT DEFINED TWX_TIA_OBJECT_MODEL_COMMIT OR
   "${TWX_TIA_OBJECT_BASELINE}" STREQUAL "" OR
   "${TWX_TIA_OBJECT_MODEL_COMMIT}" STREQUAL "")
  message(FATAL_ERROR
    "TIA_OBJECT_MODEL_INDEPENDENCE_FAIL: baseline and model commit are required")
endif()

# A gate over an empty range is not evidence of independence.
if("${TWX_TIA_OBJECT_BASELINE}" STREQUAL "${TWX_TIA_OBJECT_MODEL_COMMIT}")
  message(FATAL_ERROR
    "TIA_OBJECT_MODEL_INDEPENDENCE_FAIL: baseline equals model commit")
endif()

execute_process(
  COMMAND git diff --name-only
    "${TWX_TIA_OBJECT_BASELINE}..${TWX_TIA_OBJECT_MODEL_COMMIT}"
  WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/.."
  OUTPUT_VARIABLE TWX_TIA_OBJECT_CHANGED
  ERROR_VARIABLE TWX_TIA_OBJECT_GIT_ERROR
  RESULT_VARIABLE TWX_TIA_OBJECT_GIT_RESULT)

if(NOT TWX_TIA_OBJECT_GIT_RESULT EQUAL 0)
  message(FATAL_ERROR
    "TIA_OBJECT_MODEL_INDEPENDENCE_FAIL: git diff failed: ${TWX_TIA_OBJECT_GIT_ERROR}")
endif()

string(REPLACE "\r\n" "\n" TWX_TIA_OBJECT_CHANGED "${TWX_TIA_OBJECT_CHANGED}")
string(STRIP "${TWX_TIA_OBJECT_CHANGED}" TWX_TIA_OBJECT_CHANGED_STRIPPED)
if("${TWX_TIA_OBJECT_CHANGED_STRIPPED}" STREQUAL "")
  message(FATAL_ERROR
    "TIA_OBJECT_MODEL_INDEPENDENCE_FAIL: empty change set between baseline and model commit")
endif()

string(REPLACE "\n" ";" TWX_TIA_OBJECT_CHANGED_LIST "${TWX_TIA_OBJECT_CHANGED}")
foreach(TWX_TIA_OBJECT_PATH IN LISTS TWX_TIA_OBJECT_CHANGED_LIST)
  if(TWX_TIA_OBJECT_PATH MATCHES "^src/" OR
     TWX_TIA_OBJECT_PATH MATCHES "^include/")
    message(FATAL_ERROR
      "TIA_OBJECT_MODEL_INDEPENDENCE_FAIL: project path in model commit: ${TWX_TIA_OBJECT_PATH}")
  endif()
endforeach()

# The model commit range alone cannot prove a later header edit did not add a
# project include, so inspect the frozen headers themselves. Only the
# #include directives are checked; prose may mention src/tia.c.
set(TWX_TIA_OBJECT_HEADERS
  "${CMAKE_CURRENT_LIST_DIR}/fixtures/tia_object_model.h"
  "${CMAKE_CURRENT_LIST_DIR}/fixtures/tia_object_anchors.h"
  "${CMAKE_CURRENT_LIST_DIR}/fixtures/tia_object_scenarios.h")
foreach(TWX_TIA_OBJECT_HEADER IN LISTS TWX_TIA_OBJECT_HEADERS)
  file(READ "${TWX_TIA_OBJECT_HEADER}" TWX_TIA_OBJECT_HEADER_TEXT)
  string(REPLACE "\r\n" "\n" TWX_TIA_OBJECT_HEADER_TEXT
    "${TWX_TIA_OBJECT_HEADER_TEXT}")
  string(REPLACE "\n" ";" TWX_TIA_OBJECT_HEADER_LINES
    "${TWX_TIA_OBJECT_HEADER_TEXT}")
  foreach(TWX_TIA_OBJECT_LINE IN LISTS TWX_TIA_OBJECT_HEADER_LINES)
    if(TWX_TIA_OBJECT_LINE MATCHES "^[ \t]*#include")
      if(TWX_TIA_OBJECT_LINE MATCHES "src/" OR
         TWX_TIA_OBJECT_LINE MATCHES "include/" OR
         TWX_TIA_OBJECT_LINE MATCHES "\\.\\.")
        message(FATAL_ERROR
          "TIA_OBJECT_MODEL_INDEPENDENCE_FAIL: project include in "
          "${TWX_TIA_OBJECT_HEADER}: ${TWX_TIA_OBJECT_LINE}")
      endif()
    endif()
  endforeach()
endforeach()

message(STATUS "TIA_OBJECT_MODEL_INDEPENDENCE_PASS")
