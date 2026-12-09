cmake_minimum_required(VERSION 3.21)

include("${CMAKE_CURRENT_LIST_DIR}/fixtures/tia_object_model.lock.cmake")

if(DEFINED TWX_TIA_OBJECT_MODEL_DIR AND
   NOT "${TWX_TIA_OBJECT_MODEL_DIR}" STREQUAL "")
  set(TWX_TIA_OBJECT_HEADER_DIR "${TWX_TIA_OBJECT_MODEL_DIR}")
else()
  set(TWX_TIA_OBJECT_HEADER_DIR "${CMAKE_CURRENT_LIST_DIR}/fixtures")
endif()

function(twx_tia_object_check_header header_path expected_sha256)
  file(SHA256 "${header_path}" actual_sha256)
  if(NOT actual_sha256 STREQUAL expected_sha256)
    message(FATAL_ERROR
      "TIA_OBJECT_MODEL_FREEZE_MISMATCH: ${header_path} "
      "expected=${expected_sha256} actual=${actual_sha256}")
  endif()
endfunction()

twx_tia_object_check_header(
  "${TWX_TIA_OBJECT_HEADER_DIR}/tia_object_model.h"
  "${TWX_TIA_OBJECT_MODEL_SHA256}")
twx_tia_object_check_header(
  "${TWX_TIA_OBJECT_HEADER_DIR}/tia_object_anchors.h"
  "${TWX_TIA_OBJECT_ANCHORS_SHA256}")
twx_tia_object_check_header(
  "${TWX_TIA_OBJECT_HEADER_DIR}/tia_object_scenarios.h"
  "${TWX_TIA_OBJECT_SCENARIOS_SHA256}")

message(STATUS "TIA_OBJECT_MODEL_FREEZE_PASS")
