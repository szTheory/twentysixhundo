cmake_minimum_required(VERSION 3.21)
set(ENV{SDL_VIDEO_DRIVER} dummy)
set(ENV{SDL_AUDIO_DRIVER} dummy)
include("${CMAKE_CURRENT_LIST_DIR}/../../scripts/perf-snapshot-report.cmake")

function(check_snapshot_report LABEL OUTPUT EXPECTED)
  twx_perf_snapshot_report_valid("${OUTPUT}" VALID)
  if(EXPECTED AND NOT VALID)
    message(FATAL_ERROR "PERF_REPORT_CONTROL_FAILURE: accepted receipt rejected: ${LABEL}")
  elseif(NOT EXPECTED AND VALID)
    message(FATAL_ERROR "PERF_REPORT_CONTROL_FAILURE: malformed receipt accepted: ${LABEL}")
  endif()
endfunction()

check_snapshot_report("valid exact extent"
  "SNAPSHOT_PERF_REPORT status=PASS profile=NTSC_COLOR snapshot_size_bytes=692 batches=20" TRUE)
check_snapshot_report("size on a separate line"
  "SNAPSHOT_PERF_REPORT status=PASS profile=NTSC_COLOR\nsnapshot_size_bytes=692" FALSE)
check_snapshot_report("near-matching extent"
  "SNAPSHOT_PERF_REPORT status=PASS profile=NTSC_COLOR snapshot_size_bytes=6920 batches=20" FALSE)
check_snapshot_report("superseded format-3 extent"
  "SNAPSHOT_PERF_REPORT status=PASS profile=NTSC_COLOR snapshot_size_bytes=386 batches=20" FALSE)
check_snapshot_report("superseded format-4 extent"
  "SNAPSHOT_PERF_REPORT status=PASS profile=NTSC_COLOR snapshot_size_bytes=393 batches=20" FALSE)
check_snapshot_report("superseded format-5 extent"
  "SNAPSHOT_PERF_REPORT status=PASS profile=NTSC_COLOR snapshot_size_bytes=561 batches=20" FALSE)
check_snapshot_report("superseded format-6 extent"
  "SNAPSHOT_PERF_REPORT status=PASS profile=NTSC_COLOR snapshot_size_bytes=562 batches=20" FALSE)
check_snapshot_report("failed status"
  "SNAPSHOT_PERF_REPORT status=FAIL profile=NTSC_COLOR snapshot_size_bytes=692" FALSE)
check_snapshot_report("status prefix"
  "SNAPSHOT_PERF_REPORT status=PASSING profile=NTSC_COLOR snapshot_size_bytes=692" FALSE)
check_snapshot_report("duplicate passing report"
  "SNAPSHOT_PERF_REPORT status=PASS snapshot_size_bytes=692\nSNAPSHOT_PERF_REPORT status=PASS snapshot_size_bytes=692" FALSE)
check_snapshot_report("extra report with another status"
  "SNAPSHOT_PERF_REPORT status=PASS snapshot_size_bytes=692\nSNAPSHOT_PERF_REPORT status=FAIL snapshot_size_bytes=692" FALSE)
message(STATUS "PERF_REPORT_CONTROLS_PASS: exact extent, line binding, status and uniqueness")
message(STATUS "PERF_SNAPSHOT_REPORT_CONTROLS_PASS extent=692 stale=562")

# The matcher controls above need no built perf executable. TWX_PERF_REPORT_ONLY
# stops the script here so they can be exercised without the 2048 image; the
# full run_case controls below run through the SDL3-ON qualification.
if(TWX_PERF_REPORT_ONLY)
  return()
endif()

function(run_case CONTROL EXPECTED)
  execute_process(COMMAND "${TWX_PERF_EXE}" "${TWX_GAME2048_IMAGE}" --short ${CONTROL}
    RESULT_VARIABLE R OUTPUT_VARIABLE O ERROR_VARIABLE E TIMEOUT 15)
  if(CONTROL STREQUAL "")
    if(NOT R STREQUAL "0" OR NOT O MATCHES "PERF_SHORT_PASS:")
      message(FATAL_ERROR "PERF_HARNESS_FAILURE: baseline ${R}\n${O}${E}")
    endif()
  elseif(NOT R STREQUAL "1" OR NOT E MATCHES "${EXPECTED}:" OR O MATCHES "PERF_REPORT:")
    message(FATAL_ERROR "PERF_CONTROL_FAILURE: ${CONTROL} result=${R}\n${O}${E}")
  endif()
  message(STATUS "PERF_CONTROL: ${CONTROL} intended=${EXPECTED} result=${R}")
endfunction()
run_case("" PASS)
run_case(wrong-board BOARD_MISMATCH)
run_case(wrong-score SCORE_MISMATCH)
run_case(wrong-rng STATE_MISMATCH)
run_case(no-progress NO_PROGRESS)
run_case(wrong-pixel PIXEL_MISMATCH)
run_case(wrong-audio AUDIO_MISMATCH)
message(STATUS "PERF_CONTROLS_PASS: board score RNG progress pixel audio rejected before report")
