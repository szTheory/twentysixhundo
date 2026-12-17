cmake_minimum_required(VERSION 3.21)

include("${CMAKE_CURRENT_LIST_DIR}/fixtures/tia_audio_model.lock.cmake")

if(DEFINED TWX_TIA_AUDIO_MODEL_DIR AND
   NOT "${TWX_TIA_AUDIO_MODEL_DIR}" STREQUAL "")
  set(TWX_TIA_AUDIO_HEADER_DIR "${TWX_TIA_AUDIO_MODEL_DIR}")
else()
  set(TWX_TIA_AUDIO_HEADER_DIR "${CMAKE_CURRENT_LIST_DIR}/fixtures")
endif()

function(twx_tia_audio_check_header header_path expected_sha256)
  file(SHA256 "${header_path}" actual_sha256)
  if(NOT actual_sha256 STREQUAL expected_sha256)
    message(FATAL_ERROR
      "TIA_AUDIO_MODEL_FREEZE_MISMATCH: ${header_path} "
      "expected=${expected_sha256} actual=${actual_sha256}")
  endif()
endfunction()

twx_tia_audio_check_header(
  "${TWX_TIA_AUDIO_HEADER_DIR}/tia_audio_model.h"
  "${TWX_TIA_AUDIO_MODEL_SHA256}")
twx_tia_audio_check_header(
  "${TWX_TIA_AUDIO_HEADER_DIR}/tia_audio_scenarios.h"
  "${TWX_TIA_AUDIO_SCENARIOS_SHA256}")
twx_tia_audio_check_header(
  "${TWX_TIA_AUDIO_HEADER_DIR}/tia_audio_anchors.h"
  "${TWX_TIA_AUDIO_ANCHORS_SHA256}")

message(STATUS "TIA_AUDIO_MODEL_FREEZE_PASS")
