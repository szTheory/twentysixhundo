cmake_minimum_required(VERSION 3.21)

# Phase 45 SWEEP-01 capture evidence verify driver.
#
# It configures a dedicated harness build under build/phase45-harness, authors
# the frame-stall and frame-probe guests with the existing diagnostic recipe,
# and proves the new receipt evidence end-to-end. The build directory is kept
# for later plans; only the authored fixture scratch root is removed after the
# check.
#
# Every failure is a fixed literal: a fixture path, title, image digest or
# cartridge byte is never interpolated into a diagnostic.

get_filename_component(TWX_PROJECT_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." REALPATH)
set(TWX_BUILD_ROOT "${TWX_PROJECT_ROOT}/build")
set(TWX_HARNESS_BUILD "${TWX_BUILD_ROOT}/phase45-harness")

if(CMAKE_HOST_WIN32)
  set(TWX_EXECUTABLE_SUFFIX ".exe")
else()
  set(TWX_EXECUTABLE_SUFFIX "")
endif()

# One containment-and-delete discipline for every scratch root, the same
# implementation scripts/check.cmake and scripts/sweep.cmake use. Each root is
# created fresh for this run under a random name and carries the canonical
# `.twx-check-owner` marker with a token this script knows, so no leftover
# directory is ever deleted on trust.
include("${TWX_PROJECT_ROOT}/scripts/owned-tree.cmake")
string(RANDOM LENGTH 24 ALPHABET 0123456789abcdef TWX_RUN_TOKEN)
set(TWX_SCRATCH "${TWX_HARNESS_BUILD}/sweep-capture-${TWX_RUN_TOKEN}")

if(IS_SYMLINK "${TWX_BUILD_ROOT}")
  message(FATAL_ERROR "HARNESS_FAILURE: the build root is a symlink")
endif()
file(MAKE_DIRECTORY "${TWX_HARNESS_BUILD}")
file(REAL_PATH "${TWX_BUILD_ROOT}" TWX_BUILD_ROOT_REAL)
file(REAL_PATH "${TWX_HARNESS_BUILD}" TWX_HARNESS_BUILD_REAL)
cmake_path(IS_PREFIX TWX_BUILD_ROOT_REAL "${TWX_HARNESS_BUILD_REAL}" NORMALIZE
  TWX_HARNESS_WITHIN_BUILD)
if(NOT TWX_HARNESS_WITHIN_BUILD OR
   TWX_HARNESS_BUILD_REAL STREQUAL TWX_BUILD_ROOT_REAL)
  message(FATAL_ERROR
    "HARNESS_FAILURE: the harness build is not a build-tree scratch path")
endif()

# The authored fixture scratch root is created fresh under a random name, so a
# collision is a failure rather than a leftover to delete on trust.
if(EXISTS "${TWX_SCRATCH}" OR IS_SYMLINK "${TWX_SCRATCH}")
  message(FATAL_ERROR "HARNESS_FAILURE: the sweep scratch already exists")
endif()
file(MAKE_DIRECTORY "${TWX_SCRATCH}")
file(REAL_PATH "${TWX_SCRATCH}" TWX_SCRATCH_REAL)
cmake_path(IS_PREFIX TWX_BUILD_ROOT_REAL "${TWX_SCRATCH_REAL}" NORMALIZE
  TWX_SCRATCH_WITHIN_BUILD)
if(NOT TWX_SCRATCH_WITHIN_BUILD OR
   TWX_SCRATCH_REAL STREQUAL TWX_BUILD_ROOT_REAL)
  message(FATAL_ERROR
    "HARNESS_FAILURE: the sweep scratch is not a build-tree path")
endif()
set(TWX_SCRATCH "${TWX_SCRATCH_REAL}")
set(TWX_SCRATCH_MARKER "${TWX_SCRATCH}/.twx-check-owner")
file(WRITE "${TWX_SCRATCH_MARKER}" "${TWX_RUN_TOKEN}\n")

# Every branch removes the scratch through this one owned-tree call.
function(twx_sweep_capture_remove_scratch)
  twx_remove_owned_tree("${TWX_SCRATCH}" "${TWX_BUILD_ROOT_REAL}"
    "${TWX_SCRATCH_MARKER}" "${TWX_RUN_TOKEN}")
endfunction()

# A dedicated harness build keeps the canonical core build SDL-free and free
# of the title harness (research Pitfall 9).
execute_process(
  COMMAND "${CMAKE_COMMAND}" -S "${TWX_PROJECT_ROOT}" -B "${TWX_HARNESS_BUILD}"
    -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
    -DTWX_BUILD_TITLE_REPLAY_HARNESS=ON -DTWX_ENABLE_SDL3_HOST=OFF
  RESULT_VARIABLE TWX_CONFIGURE_RESULT
  OUTPUT_VARIABLE TWX_CONFIGURE_OUTPUT
  ERROR_VARIABLE TWX_CONFIGURE_ERROR
  TIMEOUT 300
)
if(NOT "${TWX_CONFIGURE_RESULT}" STREQUAL "0")
  message(FATAL_ERROR
    "HARNESS_FAILURE: the sweep capture build could not be configured")
endif()

execute_process(
  COMMAND "${CMAKE_COMMAND}" --build "${TWX_HARNESS_BUILD}" --config Release
    --target twx_title_replay diagnostic_recipe title_pc_trace --parallel 2
  RESULT_VARIABLE TWX_BUILD_RESULT
  OUTPUT_VARIABLE TWX_BUILD_OUTPUT
  ERROR_VARIABLE TWX_BUILD_ERROR
  TIMEOUT 300
)
if(NOT "${TWX_BUILD_RESULT}" STREQUAL "0")
  message(FATAL_ERROR
    "HARNESS_FAILURE: the sweep capture targets could not be built")
endif()

set(TWX_REPLAY_EXE
  "${TWX_HARNESS_BUILD}/tests/titles/twx_title_replay${TWX_EXECUTABLE_SUFFIX}")
set(TWX_RECIPE_EXE
  "${TWX_HARNESS_BUILD}/bin/diagnostic_recipe${TWX_EXECUTABLE_SUFFIX}")
foreach(TWX_TOOL IN ITEMS "${TWX_REPLAY_EXE}" "${TWX_RECIPE_EXE}")
  if(NOT EXISTS "${TWX_TOOL}" OR IS_DIRECTORY "${TWX_TOOL}" OR
     IS_SYMLINK "${TWX_TOOL}")
    message(FATAL_ERROR
      "HARNESS_FAILURE: an expected sweep executable is missing or unsafe")
  endif()
endforeach()

# The existing PC ring invariance lane still passes in this build.
find_program(TWX_CTEST ctest REQUIRED)
execute_process(
  COMMAND "${TWX_CTEST}" --test-dir "${TWX_HARNESS_BUILD}"
    -R "^title_pc_trace$" --output-on-failure
  RESULT_VARIABLE TWX_CTEST_RESULT
  OUTPUT_VARIABLE TWX_CTEST_OUTPUT
  ERROR_VARIABLE TWX_CTEST_ERROR
  TIMEOUT 120
)
if(NOT "${TWX_CTEST_RESULT}" STREQUAL "0")
  message(FATAL_ERROR "HARNESS_FAILURE: the title PC trace lane did not pass")
endif()

# Phase 45 Plan 04 fail-closed controls: zero, drop, planted, expected,
# timeout, sentinel, nonzero-exit and invalid-receipt. The parent runs every
# control and surfaces the selected one.
if(TWX_SWEEP_CAPTURE_CONTROL)
  if(NOT TWX_SWEEP_CAPTURE_CONTROL MATCHES
     "^(planted|zero|drop|expected|timeout|sentinel|nonzero_exit|invalid_receipt)$")
    message(FATAL_ERROR "HARNESS_FAILURE: unknown sweep control")
  endif()
  set(TWX_CONTROL_ROOT "${TWX_HARNESS_BUILD}/sweep-controls-${TWX_RUN_TOKEN}")
  if(EXISTS "${TWX_CONTROL_ROOT}" OR IS_SYMLINK "${TWX_CONTROL_ROOT}")
    message(FATAL_ERROR "HARNESS_FAILURE: the control root already exists")
  endif()
  file(MAKE_DIRECTORY "${TWX_CONTROL_ROOT}")
  file(REAL_PATH "${TWX_CONTROL_ROOT}" TWX_CONTROL_ROOT_REAL)
  cmake_path(IS_PREFIX TWX_BUILD_ROOT_REAL "${TWX_CONTROL_ROOT_REAL}" NORMALIZE
    TWX_CONTROL_WITHIN_BUILD)
  if(NOT TWX_CONTROL_WITHIN_BUILD OR
     TWX_CONTROL_ROOT_REAL STREQUAL TWX_BUILD_ROOT_REAL)
    message(FATAL_ERROR
      "HARNESS_FAILURE: the control root is not a build-tree path")
  endif()
  set(TWX_CONTROL_ROOT "${TWX_CONTROL_ROOT_REAL}")
  set(TWX_CONTROL_MARKER "${TWX_CONTROL_ROOT}/.twx-check-owner")
  file(WRITE "${TWX_CONTROL_MARKER}" "${TWX_RUN_TOKEN}\n")
  file(MAKE_DIRECTORY
    "${TWX_CONTROL_ROOT}/zero" "${TWX_CONTROL_ROOT}/drop"
    "${TWX_CONTROL_ROOT}/planted" "${TWX_CONTROL_ROOT}/timeout"
    "${TWX_CONTROL_ROOT}/expected")

  function(twx_control_author DIR GUEST)
    execute_process(
      COMMAND "${TWX_RECIPE_EXE}" "${DIR}/${GUEST}.a26" "${GUEST}"
      TIMEOUT 60
      RESULT_VARIABLE TWX_CONTROL_RECIPE_RESULT
      OUTPUT_VARIABLE TWX_CONTROL_RECIPE_OUTPUT
      ERROR_VARIABLE TWX_CONTROL_RECIPE_ERROR
    )
    if(NOT "${TWX_CONTROL_RECIPE_RESULT}" STREQUAL "0")
      message(FATAL_ERROR
        "HARNESS_FAILURE: a control fixture could not be generated")
    endif()
    file(SHA256 "${DIR}/${GUEST}.a26" TWX_CONTROL_SHA256)
    file(SIZE "${DIR}/${GUEST}.a26" TWX_CONTROL_SIZE)
    file(WRITE "${DIR}/${GUEST}.manifest"
      "title=${GUEST}\n"
      "mapper=unbanked-4k\n"
      "image=${GUEST}.a26\n"
      "extent=${TWX_CONTROL_SIZE}\n"
      "sha256=${TWX_CONTROL_SHA256}\n"
      "chunk=228\n"
      "call_cap=400\n"
    )
  endfunction()
  twx_control_author("${TWX_CONTROL_ROOT}/planted" frame-stall)
  twx_control_author("${TWX_CONTROL_ROOT}/drop" frame-probe)
  twx_control_author("${TWX_CONTROL_ROOT}/timeout" frame-probe)

  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      -DTWX_SWEEP_EXE=${TWX_REPLAY_EXE}
      -DTWX_SWEEP_FIXTURE_DIR=${TWX_CONTROL_ROOT}/drop
      -DTWX_SWEEP_WORK=${TWX_CONTROL_ROOT}/work
      -DTWX_SWEEP_REPORT=${TWX_CONTROL_ROOT}/report.txt
      -DTWX_SWEEP_MODE=authored
      -DTWX_SWEEP_CONTROL=${TWX_SWEEP_CAPTURE_CONTROL}
      -DTWX_SWEEP_CONTROL_DEPTH=0
      -DTWX_SWEEP_ZERO_FIXTURE_DIR=${TWX_CONTROL_ROOT}/zero
      -DTWX_SWEEP_DROP_FIXTURE_DIR=${TWX_CONTROL_ROOT}/drop
      -DTWX_SWEEP_PLANTED_FIXTURE_DIR=${TWX_CONTROL_ROOT}/planted
      -DTWX_SWEEP_TIMEOUT_FIXTURE_DIR=${TWX_CONTROL_ROOT}/timeout
      -P "${TWX_PROJECT_ROOT}/scripts/sweep.cmake"
    TIMEOUT 600
    RESULT_VARIABLE TWX_CONTROL_RESULT
    OUTPUT_VARIABLE TWX_CONTROL_OUTPUT
    ERROR_VARIABLE TWX_CONTROL_ERROR
  )
  set(TWX_CONTROL_COMBINED "${TWX_CONTROL_OUTPUT}${TWX_CONTROL_ERROR}")
  if(TWX_SWEEP_CAPTURE_CONTROL STREQUAL "planted")
    if(NOT "${TWX_CONTROL_RESULT}" STREQUAL "0" OR
       NOT TWX_CONTROL_COMBINED MATCHES "SWEEP_CONTROLS_PASSED" OR
       NOT TWX_CONTROL_COMBINED MATCHES "presentation_refused:vsync_writes_0")
      message(FATAL_ERROR
        "HARNESS_FAILURE: the planted control did not land")
    endif()
  elseif(TWX_SWEEP_CAPTURE_CONTROL STREQUAL "zero")
    if("${TWX_CONTROL_RESULT}" STREQUAL "0" OR
       NOT TWX_CONTROL_COMBINED MATCHES "SWEEP_ZERO_PROGRAMS")
      message(FATAL_ERROR
        "HARNESS_FAILURE: the zero control did not fail")
    endif()
  elseif(TWX_SWEEP_CAPTURE_CONTROL STREQUAL "drop")
    if("${TWX_CONTROL_RESULT}" STREQUAL "0" OR
       NOT TWX_CONTROL_COMBINED MATCHES "SWEEP_RECEIPT_MISSING")
      message(FATAL_ERROR
        "HARNESS_FAILURE: the drop control did not fail")
    endif()
  elseif(TWX_SWEEP_CAPTURE_CONTROL STREQUAL "expected")
    if("${TWX_CONTROL_RESULT}" STREQUAL "0" OR
       NOT TWX_CONTROL_COMBINED MATCHES "SWEEP_EXPECTED_MISMATCH")
      message(FATAL_ERROR
        "HARNESS_FAILURE: the expected control did not fail")
    endif()
  elseif(TWX_SWEEP_CAPTURE_CONTROL STREQUAL "nonzero_exit")
    if("${TWX_CONTROL_RESULT}" STREQUAL "0" OR
       NOT TWX_CONTROL_COMBINED MATCHES "SWEEP_CONTROLS_PASSED" OR
       NOT TWX_CONTROL_COMBINED MATCHES "harness_failure:nonzero_exit")
      message(FATAL_ERROR
        "HARNESS_FAILURE: the nonzero-exit control did not fail")
    endif()
  elseif(TWX_SWEEP_CAPTURE_CONTROL STREQUAL "invalid_receipt")
    if("${TWX_CONTROL_RESULT}" STREQUAL "0" OR
       NOT TWX_CONTROL_COMBINED MATCHES "SWEEP_CONTROLS_PASSED" OR
       NOT TWX_CONTROL_COMBINED MATCHES "harness_failure:invalid_receipt")
      message(FATAL_ERROR
        "HARNESS_FAILURE: the invalid-receipt control did not fail")
    endif()
  elseif(TWX_SWEEP_CAPTURE_CONTROL STREQUAL "sentinel")
    if(NOT "${TWX_CONTROL_RESULT}" STREQUAL "0" OR
       NOT TWX_CONTROL_COMBINED MATCHES "SWEEP_CONTROLS_PASSED" OR
       NOT TWX_CONTROL_COMBINED MATCHES "SWEEP_SENTINEL_CONTROL_PASS")
      message(FATAL_ERROR
        "HARNESS_FAILURE: the sentinel control did not pass")
    endif()
    # Echo the sentinel evidence: both markers are fixed literals and the
    # sentinel report carries no title, path, receipt or digest.
    message(STATUS "${TWX_CONTROL_COMBINED}")
  else()
    if("${TWX_CONTROL_RESULT}" STREQUAL "0" OR
       NOT TWX_CONTROL_COMBINED MATCHES "harness_failure:timeout")
      message(FATAL_ERROR
        "HARNESS_FAILURE: the timeout control did not fail")
    endif()
  endif()
  twx_remove_owned_tree("${TWX_CONTROL_ROOT}" "${TWX_BUILD_ROOT_REAL}"
    "${TWX_CONTROL_MARKER}" "${TWX_RUN_TOKEN}")
  twx_sweep_capture_remove_scratch()
  message(STATUS
    "SWEEP_CAPTURE_CONTROL_PASS: ${TWX_SWEEP_CAPTURE_CONTROL}")
  return()
endif()

# Phase 45 Plan 06 private baseline: without TWX_SWEEP_PRIVATE_DIR the private
# path is an explicit not-run limit, never a zero-program distribution, and it
# writes no report. The control unsets the variable even if the caller's shell
# exported one, so the not-run branch is the branch under test.
if(TWX_SWEEP_CAPTURE_PRIVATE)
  unset(ENV{TWX_SWEEP_PRIVATE_DIR})
  set(TWX_PRIVATE_WORK "${TWX_HARNESS_BUILD}/sweep-private-work")
  set(TWX_PRIVATE_REPORT "${TWX_HARNESS_BUILD}/sweep-private-report.txt")
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      -DTWX_SWEEP_EXE=${TWX_REPLAY_EXE}
      -DTWX_SWEEP_WORK=${TWX_PRIVATE_WORK}
      -DTWX_SWEEP_REPORT=${TWX_PRIVATE_REPORT}
      -DTWX_SWEEP_MODE=private
      -P "${TWX_PROJECT_ROOT}/scripts/sweep.cmake"
    TIMEOUT 300
    RESULT_VARIABLE TWX_PRIVATE_RESULT
    OUTPUT_VARIABLE TWX_PRIVATE_OUTPUT
    ERROR_VARIABLE TWX_PRIVATE_ERROR
  )
  set(TWX_PRIVATE_COMBINED "${TWX_PRIVATE_OUTPUT}${TWX_PRIVATE_ERROR}")
  string(FIND "${TWX_PRIVATE_COMBINED}"
    "SWEEP_PRIVATE_NOT_RUN: private baseline not run — owner-supplied directory absent"
    TWX_PRIVATE_MARKER)
  if(NOT "${TWX_PRIVATE_RESULT}" STREQUAL "0" OR
     TWX_PRIVATE_MARKER EQUAL -1)
    message(FATAL_ERROR
      "HARNESS_FAILURE: the private not-run handoff did not print its fixed line")
  endif()
  if(EXISTS "${TWX_PRIVATE_REPORT}")
    message(FATAL_ERROR
      "HARNESS_FAILURE: the private not-run handoff wrote a report")
  endif()
  # Echo the fixed handoff line so the not-run limit is visible evidence.
  message(STATUS "${TWX_PRIVATE_COMBINED}")
  twx_sweep_capture_remove_scratch()
  message(STATUS "SWEEP_PRIVATE_CONTROL_PASS")
  return()
endif()

# Phase 45 edge coverage: the bounded receipt writer's overflow branch. A
# test-only build compiles the driver with a small capacity so a real receipt
# exceeds it; the run must fail with the fixed bound literal and leave no
# partial receipt file. The production 65536-byte bound is unchanged.
if(TWX_SWEEP_CAPTURE_OVERFLOW)
  execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${TWX_HARNESS_BUILD}" --config Release
      --target twx_title_replay_overflow --parallel 2
    RESULT_VARIABLE TWX_OVERFLOW_BUILD_RESULT
    OUTPUT_VARIABLE TWX_OVERFLOW_BUILD_OUTPUT
    ERROR_VARIABLE TWX_OVERFLOW_BUILD_ERROR
    TIMEOUT 300
  )
  if(NOT "${TWX_OVERFLOW_BUILD_RESULT}" STREQUAL "0")
    message(FATAL_ERROR
      "HARNESS_FAILURE: the receipt overflow target could not be built")
  endif()
  set(TWX_OVERFLOW_EXE
    "${TWX_HARNESS_BUILD}/tests/titles/twx_title_replay_overflow${TWX_EXECUTABLE_SUFFIX}")
  if(NOT EXISTS "${TWX_OVERFLOW_EXE}" OR IS_DIRECTORY "${TWX_OVERFLOW_EXE}" OR
     IS_SYMLINK "${TWX_OVERFLOW_EXE}")
    message(FATAL_ERROR
      "HARNESS_FAILURE: the receipt overflow executable is missing or unsafe")
  endif()

  execute_process(
    COMMAND "${TWX_RECIPE_EXE}" "${TWX_SCRATCH}/frame-stall.a26" frame-stall
    TIMEOUT 60
    RESULT_VARIABLE TWX_OVERFLOW_RECIPE_RESULT
    OUTPUT_VARIABLE TWX_OVERFLOW_RECIPE_OUTPUT
    ERROR_VARIABLE TWX_OVERFLOW_RECIPE_ERROR
  )
  if(NOT "${TWX_OVERFLOW_RECIPE_RESULT}" STREQUAL "0")
    message(FATAL_ERROR
      "HARNESS_FAILURE: the overflow fixture could not be generated")
  endif()
  file(SHA256 "${TWX_SCRATCH}/frame-stall.a26" TWX_OVERFLOW_SHA256)
  file(SIZE "${TWX_SCRATCH}/frame-stall.a26" TWX_OVERFLOW_SIZE)
  file(WRITE "${TWX_SCRATCH}/frame-stall.manifest"
    "title=frame-stall\n"
    "mapper=unbanked-4k\n"
    "image=frame-stall.a26\n"
    "extent=${TWX_OVERFLOW_SIZE}\n"
    "sha256=${TWX_OVERFLOW_SHA256}\n"
    "chunk=228\n"
    "call_cap=400\n"
  )

  set(TWX_OVERFLOW_RECEIPT "${TWX_SCRATCH}/overflow.receipt")
  execute_process(
    COMMAND "${TWX_OVERFLOW_EXE}" --fixture-dir "${TWX_SCRATCH}"
      --title frame-stall --receipt "${TWX_OVERFLOW_RECEIPT}" --capture on
    TIMEOUT 120
    RESULT_VARIABLE TWX_OVERFLOW_RESULT
    OUTPUT_VARIABLE TWX_OVERFLOW_OUTPUT
    ERROR_VARIABLE TWX_OVERFLOW_ERROR
  )
  set(TWX_OVERFLOW_COMBINED "${TWX_OVERFLOW_OUTPUT}${TWX_OVERFLOW_ERROR}")
  if("${TWX_OVERFLOW_RESULT}" STREQUAL "0")
    message(FATAL_ERROR
      "HARNESS_FAILURE: the receipt overflow run did not fail")
  endif()
  if(NOT TWX_OVERFLOW_COMBINED MATCHES
     "title replay receipt exceeded its bound")
    message(FATAL_ERROR
      "HARNESS_FAILURE: the receipt overflow run printed no bound literal")
  endif()
  if(EXISTS "${TWX_OVERFLOW_RECEIPT}")
    message(FATAL_ERROR
      "HARNESS_FAILURE: the receipt overflow run left a partial receipt")
  endif()
  twx_sweep_capture_remove_scratch()
  message(STATUS "SWEEP_CAPTURE_OVERFLOW_PASS")
  return()
endif()

# Phase 45 Plan 04 sweep mode: one manifest-backed frame-probe runs end-to-end
# through scripts/sweep.cmake to a receipt and a counts-only report under a
# contained work root.
if(TWX_SWEEP_CAPTURE_SWEEP)
  execute_process(
    COMMAND "${TWX_RECIPE_EXE}" "${TWX_SCRATCH}/frame-probe.a26" frame-probe
    TIMEOUT 60
    RESULT_VARIABLE TWX_RECIPE_RESULT
    OUTPUT_VARIABLE TWX_RECIPE_OUTPUT
    ERROR_VARIABLE TWX_RECIPE_ERROR
  )
  if(NOT "${TWX_RECIPE_RESULT}" STREQUAL "0")
    message(FATAL_ERROR
      "HARNESS_FAILURE: the sweep fixture could not be generated")
  endif()
  file(SHA256 "${TWX_SCRATCH}/frame-probe.a26" TWX_SWEEP_FIXTURE_SHA256)
  file(SIZE "${TWX_SCRATCH}/frame-probe.a26" TWX_SWEEP_FIXTURE_SIZE)
  file(WRITE "${TWX_SCRATCH}/frame-probe.manifest"
    "title=frame-probe\n"
    "mapper=unbanked-4k\n"
    "image=frame-probe.a26\n"
    "extent=${TWX_SWEEP_FIXTURE_SIZE}\n"
    "sha256=${TWX_SWEEP_FIXTURE_SHA256}\n"
    "chunk=228\n"
    "call_cap=400\n"
  )

  set(TWX_SWEEP_WORK "${TWX_HARNESS_BUILD}/sweep-work")
  set(TWX_SWEEP_REPORT "${TWX_SWEEP_WORK}/report.txt")
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      -DTWX_SWEEP_EXE=${TWX_REPLAY_EXE}
      -DTWX_SWEEP_FIXTURE_DIR=${TWX_SCRATCH}
      -DTWX_SWEEP_WORK=${TWX_SWEEP_WORK}
      -DTWX_SWEEP_REPORT=${TWX_SWEEP_REPORT}
      -DTWX_SWEEP_MODE=authored
      -DTWX_SWEEP_EXPECTED=strict
      -P "${TWX_PROJECT_ROOT}/scripts/sweep.cmake"
    TIMEOUT 300
    RESULT_VARIABLE TWX_SWEEP_RESULT
    OUTPUT_VARIABLE TWX_SWEEP_OUTPUT
    ERROR_VARIABLE TWX_SWEEP_ERROR
  )
  set(TWX_SWEEP_COMBINED "${TWX_SWEEP_OUTPUT}${TWX_SWEEP_ERROR}")
  if(NOT "${TWX_SWEEP_RESULT}" STREQUAL "0")
    message(FATAL_ERROR
      "HARNESS_FAILURE: the sweep stage did not pass: ${TWX_SWEEP_COMBINED}")
  endif()
  if(NOT TWX_SWEEP_COMBINED MATCHES "SWEEP_PASSED")
    message(FATAL_ERROR
      "HARNESS_FAILURE: the sweep stage printed no SWEEP_PASSED marker")
  endif()
  file(READ "${TWX_SWEEP_REPORT}" TWX_SWEEP_REPORT_TEXT)
  foreach(TWX_SWEEP_REQUIRED IN ITEMS
      "SWEEP_REPORT: mode=authored programs=1 ran=1"
      "RUNG: refused=0/1"
      "RUNG: non-uniform=1/1"
      "FAULT: call_cap=1/1"
      "LARGEST_FAULT: call_cap=1/1")
    if(NOT TWX_SWEEP_REPORT_TEXT MATCHES "${TWX_SWEEP_REQUIRED}")
      message(FATAL_ERROR
        "HARNESS_FAILURE: the sweep report lacks a required field")
    endif()
  endforeach()
  string(FIND "${TWX_SWEEP_REPORT_TEXT}" "${TWX_SCRATCH}" TWX_SWEEP_PATH_INDEX)
  if(NOT TWX_SWEEP_PATH_INDEX EQUAL -1)
    message(FATAL_ERROR
      "HARNESS_FAILURE: the sweep report carries a fixture path")
  endif()
  string(FIND "${TWX_SWEEP_REPORT_TEXT}" "frame-probe" TWX_SWEEP_TITLE_INDEX)
  if(NOT TWX_SWEEP_TITLE_INDEX EQUAL -1)
    message(FATAL_ERROR
      "HARNESS_FAILURE: the sweep report carries a title")
  endif()

  include("${TWX_PROJECT_ROOT}/scripts/owned-tree.cmake")
  file(READ "${TWX_SWEEP_WORK}/.twx-check-owner" TWX_SWEEP_TOKEN)
  string(STRIP "${TWX_SWEEP_TOKEN}" TWX_SWEEP_TOKEN)
  twx_remove_owned_tree("${TWX_SWEEP_WORK}" "${TWX_BUILD_ROOT_REAL}"
    "${TWX_SWEEP_WORK}/.twx-check-owner" "${TWX_SWEEP_TOKEN}")
  twx_sweep_capture_remove_scratch()
  message(STATUS "SWEEP_CAPTURE_SWEEP_PASS")
  return()
endif()

# Phase 45 Plan 03 authored and observe modes. The authored mode proves the
# two-pass driver writes class= and fault= beside the legacy fields; the
# observe mode prints one measured line per authored fixture and reconciles it
# against the frozen expected-rung table. Both modes author the same six
# fixtures and keep every diagnostic a fixed literal.
if(TWX_SWEEP_CAPTURE_AUTHORED OR TWX_SWEEP_CAPTURE_OBSERVE)
  set(TWX_AUTHORED_GUESTS
    frame-probe frame-stall audio-probe input-probe latency-probe console)

  foreach(TWX_GUEST IN LISTS TWX_AUTHORED_GUESTS)
    execute_process(
      COMMAND "${TWX_RECIPE_EXE}" "${TWX_SCRATCH}/${TWX_GUEST}.a26"
        "${TWX_GUEST}"
      TIMEOUT 60
      RESULT_VARIABLE TWX_RECIPE_RESULT
      OUTPUT_VARIABLE TWX_RECIPE_OUTPUT
      ERROR_VARIABLE TWX_RECIPE_ERROR
    )
    if(NOT "${TWX_RECIPE_RESULT}" STREQUAL "0")
      message(FATAL_ERROR
        "HARNESS_FAILURE: an authored sweep guest could not be generated")
    endif()
  endforeach()

  function(twx_sweep_write_authored_manifest GUEST)
    file(SHA256 "${TWX_SCRATCH}/${GUEST}.a26" TWX_GUEST_SHA256)
    file(SIZE "${TWX_SCRATCH}/${GUEST}.a26" TWX_GUEST_SIZE)
    set(TWX_MANIFEST_TEXT "")
    string(APPEND TWX_MANIFEST_TEXT "title=${GUEST}\n")
    string(APPEND TWX_MANIFEST_TEXT "mapper=unbanked-4k\n")
    string(APPEND TWX_MANIFEST_TEXT "image=${GUEST}.a26\n")
    string(APPEND TWX_MANIFEST_TEXT "extent=${TWX_GUEST_SIZE}\n")
    string(APPEND TWX_MANIFEST_TEXT "sha256=${TWX_GUEST_SHA256}\n")
    string(APPEND TWX_MANIFEST_TEXT "chunk=228\n")
    string(APPEND TWX_MANIFEST_TEXT "call_cap=400\n")
    if(GUEST STREQUAL "input-probe" OR GUEST STREQUAL "latency-probe")
      string(APPEND TWX_MANIFEST_TEXT
        "input=1 fire\n"
        "input=4 none\n")
    endif()
    file(WRITE "${TWX_SCRATCH}/${GUEST}.manifest" "${TWX_MANIFEST_TEXT}")
  endfunction()

  foreach(TWX_GUEST IN LISTS TWX_AUTHORED_GUESTS)
    twx_sweep_write_authored_manifest(${TWX_GUEST})
  endforeach()

  function(twx_sweep_run_authored GUEST)
    execute_process(
      COMMAND "${TWX_REPLAY_EXE}" --fixture-dir "${TWX_SCRATCH}"
        --title "${GUEST}" --receipt "${TWX_SCRATCH}/${GUEST}.receipt"
        --schedule both
      TIMEOUT 300
      RESULT_VARIABLE TWX_REPLAY_RESULT
      OUTPUT_VARIABLE TWX_REPLAY_OUTPUT
      ERROR_VARIABLE TWX_REPLAY_ERROR
    )
    if(NOT "${TWX_REPLAY_RESULT}" STREQUAL "0")
      message(FATAL_ERROR "HARNESS_FAILURE: an authored sweep replay refused")
    endif()
    if(NOT TWX_REPLAY_OUTPUT MATCHES "TITLE_REPLAY_RECEIPT:")
      message(FATAL_ERROR
        "HARNESS_FAILURE: an authored sweep replay wrote no receipt")
    endif()
  endfunction()

  foreach(TWX_GUEST IN LISTS TWX_AUTHORED_GUESTS)
    twx_sweep_run_authored(${TWX_GUEST})
  endforeach()

  # Every recorded fault token must be one of the documented static literals,
  # and no receipt may carry a fixture path, image name or digest.
  set(TWX_STATIC_FAULT_REGEX
    "^(refused|refused:[a-z_]+|load_refused|guest_stopped:[a-z]+:[a-z]+|presentation_refused:vsync_writes_(0|gt0)|no_video:(wait|logic|unclassified)|call_cap)$")
  function(twx_sweep_assert_static_fault GUEST)
    file(READ "${TWX_SCRATCH}/${GUEST}.receipt" TWX_RECEIPT)
    string(REGEX MATCH " fault=([^ ]+)" TWX_FAULT_MATCH "${TWX_RECEIPT}")
    if(NOT TWX_FAULT_MATCH)
      message(FATAL_ERROR
        "HARNESS_FAILURE: an authored receipt recorded no fault token")
    endif()
    set(TWX_FAULT "${CMAKE_MATCH_1}")
    if(NOT "${TWX_FAULT}" MATCHES "${TWX_STATIC_FAULT_REGEX}")
      message(FATAL_ERROR
        "HARNESS_FAILURE: an authored receipt recorded a non-static fault token")
    endif()
    string(FIND "${TWX_RECEIPT}" "${TWX_SCRATCH}" TWX_PATH_INDEX)
    if(NOT TWX_PATH_INDEX EQUAL -1)
      message(FATAL_ERROR
        "HARNESS_FAILURE: an authored receipt carries the fixture path")
    endif()
    string(FIND "${TWX_RECEIPT}" ".a26" TWX_IMAGE_INDEX)
    if(NOT TWX_IMAGE_INDEX EQUAL -1)
      message(FATAL_ERROR
        "HARNESS_FAILURE: an authored receipt carries the image name")
    endif()
    string(FIND "${TWX_RECEIPT}" "sha256" TWX_DIGEST_INDEX)
    if(NOT TWX_DIGEST_INDEX EQUAL -1)
      message(FATAL_ERROR
        "HARNESS_FAILURE: an authored receipt carries a digest field")
    endif()
  endfunction()
  foreach(TWX_GUEST IN LISTS TWX_AUTHORED_GUESTS)
    twx_sweep_assert_static_fault(${TWX_GUEST})
  endforeach()

  if(TWX_SWEEP_CAPTURE_OBSERVE)
    # One measured observation per authored fixture. The expected row is the
    # authority: a differing row is corrected only with a source reason in the
    # same change, never by copying the run's answer.
    foreach(TWX_GUEST IN LISTS TWX_AUTHORED_GUESTS)
      file(READ "${TWX_SCRATCH}/${TWX_GUEST}.receipt" TWX_RECEIPT)
      string(REGEX MATCH " class=([a-z-]+)" TWX_CLASS_MATCH "${TWX_RECEIPT}")
      set(TWX_CLASS "${CMAKE_MATCH_1}")
      string(REGEX MATCH " fault=([^ ]+)" TWX_FAULT_MATCH "${TWX_RECEIPT}")
      set(TWX_FAULT "${CMAKE_MATCH_1}")
      string(REGEX MATCH " schedule=([a-z]+)" TWX_SCHEDULE_MATCH
        "${TWX_RECEIPT}")
      set(TWX_SCHEDULE "${CMAKE_MATCH_1}")
      string(REGEX MATCH " progress_delta=([01])" TWX_DELTA_MATCH
        "${TWX_RECEIPT}")
      set(TWX_DELTA "${CMAKE_MATCH_1}")
      string(REGEX MATCH " expected=([a-z]+)" TWX_EXPECTED_MATCH
        "${TWX_RECEIPT}")
      set(TWX_EXPECTED "${CMAKE_MATCH_1}")
      string(REGEX MATCH " expected_class=([a-z-]+)" TWX_EXPECTED_CLASS_MATCH
        "${TWX_RECEIPT}")
      set(TWX_EXPECTED_CLASS "${CMAKE_MATCH_1}")
      string(REGEX MATCH " expected_fault=([^ ]+)" TWX_EXPECTED_FAULT_MATCH
        "${TWX_RECEIPT}")
      set(TWX_EXPECTED_FAULT "${CMAKE_MATCH_1}")
      if(NOT TWX_CLASS_MATCH OR NOT TWX_FAULT_MATCH OR
         NOT TWX_SCHEDULE_MATCH OR NOT TWX_DELTA_MATCH OR
         NOT TWX_EXPECTED_MATCH OR NOT TWX_EXPECTED_CLASS_MATCH OR
         NOT TWX_EXPECTED_FAULT_MATCH)
        message(FATAL_ERROR
          "HARNESS_FAILURE: an authored receipt is missing a sweep field")
      endif()
      message(STATUS
        "AUTHORED_OBSERVE: fixture=${TWX_GUEST} class=${TWX_CLASS} "
        "fault=${TWX_FAULT} schedule=${TWX_SCHEDULE} "
        "progress_delta=${TWX_DELTA}")
      if(NOT "${TWX_EXPECTED}" STREQUAL "present")
        message(FATAL_ERROR
          "AUTHORED_OBSERVE_MISMATCH: fixture=${TWX_GUEST} has no frozen expected row")
      endif()
      if(NOT "${TWX_CLASS}" STREQUAL "${TWX_EXPECTED_CLASS}" OR
         NOT "${TWX_FAULT}" STREQUAL "${TWX_EXPECTED_FAULT}")
        message(FATAL_ERROR
          "AUTHORED_OBSERVE_MISMATCH: fixture=${TWX_GUEST} "
          "observed_class=${TWX_CLASS} expected_class=${TWX_EXPECTED_CLASS} "
          "observed_fault=${TWX_FAULT} expected_fault=${TWX_EXPECTED_FAULT}")
      endif()
      if(TWX_GUEST STREQUAL "input-probe" OR
         TWX_GUEST STREQUAL "latency-probe")
        if(NOT "${TWX_SCHEDULE}" STREQUAL "present")
          message(FATAL_ERROR
            "AUTHORED_OBSERVE_MISMATCH: fixture=${TWX_GUEST} lost its schedule")
        endif()
      else()
        if(NOT "${TWX_SCHEDULE}" STREQUAL "absent")
          message(FATAL_ERROR
            "AUTHORED_OBSERVE_MISMATCH: fixture=${TWX_GUEST} gained a schedule")
        endif()
      endif()
    endforeach()
    message(STATUS "SWEEP_CAPTURE_OBSERVE_PASS")
  else()
    # A frame-stall run is admitted and the real presentation refuses it with
    # no VSYNC write; the legacy and window fields stay separate.
    file(READ "${TWX_SCRATCH}/frame-stall.receipt" TWX_STALL_RECEIPT)
    foreach(TWX_FIELD IN ITEMS
        " class=admitted"
        " fault=presentation_refused:vsync_writes_0"
        " classification=wait"
        " window_classification=wait"
        " schedule=absent")
      if(NOT TWX_STALL_RECEIPT MATCHES "${TWX_FIELD}")
        message(FATAL_ERROR
          "HARNESS_FAILURE: the authored frame-stall receipt lacks a field")
      endif()
    endforeach()

    # A syncing frame-probe keeps classification=n/a and still carries a class
    # and a fault.
    file(READ "${TWX_SCRATCH}/frame-probe.receipt" TWX_PROBE_RECEIPT)
    foreach(TWX_FIELD IN ITEMS
        " classification=n/a"
        " class="
        " fault=")
      if(NOT TWX_PROBE_RECEIPT MATCHES "${TWX_FIELD}")
        message(FATAL_ERROR
          "HARNESS_FAILURE: the authored frame-probe receipt lacks a field")
      endif()
    endforeach()

    # An input-probe carries a schedule, so the scheduled pass runs and the
    # receipt records both passes and a defined delta.
    file(READ "${TWX_SCRATCH}/input-probe.receipt" TWX_INPUT_RECEIPT)
    foreach(TWX_FIELD IN ITEMS
        " schedule=present"
        " progress_delta=[01]"
        " neutral_published=[0-9]+"
        " scheduled_published=[0-9]+"
        " class=(refused|admitted|video|non-uniform|audio|responds|playable)")
      if(NOT TWX_INPUT_RECEIPT MATCHES "${TWX_FIELD}")
        message(FATAL_ERROR
          "HARNESS_FAILURE: the authored input-probe receipt lacks a field")
      endif()
    endforeach()

    message(STATUS "SWEEP_CAPTURE_AUTHORED_PASS")
  endif()

  twx_sweep_capture_remove_scratch()
  return()
endif()

foreach(TWX_GUEST IN ITEMS frame-stall frame-probe)
  execute_process(
    COMMAND "${TWX_RECIPE_EXE}" "${TWX_SCRATCH}/${TWX_GUEST}.a26"
      "${TWX_GUEST}"
    TIMEOUT 60
    RESULT_VARIABLE TWX_RECIPE_RESULT
    OUTPUT_VARIABLE TWX_RECIPE_OUTPUT
    ERROR_VARIABLE TWX_RECIPE_ERROR
  )
  if(NOT "${TWX_RECIPE_RESULT}" STREQUAL "0")
    message(FATAL_ERROR
      "HARNESS_FAILURE: an authored sweep guest could not be generated")
  endif()
endforeach()

foreach(TWX_GUEST IN ITEMS frame-stall frame-probe)
  file(SHA256 "${TWX_SCRATCH}/${TWX_GUEST}.a26" TWX_GUEST_SHA256)
  file(SIZE "${TWX_SCRATCH}/${TWX_GUEST}.a26" TWX_GUEST_SIZE)
  file(WRITE "${TWX_SCRATCH}/${TWX_GUEST}.manifest"
    "title=${TWX_GUEST}\n"
    "mapper=unbanked-4k\n"
    "image=${TWX_GUEST}.a26\n"
    "extent=${TWX_GUEST_SIZE}\n"
    "sha256=${TWX_GUEST_SHA256}\n"
    "chunk=228\n"
    "call_cap=400\n"
  )
endforeach()

function(twx_sweep_run_replay GUEST CAPTURE RECEIPT SNAPSHOT)
  execute_process(
    COMMAND "${TWX_REPLAY_EXE}" --fixture-dir "${TWX_SCRATCH}"
      --title "${GUEST}" --receipt "${RECEIPT}" --capture "${CAPTURE}"
      --snapshot "${SNAPSHOT}"
    TIMEOUT 120
    RESULT_VARIABLE TWX_REPLAY_RESULT
    OUTPUT_VARIABLE TWX_REPLAY_OUTPUT
    ERROR_VARIABLE TWX_REPLAY_ERROR
  )
  if(NOT "${TWX_REPLAY_RESULT}" STREQUAL "0")
    message(FATAL_ERROR "HARNESS_FAILURE: an authored sweep replay refused")
  endif()
  if(NOT TWX_REPLAY_OUTPUT MATCHES "TITLE_REPLAY_RECEIPT:")
    message(FATAL_ERROR
      "HARNESS_FAILURE: an authored sweep replay wrote no receipt")
  endif()
endfunction()

twx_sweep_run_replay(frame-stall on
  "${TWX_SCRATCH}/frame-stall-on.receipt"
  "${TWX_SCRATCH}/frame-stall-on.snapshot")
twx_sweep_run_replay(frame-stall off
  "${TWX_SCRATCH}/frame-stall-off.receipt"
  "${TWX_SCRATCH}/frame-stall-off.snapshot")
twx_sweep_run_replay(frame-probe on
  "${TWX_SCRATCH}/frame-probe-on.receipt"
  "${TWX_SCRATCH}/frame-probe-on.snapshot")

# Capture must not change the 561-byte format-5 snapshot bytes.
foreach(TWX_SNAPSHOT IN ITEMS
    "${TWX_SCRATCH}/frame-stall-on.snapshot"
    "${TWX_SCRATCH}/frame-stall-off.snapshot")
  file(SIZE "${TWX_SNAPSHOT}" TWX_SNAPSHOT_SIZE)
  if(NOT TWX_SNAPSHOT_SIZE EQUAL 561)
    message(FATAL_ERROR
      "HARNESS_FAILURE: the capture snapshot is not the 561-byte format-5 size")
  endif()
endforeach()
file(READ "${TWX_SCRATCH}/frame-stall-on.snapshot" TWX_SNAPSHOT_ON HEX)
file(READ "${TWX_SCRATCH}/frame-stall-off.snapshot" TWX_SNAPSHOT_OFF HEX)
string(COMPARE EQUAL "${TWX_SNAPSHOT_ON}" "${TWX_SNAPSHOT_OFF}"
  TWX_SNAPSHOT_EQUAL)
if(NOT TWX_SNAPSHOT_EQUAL)
  message(FATAL_ERROR
    "HARNESS_FAILURE: the capture changed the format-5 snapshot bytes")
endif()

# A frame-stall run never writes VSYNC, so the real presentation refuses it.
# The retained PC tail is a hardware wait, and the capture names its writes
# and reads.
file(READ "${TWX_SCRATCH}/frame-stall-on.receipt" TWX_STALL_RECEIPT)
if(NOT TWX_STALL_RECEIPT MATCHES "fault_present=0")
  message(FATAL_ERROR
    "HARNESS_FAILURE: the frame-stall receipt did not record no fault")
endif()
if(NOT TWX_STALL_RECEIPT MATCHES " vsync_writes=0")
  message(FATAL_ERROR
    "HARNESS_FAILURE: the frame-stall receipt recorded a VSYNC write")
endif()
if(NOT TWX_STALL_RECEIPT MATCHES "write_log:")
  message(FATAL_ERROR
    "HARNESS_FAILURE: the frame-stall receipt has no write log")
endif()
if(NOT TWX_STALL_RECEIPT MATCHES "read_top:")
  message(FATAL_ERROR
    "HARNESS_FAILURE: the frame-stall receipt has no read histogram")
endif()
# A polling guest reads every loop, so the whole-run read total must be nonzero.
if(NOT TWX_STALL_RECEIPT MATCHES "read_total=[1-9][0-9]*")
  message(FATAL_ERROR
    "HARNESS_FAILURE: the frame-stall receipt recorded no read total")
endif()
if(NOT TWX_STALL_RECEIPT MATCHES "epoch_boundary_ordinal=0")
  message(FATAL_ERROR
    "HARNESS_FAILURE: the frame-stall receipt recorded a boundary epoch")
endif()
if(NOT TWX_STALL_RECEIPT MATCHES "window_classification=wait")
  message(FATAL_ERROR
    "HARNESS_FAILURE: the frame-stall window classification is not wait")
endif()
if(NOT TWX_STALL_RECEIPT MATCHES " classification=wait")
  message(FATAL_ERROR
    "HARNESS_FAILURE: the frame-stall legacy classification is not wait")
endif()

# A frame-probe run syncs every frame: the legacy classification stays n/a and
# the post-boundary window carries its own non-empty value.
file(READ "${TWX_SCRATCH}/frame-probe-on.receipt" TWX_PROBE_RECEIPT)
if(NOT TWX_PROBE_RECEIPT MATCHES " classification=n/a")
  message(FATAL_ERROR
    "HARNESS_FAILURE: the frame-probe legacy classification is not n/a")
endif()
if(NOT TWX_PROBE_RECEIPT MATCHES
   "window_classification=(logic|wait|unclassified)")
  message(FATAL_ERROR
    "HARNESS_FAILURE: the frame-probe window classification is empty")
endif()

if(TWX_SWEEP_CAPTURE_NON_UNIFORM)
  # The same authored run must emit byte-identical detail lines, so the
  # ordering is deterministic. This also proves the receipt stays bounded.
  twx_sweep_run_replay(frame-probe on
    "${TWX_SCRATCH}/frame-probe-on-2.receipt"
    "${TWX_SCRATCH}/frame-probe-on-2.snapshot")
  file(READ "${TWX_SCRATCH}/frame-probe-on-2.receipt" TWX_PROBE_RECEIPT_2)
  string(COMPARE EQUAL "${TWX_PROBE_RECEIPT}" "${TWX_PROBE_RECEIPT_2}"
    TWX_PROBE_DETERMINISTIC)
  if(NOT TWX_PROBE_DETERMINISTIC)
    message(FATAL_ERROR
      "HARNESS_FAILURE: the sweep detail lines are not deterministic")
  endif()

  string(REGEX MATCH "frames=([0-9]+)" TWX_FRAMES_MATCH
    "${TWX_PROBE_RECEIPT}")
  if(NOT TWX_FRAMES_MATCH)
    message(FATAL_ERROR
      "HARNESS_FAILURE: the frame-probe receipt recorded no frame count")
  endif()
  set(TWX_FRAMES "${CMAKE_MATCH_1}")
  if(TWX_FRAMES LESS 1)
    message(FATAL_ERROR
      "HARNESS_FAILURE: the frame-probe run published no frame")
  endif()

  string(REGEX MATCH "distinct_codes=([0-9]+)" TWX_DISTINCT_MATCH
    "${TWX_PROBE_RECEIPT}")
  if(NOT TWX_DISTINCT_MATCH)
    message(FATAL_ERROR
      "HARNESS_FAILURE: the frame-probe receipt recorded no distinct code count")
  endif()
  set(TWX_DISTINCT "${CMAKE_MATCH_1}")
  if(TWX_DISTINCT LESS 2)
    message(FATAL_ERROR
      "HARNESS_FAILURE: the frame-probe picture is not non-uniform")
  endif()

  string(REGEX MATCH "non_background=([0-9]+)" TWX_NON_BG_MATCH
    "${TWX_PROBE_RECEIPT}")
  if(NOT TWX_NON_BG_MATCH)
    message(FATAL_ERROR
      "HARNESS_FAILURE: the frame-probe receipt recorded no non-background count")
  endif()
  set(TWX_NON_BG "${CMAKE_MATCH_1}")
  if(TWX_NON_BG LESS 1)
    message(FATAL_ERROR
      "HARNESS_FAILURE: the frame-probe picture has no non-background pixel")
  endif()

  if(NOT TWX_PROBE_RECEIPT MATCHES "write_log:")
    message(FATAL_ERROR
      "HARNESS_FAILURE: the frame-probe receipt has no write log")
  endif()
  if(NOT TWX_PROBE_RECEIPT MATCHES "register:")
    message(FATAL_ERROR
      "HARNESS_FAILURE: the frame-probe receipt has no register aggregate")
  endif()

  file(SIZE "${TWX_SCRATCH}/frame-probe-on.receipt" TWX_RECEIPT_SIZE)
  if(NOT TWX_RECEIPT_SIZE LESS 65536)
    message(FATAL_ERROR
      "HARNESS_FAILURE: the frame-probe receipt exceeded its bound")
  endif()

  message(STATUS "SWEEP_CAPTURE_NON_UNIFORM_PASS")
else()
  message(STATUS "SWEEP_CAPTURE_PASS")
endif()

# Remove only the authored fixture scratch root; the harness build stays for
# later plans.
twx_sweep_capture_remove_scratch()
