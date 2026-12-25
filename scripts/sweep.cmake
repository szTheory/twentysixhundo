cmake_minimum_required(VERSION 3.21)

# Phase 45 SWEEP-03 compatibility sweep script.
#
# One process per program: every image in the fixture directory runs through the
# replay driver's sweep mode in its own child process, with its own working
# directory, a hard timeout and a per-program receipt. The report carries
# counts and static class/fault tokens only; no title, path, receipt line or
# digest is written to it.
#
# Scratch discipline follows scripts/perf.cmake and scripts/check.cmake: the
# work root resolves with real paths, must be a strict descendant of build/,
# refuses a symlink and an unmarked pre-existing tree, and is removed only
# through twx_remove_owned_tree after every containment check.
#
# Every failure is a fixed literal.

include("${CMAKE_CURRENT_LIST_DIR}/owned-tree.cmake")

# --- report privacy scanner -------------------------------------------------
# The report is the public artifact. It may carry fixed class/fault tokens and
# integers with their denominators, and nothing else: no title field, no path
# separator, no 64-hex digest, no receipt line and no planted sentinel token.
# A slash is allowed only as a count/total denominator, so the scanner scrubs
# every digit/digit pair before it looks for a path separator. A match is a
# fixed SWEEP_SENTINEL_LEAK failure that never echoes the offending content.
set(TWX_SWEEP_HEX_CLASS "[0-9a-fA-F]")
set(TWX_SWEEP_HEX64 "")
foreach(TWX_SWEEP_HEX_INDEX RANGE 1 64)
  string(APPEND TWX_SWEEP_HEX64 "${TWX_SWEEP_HEX_CLASS}")
endforeach()

function(twx_sweep_scan_report REPORT_PATH)
  if(NOT EXISTS "${REPORT_PATH}")
    message(FATAL_ERROR "SWEEP_SENTINEL_LEAK: the report is absent")
  endif()
  file(READ "${REPORT_PATH}" TWX_SWEEP_SCAN_TEXT)
  if(TWX_SWEEP_SCAN_TEXT MATCHES "title=")
    message(FATAL_ERROR "SWEEP_SENTINEL_LEAK: the report carries a title field")
  endif()
  string(FIND "${TWX_SWEEP_SCAN_TEXT}" "TITLE_REPLAY_RECEIPT"
    TWX_SWEEP_SCAN_RECEIPT)
  if(NOT TWX_SWEEP_SCAN_RECEIPT EQUAL -1)
    message(FATAL_ERROR "SWEEP_SENTINEL_LEAK: the report carries a receipt line")
  endif()
  if(TWX_SWEEP_SCAN_TEXT MATCHES "${TWX_SWEEP_HEX64}")
    message(FATAL_ERROR "SWEEP_SENTINEL_LEAK: the report carries a 64-hex digest")
  endif()
  string(REGEX REPLACE "[0-9]+/[0-9]+" "" TWX_SWEEP_SCAN_SCRUBBED
    "${TWX_SWEEP_SCAN_TEXT}")
  string(FIND "${TWX_SWEEP_SCAN_SCRUBBED}" "/" TWX_SWEEP_SCAN_SLASH)
  string(FIND "${TWX_SWEEP_SCAN_SCRUBBED}" "\\" TWX_SWEEP_SCAN_BACKSLASH)
  if(NOT TWX_SWEEP_SCAN_SLASH EQUAL -1 OR
     NOT TWX_SWEEP_SCAN_BACKSLASH EQUAL -1)
    message(FATAL_ERROR "SWEEP_SENTINEL_LEAK: the report carries a path separator")
  endif()
  if(DEFINED TWX_SWEEP_SENTINEL_TOKEN AND
     NOT "${TWX_SWEEP_SENTINEL_TOKEN}" STREQUAL "")
    string(FIND "${TWX_SWEEP_SCAN_TEXT}" "${TWX_SWEEP_SENTINEL_TOKEN}"
      TWX_SWEEP_SCAN_TOKEN)
    if(NOT TWX_SWEEP_SCAN_TOKEN EQUAL -1)
      message(FATAL_ERROR "SWEEP_SENTINEL_LEAK: the report carries the sentinel token")
    endif()
  endif()
endfunction()

# The sentinel control's rejection branch: a report the scanner must refuse.
if(DEFINED TWX_SWEEP_SCAN_REPORT AND NOT "${TWX_SWEEP_SCAN_REPORT}" STREQUAL "")
  twx_sweep_scan_report("${TWX_SWEEP_SCAN_REPORT}")
  message(FATAL_ERROR
    "SWEEP_SENTINEL_LEAK: the scanner accepted a report it must reject")
endif()

if(NOT DEFINED TWX_SWEEP_MODE OR "${TWX_SWEEP_MODE}" STREQUAL "")
  set(TWX_SWEEP_MODE authored)
endif()
if(NOT TWX_SWEEP_MODE MATCHES "^(authored|private)$")
  message(FATAL_ERROR "SWEEP_FAILURE: TWX_SWEEP_MODE must be authored or private")
endif()

# --- private baseline handoff -----------------------------------------------
# The private set is owner-held and local. Its absence is an explicit not-run
# limit, never a zero-program distribution, so this returns before any input is
# required, any work root is created and any report is written.
if(TWX_SWEEP_MODE STREQUAL "private")
  if(NOT DEFINED TWX_SWEEP_PRIVATE_DIR OR
     "${TWX_SWEEP_PRIVATE_DIR}" STREQUAL "")
    message(STATUS "SWEEP_PRIVATE_NOT_RUN: private baseline not run — owner-supplied directory absent")
    return()
  endif()
  get_filename_component(TWX_SWEEP_PRIVATE_DIR "${TWX_SWEEP_PRIVATE_DIR}"
    ABSOLUTE)
  if(IS_SYMLINK "${TWX_SWEEP_PRIVATE_DIR}" OR
     NOT IS_DIRECTORY "${TWX_SWEEP_PRIVATE_DIR}")
    message(FATAL_ERROR
      "SWEEP_FAILURE: the private fixture directory is missing or unsafe")
  endif()
  file(REAL_PATH "${TWX_SWEEP_PRIVATE_DIR}" TWX_SWEEP_PRIVATE_DIR)
  set(TWX_SWEEP_FIXTURE_DIR "${TWX_SWEEP_PRIVATE_DIR}")
endif()

foreach(TWX_SWEEP_REQUIRED IN ITEMS
    TWX_SWEEP_EXE TWX_SWEEP_FIXTURE_DIR TWX_SWEEP_WORK TWX_SWEEP_REPORT)
  if(NOT DEFINED ${TWX_SWEEP_REQUIRED} OR "${${TWX_SWEEP_REQUIRED}}" STREQUAL "")
    message(FATAL_ERROR "SWEEP_FAILURE: ${TWX_SWEEP_REQUIRED} is required")
  endif()
endforeach()

if(NOT DEFINED TWX_SWEEP_CALL_CAP OR "${TWX_SWEEP_CALL_CAP}" STREQUAL "")
  if(TWX_SWEEP_MODE STREQUAL "private")
    # The private set is larger and slower than the authored roster; a private
    # run defaults to a 3600-call cap.
    set(TWX_SWEEP_CALL_CAP 3600)
  else()
    set(TWX_SWEEP_CALL_CAP 400)
  endif()
endif()
if(NOT DEFINED TWX_SWEEP_TIMEOUT OR "${TWX_SWEEP_TIMEOUT}" STREQUAL "")
  set(TWX_SWEEP_TIMEOUT 60)
endif()
if(NOT DEFINED TWX_SWEEP_EXPECTED OR "${TWX_SWEEP_EXPECTED}" STREQUAL "")
  set(TWX_SWEEP_EXPECTED strict)
endif()
if(NOT TWX_SWEEP_EXPECTED MATCHES "^(strict|observe)$")
  message(FATAL_ERROR "SWEEP_FAILURE: TWX_SWEEP_EXPECTED must be strict or observe")
endif()
if(NOT TWX_SWEEP_CALL_CAP MATCHES "^[0-9]+$" OR
   NOT TWX_SWEEP_TIMEOUT MATCHES "^[0-9]+$")
  message(FATAL_ERROR "SWEEP_FAILURE: the call cap and timeout must be integers")
endif()

set(TWX_SWEEP_CLASSES refused admitted video non-uniform audio responds playable)
set(TWX_SWEEP_FAULT_REGEX "^(refused(:[a-z_]+)?|load_refused|guest_stopped:[a-z]+:[a-z]+|presentation_refused:vsync_writes_(0|gt0)|no_video:(wait|logic|unclassified)|call_cap|harness_failure:(timeout|nonzero_exit|no_receipt|invalid_receipt))$")
set(TWX_SWEEP_CLASS_REGEX "^(refused(:[a-z_]+)?|admitted|video|non-uniform|audio|responds|playable)$")

# --- resolve and refuse unsafe executable / fixture inputs -------------------
get_filename_component(TWX_SWEEP_EXE "${TWX_SWEEP_EXE}" ABSOLUTE)
if(NOT EXISTS "${TWX_SWEEP_EXE}" OR IS_DIRECTORY "${TWX_SWEEP_EXE}" OR
   IS_SYMLINK "${TWX_SWEEP_EXE}")
  message(FATAL_ERROR "SWEEP_FAILURE: the sweep executable is missing or unsafe")
endif()

get_filename_component(TWX_SWEEP_FIXTURE_DIR "${TWX_SWEEP_FIXTURE_DIR}" ABSOLUTE)
if(IS_SYMLINK "${TWX_SWEEP_FIXTURE_DIR}" OR
   NOT IS_DIRECTORY "${TWX_SWEEP_FIXTURE_DIR}")
  message(FATAL_ERROR "SWEEP_FAILURE: the fixture directory is missing or unsafe")
endif()
file(REAL_PATH "${TWX_SWEEP_FIXTURE_DIR}" TWX_SWEEP_FIXTURE_DIR)

if(DEFINED TWX_SWEEP_RECIPE AND NOT "${TWX_SWEEP_RECIPE}" STREQUAL "")
  get_filename_component(TWX_SWEEP_RECIPE "${TWX_SWEEP_RECIPE}" ABSOLUTE)
  if(NOT EXISTS "${TWX_SWEEP_RECIPE}" OR IS_DIRECTORY "${TWX_SWEEP_RECIPE}" OR
     IS_SYMLINK "${TWX_SWEEP_RECIPE}")
    message(FATAL_ERROR "SWEEP_FAILURE: the recipe executable is missing or unsafe")
  endif()
endif()

# --- resolve and own the work root ------------------------------------------
get_filename_component(TWX_PROJECT_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." REALPATH)
set(TWX_SWEEP_BUILD_ROOT "${TWX_PROJECT_ROOT}/build")
if(IS_SYMLINK "${TWX_SWEEP_BUILD_ROOT}")
  message(FATAL_ERROR "SWEEP_FAILURE: the build root is a symlink")
endif()
file(MAKE_DIRECTORY "${TWX_SWEEP_BUILD_ROOT}")
file(REAL_PATH "${TWX_SWEEP_BUILD_ROOT}" TWX_SWEEP_BUILD_ROOT_REAL)

get_filename_component(TWX_SWEEP_WORK "${TWX_SWEEP_WORK}" ABSOLUTE)
if(IS_SYMLINK "${TWX_SWEEP_WORK}")
  message(FATAL_ERROR "SWEEP_FAILURE: the work root is a symlink")
endif()
string(RANDOM LENGTH 24 ALPHABET 0123456789abcdef TWX_SWEEP_TOKEN)
set(TWX_SWEEP_MARKER "${TWX_SWEEP_WORK}/.twx-check-owner")
if(EXISTS "${TWX_SWEEP_WORK}")
  file(GLOB TWX_SWEEP_EXISTING "${TWX_SWEEP_WORK}/*" "${TWX_SWEEP_WORK}/.*")
  list(FILTER TWX_SWEEP_EXISTING EXCLUDE REGEX "/\\.\\.?$")
  if(TWX_SWEEP_EXISTING)
    if(NOT EXISTS "${TWX_SWEEP_MARKER}" OR IS_SYMLINK "${TWX_SWEEP_MARKER}")
      message(FATAL_ERROR "SWEEP_FAILURE: the work root is not owned by this script")
    endif()
    file(READ "${TWX_SWEEP_MARKER}" TWX_SWEEP_PREVIOUS_TOKEN)
    string(STRIP "${TWX_SWEEP_PREVIOUS_TOKEN}" TWX_SWEEP_PREVIOUS_TOKEN)
    if(TWX_SWEEP_PREVIOUS_TOKEN STREQUAL "")
      message(FATAL_ERROR "SWEEP_FAILURE: the work root marker is empty")
    endif()
    twx_remove_owned_tree("${TWX_SWEEP_WORK}" "${TWX_SWEEP_BUILD_ROOT_REAL}"
      "${TWX_SWEEP_MARKER}" "${TWX_SWEEP_PREVIOUS_TOKEN}")
  endif()
endif()
file(MAKE_DIRECTORY "${TWX_SWEEP_WORK}")
file(REAL_PATH "${TWX_SWEEP_WORK}" TWX_SWEEP_WORK_REAL)
set(TWX_SWEEP_BUILD_ROOT_PATH "${TWX_SWEEP_BUILD_ROOT_REAL}")
cmake_path(IS_PREFIX TWX_SWEEP_BUILD_ROOT_PATH "${TWX_SWEEP_WORK_REAL}" NORMALIZE
  TWX_SWEEP_WORK_WITHIN_BUILD)
if(NOT TWX_SWEEP_WORK_WITHIN_BUILD OR
   TWX_SWEEP_WORK_REAL STREQUAL TWX_SWEEP_BUILD_ROOT_REAL)
  message(FATAL_ERROR "SWEEP_FAILURE: the work root is not a build-tree scratch path")
endif()
file(WRITE "${TWX_SWEEP_WORK_REAL}/.twx-check-owner" "${TWX_SWEEP_TOKEN}\n")
set(TWX_SWEEP_WORK "${TWX_SWEEP_WORK_REAL}")

get_filename_component(TWX_SWEEP_REPORT "${TWX_SWEEP_REPORT}" ABSOLUTE)
if(IS_DIRECTORY "${TWX_SWEEP_REPORT}" OR IS_SYMLINK "${TWX_SWEEP_REPORT}")
  message(FATAL_ERROR "SWEEP_FAILURE: the report path is a directory or a symlink")
endif()

# --- authored roster --------------------------------------------------------
# The caller pre-creates the fixture directory. In authored mode with a recipe
# and an empty directory, the authored roster is written with manifests; an
# input-probe and latency-probe carry a schedule. A non-empty directory is
# never rewritten.
if(TWX_SWEEP_MODE STREQUAL "authored" AND
   DEFINED TWX_SWEEP_RECIPE AND NOT "${TWX_SWEEP_RECIPE}" STREQUAL "")
  file(GLOB TWX_SWEEP_FIXTURE_ENTRIES "${TWX_SWEEP_FIXTURE_DIR}/*")
  if(NOT TWX_SWEEP_FIXTURE_ENTRIES)
    set(TWX_SWEEP_AUTHORED_GUESTS
      frame-probe frame-stall audio-probe input-probe latency-probe
      openbus-frame openbus-input openbus-rmw-frame openbus-audio
      openbus-read-mask openbus-alias openbus-riot-decode
      openbus-cart-chain console)
    foreach(TWX_SWEEP_GUEST IN LISTS TWX_SWEEP_AUTHORED_GUESTS)
      execute_process(
        COMMAND "${TWX_SWEEP_RECIPE}" "${TWX_SWEEP_FIXTURE_DIR}/${TWX_SWEEP_GUEST}.a26"
          "${TWX_SWEEP_GUEST}"
        TIMEOUT 60
        RESULT_VARIABLE TWX_SWEEP_RECIPE_RESULT
        OUTPUT_VARIABLE TWX_SWEEP_RECIPE_OUTPUT
        ERROR_VARIABLE TWX_SWEEP_RECIPE_ERROR
      )
      if(NOT "${TWX_SWEEP_RECIPE_RESULT}" STREQUAL "0")
        message(FATAL_ERROR "SWEEP_FAILURE: an authored sweep guest could not be generated")
      endif()
      file(SHA256 "${TWX_SWEEP_FIXTURE_DIR}/${TWX_SWEEP_GUEST}.a26"
        TWX_SWEEP_GUEST_SHA256)
      file(SIZE "${TWX_SWEEP_FIXTURE_DIR}/${TWX_SWEEP_GUEST}.a26"
        TWX_SWEEP_GUEST_SIZE)
      set(TWX_SWEEP_MANIFEST "")
      string(APPEND TWX_SWEEP_MANIFEST "title=${TWX_SWEEP_GUEST}\n")
      string(APPEND TWX_SWEEP_MANIFEST "mapper=unbanked-4k\n")
      string(APPEND TWX_SWEEP_MANIFEST "image=${TWX_SWEEP_GUEST}.a26\n")
      string(APPEND TWX_SWEEP_MANIFEST "extent=${TWX_SWEEP_GUEST_SIZE}\n")
      string(APPEND TWX_SWEEP_MANIFEST "sha256=${TWX_SWEEP_GUEST_SHA256}\n")
      string(APPEND TWX_SWEEP_MANIFEST "chunk=228\n")
      string(APPEND TWX_SWEEP_MANIFEST "call_cap=400\n")
      if(TWX_SWEEP_GUEST STREQUAL "input-probe" OR
         TWX_SWEEP_GUEST STREQUAL "latency-probe" OR
         TWX_SWEEP_GUEST STREQUAL "openbus-input")
        string(APPEND TWX_SWEEP_MANIFEST "input=1 fire\n" "input=4 none\n")
      endif()
      file(WRITE "${TWX_SWEEP_FIXTURE_DIR}/${TWX_SWEEP_GUEST}.manifest"
        "${TWX_SWEEP_MANIFEST}")
    endforeach()
  endif()
endif()

# --- fail-closed controls ---------------------------------------------------
# The parent (depth 0) invokes this script once per control at depth 1 and
# requires the zero, drop, expected, ratchet-drop, timeout, nonzero-exit and
# invalid-receipt children to exit nonzero and the planted, rise and sentinel
# children to exit 0. The selected control determines the verdict the parent
# surfaces: planted, rise and sentinel exit 0, every other control fails the
# stage.
if(DEFINED TWX_SWEEP_CONTROL AND NOT "${TWX_SWEEP_CONTROL}" STREQUAL "")
  if(NOT TWX_SWEEP_CONTROL MATCHES
     "^(planted|planted_rows|zero|drop|expected|ratchet_drop|rise|refused_authored|timeout|sentinel|nonzero_exit|invalid_receipt|no_row|keyed_pass|keyed_drop|keyed_rise|keyed_absent|baseline_emit|keyed_roundtrip)$")
    message(FATAL_ERROR "SWEEP_FAILURE: unknown sweep control")
  endif()
  if(NOT DEFINED TWX_SWEEP_CONTROL_DEPTH OR
     "${TWX_SWEEP_CONTROL_DEPTH}" STREQUAL "")
    set(TWX_SWEEP_CONTROL_DEPTH 0)
  endif()
  if(TWX_SWEEP_CONTROL_DEPTH EQUAL 0)
    set(TWX_SWEEP_CONTROLS_DIR "${TWX_SWEEP_WORK}/controls")
    file(MAKE_DIRECTORY "${TWX_SWEEP_CONTROLS_DIR}")
    # The keyed controls (keyed_pass, keyed_drop, keyed_rise, keyed_absent,
    # baseline_emit and keyed_roundtrip) prove the keyed comparison and the
    # baseline emitter without private content. The counter guards the marker:
    # The canonical check runs the round trip in its preceding marked stage;
    # standalone controls run all six here.
    set(TWX_SWEEP_KEYED_CONTROLS_RUN 0)
    set(TWX_SWEEP_KEYED_CONTROLS_EXPECTED 6)
    foreach(TWX_SWEEP_CONTROL_NAME IN ITEMS
        zero drop planted planted_rows expected ratchet_drop rise
        refused_authored timeout sentinel nonzero_exit invalid_receipt no_row
        keyed_pass keyed_drop keyed_rise keyed_absent baseline_emit
        keyed_roundtrip)
      # The canonical authored stage already completed this control using its
      # own validated receipts. Standalone control invocations still run it.
      if(TWX_SWEEP_CONTROL_NAME STREQUAL "keyed_roundtrip" AND
         TWX_SWEEP_ROUNDTRIP_IN_AUTHORED_STAGE)
        message(STATUS "SWEEP_KEYED_ROUNDTRIP_IN_AUTHORED_STAGE")
        set(TWX_SWEEP_KEYED_CONTROLS_EXPECTED 5)
        continue()
      endif()
      if(TWX_SWEEP_CONTROL_NAME STREQUAL "planted_rows")
        # The planted_rows control is a per-guest sweep: each entry names a
        # roster guest and its source-derived class. For each entry the child
        # writes a receipt carrying that class as the actual value and the next
        # rank up as the expected value, so a frozen row mutated one rank up
        # must fail as a drop or an equal-rank mismatch. The parent requires
        # every entry to fail, so one surviving row fails the stage.
        set(TWX_SWEEP_PLANTED_ROWS
          openbus-frame:non-uniform
          openbus-input:non-uniform
          openbus-rmw-frame:non-uniform
          openbus-audio:audio
          openbus-read-mask:non-uniform
          openbus-alias:non-uniform
          openbus-riot-decode:non-uniform
          openbus-cart-chain:non-uniform)
        set(TWX_SWEEP_PLANTED_ROWS_OK TRUE)
        foreach(TWX_SWEEP_PLANTED_ROW IN LISTS TWX_SWEEP_PLANTED_ROWS)
          string(REPLACE ":" "-" TWX_SWEEP_PLANTED_ROW_KEY
            "${TWX_SWEEP_PLANTED_ROW}")
          execute_process(
            COMMAND "${CMAKE_COMMAND}"
              "-DTWX_SWEEP_EXE=${TWX_SWEEP_EXE}"
              "-DTWX_SWEEP_FIXTURE_DIR=${TWX_SWEEP_FIXTURE_DIR}"
              "-DTWX_SWEEP_WORK=${TWX_SWEEP_CONTROLS_DIR}/planted-rows-work-${TWX_SWEEP_PLANTED_ROW_KEY}"
              "-DTWX_SWEEP_REPORT=${TWX_SWEEP_CONTROLS_DIR}/planted-rows-report-${TWX_SWEEP_PLANTED_ROW_KEY}.txt"
              -DTWX_SWEEP_MODE=authored
              -DTWX_SWEEP_EXPECTED=strict
              -DTWX_SWEEP_CONTROL=planted_rows
              -DTWX_SWEEP_CONTROL_DEPTH=1
              "-DTWX_SWEEP_PLANTED_ROW=${TWX_SWEEP_PLANTED_ROW}"
              -P "${CMAKE_CURRENT_LIST_FILE}"
            TIMEOUT 120
            RESULT_VARIABLE TWX_SWEEP_PLANTED_RESULT
            OUTPUT_VARIABLE TWX_SWEEP_PLANTED_OUTPUT
            ERROR_VARIABLE TWX_SWEEP_PLANTED_ERROR)
          set(TWX_SWEEP_PLANTED_COMBINED
            "${TWX_SWEEP_PLANTED_OUTPUT}${TWX_SWEEP_PLANTED_ERROR}")
          if("${TWX_SWEEP_PLANTED_RESULT}" STREQUAL "0" OR
             NOT TWX_SWEEP_PLANTED_COMBINED MATCHES
               "SWEEP_(RATCHET_DROP|EXPECTED_MISMATCH)")
            set(TWX_SWEEP_PLANTED_ROWS_OK FALSE)
          endif()
        endforeach()
        if(NOT TWX_SWEEP_PLANTED_ROWS_OK)
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: a planted row did not fail as required")
        endif()
        message(STATUS "SWEEP_PLANTED_ROWS_PASS")
        continue()
      endif()
      if(TWX_SWEEP_CONTROL_NAME STREQUAL "zero")
        set(TWX_SWEEP_CONTROL_FIXTURES "${TWX_SWEEP_ZERO_FIXTURE_DIR}")
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "drop")
        set(TWX_SWEEP_CONTROL_FIXTURES "${TWX_SWEEP_DROP_FIXTURE_DIR}")
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "planted")
        set(TWX_SWEEP_CONTROL_FIXTURES "${TWX_SWEEP_PLANTED_FIXTURE_DIR}")
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "timeout")
        set(TWX_SWEEP_CONTROL_FIXTURES "${TWX_SWEEP_TIMEOUT_FIXTURE_DIR}")
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "sentinel")
        # The sentinel control writes its own reports and never enumerates the
        # directory, so it reuses the drop fixture input.
        set(TWX_SWEEP_CONTROL_FIXTURES "${TWX_SWEEP_DROP_FIXTURE_DIR}")
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "refused_authored")
        # The refused-authored control holds one wrong-size image whose basename
        # matches a frozen authored row. Admission refuses it by extent while the
        # receipt still carries that row's expected class and fault, so the rank
        # comparison must fire as a drop (or an equal-rank mismatch) rather than
        # as a harness invalid-receipt failure.
        set(TWX_SWEEP_CONTROL_FIXTURES "${TWX_SWEEP_REFUSED_FIXTURE_DIR}")
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "nonzero_exit" OR
             TWX_SWEEP_CONTROL_NAME STREQUAL "invalid_receipt")
        # Both drive a real fixture; the nonzero-exit child replaces the
        # executable below, and the invalid-receipt child rewrites the receipt
        # after the real driver writes it.
        set(TWX_SWEEP_CONTROL_FIXTURES "${TWX_SWEEP_DROP_FIXTURE_DIR}")
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "keyed_roundtrip")
        # The round trip emits a keyed baseline from the authored fixtures and
        # immediately re-runs the keyed comparison against the emitted table.
        set(TWX_SWEEP_CONTROL_FIXTURES "${TWX_SWEEP_FIXTURE_DIR}")
      else()
        set(TWX_SWEEP_CONTROL_FIXTURES
          "${TWX_SWEEP_CONTROLS_DIR}/expected-fixtures")
        file(MAKE_DIRECTORY "${TWX_SWEEP_CONTROL_FIXTURES}")
      endif()
      if(NOT DEFINED TWX_SWEEP_CONTROL_FIXTURES OR
         NOT IS_DIRECTORY "${TWX_SWEEP_CONTROL_FIXTURES}" OR
         IS_SYMLINK "${TWX_SWEEP_CONTROL_FIXTURES}")
        message(FATAL_ERROR
          "SWEEP_FAILURE: a control fixture directory is missing or unsafe")
      endif()
      set(TWX_SWEEP_CONTROL_WORK
        "${TWX_SWEEP_CONTROLS_DIR}/${TWX_SWEEP_CONTROL_NAME}-work")
      set(TWX_SWEEP_CONTROL_REPORT
        "${TWX_SWEEP_CONTROLS_DIR}/${TWX_SWEEP_CONTROL_NAME}-report.txt")
      # The nonzero-exit control needs a child that fails fast without timing
      # out. CMake itself rejects the sweep argument list and exits nonzero.
      # Resolve any launcher symlink so the executable passes the same
      # regular-file check the real driver does.
      set(TWX_SWEEP_CONTROL_EXE "${TWX_SWEEP_EXE}")
      if(TWX_SWEEP_CONTROL_NAME STREQUAL "nonzero_exit")
        file(REAL_PATH "${CMAKE_COMMAND}" TWX_SWEEP_CONTROL_EXE)
      endif()
      set(TWX_SWEEP_CONTROL_ARGS
        -DTWX_SWEEP_EXE=${TWX_SWEEP_CONTROL_EXE}
        -DTWX_SWEEP_FIXTURE_DIR=${TWX_SWEEP_CONTROL_FIXTURES}
        -DTWX_SWEEP_WORK=${TWX_SWEEP_CONTROL_WORK}
        -DTWX_SWEEP_REPORT=${TWX_SWEEP_CONTROL_REPORT}
        -DTWX_SWEEP_MODE=authored
        -DTWX_SWEEP_EXPECTED=strict
        -DTWX_SWEEP_CONTROL=${TWX_SWEEP_CONTROL_NAME}
        -DTWX_SWEEP_CONTROL_DEPTH=1)
      if(TWX_SWEEP_CONTROL_NAME STREQUAL "timeout")
        list(APPEND TWX_SWEEP_CONTROL_ARGS
          -DTWX_SWEEP_TIMEOUT=1 -DTWX_SWEEP_CALL_CAP=100000)
      endif()
      execute_process(
        COMMAND "${CMAKE_COMMAND}" ${TWX_SWEEP_CONTROL_ARGS}
          -P "${CMAKE_CURRENT_LIST_FILE}"
        TIMEOUT 300
        RESULT_VARIABLE TWX_SWEEP_CONTROL_RESULT
        OUTPUT_VARIABLE TWX_SWEEP_CONTROL_OUTPUT
        ERROR_VARIABLE TWX_SWEEP_CONTROL_ERROR
      )
      set(TWX_SWEEP_CONTROL_COMBINED
        "${TWX_SWEEP_CONTROL_OUTPUT}${TWX_SWEEP_CONTROL_ERROR}")
      if(TWX_SWEEP_CONTROL_NAME STREQUAL "planted")
        if(NOT "${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES
             "presentation_refused:vsync_writes_0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES
             "SWEEP_PLANTED_IDENTITY_PASS")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the planted control did not land")
        endif()
        # The child's output is captured above; re-emit the fixed marker so the
        # canonical check log shows the identity proof. No receipt content is
        # echoed — only this literal.
        message(STATUS "SWEEP_PLANTED_IDENTITY_PASS")
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "zero")
        if("${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES "SWEEP_ZERO_PROGRAMS")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the zero control did not fail")
        endif()
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "drop")
        if("${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES "SWEEP_RECEIPT_MISSING")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the drop control did not fail")
        endif()
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "expected")
        if("${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES "SWEEP_EXPECTED_MISMATCH")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the expected control did not fail")
        endif()
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "ratchet_drop")
        if("${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES "SWEEP_RATCHET_DROP")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the ratchet-drop control did not fail")
        endif()
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "rise")
        if(NOT "${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES "SWEEP_RATCHET_RISE")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the rise control did not pass")
        endif()
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "timeout")
        if("${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES "harness_failure:timeout")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the timeout control did not fail")
        endif()
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "nonzero_exit")
        if("${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES
             "harness_failure:nonzero_exit")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the nonzero-exit control did not fail")
        endif()
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "invalid_receipt")
        if("${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES
             "harness_failure:invalid_receipt")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the invalid-receipt control did not fail")
        endif()
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "no_row")
        # The no_row control writes a receipt carrying expected=none for a
        # roster guest whose frozen row is absent; authored strict mode must
        # fail it with SWEEP_EXPECTED_ABSENT rather than skip the fixture.
        if("${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES "SWEEP_EXPECTED_ABSENT")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the no-row control did not fail")
        endif()
        message(STATUS "SWEEP_NO_ROW_PASS")
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "refused_authored")
        if("${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES
             "SWEEP_(RATCHET_DROP|EXPECTED_MISMATCH)" OR
           TWX_SWEEP_CONTROL_COMBINED MATCHES
             "harness_failure:invalid_receipt")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the refused-authored control did not rank the refusal")
        endif()
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "sentinel")
        if(NOT "${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES
             "SWEEP_SENTINEL_CONTROL_PASS")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the sentinel control did not pass")
        endif()
        message(STATUS "${TWX_SWEEP_CONTROL_COMBINED}")
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "keyed_pass")
        if(NOT "${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES "SWEEP_KEYED_PASS")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the keyed-pass control did not pass")
        endif()
        math(EXPR TWX_SWEEP_KEYED_CONTROLS_RUN
          "${TWX_SWEEP_KEYED_CONTROLS_RUN} + 1")
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "keyed_drop")
        if("${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES "SWEEP_RATCHET_DROP")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the keyed-drop control did not fail")
        endif()
        math(EXPR TWX_SWEEP_KEYED_CONTROLS_RUN
          "${TWX_SWEEP_KEYED_CONTROLS_RUN} + 1")
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "keyed_rise")
        if(NOT "${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES "SWEEP_RATCHET_RISE")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the keyed-rise control did not pass")
        endif()
        math(EXPR TWX_SWEEP_KEYED_CONTROLS_RUN
          "${TWX_SWEEP_KEYED_CONTROLS_RUN} + 1")
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "keyed_absent")
        if("${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES "SWEEP_EXPECTED_ABSENT")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the keyed-absent control did not fail")
        endif()
        math(EXPR TWX_SWEEP_KEYED_CONTROLS_RUN
          "${TWX_SWEEP_KEYED_CONTROLS_RUN} + 1")
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "baseline_emit")
        if(NOT "${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES
             "SWEEP_BASELINE_EMIT_PASS")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the baseline-emit control did not pass")
        endif()
        # Re-emit the fixed marker so the canonical log records the emit proof.
        message(STATUS "SWEEP_BASELINE_EMIT_PASS")
        math(EXPR TWX_SWEEP_KEYED_CONTROLS_RUN
          "${TWX_SWEEP_KEYED_CONTROLS_RUN} + 1")
      elseif(TWX_SWEEP_CONTROL_NAME STREQUAL "keyed_roundtrip")
        if(NOT "${TWX_SWEEP_CONTROL_RESULT}" STREQUAL "0" OR
           NOT TWX_SWEEP_CONTROL_COMBINED MATCHES
             "SWEEP_KEYED_ROUNDTRIP_PASS")
          message(FATAL_ERROR
            "SWEEP_CONTROLS_FAILED: the keyed-roundtrip control did not pass")
        endif()
        # Re-emit the fixed marker so the canonical log records the round trip.
        message(STATUS "SWEEP_KEYED_ROUNDTRIP_PASS")
        math(EXPR TWX_SWEEP_KEYED_CONTROLS_RUN
          "${TWX_SWEEP_KEYED_CONTROLS_RUN} + 1")
      endif()
    endforeach()
    # The marker follows every keyed control assigned to this invocation.
    if(NOT TWX_SWEEP_KEYED_CONTROLS_RUN EQUAL TWX_SWEEP_KEYED_CONTROLS_EXPECTED)
      message(FATAL_ERROR
        "SWEEP_CONTROLS_FAILED: a keyed control did not run")
    endif()
    message(STATUS "SWEEP_KEYED_CONTROLS_PASSED")
    message(STATUS "SWEEP_CONTROLS_PASSED")
    message(STATUS "SWEEP_PLANTED_GROUP: presentation_refused:vsync_writes_0")
    message(STATUS "SWEEP_SENTINEL_CONTROL_PASS")
    if(TWX_SWEEP_CONTROL STREQUAL "planted")
      return()
    elseif(TWX_SWEEP_CONTROL STREQUAL "sentinel")
      return()
    elseif(TWX_SWEEP_CONTROL STREQUAL "rise")
      return()
    elseif(TWX_SWEEP_CONTROL STREQUAL "zero")
      message(FATAL_ERROR
        "SWEEP_ZERO_PROGRAMS: the zero control failed as required")
    elseif(TWX_SWEEP_CONTROL STREQUAL "drop")
      message(FATAL_ERROR
        "SWEEP_RECEIPT_MISSING: the drop control failed as required")
    elseif(TWX_SWEEP_CONTROL STREQUAL "expected")
      message(FATAL_ERROR
        "SWEEP_EXPECTED_MISMATCH: the expected control failed as required")
    elseif(TWX_SWEEP_CONTROL STREQUAL "ratchet_drop")
      message(FATAL_ERROR
        "SWEEP_RATCHET_DROP: the ratchet-drop control failed as required")
    elseif(TWX_SWEEP_CONTROL STREQUAL "refused_authored")
      message(FATAL_ERROR
        "SWEEP_RATCHET_DROP: the refused-authored control failed as required")
    elseif(TWX_SWEEP_CONTROL STREQUAL "nonzero_exit")
      message(FATAL_ERROR
        "SWEEP_FAILURE: harness_failure:nonzero_exit")
    elseif(TWX_SWEEP_CONTROL STREQUAL "invalid_receipt")
      message(FATAL_ERROR
        "SWEEP_FAILURE: harness_failure:invalid_receipt")
    else()
      message(FATAL_ERROR "SWEEP_FAILURE: harness_failure:timeout")
    endif()
  elseif(TWX_SWEEP_CONTROL STREQUAL "sentinel")
    # The sentinel control proves the scanner is not vacuous. It writes a clean
    # counts-only report and requires the scanner to accept it, then writes a
    # synthetic report carrying a fixed sentinel token and requires the scanner
    # to reject it with SWEEP_SENTINEL_LEAK. The token exists only here.
    set(TWX_SWEEP_SENTINEL_TOKEN "SWEEP_SENTINEL_TOKEN_6f2c1a9d")
    set(TWX_SWEEP_SENTINEL_CLEAN "${TWX_SWEEP_WORK}/sentinel-clean.txt")
    set(TWX_SWEEP_SENTINEL_LEAKY "${TWX_SWEEP_WORK}/sentinel-leaky.txt")
    file(WRITE "${TWX_SWEEP_SENTINEL_CLEAN}"
      "SWEEP_REPORT: mode=authored programs=1 ran=1\n"
      "RUNG: refused=0/1 admitted=1/1 video=0/1 non-uniform=0/1 audio=0/1 responds=0/1 playable=0/1\n"
      "FAULT: call_cap=1/1\n"
      "LARGEST_FAULT: call_cap=1/1\n")
    twx_sweep_scan_report("${TWX_SWEEP_SENTINEL_CLEAN}")
    file(WRITE "${TWX_SWEEP_SENTINEL_LEAKY}"
      "SWEEP_REPORT: mode=authored programs=1 ran=1\n"
      "FAULT: ${TWX_SWEEP_SENTINEL_TOKEN}=1/1\n")
    execute_process(
      COMMAND "${CMAKE_COMMAND}"
        "-DTWX_SWEEP_SCAN_REPORT=${TWX_SWEEP_SENTINEL_LEAKY}"
        "-DTWX_SWEEP_SENTINEL_TOKEN=${TWX_SWEEP_SENTINEL_TOKEN}"
        -P "${CMAKE_CURRENT_LIST_FILE}"
      TIMEOUT 60
      RESULT_VARIABLE TWX_SWEEP_SENTINEL_RESULT
      OUTPUT_VARIABLE TWX_SWEEP_SENTINEL_OUTPUT
      ERROR_VARIABLE TWX_SWEEP_SENTINEL_ERROR)
    set(TWX_SWEEP_SENTINEL_COMBINED
      "${TWX_SWEEP_SENTINEL_OUTPUT}${TWX_SWEEP_SENTINEL_ERROR}")
    if("${TWX_SWEEP_SENTINEL_RESULT}" STREQUAL "0" OR
       NOT TWX_SWEEP_SENTINEL_COMBINED MATCHES "SWEEP_SENTINEL_LEAK")
      message(FATAL_ERROR
        "SWEEP_CONTROLS_FAILED: the sentinel control did not reject the planted report")
    endif()
    message(STATUS "${TWX_SWEEP_SENTINEL_COMBINED}")
    message(STATUS "SWEEP_SENTINEL_CONTROL_PASS")
    return()
  endif()
endif()

# --- read and check one receipt ---------------------------------------------
function(twx_sweep_read_receipt RECEIPT OUT_VALID OUT_CLASS OUT_FAULT
         OUT_EXPECTED OUT_EXPECTED_CLASS OUT_EXPECTED_FAULT)
  set(TWX_READ_VALID FALSE)
  set(TWX_READ_CLASS "")
  set(TWX_READ_FAULT "")
  set(TWX_READ_EXPECTED "")
  set(TWX_READ_EXPECTED_CLASS "")
  set(TWX_READ_EXPECTED_FAULT "")
  if(EXISTS "${RECEIPT}")
    file(READ "${RECEIPT}" TWX_RECEIPT_TEXT)
    # Every sweep field is read from the one SWEEP_EVIDENCE line. The receipt's
    # first line echoes the title verbatim, so matching over the whole file
    # would let an untrusted title contribute a class= or fault= field.
    string(REGEX MATCH "SWEEP_EVIDENCE: [^\n]*" TWX_EVIDENCE_LINE
      "${TWX_RECEIPT_TEXT}")
    string(REGEX MATCH " class=([^ \n]+)" TWX_CLASS_MATCH "${TWX_EVIDENCE_LINE}")
    if(TWX_CLASS_MATCH)
      set(TWX_READ_CLASS "${CMAKE_MATCH_1}")
    endif()
    string(REGEX MATCH " fault=([^ \n]+)" TWX_FAULT_MATCH "${TWX_EVIDENCE_LINE}")
    if(TWX_FAULT_MATCH)
      set(TWX_READ_FAULT "${CMAKE_MATCH_1}")
    endif()
    string(REGEX MATCH " expected=([a-z]+)" TWX_EXPECTED_MATCH
      "${TWX_EVIDENCE_LINE}")
    if(TWX_EXPECTED_MATCH)
      set(TWX_READ_EXPECTED "${CMAKE_MATCH_1}")
    endif()
    string(REGEX MATCH " expected_class=([^ \n]+)" TWX_EXPECTED_CLASS_MATCH
      "${TWX_EVIDENCE_LINE}")
    if(TWX_EXPECTED_CLASS_MATCH)
      set(TWX_READ_EXPECTED_CLASS "${CMAKE_MATCH_1}")
    endif()
    string(REGEX MATCH " expected_fault=([^ \n]+)" TWX_EXPECTED_FAULT_MATCH
      "${TWX_EVIDENCE_LINE}")
    if(TWX_EXPECTED_FAULT_MATCH)
      set(TWX_READ_EXPECTED_FAULT "${CMAKE_MATCH_1}")
    endif()
    if(TWX_CLASS_MATCH AND TWX_FAULT_MATCH AND TWX_EXPECTED_MATCH AND
       TWX_EXPECTED_CLASS_MATCH AND TWX_EXPECTED_FAULT_MATCH)
      set(TWX_READ_VALID TRUE)
    endif()
  endif()
  set(${OUT_VALID} "${TWX_READ_VALID}" PARENT_SCOPE)
  set(${OUT_CLASS} "${TWX_READ_CLASS}" PARENT_SCOPE)
  set(${OUT_FAULT} "${TWX_READ_FAULT}" PARENT_SCOPE)
  set(${OUT_EXPECTED} "${TWX_READ_EXPECTED}" PARENT_SCOPE)
  set(${OUT_EXPECTED_CLASS} "${TWX_READ_EXPECTED_CLASS}" PARENT_SCOPE)
  set(${OUT_EXPECTED_FAULT} "${TWX_READ_EXPECTED_FAULT}" PARENT_SCOPE)
endfunction()

# The seven ladder classes in ascending rank. The rank comparison allows a rise
# (an improvement) while still failing a drop (a regression); the equal-rank
# fault comparison stays exact.
set(TWX_SWEEP_CLASS_RANKS
  refused admitted video non-uniform audio responds playable)
function(twx_sweep_class_rank CLASS OUT)
  # A refusal receipt may carry the reason-bearing form `refused:<reason>` (the
  # canonical class is `refused`). Every refusal is the lowest rung, so rank the
  # whole family at 0 instead of treating the reason suffix as an unknown token.
  if("${CLASS}" MATCHES "^refused")
    set(_twx_sweep_rank 0)
  else()
    list(FIND TWX_SWEEP_CLASS_RANKS "${CLASS}" _twx_sweep_rank_index)
    if(_twx_sweep_rank_index LESS 0)
      set(_twx_sweep_rank -1)
    else()
      set(_twx_sweep_rank "${_twx_sweep_rank_index}")
    endif()
  endif()
  set(${OUT} "${_twx_sweep_rank}" PARENT_SCOPE)
endfunction()

function(twx_sweep_check_expected RECEIPT)
  twx_sweep_read_receipt("${RECEIPT}" TWX_CHECK_VALID TWX_CHECK_CLASS
    TWX_CHECK_FAULT TWX_CHECK_EXPECTED TWX_CHECK_EXPECTED_CLASS
    TWX_CHECK_EXPECTED_FAULT)
  if(NOT TWX_CHECK_VALID)
    message(FATAL_ERROR "SWEEP_FAILURE: harness_failure:invalid_receipt")
  endif()
  if(TWX_CHECK_EXPECTED STREQUAL "none")
    # Authored strict mode may not silently skip a fixture. A roster guest with
    # no frozen row is a SWEEP_EXPECTED_ABSENT failure, never a pass. The private
    # mode keeps its expected=none path for the keyed table.
    if(TWX_SWEEP_MODE STREQUAL "authored" AND
       TWX_SWEEP_EXPECTED STREQUAL "strict")
      message(FATAL_ERROR
        "SWEEP_EXPECTED_ABSENT: the authored fixture has no frozen expected row")
    endif()
    return()
  endif()
  twx_sweep_class_rank("${TWX_CHECK_CLASS}" TWX_CHECK_ACTUAL_RANK)
  twx_sweep_class_rank("${TWX_CHECK_EXPECTED_CLASS}" TWX_CHECK_EXPECTED_RANK)
  if(TWX_CHECK_ACTUAL_RANK LESS 0 OR TWX_CHECK_EXPECTED_RANK LESS 0)
    message(FATAL_ERROR "SWEEP_FAILURE: harness_failure:invalid_receipt")
  endif()
  if(TWX_CHECK_ACTUAL_RANK LESS TWX_CHECK_EXPECTED_RANK)
    if(TWX_SWEEP_EXPECTED STREQUAL "strict")
      message(FATAL_ERROR
        "SWEEP_RATCHET_DROP: class=${TWX_CHECK_CLASS} expected_class=${TWX_CHECK_EXPECTED_CLASS} fault=${TWX_CHECK_FAULT} expected_fault=${TWX_CHECK_EXPECTED_FAULT}")
    endif()
    message(STATUS
      "SWEEP_RATCHET_OBSERVE: class=${TWX_CHECK_CLASS} expected_class=${TWX_CHECK_EXPECTED_CLASS} fault=${TWX_CHECK_FAULT} expected_fault=${TWX_CHECK_EXPECTED_FAULT}")
  elseif(TWX_CHECK_ACTUAL_RANK GREATER TWX_CHECK_EXPECTED_RANK)
    # A rise necessarily changes the stop reason, so the fault token is not
    # compared: the rank comparison is the no-lost-pass gate.
    message(STATUS
      "SWEEP_RATCHET_RISE: class=${TWX_CHECK_CLASS} expected_class=${TWX_CHECK_EXPECTED_CLASS} fault=${TWX_CHECK_FAULT} expected_fault=${TWX_CHECK_EXPECTED_FAULT}")
  elseif(NOT TWX_CHECK_CLASS STREQUAL TWX_CHECK_EXPECTED_CLASS OR
         NOT TWX_CHECK_FAULT STREQUAL TWX_CHECK_EXPECTED_FAULT)
    # Equal rank means equal class (the rank map is injective), so this branch
    # is the preserved strict class-and-fault equality check.
    if(TWX_SWEEP_EXPECTED STREQUAL "strict")
      message(FATAL_ERROR
        "SWEEP_EXPECTED_MISMATCH: class=${TWX_CHECK_CLASS} expected_class=${TWX_CHECK_EXPECTED_CLASS} fault=${TWX_CHECK_FAULT} expected_fault=${TWX_CHECK_EXPECTED_FAULT}")
    endif()
    message(STATUS
      "SWEEP_EXPECTED_OBSERVE: class=${TWX_CHECK_CLASS} expected_class=${TWX_CHECK_EXPECTED_CLASS} fault=${TWX_CHECK_FAULT} expected_fault=${TWX_CHECK_EXPECTED_FAULT}")
  endif()
endfunction()

# --- keyed private baseline -------------------------------------------------
# The private expected table is keyed by the 1-based sorted enumeration index
# computed by the sweep loop (file(GLOB) then list(SORT)); it is never keyed by
# a title, path or digest. The file starts with a "# programs=<N>" header and
# then one "<index> <class> <fault>" line per program. The writer refuses a
# class or fault that is not a fixed sweep token, so a path separator, a 64-hex
# digest or a receipt cannot enter the table. The index is the sorted
# enumeration order, so the private directory must be unchanged between the
# baseline capture and the re-run; the reader rejects a program-count mismatch,
# an out-of-range index and a duplicate index before comparing any row, so a
# program removed from the middle of the sorted set fails loudly instead of
# shifting every later comparison onto the wrong row.

function(twx_sweep_write_synthetic_receipt RECEIPT CLASS FAULT)
  # The keyed comparison reads only class and fault, but the receipt reader
  # requires the full SWEEP_EVIDENCE field set, so the expected fields carry the
  # actual values.
  file(WRITE "${RECEIPT}"
    "SWEEP_EVIDENCE: class=${CLASS} fault=${FAULT} expected=present expected_class=${CLASS} expected_fault=${FAULT}\n")
endfunction()

function(twx_sweep_write_baseline BASELINE_PATH PROGRAM_COUNT)
  if(IS_DIRECTORY "${BASELINE_PATH}" OR IS_SYMLINK "${BASELINE_PATH}")
    message(FATAL_ERROR
      "SWEEP_FAILURE: the baseline path is a directory or a symlink")
  endif()
  if(NOT "${PROGRAM_COUNT}" MATCHES "^[0-9]+$")
    message(FATAL_ERROR
      "SWEEP_FAILURE: the baseline program count is malformed")
  endif()
  if(PROGRAM_COUNT LESS 1)
    message(FATAL_ERROR
      "SWEEP_FAILURE: the baseline program count is empty")
  endif()
  foreach(TWX_BASELINE_ROW IN LISTS ARGN)
    if(NOT TWX_BASELINE_ROW MATCHES "^([0-9]+) ([^ ]+) ([^ ]+)$")
      message(FATAL_ERROR "SWEEP_FAILURE: a baseline row is malformed")
    endif()
    set(TWX_BASELINE_ROW_INDEX "${CMAKE_MATCH_1}")
    set(TWX_BASELINE_ROW_CLASS "${CMAKE_MATCH_2}")
    set(TWX_BASELINE_ROW_FAULT "${CMAKE_MATCH_3}")
    if(TWX_BASELINE_ROW_INDEX LESS 1 OR
       TWX_BASELINE_ROW_INDEX GREATER PROGRAM_COUNT)
      message(FATAL_ERROR
        "SWEEP_FAILURE: a baseline row index is outside the program count")
    endif()
    if(NOT TWX_BASELINE_ROW_CLASS MATCHES "${TWX_SWEEP_CLASS_REGEX}" OR
       NOT TWX_BASELINE_ROW_FAULT MATCHES "${TWX_SWEEP_FAULT_REGEX}")
      message(FATAL_ERROR
        "SWEEP_FAILURE: a baseline class or fault is not a fixed sweep token")
    endif()
  endforeach()
  string(JOIN "\n" TWX_BASELINE_TEXT ${ARGN})
  file(WRITE "${BASELINE_PATH}"
    "# programs=${PROGRAM_COUNT}\n${TWX_BASELINE_TEXT}\n")
endfunction()

function(twx_sweep_check_keyed EXPECTED_TOTAL INDEX RECEIPT)
  if(NOT DEFINED TWX_SWEEP_BASELINE OR "${TWX_SWEEP_BASELINE}" STREQUAL "" OR
     NOT EXISTS "${TWX_SWEEP_BASELINE}")
    message(FATAL_ERROR "SWEEP_EXPECTED_ABSENT: the keyed baseline is absent")
  endif()
  twx_sweep_read_receipt("${RECEIPT}" TWX_KEYED_VALID TWX_KEYED_CLASS
    TWX_KEYED_FAULT TWX_KEYED_EXPECTED TWX_KEYED_EXPECTED_CLASS
    TWX_KEYED_EXPECTED_FAULT)
  if(NOT TWX_KEYED_VALID)
    message(FATAL_ERROR "SWEEP_FAILURE: harness_failure:invalid_receipt")
  endif()
  file(STRINGS "${TWX_SWEEP_BASELINE}" TWX_KEYED_ROWS)
  list(FILTER TWX_KEYED_ROWS EXCLUDE REGEX "^[ \t]*$")
  list(LENGTH TWX_KEYED_ROWS TWX_KEYED_ROW_COUNT)
  if(TWX_KEYED_ROW_COUNT LESS 1)
    message(FATAL_ERROR "SWEEP_FAILURE: the keyed baseline is empty")
  endif()
  list(GET TWX_KEYED_ROWS 0 TWX_KEYED_HEADER)
  if(NOT TWX_KEYED_HEADER MATCHES "^# programs=([0-9]+)$")
    message(FATAL_ERROR
      "SWEEP_FAILURE: the keyed baseline has no program-count header")
  endif()
  set(TWX_KEYED_PROGRAM_COUNT "${CMAKE_MATCH_1}")
  if(NOT TWX_KEYED_PROGRAM_COUNT EQUAL EXPECTED_TOTAL)
    message(FATAL_ERROR
      "SWEEP_EXPECTED_ABSENT: the baseline program count ${TWX_KEYED_PROGRAM_COUNT} does not match the current program count ${EXPECTED_TOTAL}")
  endif()
  set(TWX_KEYED_FOUND FALSE)
  set(TWX_KEYED_BASELINE_CLASS "")
  set(TWX_KEYED_BASELINE_FAULT "")
  set(TWX_KEYED_SEEN_INDICES)
  foreach(TWX_KEYED_ROW IN LISTS TWX_KEYED_ROWS)
    if(TWX_KEYED_ROW MATCHES "^# programs=")
      continue()
    endif()
    if(NOT TWX_KEYED_ROW MATCHES "^([0-9]+) ([^ ]+) ([^ ]+)$")
      message(FATAL_ERROR "SWEEP_FAILURE: a baseline row is malformed")
    endif()
    set(TWX_KEYED_ROW_INDEX "${CMAKE_MATCH_1}")
    set(TWX_KEYED_ROW_CLASS "${CMAKE_MATCH_2}")
    set(TWX_KEYED_ROW_FAULT "${CMAKE_MATCH_3}")
    if(TWX_KEYED_ROW_INDEX LESS 1 OR
       TWX_KEYED_ROW_INDEX GREATER TWX_KEYED_PROGRAM_COUNT)
      message(FATAL_ERROR
        "SWEEP_FAILURE: a baseline row index is outside the program count")
    endif()
    list(FIND TWX_KEYED_SEEN_INDICES "${TWX_KEYED_ROW_INDEX}"
      TWX_KEYED_SEEN_AT)
    if(NOT TWX_KEYED_SEEN_AT EQUAL -1)
      message(FATAL_ERROR
        "SWEEP_FAILURE: the keyed baseline has a duplicate index")
    endif()
    list(APPEND TWX_KEYED_SEEN_INDICES "${TWX_KEYED_ROW_INDEX}")
    if(TWX_KEYED_ROW_INDEX STREQUAL "${INDEX}")
      set(TWX_KEYED_FOUND TRUE)
      set(TWX_KEYED_BASELINE_CLASS "${TWX_KEYED_ROW_CLASS}")
      set(TWX_KEYED_BASELINE_FAULT "${TWX_KEYED_ROW_FAULT}")
    endif()
  endforeach()
  if(NOT TWX_KEYED_FOUND)
    # The absent-key failure names only the integer index; no title, path or
    # digest may appear here.
    message(FATAL_ERROR
      "SWEEP_EXPECTED_ABSENT: no baseline row for index ${INDEX}")
  endif()
  twx_sweep_class_rank("${TWX_KEYED_CLASS}" TWX_KEYED_ACTUAL_RANK)
  twx_sweep_class_rank("${TWX_KEYED_BASELINE_CLASS}" TWX_KEYED_EXPECTED_RANK)
  if(TWX_KEYED_ACTUAL_RANK LESS 0 OR TWX_KEYED_EXPECTED_RANK LESS 0)
    message(FATAL_ERROR "SWEEP_FAILURE: harness_failure:invalid_receipt")
  endif()
  if(TWX_KEYED_ACTUAL_RANK LESS TWX_KEYED_EXPECTED_RANK)
    message(FATAL_ERROR
      "SWEEP_RATCHET_DROP: index=${INDEX} class=${TWX_KEYED_CLASS} expected_class=${TWX_KEYED_BASELINE_CLASS} fault=${TWX_KEYED_FAULT} expected_fault=${TWX_KEYED_BASELINE_FAULT}")
  elseif(TWX_KEYED_ACTUAL_RANK GREATER TWX_KEYED_EXPECTED_RANK)
    # A rise necessarily changes the stop reason, so the fault token is not
    # compared: the rank comparison is the no-lost-pass gate.
    message(STATUS
      "SWEEP_RATCHET_RISE: index=${INDEX} class=${TWX_KEYED_CLASS} expected_class=${TWX_KEYED_BASELINE_CLASS} fault=${TWX_KEYED_FAULT} expected_fault=${TWX_KEYED_BASELINE_FAULT}")
  elseif(NOT TWX_KEYED_CLASS STREQUAL TWX_KEYED_BASELINE_CLASS OR
         NOT TWX_KEYED_FAULT STREQUAL TWX_KEYED_BASELINE_FAULT)
    message(FATAL_ERROR
      "SWEEP_EXPECTED_MISMATCH: index=${INDEX} class=${TWX_KEYED_CLASS} expected_class=${TWX_KEYED_BASELINE_CLASS} fault=${TWX_KEYED_FAULT} expected_fault=${TWX_KEYED_BASELINE_FAULT}")
  endif()
endfunction()

# The expected control keeps the equal-rank fault comparison honest: the class
# ranks are equal, so the strict class-and-fault equality check must still fire.
if(DEFINED TWX_SWEEP_CONTROL AND TWX_SWEEP_CONTROL STREQUAL "expected")
  set(TWX_SWEEP_SYNTHETIC "${TWX_SWEEP_WORK}/expected.receipt")
  file(WRITE "${TWX_SWEEP_SYNTHETIC}"
    "SWEEP_EVIDENCE: class=video fault=call_cap expected=present expected_class=video expected_fault=presentation_refused:vsync_writes_0\n")
  twx_sweep_check_expected("${TWX_SWEEP_SYNTHETIC}")
  message(FATAL_ERROR
    "SWEEP_EXPECTED_MISMATCH: the strict comparison did not fire")
endif()

# The ratchet_drop control writes a receipt whose class rank is below its
# expected rank and requires the strict rank comparison to fail.
if(DEFINED TWX_SWEEP_CONTROL AND TWX_SWEEP_CONTROL STREQUAL "ratchet_drop")
  file(MAKE_DIRECTORY "${TWX_SWEEP_WORK}")
  set(TWX_SWEEP_SYNTHETIC "${TWX_SWEEP_WORK}/ratchet_drop.receipt")
  file(WRITE "${TWX_SWEEP_SYNTHETIC}"
    "SWEEP_EVIDENCE: class=video fault=call_cap expected=present expected_class=playable expected_fault=call_cap\n")
  twx_sweep_check_expected("${TWX_SWEEP_SYNTHETIC}")
  message(FATAL_ERROR
    "SWEEP_RATCHET_DROP: the rank comparison did not fire")
endif()

# The rise control writes a receipt whose class rank is above its expected rank
# and requires the comparison to pass with SWEEP_RATCHET_RISE.
if(DEFINED TWX_SWEEP_CONTROL AND TWX_SWEEP_CONTROL STREQUAL "rise")
  file(MAKE_DIRECTORY "${TWX_SWEEP_WORK}")
  set(TWX_SWEEP_SYNTHETIC "${TWX_SWEEP_WORK}/rise.receipt")
  file(WRITE "${TWX_SWEEP_SYNTHETIC}"
    "SWEEP_EVIDENCE: class=playable fault=call_cap expected=present expected_class=video expected_fault=call_cap\n")
  twx_sweep_check_expected("${TWX_SWEEP_SYNTHETIC}")
  return()
endif()

# The planted_rows child writes one receipt for the named guest:class entry.
# The receipt carries the entry's source-derived class as the actual value and
# the next rank up as the expected value, so the frozen row mutated one rank up
# must fail the strict comparison as a drop or an equal-rank mismatch. The
# parent runs one child per entry and requires every one to fail.
if(DEFINED TWX_SWEEP_CONTROL AND TWX_SWEEP_CONTROL STREQUAL "planted_rows")
  if(NOT DEFINED TWX_SWEEP_PLANTED_ROW OR
     "${TWX_SWEEP_PLANTED_ROW}" STREQUAL "" OR
     NOT TWX_SWEEP_PLANTED_ROW MATCHES "^[a-z0-9-]+:[a-z-]+$")
    message(FATAL_ERROR
      "SWEEP_FAILURE: the planted_rows control needs a guest:class entry")
  endif()
  string(REPLACE ":" ";" TWX_SWEEP_PLANTED_PARTS "${TWX_SWEEP_PLANTED_ROW}")
  list(GET TWX_SWEEP_PLANTED_PARTS 0 TWX_SWEEP_PLANTED_GUEST)
  list(GET TWX_SWEEP_PLANTED_PARTS 1 TWX_SWEEP_PLANTED_CLASS)
  twx_sweep_class_rank("${TWX_SWEEP_PLANTED_CLASS}" TWX_SWEEP_PLANTED_RANK)
  math(EXPR TWX_SWEEP_PLANTED_UP "${TWX_SWEEP_PLANTED_RANK} + 1")
  list(LENGTH TWX_SWEEP_CLASS_RANKS TWX_SWEEP_PLANTED_RANK_COUNT)
  if(TWX_SWEEP_PLANTED_RANK LESS 0 OR
     NOT TWX_SWEEP_PLANTED_UP LESS TWX_SWEEP_PLANTED_RANK_COUNT)
    message(FATAL_ERROR
      "SWEEP_FAILURE: the planted_rows class has no higher rank to plant")
  endif()
  list(GET TWX_SWEEP_CLASS_RANKS ${TWX_SWEEP_PLANTED_UP}
    TWX_SWEEP_PLANTED_EXPECTED_CLASS)
  file(MAKE_DIRECTORY "${TWX_SWEEP_WORK}")
  set(TWX_SWEEP_SYNTHETIC "${TWX_SWEEP_WORK}/planted_rows.receipt")
  file(WRITE "${TWX_SWEEP_SYNTHETIC}"
    "SWEEP_EVIDENCE: class=${TWX_SWEEP_PLANTED_CLASS} fault=call_cap expected=present expected_class=${TWX_SWEEP_PLANTED_EXPECTED_CLASS} expected_fault=call_cap\n")
  twx_sweep_check_expected("${TWX_SWEEP_SYNTHETIC}")
  message(FATAL_ERROR
    "SWEEP_FAILURE: the planted row did not fail as required")
endif()

# The no_row child writes a receipt for a roster guest whose frozen row is
# absent. Authored strict mode must fail it with SWEEP_EXPECTED_ABSENT.
if(DEFINED TWX_SWEEP_CONTROL AND TWX_SWEEP_CONTROL STREQUAL "no_row")
  file(MAKE_DIRECTORY "${TWX_SWEEP_WORK}")
  set(TWX_SWEEP_SYNTHETIC "${TWX_SWEEP_WORK}/no_row.receipt")
  file(WRITE "${TWX_SWEEP_SYNTHETIC}"
    "SWEEP_EVIDENCE: class=non-uniform fault=call_cap expected=none expected_class=none expected_fault=none\n")
  twx_sweep_check_expected("${TWX_SWEEP_SYNTHETIC}")
  message(FATAL_ERROR
    "SWEEP_FAILURE: the no-row receipt did not fail as required")
endif()

# The keyed controls write a synthetic receipt and a synthetic keyed baseline
# under the work root and assert the keyed verdict. They need no private content
# and no driver: keyed_pass passes at equal rank, keyed_drop fails as a rank
# drop, keyed_rise passes as a rank rise, and keyed_absent fails because the
# baseline has no row for the receipt's index.
if(DEFINED TWX_SWEEP_CONTROL AND
   TWX_SWEEP_CONTROL MATCHES "^(keyed_pass|keyed_drop|keyed_rise|keyed_absent)$")
  file(MAKE_DIRECTORY "${TWX_SWEEP_WORK}")
  set(TWX_KEYED_RECEIPT "${TWX_SWEEP_WORK}/keyed.receipt")
  set(TWX_KEYED_BASELINE "${TWX_SWEEP_WORK}/keyed.baseline")
  if(TWX_SWEEP_CONTROL STREQUAL "keyed_drop")
    # The receipt's rank is below the baseline's rank.
    twx_sweep_write_synthetic_receipt("${TWX_KEYED_RECEIPT}" video call_cap)
    twx_sweep_write_baseline("${TWX_KEYED_BASELINE}" 1 "1 playable call_cap")
  elseif(TWX_SWEEP_CONTROL STREQUAL "keyed_rise")
    # The receipt's rank is above the baseline's rank.
    twx_sweep_write_synthetic_receipt("${TWX_KEYED_RECEIPT}" playable call_cap)
    twx_sweep_write_baseline("${TWX_KEYED_BASELINE}" 1 "1 video call_cap")
  elseif(TWX_SWEEP_CONTROL STREQUAL "keyed_absent")
    # The baseline has a row for index 2 but none for the receipt's index 1.
    twx_sweep_write_synthetic_receipt("${TWX_KEYED_RECEIPT}" video call_cap)
    twx_sweep_write_baseline("${TWX_KEYED_BASELINE}" 2 "2 video call_cap")
  else()
    twx_sweep_write_synthetic_receipt("${TWX_KEYED_RECEIPT}" video call_cap)
    twx_sweep_write_baseline("${TWX_KEYED_BASELINE}" 1 "1 video call_cap")
  endif()
  if(TWX_SWEEP_CONTROL STREQUAL "keyed_absent")
    set(TWX_KEYED_TOTAL 2)
  else()
    set(TWX_KEYED_TOTAL 1)
  endif()
  set(TWX_SWEEP_BASELINE "${TWX_KEYED_BASELINE}")
  twx_sweep_check_keyed("${TWX_KEYED_TOTAL}" "1" "${TWX_KEYED_RECEIPT}")
  if(TWX_SWEEP_CONTROL STREQUAL "keyed_pass")
    message(STATUS "SWEEP_KEYED_PASS")
    return()
  elseif(TWX_SWEEP_CONTROL STREQUAL "keyed_rise")
    return()
  endif()
  message(FATAL_ERROR
    "SWEEP_FAILURE: the keyed control did not fail as required")
endif()

# The baseline_emit control writes two synthetic receipts, emits a keyed
# baseline from them through the same writer the run uses, reads it back and
# requires exactly two well-formed lines with no path separator and no 64-hex
# digest. It proves the emitter carries counts and classes only.
if(DEFINED TWX_SWEEP_CONTROL AND TWX_SWEEP_CONTROL STREQUAL "baseline_emit")
  file(MAKE_DIRECTORY "${TWX_SWEEP_WORK}")
  set(TWX_EMIT_ONE "${TWX_SWEEP_WORK}/emit-one.receipt")
  set(TWX_EMIT_TWO "${TWX_SWEEP_WORK}/emit-two.receipt")
  twx_sweep_write_synthetic_receipt("${TWX_EMIT_ONE}" video call_cap)
  twx_sweep_write_synthetic_receipt("${TWX_EMIT_TWO}" non-uniform call_cap)
  twx_sweep_read_receipt("${TWX_EMIT_ONE}" TWX_EMIT_V1 TWX_EMIT_C1
    TWX_EMIT_F1 TWX_EMIT_E1 TWX_EMIT_EC1 TWX_EMIT_EF1)
  twx_sweep_read_receipt("${TWX_EMIT_TWO}" TWX_EMIT_V2 TWX_EMIT_C2
    TWX_EMIT_F2 TWX_EMIT_E2 TWX_EMIT_EC2 TWX_EMIT_EF2)
  if(NOT TWX_EMIT_V1 OR NOT TWX_EMIT_V2)
    message(FATAL_ERROR "SWEEP_FAILURE: a synthetic emit receipt is invalid")
  endif()
  set(TWX_EMIT_BASELINE "${TWX_SWEEP_WORK}/emit.baseline")
  twx_sweep_write_baseline("${TWX_EMIT_BASELINE}" 2
    "1 ${TWX_EMIT_C1} ${TWX_EMIT_F1}" "2 ${TWX_EMIT_C2} ${TWX_EMIT_F2}")
  file(STRINGS "${TWX_EMIT_BASELINE}" TWX_EMIT_ROWS)
  list(LENGTH TWX_EMIT_ROWS TWX_EMIT_ROW_COUNT)
  if(NOT TWX_EMIT_ROW_COUNT EQUAL 3)
    message(FATAL_ERROR
      "SWEEP_FAILURE: the emitted baseline does not have a header and two rows")
  endif()
  list(GET TWX_EMIT_ROWS 0 TWX_EMIT_HEADER)
  if(NOT TWX_EMIT_HEADER STREQUAL "# programs=2")
    message(FATAL_ERROR
      "SWEEP_FAILURE: the emitted baseline header does not record the program count")
  endif()
  foreach(TWX_EMIT_ROW IN LISTS TWX_EMIT_ROWS)
    if(TWX_EMIT_ROW MATCHES "^# programs=")
      continue()
    endif()
    if(NOT TWX_EMIT_ROW MATCHES
       "^[0-9]+ (refused(:[a-z_]+)?|admitted|video|non-uniform|audio|responds|playable) [a-z0-9_:.-]+$")
      message(FATAL_ERROR
        "SWEEP_FAILURE: an emitted baseline row is malformed")
    endif()
  endforeach()
  file(READ "${TWX_EMIT_BASELINE}" TWX_EMIT_TEXT)
  string(FIND "${TWX_EMIT_TEXT}" "/" TWX_EMIT_SLASH)
  string(FIND "${TWX_EMIT_TEXT}" "\\" TWX_EMIT_BACKSLASH)
  if(NOT TWX_EMIT_SLASH EQUAL -1 OR NOT TWX_EMIT_BACKSLASH EQUAL -1)
    message(FATAL_ERROR
      "SWEEP_FAILURE: the emitted baseline carries a path separator")
  endif()
  if(TWX_EMIT_TEXT MATCHES "${TWX_SWEEP_HEX64}")
    message(FATAL_ERROR
      "SWEEP_FAILURE: the emitted baseline carries a 64-hex digest")
  endif()
  message(STATUS "SWEEP_BASELINE_EMIT_PASS")
  return()
endif()

# The keyed_roundtrip child runs the authored fixtures, emits a keyed baseline
# from the real receipts and re-runs the keyed comparison against it. The run
# below writes the baseline; the re-check sits after the run loop.
if((DEFINED TWX_SWEEP_CONTROL AND TWX_SWEEP_CONTROL STREQUAL "keyed_roundtrip") OR
   TWX_SWEEP_ROUNDTRIP)
  set(TWX_SWEEP_EMIT_BASELINE "${TWX_SWEEP_WORK}/roundtrip.baseline")
endif()

# --- enumerate programs -----------------------------------------------------
# Regular non-symlink files only; manifests, receipts and dotfiles are not
# programs.
file(GLOB TWX_SWEEP_CANDIDATES "${TWX_SWEEP_FIXTURE_DIR}/*")
list(SORT TWX_SWEEP_CANDIDATES)
set(TWX_SWEEP_IMAGES)
foreach(TWX_SWEEP_CANDIDATE IN LISTS TWX_SWEEP_CANDIDATES)
  get_filename_component(TWX_SWEEP_NAME "${TWX_SWEEP_CANDIDATE}" NAME)
  if(TWX_SWEEP_NAME MATCHES "^\\." OR
     TWX_SWEEP_NAME MATCHES "\\.(manifest|receipt)$")
    continue()
  endif()
  if(IS_DIRECTORY "${TWX_SWEEP_CANDIDATE}" OR IS_SYMLINK "${TWX_SWEEP_CANDIDATE}")
    message(FATAL_ERROR "SWEEP_FAILURE: a fixture entry is not a regular file")
  endif()
  list(APPEND TWX_SWEEP_IMAGES "${TWX_SWEEP_CANDIDATE}")
endforeach()
list(LENGTH TWX_SWEEP_IMAGES TWX_SWEEP_TOTAL)
if(TWX_SWEEP_TOTAL EQUAL 0)
  message(FATAL_ERROR "SWEEP_ZERO_PROGRAMS: the fixture directory holds no program")
endif()

# --- run one child per program ----------------------------------------------
set(TWX_SWEEP_RAN 0)
set(TWX_SWEEP_PRESENT_ROWS 0)
set(TWX_SWEEP_FAILED FALSE)
set(TWX_SWEEP_MISSING_RECEIPT FALSE)
set(TWX_SWEEP_FAILURE_TOKEN "")
set(TWX_SWEEP_FAULTS)
set(TWX_SWEEP_FAULT_COUNTS)
foreach(TWX_SWEEP_RUNG IN LISTS TWX_SWEEP_CLASSES)
  string(REPLACE "-" "_" TWX_SWEEP_RUNG_KEY "${TWX_SWEEP_RUNG}")
  set(TWX_SWEEP_RUNG_${TWX_SWEEP_RUNG_KEY} 0)
endforeach()

set(TWX_SWEEP_INDEX 0)
foreach(TWX_SWEEP_IMAGE IN LISTS TWX_SWEEP_IMAGES)
  get_filename_component(TWX_SWEEP_FILE "${TWX_SWEEP_IMAGE}" NAME)
  math(EXPR TWX_SWEEP_INDEX "${TWX_SWEEP_INDEX} + 1")
  set(TWX_SWEEP_PROGRAM_DIR
    "${TWX_SWEEP_WORK}/programs/${TWX_SWEEP_INDEX}")
  file(MAKE_DIRECTORY "${TWX_SWEEP_PROGRAM_DIR}")
  set(TWX_SWEEP_RECEIPT "${TWX_SWEEP_PROGRAM_DIR}/receipt.txt")

  execute_process(
    COMMAND "${TWX_SWEEP_EXE}" --mode sweep
      --fixture-dir "${TWX_SWEEP_FIXTURE_DIR}"
      --image "${TWX_SWEEP_IMAGE}"
      --receipt "${TWX_SWEEP_RECEIPT}"
      --call-cap "${TWX_SWEEP_CALL_CAP}"
      --quiet
    WORKING_DIRECTORY "${TWX_SWEEP_PROGRAM_DIR}"
    TIMEOUT "${TWX_SWEEP_TIMEOUT}"
    RESULT_VARIABLE TWX_SWEEP_CHILD_RESULT
    OUTPUT_VARIABLE TWX_SWEEP_CHILD_OUTPUT
    ERROR_VARIABLE TWX_SWEEP_CHILD_ERROR
  )

  # In authored mode the child's own output may name the authored fixture; in
  # private mode it is captured here and never printed.
  if(TWX_SWEEP_MODE STREQUAL "authored" AND NOT "${TWX_SWEEP_CHILD_RESULT}" STREQUAL "0")
    message(STATUS "SWEEP_CHILD_FAILED: fixture=${TWX_SWEEP_FILE}")
  endif()

  # The drop control removes the receipt the child just wrote, before any
  # aggregation, to prove a missing receipt fails the stage.
  if(DEFINED TWX_SWEEP_CONTROL AND TWX_SWEEP_CONTROL STREQUAL "drop" AND
     EXISTS "${TWX_SWEEP_RECEIPT}")
    file(REMOVE "${TWX_SWEEP_RECEIPT}")
  endif()

  # The invalid-receipt control strips the SWEEP_EVIDENCE line from the real
  # receipt, so the reader must classify it as an invalid receipt rather than
  # reading a class or fault out of the header.
  if(DEFINED TWX_SWEEP_CONTROL AND
     TWX_SWEEP_CONTROL STREQUAL "invalid_receipt" AND
     EXISTS "${TWX_SWEEP_RECEIPT}")
    file(READ "${TWX_SWEEP_RECEIPT}" TWX_INVALID_RECEIPT_TEXT)
    string(REGEX REPLACE "SWEEP_EVIDENCE: [^\n]*\n" ""
      TWX_INVALID_RECEIPT_TEXT "${TWX_INVALID_RECEIPT_TEXT}")
    file(WRITE "${TWX_SWEEP_RECEIPT}" "${TWX_INVALID_RECEIPT_TEXT}")
  endif()

  set(TWX_SWEEP_ROW_FAULT "")
  if(TWX_SWEEP_CHILD_RESULT MATCHES "[Tt]imeout")
    set(TWX_SWEEP_ROW_FAULT "harness_failure:timeout")
    set(TWX_SWEEP_FAILED TRUE)
  elseif(NOT TWX_SWEEP_CHILD_RESULT STREQUAL "0")
    set(TWX_SWEEP_ROW_FAULT "harness_failure:nonzero_exit")
    set(TWX_SWEEP_FAILED TRUE)
  elseif(NOT EXISTS "${TWX_SWEEP_RECEIPT}")
    set(TWX_SWEEP_ROW_FAULT "harness_failure:no_receipt")
    set(TWX_SWEEP_FAILED TRUE)
    set(TWX_SWEEP_MISSING_RECEIPT TRUE)
  else()
    twx_sweep_read_receipt("${TWX_SWEEP_RECEIPT}" TWX_SWEEP_VALID
      TWX_SWEEP_CLASS TWX_SWEEP_FAULT TWX_SWEEP_RECEIPT_EXPECTED
      TWX_SWEEP_EXPECTED_CLASS TWX_SWEEP_EXPECTED_FAULT)
    if(NOT TWX_SWEEP_VALID OR NOT TWX_SWEEP_CLASS MATCHES "${TWX_SWEEP_CLASS_REGEX}" OR
       NOT TWX_SWEEP_FAULT MATCHES "${TWX_SWEEP_FAULT_REGEX}")
      set(TWX_SWEEP_ROW_FAULT "harness_failure:invalid_receipt")
      set(TWX_SWEEP_FAILED TRUE)
    else()
      twx_sweep_check_expected("${TWX_SWEEP_RECEIPT}")
      # A supplied keyed baseline turns the run into a per-index ratchet: the
      # receipt's class rank must not drop below its baseline row.
      if(DEFINED TWX_SWEEP_BASELINE AND
         NOT "${TWX_SWEEP_BASELINE}" STREQUAL "")
        twx_sweep_check_keyed("${TWX_SWEEP_TOTAL}" "${TWX_SWEEP_INDEX}"
          "${TWX_SWEEP_RECEIPT}")
      endif()
      set(TWX_SWEEP_ROW_FAULT "${TWX_SWEEP_FAULT}")
      math(EXPR TWX_SWEEP_RAN "${TWX_SWEEP_RAN} + 1")
      if(TWX_SWEEP_RECEIPT_EXPECTED STREQUAL "present")
        math(EXPR TWX_SWEEP_PRESENT_ROWS "${TWX_SWEEP_PRESENT_ROWS} + 1")
      endif()
      set(TWX_SWEEP_RUNG_VALUE "${TWX_SWEEP_CLASS}")
      if(TWX_SWEEP_RUNG_VALUE MATCHES "^refused")
        set(TWX_SWEEP_RUNG_VALUE "refused")
      endif()
      string(REPLACE "-" "_" TWX_SWEEP_RUNG_KEY "${TWX_SWEEP_RUNG_VALUE}")
      math(EXPR TWX_SWEEP_RUNG_${TWX_SWEEP_RUNG_KEY}
        "${TWX_SWEEP_RUNG_${TWX_SWEEP_RUNG_KEY}} + 1")
      if(DEFINED TWX_SWEEP_EMIT_BASELINE AND
         NOT "${TWX_SWEEP_EMIT_BASELINE}" STREQUAL "")
        list(APPEND TWX_SWEEP_BASELINE_ROWS
          "${TWX_SWEEP_INDEX} ${TWX_SWEEP_CLASS} ${TWX_SWEEP_FAULT}")
      endif()
    endif()
  endif()

  if(TWX_SWEEP_FAILED AND TWX_SWEEP_FAILURE_TOKEN STREQUAL "" AND
     NOT TWX_SWEEP_ROW_FAULT STREQUAL "")
    set(TWX_SWEEP_FAILURE_TOKEN "${TWX_SWEEP_ROW_FAULT}")
  endif()

  if(NOT TWX_SWEEP_ROW_FAULT STREQUAL "")
    list(FIND TWX_SWEEP_FAULTS "${TWX_SWEEP_ROW_FAULT}" TWX_SWEEP_FAULT_INDEX)
    if(TWX_SWEEP_FAULT_INDEX EQUAL -1)
      list(APPEND TWX_SWEEP_FAULTS "${TWX_SWEEP_ROW_FAULT}")
      list(APPEND TWX_SWEEP_FAULT_COUNTS 1)
    else()
      list(GET TWX_SWEEP_FAULT_COUNTS ${TWX_SWEEP_FAULT_INDEX}
        TWX_SWEEP_FAULT_COUNT)
      math(EXPR TWX_SWEEP_FAULT_COUNT "${TWX_SWEEP_FAULT_COUNT} + 1")
      list(REMOVE_AT TWX_SWEEP_FAULT_COUNTS ${TWX_SWEEP_FAULT_INDEX})
      list(INSERT TWX_SWEEP_FAULT_COUNTS ${TWX_SWEEP_FAULT_INDEX}
        "${TWX_SWEEP_FAULT_COUNT}")
    endif()
  endif()
endforeach()

# --- keyed baseline emit ----------------------------------------------------
# After a run, TWX_SWEEP_EMIT_BASELINE writes a "# programs=<N>" header and one
# keyed line per program in the form "<index> <class> <fault>". The writer
# refuses a class or fault that is not a fixed sweep token, so the table
# carries no title, path, digest or receipt text. The index is the sorted
# enumeration order, so the private directory must be unchanged between the
# capture and the re-run; the recorded program count makes a shifted directory
# visible on the next comparison.
if(DEFINED TWX_SWEEP_EMIT_BASELINE AND
   NOT "${TWX_SWEEP_EMIT_BASELINE}" STREQUAL "" AND
   NOT ((TWX_SWEEP_ROUNDTRIP OR TWX_SWEEP_CONTROL STREQUAL "keyed_roundtrip") AND TWX_SWEEP_FAILED))
  get_filename_component(TWX_SWEEP_EMIT_BASELINE
    "${TWX_SWEEP_EMIT_BASELINE}" ABSOLUTE)
  list(LENGTH TWX_SWEEP_BASELINE_ROWS TWX_SWEEP_EMITTED_COUNT)
  if(TWX_SWEEP_EMITTED_COUNT LESS 1)
    message(FATAL_ERROR "SWEEP_FAILURE: the emitted baseline has no rows")
  endif()
  twx_sweep_write_baseline("${TWX_SWEEP_EMIT_BASELINE}"
    "${TWX_SWEEP_TOTAL}" ${TWX_SWEEP_BASELINE_ROWS})
  message(STATUS
    "SWEEP_BASELINE_EMITTED: programs=${TWX_SWEEP_EMITTED_COUNT}")
endif()

# --- counts-only report -----------------------------------------------------
set(TWX_SWEEP_REPORT_TEXT
  "SWEEP_REPORT: mode=${TWX_SWEEP_MODE} programs=${TWX_SWEEP_TOTAL} ran=${TWX_SWEEP_RAN}\n")
foreach(TWX_SWEEP_RUNG IN LISTS TWX_SWEEP_CLASSES)
  string(REPLACE "-" "_" TWX_SWEEP_RUNG_KEY "${TWX_SWEEP_RUNG}")
  string(APPEND TWX_SWEEP_REPORT_TEXT
    "RUNG: ${TWX_SWEEP_RUNG}=${TWX_SWEEP_RUNG_${TWX_SWEEP_RUNG_KEY}}/${TWX_SWEEP_TOTAL}\n")
endforeach()
set(TWX_SWEEP_LARGEST_FAULT "none")
set(TWX_SWEEP_LARGEST_COUNT 0)
foreach(TWX_SWEEP_FAULT IN LISTS TWX_SWEEP_FAULTS)
  list(FIND TWX_SWEEP_FAULTS "${TWX_SWEEP_FAULT}" TWX_SWEEP_FAULT_INDEX)
  list(GET TWX_SWEEP_FAULT_COUNTS ${TWX_SWEEP_FAULT_INDEX} TWX_SWEEP_FAULT_COUNT)
  string(APPEND TWX_SWEEP_REPORT_TEXT
    "FAULT: ${TWX_SWEEP_FAULT}=${TWX_SWEEP_FAULT_COUNT}/${TWX_SWEEP_TOTAL}\n")
  if(TWX_SWEEP_FAULT_COUNT GREATER TWX_SWEEP_LARGEST_COUNT)
    set(TWX_SWEEP_LARGEST_COUNT ${TWX_SWEEP_FAULT_COUNT})
    set(TWX_SWEEP_LARGEST_FAULT "${TWX_SWEEP_FAULT}")
  endif()
endforeach()
string(APPEND TWX_SWEEP_REPORT_TEXT
  "LARGEST_FAULT: ${TWX_SWEEP_LARGEST_FAULT}=${TWX_SWEEP_LARGEST_COUNT}/${TWX_SWEEP_TOTAL}\n")
file(WRITE "${TWX_SWEEP_REPORT}" "${TWX_SWEEP_REPORT_TEXT}")
# The report is scanned before any success marker is printed, so a leak can
# never be reported as a pass.
twx_sweep_scan_report("${TWX_SWEEP_REPORT}")
message(STATUS "${TWX_SWEEP_REPORT_TEXT}")

# The planted control must land in exactly one fault group: the frame-stall
# guest's real presentation refusal with zero VSYNC writes.
if(DEFINED TWX_SWEEP_CONTROL AND TWX_SWEEP_CONTROL STREQUAL "planted")
  list(LENGTH TWX_SWEEP_FAULTS TWX_SWEEP_PLANTED_GROUPS)
  if(NOT TWX_SWEEP_PLANTED_GROUPS EQUAL 1 OR
     NOT TWX_SWEEP_FAULTS STREQUAL "presentation_refused:vsync_writes_0")
    message(FATAL_ERROR
      "SWEEP_PLANTED_MISMATCH: the planted guest did not land in one group")
  endif()
  list(GET TWX_SWEEP_FAULT_COUNTS 0 TWX_SWEEP_PLANTED_COUNT)
  if(NOT TWX_SWEEP_PLANTED_COUNT EQUAL TWX_SWEEP_TOTAL)
    message(FATAL_ERROR
      "SWEEP_PLANTED_MISMATCH: the planted group is not the whole denominator")
  endif()
  # The planted fixture is authored as a .bin image with a matching manifest, so
  # its single receipt must prove the manifest was found: identity=digest and
  # mapper_source=declared. The receipt is read but never printed or echoed; a
  # failure is a fixed literal.
  file(GLOB TWX_SWEEP_PLANTED_RECEIPTS
    "${TWX_SWEEP_WORK}/programs/*/receipt.txt")
  list(LENGTH TWX_SWEEP_PLANTED_RECEIPTS TWX_SWEEP_PLANTED_RECEIPT_COUNT)
  if(NOT TWX_SWEEP_PLANTED_RECEIPT_COUNT EQUAL 1)
    message(FATAL_ERROR
      "SWEEP_PLANTED_IDENTITY_MISMATCH: the planted control did not resolve its manifest")
  endif()
  list(GET TWX_SWEEP_PLANTED_RECEIPTS 0 TWX_SWEEP_PLANTED_RECEIPT)
  file(READ "${TWX_SWEEP_PLANTED_RECEIPT}" TWX_SWEEP_PLANTED_RECEIPT_TEXT)
  if(NOT TWX_SWEEP_PLANTED_RECEIPT_TEXT MATCHES "identity=digest" OR
     NOT TWX_SWEEP_PLANTED_RECEIPT_TEXT MATCHES "mapper_source=declared")
    message(FATAL_ERROR
      "SWEEP_PLANTED_IDENTITY_MISMATCH: the planted control did not resolve its manifest")
  endif()
  message(STATUS "SWEEP_PLANTED_IDENTITY_PASS")
  message(STATUS "SWEEP_PLANTED_GROUP: presentation_refused:vsync_writes_0")
endif()

if(TWX_SWEEP_FAILED)
  if(TWX_SWEEP_MISSING_RECEIPT)
    message(FATAL_ERROR "SWEEP_RECEIPT_MISSING: harness_failure:no_receipt")
  endif()
  if(TWX_SWEEP_FAILURE_TOKEN STREQUAL "harness_failure:timeout")
    message(FATAL_ERROR "SWEEP_FAILURE: harness_failure:timeout")
  elseif(TWX_SWEEP_FAILURE_TOKEN STREQUAL "harness_failure:nonzero_exit")
    message(FATAL_ERROR "SWEEP_FAILURE: harness_failure:nonzero_exit")
  else()
    message(FATAL_ERROR "SWEEP_FAILURE: harness_failure:invalid_receipt")
  endif()
endif()

# Authored strict mode requires every fixture to match a frozen row. A receipt
# with expected=present is the matched row; the count must equal the fixture
# count exactly, so one missing row cannot hide behind the others. This runs
# after the harness-failure block so an intentional control failure (timeout,
# missing receipt) still reports its own fixed token first.
if(TWX_SWEEP_MODE STREQUAL "authored" AND
   TWX_SWEEP_EXPECTED STREQUAL "strict")
  if(NOT TWX_SWEEP_PRESENT_ROWS EQUAL TWX_SWEEP_TOTAL)
    message(FATAL_ERROR
      "SWEEP_EXPECTED_ABSENT: matched rows ${TWX_SWEEP_PRESENT_ROWS} do not equal the fixture count ${TWX_SWEEP_TOTAL}")
  endif()
endif()

# The keyed_roundtrip control re-runs the keyed comparison against the baseline
# it just emitted from the authored fixtures. Every receipt must pass at equal
# rank (or rise); a drop fails the control.
if((DEFINED TWX_SWEEP_CONTROL AND TWX_SWEEP_CONTROL STREQUAL "keyed_roundtrip") OR
   TWX_SWEEP_ROUNDTRIP)
  set(TWX_SWEEP_BASELINE "${TWX_SWEEP_EMIT_BASELINE}")
  foreach(TWX_ROUNDTRIP_INDEX RANGE 1 ${TWX_SWEEP_TOTAL})
    set(TWX_ROUNDTRIP_RECEIPT
      "${TWX_SWEEP_WORK}/programs/${TWX_ROUNDTRIP_INDEX}/receipt.txt")
    if(NOT EXISTS "${TWX_ROUNDTRIP_RECEIPT}")
      message(FATAL_ERROR "SWEEP_RECEIPT_MISSING: harness_failure:no_receipt")
    endif()
    twx_sweep_check_keyed("${TWX_SWEEP_TOTAL}"
      "${TWX_ROUNDTRIP_INDEX}" "${TWX_ROUNDTRIP_RECEIPT}")
  endforeach()
  message(STATUS "SWEEP_KEYED_ROUNDTRIP_PASS")
  if(DEFINED TWX_SWEEP_CONTROL AND TWX_SWEEP_CONTROL STREQUAL "keyed_roundtrip")
    return()
  endif()
endif()

if(TWX_SWEEP_MODE STREQUAL "private")
  # The private marker names counts only: no title, path, receipt or digest.
  message(STATUS
    "SWEEP_PRIVATE_PASSED: mode=private programs=${TWX_SWEEP_TOTAL} ran=${TWX_SWEEP_RAN}")
else()
  message(STATUS
    "SWEEP_PASSED: mode=${TWX_SWEEP_MODE} programs=${TWX_SWEEP_TOTAL} ran=${TWX_SWEEP_RAN}")
endif()
