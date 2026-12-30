cmake_minimum_required(VERSION 3.21)
set(TWX_BUILD_HOST OFF)
if(DEFINED TWX_FULL_HOST)
  message(FATAL_ERROR "HOST_SELECTOR_INVALID: use TWX_ENABLE_SDL3_HOST=ON or OFF")
endif()
if(NOT DEFINED TWX_ENABLE_SDL3_HOST)
  set(TWX_ENABLE_SDL3_HOST OFF)
elseif(NOT "${TWX_ENABLE_SDL3_HOST}" MATCHES "^(ON|OFF)$")
  message(FATAL_ERROR "HOST_SELECTOR_INVALID: TWX_ENABLE_SDL3_HOST must be ON or OFF")
endif()
if(TWX_ENABLE_SDL3_HOST)
  if(DEFINED TWX_HOST_FOCUSED_LANE OR TWX_PERF_HANDOFF OR
     TWX_CHECK_DOCUMENTATION_ONLY OR DEFINED TWX_CHECK_CONTROL)
    message(FATAL_ERROR "HOST_SELECTOR_INVALID: full mode cannot use a focused/control/documentation/handoff selector")
  endif()
  set(TWX_BUILD_HOST ON)
  if(CMAKE_DISABLE_FIND_PACKAGE_SDL3)
    message(FATAL_ERROR "HOST_SDL_REQUIRED: full mode cannot disable SDL3 discovery")
  endif()
endif()
if(DEFINED TWX_HOST_FOCUSED_LANE)
  if(NOT TWX_HOST_FOCUSED_LANE MATCHES "^(installed_sdl3_tracer|installed_sdl3_build_controls|installed_sdl3_presentation|installed_sdl3_source_pixels|installed_sdl3_palette|installed_sdl3_palette_pal|installed_sdl3_palette_pal_drift|installed_sdl3_palette_pal_native_index|installed_sdl3_pal_presentation|installed_sdl3_pal_presentation_controls|installed_sdl3_video|installed_sdl3_files|installed_sdl3_controls|installed_sdl3_events|installed_sdl3_pcm|installed_sdl3_pacing|installed_sdl3_audio_queue|installed_sdl3_perf_controls|installed_sdl3_inventory_controls|installed_sdl3_f8game|installed_sdl3_object_picture|installed_sdl3_first_fault|installed_sdl3_owner_launch_controls|installed_sdl3_board_state|installed_sdl3_board_state_skipped_restore)$")
    message(FATAL_ERROR "HOST_SELECTOR_INVALID: unknown focused lane")
  endif()
  set(TWX_BUILD_HOST ON)
endif()
if(TWX_BUILD_HOST)
  # Force both before any child can initialize SDL; never inherit a real backend.
  set(ENV{SDL_VIDEO_DRIVER} dummy)
  set(ENV{SDL_AUDIO_DRIVER} dummy)
endif()

get_filename_component(TWX_PROJECT_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." REALPATH)
if(NOT DEFINED TWX_DASM_ARCHIVE OR "${TWX_DASM_ARCHIVE}" STREQUAL "")
  message(FATAL_ERROR
    "CONTENT_DASM_ARCHIVE_REQUIRED: canonical checks do not download DASM. Obtain the commit archive https://github.com/dasm-assembler/dasm/archive/e629d260b92dd8d2b5c2ff11cbbc6265ebb46946.tar.gz, verify SHA-256 7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1, then run: cmake -DTWX_DASM_ARCHIVE=<verified-local-archive> -P scripts/check.cmake")
endif()
get_filename_component(TWX_DASM_ARCHIVE "${TWX_DASM_ARCHIVE}" ABSOLUTE
  BASE_DIR "${TWX_PROJECT_ROOT}")
if(NOT EXISTS "${TWX_DASM_ARCHIVE}" OR
   IS_DIRECTORY "${TWX_DASM_ARCHIVE}" OR IS_SYMLINK "${TWX_DASM_ARCHIVE}")
  message(FATAL_ERROR
    "CONTENT_DASM_ARCHIVE_MISSING: provide the verified local archive using -DTWX_DASM_ARCHIVE=<path>; canonical checks never download it")
endif()
set(TWX_EXPECTED_DASM_ARCHIVE_SHA256
  "7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1")
file(SHA256 "${TWX_DASM_ARCHIVE}" TWX_ACTUAL_DASM_ARCHIVE_SHA256)
if(NOT TWX_ACTUAL_DASM_ARCHIVE_SHA256 STREQUAL
    TWX_EXPECTED_DASM_ARCHIVE_SHA256)
  message(FATAL_ERROR
    "CONTENT_DASM_ARCHIVE_HASH: expected ${TWX_EXPECTED_DASM_ARCHIVE_SHA256}, got ${TWX_ACTUAL_DASM_ARCHIVE_SHA256}")
endif()
if(DEFINED TWX_CHECK_BUILD_PARENT AND
   NOT "${TWX_CHECK_BUILD_PARENT}" STREQUAL "")
  if(NOT IS_ABSOLUTE "${TWX_CHECK_BUILD_PARENT}" OR
     "${TWX_CHECK_BUILD_PARENT}" MATCHES "[;\r\n]")
    message(FATAL_ERROR
      "HARNESS_FAILURE: TWX_CHECK_BUILD_PARENT must be an absolute path without list separators")
  endif()
  set(TWX_BUILD_ROOT "${TWX_CHECK_BUILD_PARENT}")
else()
  set(TWX_BUILD_ROOT "${TWX_PROJECT_ROOT}/build")
endif()
if(DEFINED TWX_ENABLE_SANITIZERS)
  if(NOT "${TWX_ENABLE_SANITIZERS}" STREQUAL "ON" AND
     NOT "${TWX_ENABLE_SANITIZERS}" STREQUAL "OFF")
    message(FATAL_ERROR
      "HARNESS_FAILURE: TWX_ENABLE_SANITIZERS must be ON or OFF")
  endif()
else()
  set(TWX_ENABLE_SANITIZERS OFF)
endif()
# Phase 54 INST-01: the product option stays OFF, but the canonical check builds
# its test cores counter-enabled by harness default so io_counter_positive runs
# without a caller flag. A caller may pass ON or OFF explicitly.
if(DEFINED TWX_ENABLE_IO_COUNTERS)
  if(NOT "${TWX_ENABLE_IO_COUNTERS}" STREQUAL "ON" AND
     NOT "${TWX_ENABLE_IO_COUNTERS}" STREQUAL "OFF")
    message(FATAL_ERROR
      "HARNESS_FAILURE: TWX_ENABLE_IO_COUNTERS must be ON or OFF")
  endif()
else()
  set(TWX_ENABLE_IO_COUNTERS ON)
endif()
string(RANDOM LENGTH 24 ALPHABET 0123456789abcdef TWX_CHECK_TOKEN)
set(TWX_CHECK_ROOT "${TWX_BUILD_ROOT}/check-${TWX_CHECK_TOKEN}")
set(TWX_CORE_BUILD "${TWX_CHECK_ROOT}/core")
set(TWX_INSTALL_STAGE "${TWX_CHECK_ROOT}/install-stage")
set(TWX_INSTALL_RELOCATED "${TWX_CHECK_ROOT}/install-relocated")
set(TWX_FIXTURE_DIR "${TWX_CHECK_ROOT}/fixture")
set(TWX_FIXTURE "${TWX_FIXTURE_DIR}/diagnostic.bin")
set(TWX_VARIANT_FIXTURE "${TWX_FIXTURE_DIR}/diagnostic-variant.bin")
set(TWX_PROBE_FIXTURE_DIR "${TWX_CHECK_ROOT}/probes")

if(CMAKE_HOST_WIN32)
  set(TWX_EXECUTABLE_SUFFIX ".exe")
else()
  set(TWX_EXECUTABLE_SUFFIX "")
endif()
find_program(TWX_CTEST_EXECUTABLE NAMES ctest REQUIRED)

# One containment-and-delete implementation for every scratch root. The sweep
# script includes the same definition, so the canonical check and the sweep
# cannot drift into two different deletion disciplines (Phase 45 SWEEP-03).
include("${TWX_PROJECT_ROOT}/scripts/owned-tree.cmake")

# REL-03 live inventory counts. The manifest is the source of truth, and these
# length assertions catch a deleted or renamed lane before the frozen
# documentation literals can drift silently. The expected values are
# platform-conditional: six determinism_lint core lanes and three host lanes are
# registered only under UNIX, and release_controls only in the regular UNIX mode. Keep the frozen literals as the independent
# ratchet; this asserts beside them (T-50-03).
function(twx_assert_required_counts)
  set(TWX_COUNT_CORE 0)
  set(TWX_COUNT_CONSUMER 0)
  foreach(TWX_COUNT_ENTRY IN LISTS TWX_REQUIRED_TESTS)
    if(TWX_COUNT_ENTRY MATCHES "\\|core$")
      math(EXPR TWX_COUNT_CORE "${TWX_COUNT_CORE} + 1")
    elseif(TWX_COUNT_ENTRY MATCHES "\\|consumer$")
      math(EXPR TWX_COUNT_CONSUMER "${TWX_COUNT_CONSUMER} + 1")
    endif()
  endforeach()
  list(LENGTH TWX_REQUIRED_HOST_TESTS TWX_COUNT_HOST)
  list(LENGTH TWX_REQUIRED_LIBRETRO_TESTS TWX_COUNT_LIBRETRO)
  if(UNIX)
    # The sanitized mode leaves release_controls to the regular mode.
    if(TWX_ENABLE_SANITIZERS)
      set(TWX_COUNT_EXPECTED_CORE 273)
    else()
      set(TWX_COUNT_EXPECTED_CORE 274)
    endif()
    set(TWX_COUNT_EXPECTED_HOST 41)
  else()
    set(TWX_COUNT_EXPECTED_CORE 267)
    set(TWX_COUNT_EXPECTED_HOST 36)
  endif()
  set(TWX_COUNT_EXPECTED_CONSUMER 103)
  set(TWX_COUNT_EXPECTED_LIBRETRO 124)
  foreach(TWX_COUNT_PAIR
      "core;${TWX_COUNT_CORE};${TWX_COUNT_EXPECTED_CORE}"
      "consumer;${TWX_COUNT_CONSUMER};${TWX_COUNT_EXPECTED_CONSUMER}"
      "host;${TWX_COUNT_HOST};${TWX_COUNT_EXPECTED_HOST}"
      "libretro;${TWX_COUNT_LIBRETRO};${TWX_COUNT_EXPECTED_LIBRETRO}")
    list(GET TWX_COUNT_PAIR 0 TWX_COUNT_LABEL)
    list(GET TWX_COUNT_PAIR 1 TWX_COUNT_ACTUAL)
    list(GET TWX_COUNT_PAIR 2 TWX_COUNT_EXPECTED)
    if(NOT "${TWX_COUNT_ACTUAL}" EQUAL "${TWX_COUNT_EXPECTED}")
      message(FATAL_ERROR
        "INVENTORY_COUNT_MISMATCH: ${TWX_COUNT_LABEL} has ${TWX_COUNT_ACTUAL}, expected ${TWX_COUNT_EXPECTED}")
    endif()
  endforeach()
endfunction()

# Each supported fixture has an explicit extent; unknown and duplicate keys
# never inherit an assumed 4 KiB size.
set(TWX_PROBE_EXTENTS
  boot=4096 boot-variant=4096 input=4096 input-variant=4096
  console=4096 console-variant=4096 riot-ports=4096 riot-ports-variant=4096
  riot-timer=4096 riot-timer-variant=4096 timed-wsync=4096 timed-wsync-variant=4096
  audio=4096 audio-variant=4096 stack=4096 edge=4096 object-probe=4096
  frame-probe=4096 audio-probe=4096 frame-stall=4096 input-probe=4096 latency-probe=4096
  openbus-frame=4096 openbus-input=4096 openbus-rmw-frame=4096 openbus-audio=4096
  openbus-read-mask=4096 openbus-alias=4096 openbus-riot-decode=4096 openbus-cart-chain=4096
  f8-reset-any=8192 f8=8192 f6-reset-any=16384 f6=16384 f4-reset-any=32768 f4=32768)
function(twx_probe_extent KEY ENTRIES OUT_SIZE)
  set(SIZE "")
  foreach(ENTRY IN LISTS ENTRIES)
    if(NOT ENTRY MATCHES "^([^=]+)=([0-9]+)$")
      set(${OUT_SIZE} "" PARENT_SCOPE)
      return()
    endif()
    if(CMAKE_MATCH_1 STREQUAL KEY)
      if(NOT SIZE STREQUAL "")
        set(${OUT_SIZE} "" PARENT_SCOPE)
        return()
      endif()
      set(SIZE "${CMAKE_MATCH_2}")
    endif()
  endforeach()
  set(${OUT_SIZE} "${SIZE}" PARENT_SCOPE)
endfunction()
function(twx_probe_extent_matches KEY ENTRIES ACTUAL OUT_MATCH)
  twx_probe_extent("${KEY}" "${ENTRIES}" EXPECTED)
  if(EXPECTED STREQUAL "" OR NOT ACTUAL STREQUAL EXPECTED)
    set(${OUT_MATCH} FALSE PARENT_SCOPE)
  else()
    set(${OUT_MATCH} TRUE PARENT_SCOPE)
  endif()
endfunction()
twx_probe_extent("unknown" "${TWX_PROBE_EXTENTS}" TWX_PROBE_CONTROL)
if(NOT TWX_PROBE_CONTROL STREQUAL "")
  message(FATAL_ERROR "FIXTURE_EXTENT_CONTROL_FAILED: unknown key accepted")
endif()
twx_probe_extent("boot" "${TWX_PROBE_EXTENTS};boot=4096" TWX_PROBE_CONTROL)
if(NOT TWX_PROBE_CONTROL STREQUAL "")
  message(FATAL_ERROR "FIXTURE_EXTENT_CONTROL_FAILED: duplicate key accepted")
endif()
twx_probe_extent_matches("f8" "${TWX_PROBE_EXTENTS}" "4096" TWX_PROBE_CONTROL)
if(TWX_PROBE_CONTROL)
  message(FATAL_ERROR "FIXTURE_EXTENT_CONTROL_FAILED: wrong size accepted")
endif()

if(DEFINED TWX_CHECK_DOCUMENTATION_ONLY AND TWX_CHECK_DOCUMENTATION_ONLY)
  function(twx_validate_beacon_matrix SECTION EXPECTED_ROWS OUT_ERROR)
    set(TWX_BEACON_ERROR "")
    set(TWX_BEACON_EXPECTED_LANES)
    foreach(TWX_BEACON_EXPECTED_ROW IN LISTS EXPECTED_ROWS)
      string(REPLACE "|" ";" TWX_BEACON_EXPECTED_FIELDS
        "${TWX_BEACON_EXPECTED_ROW}")
      list(LENGTH TWX_BEACON_EXPECTED_FIELDS TWX_BEACON_EXPECTED_FIELD_COUNT)
      if(NOT TWX_BEACON_EXPECTED_FIELD_COUNT EQUAL 3)
        set(TWX_BEACON_ERROR "expected row definition is malformed")
        break()
      endif()
      list(GET TWX_BEACON_EXPECTED_FIELDS 0 TWX_BEACON_EXPECTED_LANE)
      list(APPEND TWX_BEACON_EXPECTED_LANES "${TWX_BEACON_EXPECTED_LANE}")
    endforeach()

    set(TWX_BEACON_TABLE_STATE "search")
    set(TWX_BEACON_IN_FENCE OFF)
    set(TWX_BEACON_FENCE_MARKER "")
    set(TWX_BEACON_HEADER_COUNT 0)
    set(TWX_BEACON_SEEN_LANES)
    string(REPLACE "\r\n" "\n" TWX_BEACON_REMAINING "${SECTION}\n")
    string(REPLACE "\r" "\n" TWX_BEACON_REMAINING
      "${TWX_BEACON_REMAINING}")
    while(NOT TWX_BEACON_REMAINING STREQUAL "" AND
        TWX_BEACON_ERROR STREQUAL "")
      string(FIND "${TWX_BEACON_REMAINING}" "\n" TWX_BEACON_LINE_END)
      if(TWX_BEACON_LINE_END EQUAL -1)
        set(TWX_BEACON_LINE "${TWX_BEACON_REMAINING}")
        set(TWX_BEACON_REMAINING "")
      else()
        string(SUBSTRING "${TWX_BEACON_REMAINING}" 0
          ${TWX_BEACON_LINE_END} TWX_BEACON_LINE)
        math(EXPR TWX_BEACON_REMAINDER_START "${TWX_BEACON_LINE_END} + 1")
        string(SUBSTRING "${TWX_BEACON_REMAINING}"
          ${TWX_BEACON_REMAINDER_START} -1 TWX_BEACON_REMAINING)
      endif()
      string(STRIP "${TWX_BEACON_LINE}" TWX_BEACON_TRIMMED_LINE)
      if(TWX_BEACON_LINE MATCHES "^ {0,3}(.*)$")
        set(TWX_BEACON_MARKDOWN_LINE "${CMAKE_MATCH_1}")
      else()
        set(TWX_BEACON_MARKDOWN_LINE "${TWX_BEACON_LINE}")
      endif()
      string(REGEX REPLACE "[ \t]+$" "" TWX_BEACON_MARKDOWN_LINE
        "${TWX_BEACON_MARKDOWN_LINE}")

      if(TWX_BEACON_TABLE_STATE STREQUAL "rows" AND
         (TWX_BEACON_TRIMMED_LINE STREQUAL "" OR
          NOT TWX_BEACON_MARKDOWN_LINE MATCHES "^\\|"))
        set(TWX_BEACON_TABLE_STATE "done")
      endif()

      if(TWX_BEACON_IN_FENCE)
        string(LENGTH "${TWX_BEACON_MARKDOWN_LINE}" TWX_BEACON_LINE_LENGTH)
        string(LENGTH "${TWX_BEACON_FENCE_MARKER}" TWX_BEACON_FENCE_LENGTH)
        if(TWX_BEACON_LINE_LENGTH GREATER_EQUAL TWX_BEACON_FENCE_LENGTH)
          string(SUBSTRING "${TWX_BEACON_MARKDOWN_LINE}" 0
            ${TWX_BEACON_FENCE_LENGTH} TWX_BEACON_FENCE_PREFIX)
          math(EXPR TWX_BEACON_FENCE_SUFFIX_START
            "${TWX_BEACON_FENCE_LENGTH}")
          string(SUBSTRING "${TWX_BEACON_MARKDOWN_LINE}"
            ${TWX_BEACON_FENCE_SUFFIX_START} -1 TWX_BEACON_FENCE_SUFFIX)
          if(TWX_BEACON_FENCE_PREFIX STREQUAL TWX_BEACON_FENCE_MARKER AND
             (TWX_BEACON_FENCE_SUFFIX STREQUAL "" OR
              TWX_BEACON_FENCE_SUFFIX MATCHES
                "^${TWX_BEACON_FENCE_CHAR}+$"))
            set(TWX_BEACON_IN_FENCE OFF)
            set(TWX_BEACON_FENCE_MARKER "")
            set(TWX_BEACON_FENCE_CHAR "")
          endif()
        endif()
        continue()
      elseif(TWX_BEACON_MARKDOWN_LINE MATCHES "^(```+|~~~+)")
        set(TWX_BEACON_FENCE_MARKER "${CMAKE_MATCH_1}")
        string(SUBSTRING "${TWX_BEACON_FENCE_MARKER}" 0 1
          TWX_BEACON_FENCE_CHAR)
        set(TWX_BEACON_IN_FENCE ON)
        continue()
      endif()

      if(TWX_BEACON_MARKDOWN_LINE STREQUAL
          "| Exact identity | Required suite | Expected receipt or diagnostic |")
        math(EXPR TWX_BEACON_HEADER_COUNT "${TWX_BEACON_HEADER_COUNT} + 1")
        if(TWX_BEACON_HEADER_COUNT GREATER 1)
          set(TWX_BEACON_ERROR "matrix contains more than one identity table")
        else()
          set(TWX_BEACON_TABLE_STATE "separator")
        endif()
        continue()
      endif()

      if(TWX_BEACON_TABLE_STATE STREQUAL "separator")
        if(NOT TWX_BEACON_MARKDOWN_LINE STREQUAL "|---|---|---|")
          set(TWX_BEACON_ERROR "identity table header lacks its three-column separator")
        else()
          set(TWX_BEACON_TABLE_STATE "rows")
        endif()
      elseif(TWX_BEACON_TABLE_STATE STREQUAL "rows")
        if(TWX_BEACON_TRIMMED_LINE STREQUAL "")
          set(TWX_BEACON_TABLE_STATE "done")
        elseif(TWX_BEACON_MARKDOWN_LINE MATCHES "^\\|")
          if(NOT TWX_BEACON_MARKDOWN_LINE MATCHES
              "^\\|[ \t]*([^|]*)[ \t]*\\|[ \t]*([^|]*)[ \t]*\\|[ \t]*([^|]*)[ \t]*\\|[ \t]*$")
            set(TWX_BEACON_ERROR "identity table contains a malformed row")
          else()
            string(STRIP "${CMAKE_MATCH_1}" TWX_BEACON_LANE_CELL)
            string(STRIP "${CMAKE_MATCH_2}" TWX_BEACON_SUITE_CELL)
            string(STRIP "${CMAKE_MATCH_3}" TWX_BEACON_RECEIPT_CELL)
            if(NOT TWX_BEACON_LANE_CELL MATCHES "^`([a-z0-9_]+)`$")
              set(TWX_BEACON_ERROR "identity table has a malformed lane key")
            else()
              set(TWX_BEACON_LANE "${CMAKE_MATCH_1}")
              list(FIND TWX_BEACON_EXPECTED_LANES "${TWX_BEACON_LANE}"
                TWX_BEACON_EXPECTED_INDEX)
              if(TWX_BEACON_EXPECTED_INDEX EQUAL -1)
                set(TWX_BEACON_ERROR
                  "identity table contains unexpected lane ${TWX_BEACON_LANE}")
              else()
                list(FIND TWX_BEACON_SEEN_LANES "${TWX_BEACON_LANE}"
                  TWX_BEACON_DUPLICATE_INDEX)
                if(NOT TWX_BEACON_DUPLICATE_INDEX EQUAL -1)
                  set(TWX_BEACON_ERROR
                    "identity table repeats lane ${TWX_BEACON_LANE}")
                else()
                  list(APPEND TWX_BEACON_SEEN_LANES "${TWX_BEACON_LANE}")
                  list(GET EXPECTED_ROWS ${TWX_BEACON_EXPECTED_INDEX}
                    TWX_BEACON_EXPECTED_ROW)
                  string(REPLACE "|" ";" TWX_BEACON_EXPECTED_FIELDS
                    "${TWX_BEACON_EXPECTED_ROW}")
                  list(GET TWX_BEACON_EXPECTED_FIELDS 1 TWX_BEACON_EXPECTED_SUITE)
                  list(GET TWX_BEACON_EXPECTED_FIELDS 2 TWX_BEACON_EXPECTED_RECEIPT)
                  if(TWX_BEACON_EXPECTED_SUITE STREQUAL "host" AND NOT (ARGC GREATER 3 AND ARGV3))
                    set(TWX_BEACON_EXPECTED_SUITE "SDL3 host")
                  endif()
                  if(ARGC GREATER 3 AND ARGV3)
                    set(TWX_BEACON_EXPECTED_SUITE "`${TWX_BEACON_EXPECTED_SUITE}`")
                  endif()
                  if(NOT TWX_BEACON_SUITE_CELL STREQUAL
                      TWX_BEACON_EXPECTED_SUITE OR
                     NOT TWX_BEACON_RECEIPT_CELL STREQUAL
                      "`${TWX_BEACON_EXPECTED_RECEIPT}`")
                    set(TWX_BEACON_ERROR
                      "${TWX_BEACON_LANE} suite or expected receipt differs")
                  endif()
                endif()
              endif()
            endif()
          endif()
        else()
          set(TWX_BEACON_TABLE_STATE "done")
        endif()
      endif()
    endwhile()

    if(TWX_BEACON_ERROR STREQUAL "" AND NOT TWX_BEACON_HEADER_COUNT EQUAL 1)
      set(TWX_BEACON_ERROR "matrix has no identity table")
    endif()
    if(TWX_BEACON_ERROR STREQUAL "" AND
       TWX_BEACON_TABLE_STATE STREQUAL "rows" AND
       TWX_BEACON_SEEN_LANES)
      set(TWX_BEACON_TABLE_STATE "done")
    endif()
    if(TWX_BEACON_ERROR STREQUAL "" AND
       NOT TWX_BEACON_TABLE_STATE STREQUAL "done")
      set(TWX_BEACON_ERROR "identity table is incomplete")
    endif()
    if(TWX_BEACON_ERROR STREQUAL "")
      foreach(TWX_BEACON_EXPECTED_LANE IN LISTS TWX_BEACON_EXPECTED_LANES)
        list(FIND TWX_BEACON_SEEN_LANES "${TWX_BEACON_EXPECTED_LANE}"
          TWX_BEACON_SEEN_INDEX)
        if(TWX_BEACON_SEEN_INDEX EQUAL -1)
          set(TWX_BEACON_ERROR
            "identity table is missing lane ${TWX_BEACON_EXPECTED_LANE}")
          break()
        endif()
      endforeach()
    endif()
    set(${OUT_ERROR} "${TWX_BEACON_ERROR}" PARENT_SCOPE)
  endfunction()

  # Examine current sections only: historical observations cannot satisfy a
  # missing current field. The same validator is used on mutated copies below.
  function(twx_current_section PATH START END OUT)
    file(READ "${TWX_PROJECT_ROOT}/${PATH}" TEXT)
    string(FIND "${TEXT}" "${START}" BEGIN)
    if(BEGIN EQUAL -1)
      message(FATAL_ERROR "CURRENT_WIRE_SECTION_MISSING: ${PATH}: ${START}")
    endif()
    string(SUBSTRING "${TEXT}" ${BEGIN} -1 SECTION)
    if(NOT "${END}" STREQUAL "")
      string(FIND "${SECTION}" "${END}" FINISH)
      if(FINISH EQUAL -1)
        message(FATAL_ERROR "CURRENT_WIRE_SECTION_MISSING: ${PATH}: ${END}")
      endif()
      string(SUBSTRING "${SECTION}" 0 ${FINISH} SECTION)
    endif()
    set(${OUT} "${SECTION}" PARENT_SCOPE)
  endfunction()
  function(twx_current_fields SECTION KIND OUT)
    if(KIND STREQUAL "policy")
      set(FIELDS "regular deadline is 180 seconds" "sanitized deadline is 240 seconds"
        "274 required core lanes" "sanitized UNIX mode requires 273 core lanes"
        "103 installed consumer lanes" "41 SDL3 host lanes"
        "124" "267 core" "139 combined" "692 bytes" "172.843 s" "75.3333 s"
        "156.392 s" "Two Phase 66 paired" "attempts timed out at 180 s"
        "186.283 s" "77.62%" "53.717 s" "192 s"
        "stage and per-test" "(snapshot-format-v8.md)")
    elseif(KIND STREQUAL "header")
      set(FIELDS "| 0 | 8 | ASCII `TWXSTATE` |" "| 8 | 2 | Version: 8 or 9 |"
        "| 10 | 2 | Header extent: 64 |" "| 12 | 4 | Reserved: zero |"
        "| 16 | 4 | Profile wire |" "| 20 | 4 | Board wire |"
        "| 24 | 4 | Exact image extent in bytes |" "| 28 | 4 | Payload extent: 628 |"
        "| 32 | 32 | SHA-256 of the exact loaded image |"
        "| 0 | `TWX_CART_UNBANKED_4K` | 4,096 | 1 | 0 |"
        "| 1 | `TWX_CART_UNBANKED_2K` | 2,048 | 1 | 0 |"
        "| 2 | `TWX_CART_BANKED_F8_8K` | 8,192 | 2 | 0–1 |"
        "| 3 | `TWX_CART_BANKED_F6_16K` | 16,384 | 4 | 0–3 |"
        "| 4 | `TWX_CART_BANKED_F4_32K` | 32,768 | 8 | 0–7 |"
        "| 5 | `TWX_CART_BANKED_F8SC_8K` | 8,192 | 2 | 0–1 |"
        "| 6 | `TWX_CART_BANKED_F6SC_16K` | 16,384 | 4 | 0–3 |"
        "| 7 | `TWX_CART_BANKED_F4SC_32K` | 32,768 | 8 | 0–7 |"
        "| 8 | `TWX_CART_BANKED_E0_8K` | 8,192 | 8 | 0–7 |")
    elseif(KIND STREQUAL "payload")
      set(FIELDS "| 371 | 1 | Selector 0" "| 561 | 1 | Retained shared bus latch"
        "| 562 | 128 | Shared SuperChip RAM" "| 690 | 1 | E0 selector 1"
        "| 691 | 1 | E0 selector 2" "| 1 | 372 | 308 | 0, 1, 2 | 0–4 |"
        "| 2 | 374 | 310 | 0, 1, 2 | 0–4 |" "| 3 | 386 | 322 | 0, 1, 2 | 0–4 |"
        "| 4 | 393 | 329 | 0, 1, 2 | 0–4 |" "| 5 | 561 | 497 | 0, 1, 2 | 0–4 |"
        "| 6 | 562 | 498 | 0, 1 | 0–4 |" "| 7 | 562 | 498 | 2 | 0–4 |"
        "| 8 | 692 | 628 | 0, 1 | 0–8 |"
        "| 9 | 692 | 628 | 2 | 0–8 |" "Formats 1–7 cannot represent"
        "`0xFF`" "Missing cartridge" "(snapshot-format-v7.md)")
    elseif(KIND STREQUAL "refusal")
      set(FIELDS "TWX_INVALID_ARGUMENT" "TWX_NO_CARTRIDGE" "TWX_UNSUPPORTED_SNAPSHOT_VERSION"
        "TWX_SNAPSHOT_MISMATCH" "TWX_INVALID_SNAPSHOT" "every refusal preserves")
    elseif(KIND STREQUAL "sdl")
      set(FIELDS "`unbanked-4k` | 4096" "`unbanked-2k` | 2048" "`f8-8k` | 8192"
        "`f6-16k` | 16384" "`f4-32k` | 32768" "`f8sc-8k` | 8192"
        "`f6sc-16k` | 16384" "`f4sc-32k` | 32768" "`e0-8k` | 8192"
        "exact extents 372, 374, 386, 393, 561, 562 and 692 bytes"
        "(../../docs/snapshot-format-v8.md)")
    elseif(KIND STREQUAL "hardware")
      set(FIELDS "`$1000–$107F`" "`$1080–$10FF`" "pre-access shared bus latch"
        "reset preserves" "`$1FE0–$1FE7`" "`$1FE8–$1FEF`" "`$1FF0–$1FF7`"
        "`$1FF8`" "4/5/6" "physical hardware behavior")
    elseif(KIND STREQUAL "release")
      set(FIELDS "v0.13.0-preview.4" "F8SC" "F6SC" "F4SC" "E0" "692 bytes"
        "format 8" "format 9" "/docs/snapshot-format-v8.md)" "LADDER-03"
        "physical-console" "compatibility rate" "SECAM" "PAL-M" "0.13.0"
        "colour loss is unmodelled" "`$1FF7`" "4/5/6" "352-line")
    elseif(KIND STREQUAL "overview")
      set(FIELDS "(snapshot-format-v8.md)" "692 bytes" "(8,692)" "(9,692)"
        "TWX_INVALID_SNAPSHOT" "TWX_SNAPSHOT_MISMATCH")
    elseif(KIND STREQUAL "native")
      set(FIELDS "692 bytes" "format 8" "format 9" "Formats 1–7" "refusal leaves live state"
        "(snapshot-format-v8.md)")
    elseif(KIND STREQUAL "libretro")
      set(FIELDS "692 bytes" "format 8" "format 9" "formats 1–7" "(../../docs/snapshot-format-v8.md)"
        "bounded refusal")
    elseif(KIND STREQUAL "api")
      set(FIELDS "(snapshot-format-v8.md)" "nine explicitly" "formats 8")
    elseif(KIND STREQUAL "public-header")
      set(FIELDS "docs/snapshot-format-v8.md" "690-691" "692 bytes" "Formats 1-7 cannot")
    endif()
    foreach(FIELD IN LISTS FIELDS)
      string(FIND "${SECTION}" "${FIELD}" POSITION)
      if(POSITION EQUAL -1)
        set(${OUT} "CURRENT_WIRE_FIELD_MISSING: ${KIND}: ${FIELD}" PARENT_SCOPE)
        return()
      endif()
    endforeach()
    set(${OUT} "" PARENT_SCOPE)
  endfunction()
  foreach(POLICY_DOC IN ITEMS qualification.md sdl3-qualification.md)
    twx_current_section("docs/${POLICY_DOC}" "## Current qualification policy" "\n## " POLICY)
    twx_current_fields("${POLICY}" policy ERROR)
    if(NOT ERROR STREQUAL "")
      message(FATAL_ERROR "${ERROR}: ${POLICY_DOC}")
    endif()
  endforeach()
  twx_current_section("docs/snapshot-format-v8.md" "## Header and identity" "\n## Payload" WIRE_HEADER)
  twx_current_section("docs/snapshot-format-v8.md" "## Payload and compatibility" "\n## Validation" WIRE_PAYLOAD)
  twx_current_section("docs/snapshot-format-v8.md" "## Validation and refusal" "" WIRE_REFUSAL)
  twx_current_section("hosts/sdl3/README.md" "Board identity and image size" "in the [native snapshot format]" SDL_CURRENT)
  twx_current_section("docs/hardware-timing.md" "### SuperChip RAM" "\n## Documented NMOS" HARDWARE_CURRENT)
  twx_current_section("docs/releases/v0.13.0-preview.4.md" "# twentysixhundo v0.13.0-preview.4" "" RELEASE_CURRENT)
  twx_current_section("docs/snapshot-format.md" "## Current formats and historical records" "\n## Format 1" OVERVIEW_CURRENT)
  twx_current_section("docs/native-api.md" "## Machine snapshots" "" NATIVE_CURRENT)
  twx_current_section("hosts/libretro/README.md" "## Savestates" "\n## " LIBRETRO_CURRENT)
  twx_current_section("docs/api.md" "# Native API and logical input" "\n## " API_CURRENT)
  twx_current_section("include/twentysixhundo/twentysixhundo.h" " * Formats 6 and 7 share" "twx_machine_restore_snapshot" PUBLIC_HEADER_CURRENT)
  foreach(PAIR IN ITEMS "WIRE_HEADER;header" "WIRE_PAYLOAD;payload" "WIRE_REFUSAL;refusal"
      "SDL_CURRENT;sdl" "HARDWARE_CURRENT;hardware" "RELEASE_CURRENT;release"
      "OVERVIEW_CURRENT;overview" "NATIVE_CURRENT;native" "LIBRETRO_CURRENT;libretro"
      "API_CURRENT;api" "PUBLIC_HEADER_CURRENT;public-header")
    list(GET PAIR 0 VAR)
    list(GET PAIR 1 KIND)
    twx_current_fields("${${VAR}}" "${KIND}" ERROR)
    if(NOT ERROR STREQUAL "")
      message(FATAL_ERROR "${ERROR}")
    endif()
  endforeach()
  foreach(CONTROL IN ITEMS link offset extent board deadline)
    if(CONTROL STREQUAL "link")
      set(KIND policy)
      string(REPLACE "(snapshot-format-v8.md)" "(missing.md)" MUTATED "${POLICY}")
      set(EXPECT "CURRENT_WIRE_FIELD_MISSING: policy: (snapshot-format-v8.md)")
      set(ORIGINAL "${POLICY}")
    elseif(CONTROL STREQUAL "offset")
      set(KIND payload)
      string(REPLACE "| 690 | 1 | E0 selector 1" "| 689 | 1 | E0 selector 1" MUTATED "${WIRE_PAYLOAD}")
      set(EXPECT "CURRENT_WIRE_FIELD_MISSING: payload: | 690 | 1 | E0 selector 1")
      set(ORIGINAL "${WIRE_PAYLOAD}")
    elseif(CONTROL STREQUAL "extent")
      set(KIND sdl)
      string(REPLACE "561, 562 and 692 bytes" "561 and 562 bytes" MUTATED "${SDL_CURRENT}")
      set(EXPECT "CURRENT_WIRE_FIELD_MISSING: sdl: exact extents 372, 374, 386, 393, 561, 562 and 692 bytes")
      set(ORIGINAL "${SDL_CURRENT}")
    elseif(CONTROL STREQUAL "board")
      set(KIND header)
      string(REPLACE "TWX_CART_BANKED_E0_8K" "TWX_CART_BANKED_X0_8K" MUTATED "${WIRE_HEADER}")
      set(EXPECT "CURRENT_WIRE_FIELD_MISSING: header: | 8 | `TWX_CART_BANKED_E0_8K` | 8,192 | 8 | 0–7 |")
      set(ORIGINAL "${WIRE_HEADER}")
    else()
      set(KIND policy)
      string(REPLACE "sanitized deadline is 240 seconds" "sanitized deadline is 180 seconds" MUTATED "${POLICY}")
      set(EXPECT "CURRENT_WIRE_FIELD_MISSING: policy: sanitized deadline is 240 seconds")
      set(ORIGINAL "${POLICY}")
    endif()
    if(MUTATED STREQUAL ORIGINAL)
      message(FATAL_ERROR "CURRENT_WIRE_CONTROL_INVALID: ${CONTROL} did not mutate")
    endif()
    twx_current_fields("${MUTATED}" "${KIND}" ERROR)
    if(NOT ERROR STREQUAL EXPECT)
      message(FATAL_ERROR "CURRENT_WIRE_CONTROL_FAILED: ${CONTROL}: ${ERROR}")
    endif()
  endforeach()
  message(STATUS "CURRENT_WIRE_CONTROLS_PASS: link offset extent board deadline")

  function(twx_require_document_fields PATH LABEL)
    if(NOT EXISTS "${PATH}")
      message(FATAL_ERROR "DOCUMENTATION_MISSING: ${LABEL} is absent")
    endif()
    file(SIZE "${PATH}" DOCUMENT_SIZE)
    if(DOCUMENT_SIZE EQUAL 0)
      message(FATAL_ERROR "DOCUMENTATION_EMPTY: ${LABEL} is empty")
    endif()
    file(READ "${PATH}" DOCUMENT_TEXT)
    math(EXPR LAST_REQUIRED_ARGUMENT "${ARGC} - 1")
    foreach(ARGUMENT_INDEX RANGE 2 ${LAST_REQUIRED_ARGUMENT})
      set(ARGUMENT_NAME "ARGV${ARGUMENT_INDEX}")
      set(REQUIRED_FIELD "${${ARGUMENT_NAME}}")
      string(FIND "${DOCUMENT_TEXT}" "${REQUIRED_FIELD}" FIELD_POSITION)
      if(FIELD_POSITION EQUAL -1)
        message(FATAL_ERROR
          "DOCUMENTATION_FIELD_MISSING: ${LABEL} lacks '${REQUIRED_FIELD}'")
      endif()
    endforeach()
    if(DOCUMENT_TEXT MATCHES "/Users/|/private/|/home/[^ /]+")
      message(FATAL_ERROR "DOCUMENTATION_PRIVATE_PATH: ${LABEL} contains a private machine path")
    endif()
    string(FIND "${DOCUMENT_TEXT}" ".planning/" PLANNING_LOCATOR_POSITION)
    if(NOT PLANNING_LOCATOR_POSITION EQUAL -1)
      message(FATAL_ERROR "DOCUMENTATION_PLANNING_LOCATOR: ${LABEL} names a planning-directory locator")
    endif()
  endfunction()

  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/native-api.md" native-api
    "# Native C API and qualified local route"
    "find_package(twentysixhundo 0.3.0 EXACT CONFIG REQUIRED)"
    "find_package(twentysixhundo 0.2.0 EXACT CONFIG REQUIRED)"
    "find_package(twentysixhundo 0.1.0 EXACT CONFIG REQUIRED)"
    "`twx_cartridge_get_info(id, info)`"
    "`twx_cartridge_info`"
    "TWX_CART_BANKED_F8_8K"
    "TWX_CART_BANKED_F6_16K"
    "TWX_CART_BANKED_F4_32K"
    "TWX_CART_BANKED_F8SC_8K"
    "TWX_CART_BANKED_F6SC_16K"
    "TWX_CART_BANKED_F4SC_32K"
    "TWX_CART_BANKED_E0_8K"
    "Board identity and image size are never inferred"
    "`f8-8k`"
    "`unbanked-4k`" "`unbanked-2k`" "`f6-16k`" "`f4-32k`"
    "`f8sc-8k`" "`f6sc-16k`" "`f4sc-32k`" "`e0-8k`"
    "emulator model policy"
    "the last bank"
    "$1FF8"
    "$1FF6"
    "$1FF4"
    "32768 bytes of cartridge storage"
    "`twx_profile_get(profile, out)`"
    "`twx_machine_create(profile, out)`"
    "`twx_machine_destroy(machine)`"
    "`twx_machine_load_cartridge(machine, board, bytes, size)`"
    "`twx_machine_reset(machine)`"
    "`twx_machine_advance(machine, input, budget, output, result)`"
    "`twx_machine_read_riot_ram(machine, offset, out, count)`"
    "`twx_machine_audio_read(machine, out, capacity, written, info)`"
    "`twx_machine_audio_read`"
    "twx_audio_output_info"
    "preclamp_peak"
    "preclamp_clip_count"
    "TWX_OUTPUT_TOO_SMALL"
    "`twx_diagnostics_init(diagnostics, events, capacity)`"
    "`twx_machine_set_diagnostics(machine, diagnostics)`"
    "`twx_diagnostics_corrupt(diagnostics)`"
    "`twx_diagnostics_get_event(diagnostics, index, out)`"
    "`twx_diagnostics_first_fault(diagnostics, out)`"
    "twx_diagnostic_event"
    "twx_diagnostic_first_fault"
    "## First-fault diagnostics"
    "TWX_CAPTURE_AUDIO"
    "TWX_OUTPUT_TOO_SMALL"
    "TWX_STOP_UNSUPPORTED_EXECUTION"
    "all 57 opcode/addressing-mode pairs"
    "six source-used"
    "taken across a page"
    "P0 directions drive active-low SWCHA D7-D4"
    "`console_reset` drives active-low SWCHB D0"
    "`console_select` drives active-low SWCHB D1"
    "These guest switch inputs do not invoke"
    "`twx_machine_reset`"
    "caller-owned"
    "refused call preserves machine state"
    "f8game.md"
    "Hosts should take each board's image extent from `twx_cartridge_get_info`")
  if(NOT DEFINED TWX_BANKED_EXECUTABLE OR NOT EXISTS "${TWX_BANKED_EXECUTABLE}" OR
     IS_DIRECTORY "${TWX_BANKED_EXECUTABLE}")
    message(FATAL_ERROR
      "DOCUMENTATION_GATE_INPUT: TWX_BANKED_EXECUTABLE must name the cartridge_banked test executable")
  endif()
  execute_process(COMMAND "${TWX_BANKED_EXECUTABLE}" --case=info
    RESULT_VARIABLE BANKED_INFO_RESULT OUTPUT_VARIABLE BANKED_INFO_OUTPUT
    ERROR_VARIABLE BANKED_INFO_ERROR TIMEOUT 5)
  if(NOT BANKED_INFO_RESULT EQUAL 0 OR
     NOT BANKED_INFO_OUTPUT MATCHES "STORAGE_GROWTH:[^\n]* growth_bytes=([0-9]+)")
    message(FATAL_ERROR
      "DOCUMENTATION_GATE_INPUT: cartridge_banked --case=info printed no STORAGE_GROWTH figure")
  endif()
  set(BANKED_GROWTH_BYTES "${CMAKE_MATCH_1}")
  file(READ "${TWX_PROJECT_ROOT}/docs/native-api.md" NATIVE_API_TEXT)
  if(NOT NATIVE_API_TEXT MATCHES "(^|[^0-9])${BANKED_GROWTH_BYTES} bytes")
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: native-api growth figure ${BANKED_GROWTH_BYTES} bytes")
  endif()
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/api.md" input-api
    "# Logical input for the NTSC diagnostic profile"
    "all seven fields together"
    "joystick_right"
    "SWCHA D7"
    "INPT4 bit 7"
    "console_reset"
    "console_select"
    "native-api.md"
    "hardware-timing.md"
    "https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/libfuturo-fit.md" libfuturo-fit
    "# LibFuturo fit record"
    "| Inspection date | 2026-11-10 |"
    "Exact inspected revision"
    "Public source URL"
    "Atari 2600 profile evidence"
    "Machine/profile identity"
    "Logical input schedule"
    "`console_reset` drives active-low SWCHB D0"
    "`console_select` drives active-low SWCHB D1"
    "these guest switch inputs do not invoke `twx_machine_reset`"
    "Bounded guest time"
    "Output ownership and extents"
    "Failed-operation preservation"
    "Reset and replacement"
    "Installed-consumer requirements"
    "Decision and reopening condition"
    "adoption can be reopened"
    "## Addendum: banked boards"
    "adoption deferred"
    "unattributable"
    "2600 profile"
    "data-driven"
    "read only")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/f8game.md" f8game
    "# F8 game"
    "redistribution is not granted"
    "update procedure"
    "--board f8-8k"
    "reference model")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/hosts/sdl3/README.md" sdl3-host-readme
    "unbanked-4k"
    "unbanked-2k"
    "f8-8k"
    "f6-16k"
    "f4-32k"
    "f8sc-8k"
    "f6sc-16k"
    "f4sc-32k"
    "e0-8k"
    "Board identity and image size are never inferred"
    "32769"
    "f8game.md"
    "same-board")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/hosts/libretro/README.md" libretro-host-readme
    "Board identity and image size are never inferred"
    "unbanked-4k" "unbanked-2k" "f8-8k" "f6-16k" "f4-32k"
    "f8sc-8k" "f6sc-16k" "f4sc-32k" "e0-8k")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/README.md" root-readme
    "F8"
    "performance-v0.3.md")
  foreach(INPUT_CONTRACT_DOC IN ITEMS native-api.md libfuturo-fit.md)
    file(READ "${TWX_PROJECT_ROOT}/docs/${INPUT_CONTRACT_DOC}"
      INPUT_CONTRACT_TEXT)
    string(FIND "${INPUT_CONTRACT_TEXT}" "do not yet drive guest"
      STALE_SWITCH_CLAIM_POSITION)
    if(NOT STALE_SWITCH_CLAIM_POSITION EQUAL -1)
      message(FATAL_ERROR
        "DOCUMENTATION_CONTRADICTION: ${INPUT_CONTRACT_DOC} claims Reset/Select do not drive guest switches")
    endif()
  endforeach()
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/fixtures/diagnostic_recipe.c"
    TWX_DIAGNOSTIC_RECIPE_SHA256)
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/fixtures/diagnostic_recipe_internal.h"
    TWX_DIAGNOSTIC_RECIPE_HEADER_SHA256)
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/fixtures/diagnostic_expectations.h"
    TWX_DIAGNOSTIC_EXPECTATIONS_SHA256)
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/unit/test_fixture_layout_validation.c"
    TWX_FIXTURE_LAYOUT_TEST_SHA256)
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/machine/test_sync.c"
    TWX_SYNC_TEST_SHA256)
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/unit/test_output_refusal.c"
    TWX_OUTPUT_REFUSAL_TEST_SHA256)
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/unit/test_cartridge_2k.c"
    TWX_CARTRIDGE_2K_SOURCE_SHA256)
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/machine/test_negative_controls.c"
    TWX_NEGATIVE_CONTROLS_TEST_SHA256)
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/fixtures/stack_guest_expectations.h"
    TWX_STACK_GUEST_EXPECTATIONS_SHA256)
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/fixtures/edge_guest_expectations.h"
    TWX_EDGE_GUEST_EXPECTATIONS_SHA256)
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/fixtures/fseries_guest_expectations.h"
    TWX_FSERIES_GUEST_EXPECTATIONS_SHA256)
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/unit/test_cpu_edge_vectors.c"
    TWX_CPU_EDGE_VECTORS_SHA256)
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/unit/test_cartridge_banked.c"
    TWX_CARTRIDGE_BANKED_TEST_SHA256)
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/fixtures/snapshot_wire_expectations.h"
    TWX_SNAPSHOT_WIRE_MODEL_SHA256)
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/fixtures/tia_object_probe_expectations.h"
    TWX_OBJECT_PROBE_EXPECTATIONS_SHA256)
  file(SHA256 "${TWX_PROJECT_ROOT}/tests/fixtures/tia_object_probe_video_expectations.h"
    TWX_OBJECT_PROBE_VIDEO_EXPECTATIONS_SHA256)
  include("${TWX_PROJECT_ROOT}/tests/fixtures/tia_object_model.lock.cmake")
  include("${TWX_PROJECT_ROOT}/tests/fixtures/sc_admission.cmake")
  foreach(TWX_SC_SOURCE IN ITEMS MODEL RECIPE RUNNER)
    if(TWX_SC_SOURCE STREQUAL "MODEL")
      set(TWX_SC_PATH "tests/fixtures/sc_guest_expectations.h")
    elseif(TWX_SC_SOURCE STREQUAL "RECIPE")
      set(TWX_SC_PATH "tests/fixtures/sc_guest.h")
    else()
      set(TWX_SC_PATH "tests/unit/test_superchip.c")
    endif()
    file(SHA256 "${TWX_PROJECT_ROOT}/${TWX_SC_PATH}" TWX_SC_ACTUAL_SHA256)
    if(NOT TWX_SC_ACTUAL_SHA256 STREQUAL TWX_SC_${TWX_SC_SOURCE}_SHA256)
      message(FATAL_ERROR "SUPERCHIP_SOURCE_MISMATCH: ${TWX_SC_SOURCE}")
    endif()
  endforeach()
  if(NOT TWX_SC_F8SC_BOARD STREQUAL "f8sc" OR NOT TWX_SC_F8SC_EXTENT EQUAL 8192 OR
     NOT TWX_SC_F6SC_BOARD STREQUAL "f6sc" OR NOT TWX_SC_F6SC_EXTENT EQUAL 16384 OR
     NOT TWX_SC_F4SC_BOARD STREQUAL "f4sc" OR NOT TWX_SC_F4SC_EXTENT EQUAL 32768)
    message(FATAL_ERROR "SUPERCHIP_IDENTITY_MISMATCH: board or extent")
  endif()
  include("${TWX_PROJECT_ROOT}/tests/fixtures/e0_admission.cmake")
  foreach(TWX_E0_SOURCE IN ITEMS MODEL RECIPE RUNNER)
    if(TWX_E0_SOURCE STREQUAL "MODEL")
      set(TWX_E0_PATH "tests/fixtures/e0_guest_expectations.h")
    elseif(TWX_E0_SOURCE STREQUAL "RECIPE")
      set(TWX_E0_PATH "tests/fixtures/e0_guest.h")
    else()
      set(TWX_E0_PATH "tests/unit/test_e0.c")
    endif()
    file(SHA256 "${TWX_PROJECT_ROOT}/${TWX_E0_PATH}" TWX_E0_ACTUAL_SHA256)
    if(NOT TWX_E0_ACTUAL_SHA256 STREQUAL TWX_E0_${TWX_E0_SOURCE}_SHA256)
      message(FATAL_ERROR "E0_SOURCE_MISMATCH: ${TWX_E0_SOURCE}")
    endif()
  endforeach()
  if(NOT TWX_E0_BOARD STREQUAL "e0-8k" OR NOT TWX_E0_EXTENT EQUAL 8192 OR
     NOT TWX_E0_IMAGE_SHA256 STREQUAL "7c725c6fd4042677f6622e8947160a5a0498d1c79ad4402d7db9f697887d788d")
    message(FATAL_ERROR "E0_IDENTITY_MISMATCH: board, extent or image digest")
  endif()
  twx_require_document_fields("${TWX_PROJECT_ROOT}/tests/fixtures/PROVENANCE.md" e0-provenance
    "## Project-authored E0 guest" "${TWX_E0_MODEL_SHA256}" "${TWX_E0_RECIPE_SHA256}"
    "${TWX_E0_RUNNER_SHA256}" "${TWX_E0_IMAGE_SHA256}" "e0-8k" "exactly 8192 bytes"
    "7ae4a5c6b278c9f223bfdde412498e2cd9203be5"
    "56a6c896dd6f74c1720e8400c5a88152b164a0f5"
    "6cfee996d6052c71a9ee22e405306cc5f8800309"
    "Apache-2.0" "third-party image or imported code" "300 color clocks")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/tests/fixtures/PROVENANCE.md" superchip-provenance
    "## SuperChip authored guests"
    "${TWX_SC_MODEL_SHA256}" "${TWX_SC_RECIPE_SHA256}"
    "${TWX_SC_RUNNER_SHA256}" "${TWX_SC_F8SC_SHA256}"
    "${TWX_SC_F6SC_SHA256}" "${TWX_SC_F4SC_SHA256}"
    "1afc1fb20523b1e5d3475c06d74ebc41d1298959"
    "exactly 8192 bytes" "exactly 16384 bytes" "exactly 32768 bytes")
  # Restrict the current model digest check to its own provenance entry.
  file(READ "${TWX_PROJECT_ROOT}/tests/fixtures/PROVENANCE.md" TWX_PROVENANCE_TEXT)
  string(FIND "${TWX_PROVENANCE_TEXT}" "## Format 8/9 independent snapshot model" TWX_MODEL_START)
  string(FIND "${TWX_PROVENANCE_TEXT}" "## Embedded banked-cartridge probes" TWX_MODEL_END)
  if(TWX_MODEL_START LESS 0 OR TWX_MODEL_END LESS_EQUAL TWX_MODEL_START)
    message(FATAL_ERROR "SNAPSHOT_MODEL_PROVENANCE_MISSING: model section")
  endif()
  math(EXPR TWX_MODEL_LENGTH "${TWX_MODEL_END} - ${TWX_MODEL_START}")
  string(SUBSTRING "${TWX_PROVENANCE_TEXT}" ${TWX_MODEL_START} ${TWX_MODEL_LENGTH} TWX_MODEL_ENTRY)
  string(FIND "${TWX_MODEL_ENTRY}" "${TWX_SNAPSHOT_WIRE_MODEL_SHA256}" TWX_MODEL_DIGEST_AT)
  if(TWX_MODEL_DIGEST_AT LESS 0)
    message(FATAL_ERROR "SNAPSHOT_MODEL_PROVENANCE_MISMATCH: model section digest")
  endif()
  twx_require_document_fields("${TWX_PROJECT_ROOT}/tests/fixtures/PROVENANCE.md" fixture-provenance
    "# Diagnostic fixtures and embedded probe provenance"
    "## Standalone boot images"
    "${TWX_DIAGNOSTIC_RECIPE_SHA256}"
    "cdc72cbaf423b8edb3d91c61ce525c6f9fe7795a134ccd1d5232cd2235ccd94d"
    "2da56629c20efecec88758f6dad0a5632f0eccb96d4e5b0852789a6803ac969b"
    "15bfebb95d36ba38baf5581525724a78dac03e43283c523e66bf3651fdfb1e10"
    "## Private fixture layout builder and validation"
    "Phase 1 baseline recipe source revision: `c61aac7c16a927b0158c06d89dded6c9c9f29b9e`"
    "Current recipe source SHA-256: `${TWX_DIAGNOSTIC_RECIPE_SHA256}`"
    "Current expectation source SHA-256: `${TWX_DIAGNOSTIC_EXPECTATIONS_SHA256}`"
    "## Current recipe and finite probe inventory"
    "--list-variants"
    "header source revision: `949ddf4a9c2228368abcc8d11e821feec85c1d00`"
    "header source SHA-256: `${TWX_DIAGNOSTIC_RECIPE_HEADER_SHA256}`"
    "test source revision: `c61aac7c16a927b0158c06d89dded6c9c9f29b9e`"
    "test source SHA-256: `${TWX_FIXTURE_LAYOUT_TEST_SHA256}`"
    "program `[0,11)`"
    "program `[64,75)`"
    "reset vector `[4092,4094)`"
    "subtraction-based boundary checks"
    "outside-buffer canaries"
    "--wrong-expectation"
    "TWX_FIXTURE_NO_MAIN"
    "## Stack and subroutine guest"
    "${TWX_STACK_GUEST_EXPECTATIONS_SHA256}"
    "not produced by running the emulator"
    "## Edge-opcode guest"
    "${TWX_EDGE_GUEST_EXPECTATIONS_SHA256}"
    "The edge guest cells were not produced by running the emulator"
    "## F-series bank-switching guests"
    "${TWX_FSERIES_GUEST_EXPECTATIONS_SHA256}"
    "## Embedded banked-cartridge probes"
    "${TWX_CARTRIDGE_BANKED_TEST_SHA256}"
    "## Embedded CPU and bus probes"
    "e35e985dd450a929a6030d8f610cf016a86d8db2fa76a8133f269dd656d0edfb"
    "## Embedded TIA raster and sync probes"
    "bb056c0594481c5dfa06d5a19e435b03741a908ec2e2bfa3a9c18ee6e1584ed1"
    "## Embedded CPU edge vectors"
    "${TWX_CPU_EDGE_VECTORS_SHA256}"
    "Hand derivation"
    "## Bounded sync and refused-output probes"
    "${TWX_SYNC_TEST_SHA256}"
    "${TWX_OUTPUT_REFUSAL_TEST_SHA256}"
    "## Embedded 2 KiB cartridge and reset probes"
    "${TWX_CARTRIDGE_2K_SOURCE_SHA256}"
    "## Negative-control inputs"
    "${TWX_NEGATIVE_CONTROLS_TEST_SHA256}"
    "Expected-result basis"
    "Rights for source and generated bytes"
    "local diagnostic use"
    "redistribution grant"
    "## Atari 2600 2048 fixture"
    "e629d260b92dd8d2b5c2ff11cbbc6265ebb46946"
    "7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1"
    "eab50b6c4376868884a22399a32ffab0c676740c7a7efce1655240a44759bb97"
    "691 emitted instructions; 57 opcode/addressing pairs"
    "https://github.com/chesterbr/2048-2600/tree/35de3c1b3b7bc4c3aadc8cf7fe630050a6984761"
    "game2048/NOTICE.md"
    "canonical check never fetches DASM"
    "## Frozen TIA object model — Phase 19"
    "${TWX_TIA_OBJECT_MODEL_SHA256}"
    "${TWX_TIA_OBJECT_ANCHORS_SHA256}"
    "${TWX_TIA_OBJECT_SCENARIOS_SHA256}"
    "Source revision"
    "Freeze date"
    "Expected-result basis"
    "Rights"
    "PAL measurement provenance"
    "NTSC evidence is differential"
    "## Object probe guest"
    "Variant `object-probe` is generated with `diagnostic_recipe"
    "${TWX_OBJECT_PROBE_EXPECTATIONS_SHA256}"
    "${TWX_OBJECT_PROBE_VIDEO_EXPECTATIONS_SHA256}"
    "## Authored frame guests"
    "`input-probe` is generated with `diagnostic_recipe"
    "| input-probe |"
    "## FIX-09 re-derivation ledger"
    "Phase 20"
    "Phase 21"
    "Phase 22"
    "Phase 23"
    "Phase 24"
    "APPLIED_LITERALS_MATCH"
    "never derived from emulator output"
    "## missingno self-test cross-check fixture"
    "891c079976a2f68033ca4af2fe2fd85aaf1906c9"
    "01fa4a27b1c83c343b3fedaafc79d922bf7f1282a81641aef80b12ccdc74e214"
    "NO_ILLEGAL_OPCODES")
  foreach(TWX_F8GAME_DOCUMENTED IN ITEMS
      f8game_expectations.h f8game_contract.h f8game_oracle.h
      f8game/f8game.asm f8game/regs.h f8game/NOTICE.md)
    string(MAKE_C_IDENTIFIER "${TWX_F8GAME_DOCUMENTED}" TWX_F8GAME_DOC_ID)
    file(SHA256 "${TWX_PROJECT_ROOT}/tests/fixtures/${TWX_F8GAME_DOCUMENTED}"
      TWX_F8GAME_DOC_SHA256_${TWX_F8GAME_DOC_ID})
  endforeach()
  include("${TWX_PROJECT_ROOT}/tests/fixtures/f8game/admission.cmake")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/tests/fixtures/PROVENANCE.md" f8game-provenance
    "## F8 game and host selection local qualification record"
    "QUALIFICATION_PASSED"
    "Not run"
    "## Atari 2600 F8 game fixture"
    "${TWX_F8GAME_DOC_SHA256_f8game_expectations_h}"
    "${TWX_F8GAME_DOC_SHA256_f8game_contract_h}"
    "${TWX_F8GAME_DOC_SHA256_f8game_oracle_h}"
    "${TWX_F8GAME_DOC_SHA256_f8game_f8game_asm}"
    "${TWX_F8GAME_DOC_SHA256_f8game_regs_h}"
    "${TWX_F8GAME_DOC_SHA256_f8game_NOTICE_md}"
    "${TWX_F8GAME_PIN_IMAGE_SHA256}"
    "${TWX_F8GAME_PIN_LISTING_SHA256}"
    "${TWX_F8GAME_PIN_SYMBOL_SHA256}"
    "${TWX_F8GAME_ADMISSION_DASM_SOURCE_REVISION}"
    "${TWX_F8GAME_ADMISSION_DASM_ARCHIVE_SHA256}"
    "f8game/NOTICE.md"
    "redistribution is not granted"
    "never an expectation"
    "f8game_content_controls"
    "installed_f8game_boot_no_switch"
    "installed_f8game_replay"
    "installed_f8game_replay_wrong_expectation"
    "installed_f8game_replay_no_progress"
    "installed_f8game_replay_unsupported_stop"
    "installed_f8game_replay_no_switch"
    "installed_f8game_replay_missing_output"
    "installed_f8game_replay_wrong_pixel"
    "installed_f8game_replay_wrong_audio"
    "Boundary rule"
    "Replay coverage"
    "boundary"
    "coverage")
  foreach(TWX_PAL_DIAG_DOCUMENTED IN ITEMS
      pal_diagnostic/pal_diagnostic.asm pal_diagnostic/regs.h
      pal_diagnostic/NOTICE.md pal_diagnostic/pal_diagnostic_expectations.h
      pal_diagnostic/pal_diagnostic_order.lock.cmake)
    string(MAKE_C_IDENTIFIER "${TWX_PAL_DIAG_DOCUMENTED}" TWX_PAL_DIAG_DOC_ID)
    file(SHA256 "${TWX_PROJECT_ROOT}/tests/fixtures/${TWX_PAL_DIAG_DOCUMENTED}"
      TWX_PAL_DIAG_DOC_SHA256_${TWX_PAL_DIAG_DOC_ID})
  endforeach()
  include("${TWX_PROJECT_ROOT}/tests/fixtures/pal_diagnostic/admission.cmake")
  include("${TWX_PROJECT_ROOT}/tests/fixtures/pal_diagnostic/pal_diagnostic_order.lock.cmake")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/tests/fixtures/PROVENANCE.md"
    pal-diagnostic-provenance
    "## Atari 2600 PAL diagnostic fixture"
    "identify build output"
    "not expected behaviour"
    "never an expectation"
    "Apache License 2.0"
    "pal_diagnostic_content"
    "pal_diagnostic_content_controls"
    "pal_diagnostic_order"
    "PAL_DIAGNOSTIC_ORDER_HISTORY_UNAVAILABLE"
    "PAL_DIAGNOSTIC_ORDER_DIGEST_PROOF_OK"
    "${TWX_PAL_DIAG_DOC_SHA256_pal_diagnostic_pal_diagnostic_asm}"
    "${TWX_PAL_DIAG_DOC_SHA256_pal_diagnostic_regs_h}"
    "${TWX_PAL_DIAG_DOC_SHA256_pal_diagnostic_NOTICE_md}"
    "${TWX_PAL_DIAG_DOC_SHA256_pal_diagnostic_pal_diagnostic_expectations_h}"
    "${TWX_PAL_DIAG_DOC_SHA256_pal_diagnostic_pal_diagnostic_order_lock_cmake}"
    "${TWX_PAL_DIAG_PIN_IMAGE_SHA256}"
    "${TWX_PAL_DIAG_PIN_LISTING_SHA256}"
    "${TWX_PAL_DIAG_PIN_SYMBOL_SHA256}"
    "${TWX_PAL_DIAG_ADMISSION_DASM_SOURCE_REVISION}"
    "${TWX_PAL_DIAG_ADMISSION_DASM_ARCHIVE_SHA256}")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/qualification.md" qualification-record
    "## Current paired run"
    "## Control matrix for banked cartridges, the F8 game and host selection"
    "## Phase 24 installed evidence and external cross-check matrix"
    "QUALIFICATION_PASSED"
    "FULL_HOST_CHECK_PASSED"
    "Not run"
    "SDL versions other than"
    "Real windows and audio devices"
    "Human perception of picture and sound"
    "Physical Atari hardware"
    "Remote CI"
    "CMake 3.21"
    "186 required core lanes"
    "103 installed consumer lanes"
    "29 SDL3 host lanes"
    "131 installed consumer and host lanes"
    "274 required core lanes"
    "144 installed consumer and host lanes"
    "41 SDL3 host lanes"
    "121 required libretro lanes"
    "124 required libretro lanes"
    "## Phase 66 host selection matrix"
    "HOST_BOARD_PARITY_PASS boards=9 surfaces=19"
    "HOST_BOARD_PARITY_CONTROLS_PASS surfaces=19"
    "## Phase 39 band-limited audio output stage matrix"
    "`audio_output_resampler`"
    "`audio_output_coefficients`"
    "`audio_output_continuity`"
    "`audio_output_blocker`"
    "`audio_output_clip_control`"
    "`audio_output_source_guard`"
    "`audio_output_spectral`"
    "`audio_output_spectral_bypass`"
    "`libretro_audio_parity`"
    "`libretro_audio_parity_wrong_sample`"
    "AUDIO_OUTPUT_RESAMPLER_PASS"
    "AUDIO_OUTPUT_COEFFICIENTS_PASS"
    "AUDIO_OUTPUT_CONTINUITY_PASS"
    "AUDIO_OUTPUT_BLOCKER_PASS"
    "AUDIO_OUTPUT_CLIP_CONTROL_PASS"
    "AUDIO_OUTPUT_SOURCE_GUARD_PASS"
    "AUDIO_OUTPUT_SPECTRAL_PASS"
    "AUDIO_OUTPUT_SPECTRAL_BYPASS_PASS"
    "LIBRETRO_AUDIO_PARITY_PASS"
    "LIBRETRO_AUDIO_PARITY_WRONG_SAMPLE_PASS"
    "## Phase 41 playable-title unblocks matrix"
    "201 required core lanes"
    "201/201 core"
    "101/101 libretro"
    "## Phase 30 libretro build lane and control matrix"
    "`libretro_api_contract`"
    "`libretro_dlopen_lifecycle`"
    "`libretro_mapper_options`"
    "`libretro_include_guard`"
    "`libretro_inventory`"
    "LIBRETRO_API_CONTRACT_PASS"
    "LIBRETRO_DLOPEN_LIFECYCLE_PASS"
    "LIBRETRO_MAPPER_OPTIONS_PASS"
    "LIBRETRO_INCLUDE_GUARD_PASS"
    "LIBRETRO_INVENTORY_PASS"
    "## Phase 31 video frame and bounded retro_run matrix"
    "`libretro_video_frame`"
    "`libretro_video_fallback`"
    "LIBRETRO_VIDEO_FRAME_PASS"
    "LIBRETRO_VIDEO_RGB565_PASS"
    "LIBRETRO_VIDEO_FALLBACK_PASS"
    "LIBRETRO_NO_PACING_PASS: files="
    "LIBRETRO_NO_PACING_CONTROL_PASS")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/sdl3-qualification.md" sdl3-qualification
    "The current lane checks 692-byte snapshots."
    "`installed_sdl3_f8game`"
    "SDL3_F8GAME_PASS"
    "`installed_sdl3_first_fault`"
    "SDL3_FIRST_FAULT_PASS"
    "131 core plus 82"
    "201 required core lanes"
    "103 installed consumer lanes"
    "29 SDL3 host lanes"
    "131 installed consumer and host lanes"
    "201/201 core and 131/131"
    "101 required libretro lanes"
    "101/101 libretro"
    "274 required core lanes"
    "144 installed consumer and host lanes"
    "41 SDL3 host lanes"
    "124 required libretro lanes")
  # Check present-tense claims independently of the current totals elsewhere.
  function(twx_validate_stale_count PATH OUT_ERROR)
    file(READ "${PATH}" TEXT)
    string(REGEX REPLACE "[ \t\r\n]+" " " TEXT "${TEXT}")
    set(ERROR "")
    foreach(COUNT IN ITEMS 230 237 242 248 250 252 253 258 264 271)
      # A past-tense observation remains valid even after its total changes.
      string(REGEX REPLACE "${COUNT}-lane inventory (was|were) (measured|recorded|observed)" "historical observation" TEXT "${TEXT}")
      if(TEXT MATCHES "current (required )?(core )?inventory is ${COUNT}([^0-9]|$)" OR
         TEXT MATCHES "${COUNT}-lane inventory")
        set(ERROR "INVENTORY_COUNT_MISMATCH: ${PATH} retains present-tense total ${COUNT}")
        break()
      endif()
    endforeach()
    set(${OUT_ERROR} "${ERROR}" PARENT_SCOPE)
  endfunction()

  foreach(TWX_STALE_COUNT_DOC IN ITEMS
      "${TWX_PROJECT_ROOT}/docs/qualification.md"
      "${TWX_PROJECT_ROOT}/docs/sdl3-qualification.md")
    file(READ "${TWX_STALE_COUNT_DOC}" TWX_STALE_COUNT_TEXT)
    twx_validate_stale_count("${TWX_STALE_COUNT_DOC}" TWX_STALE_ERROR)
    if(NOT TWX_STALE_ERROR STREQUAL "")
      message(FATAL_ERROR "${TWX_STALE_ERROR}")
    endif()
    set(TWX_STALE_COPY "${TWX_BUILD_ROOT}/stale-count-${TWX_CHECK_TOKEN}.md")
    file(MAKE_DIRECTORY "${TWX_BUILD_ROOT}")
    foreach(TWX_STALE_COUNT IN ITEMS 230 237 242 248 250 252 253 258 264 271)
      foreach(TWX_STALE_PHRASE IN ITEMS
          "current inventory is\n${TWX_STALE_COUNT}"
          "current required inventory is\n${TWX_STALE_COUNT}"
          "current required core inventory is\n${TWX_STALE_COUNT}"
          "${TWX_STALE_COUNT}-lane inventory")
        file(WRITE "${TWX_STALE_COPY}" "${TWX_STALE_COUNT_TEXT}\n${TWX_STALE_PHRASE}\n")
        twx_validate_stale_count("${TWX_STALE_COPY}" TWX_STALE_ERROR)
        file(REMOVE "${TWX_STALE_COPY}")
        if(NOT TWX_STALE_ERROR MATCHES "INVENTORY_COUNT_MISMATCH:.*${TWX_STALE_COUNT}")
          message(FATAL_ERROR "STALE_COUNT_CONTROL_FAILED: ${TWX_STALE_PHRASE}")
        endif()
      endforeach()
    endforeach()
    foreach(TWX_HISTORICAL_COUNT IN ITEMS 252 258 264 271)
      file(WRITE "${TWX_STALE_COPY}" "${TWX_STALE_COUNT_TEXT}\nOn 2026-12-01, the ${TWX_HISTORICAL_COUNT}-lane inventory was recorded.\n")
      twx_validate_stale_count("${TWX_STALE_COPY}" TWX_STALE_ERROR)
      file(REMOVE "${TWX_STALE_COPY}")
      if(NOT TWX_STALE_ERROR STREQUAL "")
        message(FATAL_ERROR "STALE_COUNT_HISTORICAL_CONTROL_FAILED: ${TWX_STALE_ERROR}")
      endif()
    endforeach()
  endforeach()
  message(STATUS "STALE_COUNT_CONTROLS_OK: stale totals rejected independently in both documents")
  function(twx_validate_pal_timing_fields TEXT OUT_MISSING)
    set(MISSING "")
    foreach(FIELD IN ITEMS "`pal_diagnostic_timing`" "`pal_diagnostic_timing_controls`"
        "PAL_DIAGNOSTIC_TIMING_PASS" "PAL_DIAGNOSTIC_TIMING_CONTROLS_PASS")
      string(FIND "${TEXT}" "${FIELD}" POSITION)
      if(POSITION EQUAL -1)
        set(MISSING "${FIELD}")
        break()
      endif()
    endforeach()
    set(${OUT_MISSING} "${MISSING}" PARENT_SCOPE)
  endfunction()
  foreach(DOC IN ITEMS "${TWX_PROJECT_ROOT}/docs/qualification.md" "${TWX_PROJECT_ROOT}/docs/sdl3-qualification.md")
    file(READ "${DOC}" TEXT)
    twx_validate_pal_timing_fields("${TEXT}" MISSING)
    if(NOT MISSING STREQUAL "")
      message(FATAL_ERROR "DOCUMENTATION_FIELD_MISSING: ${DOC} lacks ${MISSING}")
    endif()
    foreach(FIELD IN ITEMS "`pal_diagnostic_timing`" "`pal_diagnostic_timing_controls`"
        "PAL_DIAGNOSTIC_TIMING_PASS" "PAL_DIAGNOSTIC_TIMING_CONTROLS_PASS")
      string(REPLACE "${FIELD}" "" MUTATION "${TEXT}")
      twx_validate_pal_timing_fields("${MUTATION}" MISSING)
      if(NOT MISSING STREQUAL FIELD)
        message(FATAL_ERROR "DOCUMENTATION_FIELD_CONTROL_FAILED: ${DOC} ${FIELD}")
      endif()
    endforeach()
  endforeach()
  message(STATUS "PAL_TIMING_DOCUMENTATION_CONTROLS_OK")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/libfuturo-extension-request.md"
    libfuturo-extension-request
    "# LibFuturo extension request"
    "## Requested profile and configuration identity"
    "## Requested logical input"
    "## Requested bounded guest-time unit"
    "## Requested video and audio output ownership"
    "## Requested snapshot representation"
    "no adapter"
    "no compatibility claim"
    "[LibFuturo fit record](libfuturo-fit.md)")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/vdel-disposition.md"
    vdel-disposition
    "# VDEL vertical-delay disposition"
    "v0.8"
    "tia-render/vertical-delay"
    "unconditional"
    "no v0.7 behavior change"
    "[missingno notice](../tests/fixtures/missingno/NOTICE.md)")
  foreach(TWX_STALE_DOC IN ITEMS
      "${TWX_PROJECT_ROOT}/docs/hardware-timing.md"
      "${TWX_PROJECT_ROOT}/docs/native-api.md")
    file(READ "${TWX_STALE_DOC}" TWX_STALE_TEXT)
    foreach(TWX_STALE_PHRASE IN ITEMS
        "display reads the old latch"
        "ignore NUSIZ copy scaling")
      string(FIND "${TWX_STALE_TEXT}" "${TWX_STALE_PHRASE}" TWX_STALE_POS)
      if(NOT TWX_STALE_POS EQUAL -1)
        message(FATAL_ERROR
          "DOCUMENTATION_STALE_CLAIM: ${TWX_STALE_DOC} retains '${TWX_STALE_PHRASE}'")
      endif()
    endforeach()
  endforeach()
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/owner-playable-proof.md" owner-playable-proof
    "# Owner playable proof"
    "cmake -DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz -P scripts/build-owner-proof.cmake"
    "scripts/launch-beacon-relay.sh f6"
    "scripts/launch-beacon-relay.sh f4"
    "build/owner-proof/current"
    "window"
    "title"
    "start"
    "movement"
    "readout"
    "collection"
    "completion"
    "audio cue"
    "pause/focus"
    "reset"
    "exit"
    "hardware"
    "other-platform"
    "performance"
    "independent-oracle")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/libretro-hands-on.md" libretro-hands-on
    "# twentysixhundo libretro hands-on route"
    "~/.var/app/org.libretro.RetroArch/config/retroarch/cores"
    "~/.config/retroarch/cores"
    "%EMULATOR_RETROARCH% -L %CORE_RETROARCH%/twx_libretro.so %ROM%"
    "twx_mapper"
    "unbanked-4k"
    "unbanked-2k" "f8-8k" "f6-16k" "f4-32k"
    "f8sc-8k" "f6sc-16k" "f4sc-32k" "e0-8k"
    "explicit and is never inferred from the image size"
    "D-pad"
    "fire"
    "Reset"
    "Select"
    "Geometry: 160x192"
    "Aspect: 1.333"
    "FPS: 59.92"
    "Sample rate: 48000.00 Hz"
    "GLIBC_"
    "undefined symbol"
    "quit"
    "Evidence limits"
    "Apache-2.0"
    "savestate = \"true\""
    "savestate_features = \"deterministic\""
    "twx_palette"
    "presentation-only"
    "same retro_run call"
    "692-byte"
    "format 8"
    "format 9")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/snapshot-format-v6.md"
    snapshot-format-v6
    "# Native snapshot format 6"
    "New saves are exactly **562 bytes**"
    "498"
    "561"
    "0xFF"
    "A legacy restore cannot recover a pre-save latch")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/snapshot-format-v7.md"
    snapshot-format-v7
    "# Native snapshot format 7"
    "New saves are exactly **562 bytes**"
    "498"
    "561"
    "0xFF"
    "profile byte"
    "format 6")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/snapshot-format.md"
    snapshot-format-wire-table
    "(7,562)"
    "(6,562)"
    "(8,692)"
    "(9,692)"
    "562–689"
    "690–691")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/releases/v0.12.0-preview.1.md"
    release-note-v0.12.0-preview.1
    "3546894/71136"
    "160x228"
    "format 6"
    "format 7"
    "SECAM"
    "CO11903"
    "CO12296"
    "palette model fit"
    "no-sync bound"
    "reference-side defect"
    "LADDER-03"
    "claims no compatibility rate")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/deck-repro-triage.md"
    deck-repro-triage
    "# twentysixhundo Deck repro triage"
    "## Evidence classes"
    "## Owner Deck human-check"
    "## Beamrider"
    "## Space Invaders"
    "## Ms. Pac-Man"
    "## Missile Command"
    "## Phase 41 title outcomes"
    "Phase 41"
    "Evidence class"
    "owner-observed"
    "measured"
    "derived"
    "f8-8k"
    "unbanked-4k"
    "hosts/libretro/mapper.c"
    "src/cartridge_4k.c"
    "canonical cartridge list"
    "Stella Programmer's Guide"
    "AUDC"
    "documented 16-control"
    "audio-domain stop is retired"
    "control=5"
    "volume=0"
    "zero volume mutes"
    "TWX_DIAG_DOMAIN_AUDIO"
    "src/tia.c"
    "Evidence needed"
    "768"
    "824"
    "801.031314"
    "59.922743"
    "48000"
    "## Evidence limits")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/human-observation-v0.7.md" human-observation
    "window"
    "title"
    "start"
    "movement"
    "readout"
    "collection"
    "completion"
    "audio cue"
    "pause/focus"
    "reset"
    "exit"
    "hardware"
    "other-platform"
    "performance"
    "independent-oracle")
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_OBSERVATION_DOC=${TWX_PROJECT_ROOT}/docs/human-observation-v0.7.md"
      -P "${TWX_PROJECT_ROOT}/scripts/verify-human-observation.cmake"
    RESULT_VARIABLE TWX_OBSERVATION_RESULT
    OUTPUT_VARIABLE TWX_OBSERVATION_OUTPUT
    ERROR_VARIABLE TWX_OBSERVATION_ERROR)
  if(NOT TWX_OBSERVATION_RESULT EQUAL 0)
    message(FATAL_ERROR "${TWX_OBSERVATION_OUTPUT}${TWX_OBSERVATION_ERROR}")
  endif()
  foreach(TWX_OBSERVATION_CONTROL_PAIR IN ITEMS
      "passed|OWNER_OBSERVATION_STATUS"
      "missing-field|OWNER_OBSERVATION_FIELD"
      "absolute-path|OWNER_OBSERVATION_PATH"
      "missing-limits|OWNER_OBSERVATION_LIMIT"
      "human-observed-pending-row|OWNER_OBSERVATION_FIELD"
      "human-observed-placeholder-driver|OWNER_OBSERVATION_DRIVER"
      "human-observed-placeholder-date|OWNER_OBSERVATION_HASH")
    string(REPLACE "|" ";" TWX_OBSERVATION_PAIR "${TWX_OBSERVATION_CONTROL_PAIR}")
    list(GET TWX_OBSERVATION_PAIR 0 TWX_OBSERVATION_CONTROL)
    list(GET TWX_OBSERVATION_PAIR 1 TWX_OBSERVATION_CODE)
    execute_process(
      COMMAND "${CMAKE_COMMAND}"
        "-DTWX_OBSERVATION_DOC=${TWX_PROJECT_ROOT}/docs/human-observation-v0.7.md"
        "-DTWX_OBSERVATION_CONTROL=${TWX_OBSERVATION_CONTROL}"
        -P "${TWX_PROJECT_ROOT}/scripts/verify-human-observation.cmake"
      RESULT_VARIABLE TWX_OBSERVATION_CONTROL_RESULT
      OUTPUT_VARIABLE TWX_OBSERVATION_CONTROL_OUTPUT
      ERROR_VARIABLE TWX_OBSERVATION_CONTROL_ERROR)
    if(TWX_OBSERVATION_CONTROL_RESULT EQUAL 0 OR
       NOT "${TWX_OBSERVATION_CONTROL_OUTPUT}${TWX_OBSERVATION_CONTROL_ERROR}" MATCHES "${TWX_OBSERVATION_CODE}")
      message(FATAL_ERROR
        "OWNER_OBSERVATION_CONTROL: ${TWX_OBSERVATION_CONTROL} did not fail with ${TWX_OBSERVATION_CODE}: ${TWX_OBSERVATION_CONTROL_OUTPUT}${TWX_OBSERVATION_CONTROL_ERROR}")
    endif()
  endforeach()
  message(STATUS "OWNER_OBSERVATION_CONTROLS_OK: seven attestation controls rejected")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/beacon-relay.md" beacon-relay-guide
    "# Beacon Relay"
    "RUN_DIR=\"$(mktemp -d build/beacon-relay.XXXXXX)\""
    "-DTWX_BEACON_BOARD=f6-16k"
    "-DTWX_BEACON_BOARD=f4-32k"
    "-DTWX_BEACON_WORK_DIR=\"$RUN_DIR/f6\""
    "-DTWX_BEACON_WORK_DIR=\"$RUN_DIR/f4\""
    "-DTWX_DASM_ARCHIVE=build/inputs/dasm-v2.20.18.tar.gz"
    "-P scripts/build-beacon-relay.cmake"
    "beacon_relay.bin"
    "../tests/fixtures/beacon_relay/NOTICE.md"
    "../tests/fixtures/PROVENANCE.md"
    "../hosts/sdl3/README.md"
    "build/sdl3/twx_sdl3_host --rom \"$RUN_DIR/f6/beacon_relay.bin\" --board f6-16k"
    "build/sdl3/twx_sdl3_host --rom \"$RUN_DIR/f4/beacon_relay.bin\" --board f4-32k"
    "2600-ntsc-color-joystick-p0"
    "four stages"
    "eight stages"
    "x=74–84, y=35–39"
    "The fixture notice grants no redistribution rights"
    "synthetic SDL events"
    "software-rendered picture"
    "submitted PCM"
    "original Atari hardware behavior"
    "physical input, display or audio"
    "subjective picture or sound"
    "Other platforms are unmeasured"
    "other compilers"
    "CMake/CTest"
    "SDL versions are unmeasured"
    "[core qualification record](qualification.md)"
    "[SDL3 qualification record](sdl3-qualification.md)")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/hosts/sdl3/README.md" sdl3-beacon-guide-link
    "[Beacon Relay guide](../../docs/beacon-relay.md)")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/sdl3-qualification.md" sdl3-beacon-matrix-link
    "[Beacon Relay qualification matrix](qualification.md#beacon-relay-route-and-control-matrix)")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/tests/fixtures/sst6502/NOTICE.md" sst6502-notice
    "2f6980a2d95757486c7bee24355c360e40e2a224"
    "https://github.com/SingleStepTests/65x02"
    "MIT"
    "verbatim"
    "differential"
    "never downloads anything")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/tests/fixtures/missingno/NOTICE.md" missingno-notice
    "891c079976a2f68033ca4af2fe2fd85aaf1906c9"
    "MIT"
    "01fa4a27b1c83c343b3fedaafc79d922bf7f1282a81641aef80b12ccdc74e214"
    "NO_ILLEGAL_OPCODES"
    "never downloads"
    "differential")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/hardware-timing.md" hardware-timing
    "Documented NMOS opcode coverage and refusals"
    "TWX_STOP_UNSUPPORTED_EXECUTION"
    "not original-hardware proof"
    "Banked cartridge hotspot access semantics"
    "dummy read"
    "read-modify-write"
    "emulator model policy"
    "$1FF8"
    "oracle-provenance.md"
    "Frozen TIA object model policy"
    "power-on/reset state"
    "comb set/clear clocks"
    "late-HMOVE staircase"
    "visible-line HMOVE distortion not modeled"
    "one selected NTSC profile"
    "RESP first pixel"
    "cycle-23 timing"
    "late-HMOVE artifacts"
    "FIX-09 re-derivation ledger"
    "all HBLANK"
    "68 normal, 76 combed"
    "Band-limited integer output stage"
    "39,375,000"
    "528,000"
    "64 phases"
    "16 taps"
    "8,388,608"
    "1,070,934,451"
    "612"
    "-80 dB"
    "-95.049 dB"
    "nearest-sample bypass")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/oracle-provenance.md" oracle-provenance
    "# CPU oracle provenance and update burden"
    "2f6980a2d95757486c7bee24355c360e40e2a224"
    "MIT"
    "SingleStepTests"
    "update burden"
    "refresh procedure"
    "differential"
    "never downloads"
    "891c079976a2f68033ca4af2fe2fd85aaf1906c9"
    "01fa4a27b1c83c343b3fedaafc79d922bf7f1282a81641aef80b12ccdc74e214"
    "NO_ILLEGAL_OPCODES")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/performance-v0.3.md" performance-v0.3
    "# Banked-core performance record"
    "92e06c2ca03fb5bfc500b5386a64f22996fb0f79"
    "ff8d8922a91a19ecad4cc53259a8919626097572"
    "git archive"
    "Run 1"
    "Run 2"
    "Run 3"
    "28680"
    "Explanation"
    "not a realtime"
    "no hardware")
  twx_require_document_fields("${TWX_PROJECT_ROOT}/docs/video-presentation.md"
    video-presentation
    "# Video presentation policy"
    "3579545/59736"
    "59.922743"
    "4/3"
    "4:3"
    "39375000/11"
    "528000/39375000"
    "160x192"
    "68"
    "38"
    "229"
    "project-authored"
    "no third-party"
    "not a measured composite"
    "twx_palette"
    "presentation-only"
    "phase alternation is an encoder property"
    "absorbed into the palette"
    "no per-line machine state"
    "colour loss is a documented limit"
    "seven sourced colour names"
    "one explicitly hardware-confirmed"
    "palette model fit"
    "PAL profile"
    "docs/pal-profile.md"
    "SECAM"
    "permitted PAL workload"
    "reviewed primary-source"
    "audio-resampler and snapshot-format decision"
    "project-authored PAL diagnostic")
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_OPCODE_HEADER=${TWX_PROJECT_ROOT}/tests/oracle/sst_expected_opcodes.h"
      "-DTWX_OPCODE_HARDWARE_DOC=${TWX_PROJECT_ROOT}/docs/hardware-timing.md"
      "-DTWX_OPCODE_API_DOC=${TWX_PROJECT_ROOT}/docs/native-api.md"
      -P "${TWX_PROJECT_ROOT}/scripts/opcode-doc-check.cmake"
    RESULT_VARIABLE twx_opcode_doc_result
    OUTPUT_VARIABLE twx_opcode_doc_out
    ERROR_VARIABLE twx_opcode_doc_err)
  if(NOT twx_opcode_doc_result EQUAL 0)
    message(FATAL_ERROR "${twx_opcode_doc_out}${twx_opcode_doc_err}")
  endif()
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_PALETTE_HEADER=${TWX_PROJECT_ROOT}/tests/fixtures/palette_expectations.h"
      "-DTWX_PALETTE_DOC=${TWX_PROJECT_ROOT}/docs/video-presentation.md"
      -P "${TWX_PROJECT_ROOT}/scripts/palette-doc-check.cmake"
    RESULT_VARIABLE twx_palette_doc_result
    OUTPUT_VARIABLE twx_palette_doc_out
    ERROR_VARIABLE twx_palette_doc_err)
  if(NOT twx_palette_doc_result EQUAL 0)
    message(FATAL_ERROR "${twx_palette_doc_out}${twx_palette_doc_err}")
  endif()
  # Phase 58: the PAL block is pinned beside the NTSC block by the same gate,
  # scoped to the marked PAL region so neither count can see the other.
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_PALETTE_HEADER=${TWX_PROJECT_ROOT}/tests/fixtures/palette_pal_expectations.h"
      "-DTWX_PALETTE_DOC=${TWX_PROJECT_ROOT}/docs/video-presentation.md"
      "-DTWX_PALETTE_NAME=pal"
      -P "${TWX_PROJECT_ROOT}/scripts/palette-doc-check.cmake"
    RESULT_VARIABLE twx_palette_pal_doc_result
    OUTPUT_VARIABLE twx_palette_pal_doc_out
    ERROR_VARIABLE twx_palette_pal_doc_err)
  if(NOT twx_palette_pal_doc_result EQUAL 0)
    message(FATAL_ERROR "${twx_palette_pal_doc_out}${twx_palette_pal_doc_err}")
  endif()
  # Phase 56: the PAL profile record carries the milestone's single public
  # figure authority. This branch is exercised by the contract_documentation
  # core lane, which the canonical check runs with the pinned archive and a
  # built cartridge_banked executable, so the PAL gate is part of the
  # fail-closed suite rather than an unused script.
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_PAL_DOC=${TWX_PROJECT_ROOT}/docs/pal-profile.md"
      -P "${TWX_PROJECT_ROOT}/scripts/pal-doc-check.cmake"
    RESULT_VARIABLE twx_pal_doc_result
    OUTPUT_VARIABLE twx_pal_doc_out
    ERROR_VARIABLE twx_pal_doc_err)
  if(NOT twx_pal_doc_result EQUAL 0)
    message(FATAL_ERROR "${twx_pal_doc_out}${twx_pal_doc_err}")
  endif()
  # Control matrix: every named lane must be in the matrix section of the
  # qualification record and in the fail-closed required inventory.
  set(TWX_MATRIX_LANES
    e0_control_startup e0_control_neighbor e0_control_fixed
    superchip_control_window_not_modelled superchip_control_write_port_reads_rom
    superchip_control_single_port_mirror
    cartridge_banked_wrong_hotspot_bound_high cartridge_banked_wrong_hotspot_bound_low
    installed_sdl3_files cartridge_banked_wrong_commit_before_validate
    cartridge_banked_wrong_inspection_switch cartridge_banked_wrong_size_inference
    cartridge_banked_wrong_no_tail_zero cartridge_banked_wrong_initial_bank
    cartridge_banked_wrong_cpu_expectation cartridge_banked_wrong_cycle_value
    cartridge_banked_wrong_refusal_bank_reset fseries_fixture_layout_wrong_expectation
    installed_fseries_replace_wrong_expectation
    f8game_oracle_wrong_expectation f8game_oracle_wrong_picture
    installed_f8game_replay_wrong_expectation installed_f8game_frames_wrong_expectation
    installed_f8game_frames
    f8game_content f8game_content_controls game2048_content game2048_content_controls
    provision_dasm_controls
    installed_f8game_replay_no_progress installed_f8game_replay_unsupported_stop
    installed_f8game_replay_no_switch installed_f8game_boot_no_switch
    installed_f8game_replay_missing_output installed_f8game_replay_wrong_pixel
    installed_f8game_replay_wrong_audio installed_sdl3_f8game
    perf_baseline_controls installed_sdl3_perf_controls
    contract_documentation required_inventory)
  foreach(TWX_MATRIX_BOARD IN ITEMS f8 f6 f4)
    list(APPEND TWX_MATRIX_LANES
      installed_fseries_${TWX_MATRIX_BOARD}_main_wrong_board
      installed_fseries_${TWX_MATRIX_BOARD}_main_bank0_vector
      installed_fseries_${TWX_MATRIX_BOARD}_reset_any_wrong_expectation
      installed_fseries_${TWX_MATRIX_BOARD}_main_wrong_expectation
      installed_fseries_${TWX_MATRIX_BOARD}_main_no_progress
      installed_fseries_${TWX_MATRIX_BOARD}_main_unsupported_stop)
  endforeach()
  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md" TWX_MATRIX_DOCUMENT)
  if(NOT DEFINED TWX_MATRIX_REQUIRED_FILE)
    set(TWX_MATRIX_REQUIRED_FILE "${TWX_PROJECT_ROOT}/tests/required-tests.cmake")
  endif()
  include("${TWX_MATRIX_REQUIRED_FILE}")
  function(twx_board_rows CORE HOST LIBRETRO MARKERS OUT_ROWS OUT_ERROR)
    set(TWX_BOARD_ROWS)
    set(TWX_BOARD_SEEN)
    set(TWX_BOARD_ERROR "")
    set(TWX_BOARD_ENTRIES ${CORE})
    foreach(TWX_BOARD_LANE IN LISTS HOST)
      list(APPEND TWX_BOARD_ENTRIES "${TWX_BOARD_LANE}|host")
    endforeach()
    foreach(TWX_BOARD_LANE IN LISTS LIBRETRO)
      list(APPEND TWX_BOARD_ENTRIES "${TWX_BOARD_LANE}|libretro")
    endforeach()
    foreach(TWX_BOARD_ENTRY IN LISTS TWX_BOARD_ENTRIES)
      if(NOT TWX_BOARD_ENTRY MATCHES "^([A-Za-z0-9_]+)\\|(core|consumer|host|libretro)$")
        set(TWX_BOARD_ERROR "invalid inventory entry ${TWX_BOARD_ENTRY}")
        break()
      endif()
      set(TWX_BOARD_LANE "${CMAKE_MATCH_1}")
      set(TWX_BOARD_SUITE "${CMAKE_MATCH_2}")
      if(TWX_BOARD_LANE IN_LIST TWX_BOARD_SEEN)
        set(TWX_BOARD_ERROR "duplicate inventory lane ${TWX_BOARD_LANE}")
        break()
      endif()
      list(APPEND TWX_BOARD_SEEN "${TWX_BOARD_LANE}")
      if(NOT ((TWX_BOARD_SUITE STREQUAL "core" AND TWX_BOARD_LANE MATCHES "^(superchip_|e0_|cartridge_banked_|snapshot_|profile_board_orthogonality$|host_board_parity|fseries_|f8game_)") OR
          (TWX_BOARD_SUITE STREQUAL "consumer" AND TWX_BOARD_LANE MATCHES "^installed_(fseries_|f8game_|snapshot_)") OR
          (TWX_BOARD_SUITE STREQUAL "host" AND TWX_BOARD_LANE MATCHES "^installed_sdl3_(files|events|f8game)$") OR
          (TWX_BOARD_SUITE STREQUAL "libretro" AND TWX_BOARD_LANE MATCHES "^libretro_(mapper_options|savestate)") OR
          TWX_BOARD_LANE IN_LIST TWX_MATRIX_LANES))
        continue()
      endif()
      if(TWX_BOARD_LANE MATCHES "^superchip_(f8sc|f6sc|f4sc)$")
        set(TWX_BOARD_RECEIPT "SC_GUEST_PASS board=${CMAKE_MATCH_1}")
      elseif(TWX_BOARD_LANE STREQUAL "superchip_control_window_not_modelled")
        set(TWX_BOARD_RECEIPT "SC_CONTROL_PASS model=window_not_modelled field=80")
      elseif(TWX_BOARD_LANE STREQUAL "superchip_control_write_port_reads_rom")
        set(TWX_BOARD_RECEIPT "SC_CONTROL_PASS model=write_port_reads_rom field=82")
      elseif(TWX_BOARD_LANE STREQUAL "superchip_control_single_port_mirror")
        set(TWX_BOARD_RECEIPT "SC_CONTROL_PASS model=single_port_mirror field=81")
      elseif(TWX_BOARD_LANE STREQUAL "e0_guest")
        set(TWX_BOARD_RECEIPT "E0_GUEST_PASS board=e0-8k clocks=300 fetches=27 hotspot_data=3")
      elseif(TWX_BOARD_SUITE STREQUAL "host")
        set(TWX_BOARD_RECEIPT "")
        foreach(TWX_BOARD_MARKER IN LISTS MARKERS)
          if(TWX_BOARD_MARKER MATCHES "^${TWX_BOARD_LANE}\\|(.+)$")
            if(NOT TWX_BOARD_RECEIPT STREQUAL "")
              set(TWX_BOARD_ERROR "duplicate host marker ${TWX_BOARD_LANE}")
              break()
            endif()
            set(TWX_BOARD_RECEIPT "${CMAKE_MATCH_1}")
          endif()
        endforeach()
        if(TWX_BOARD_RECEIPT STREQUAL "")
          set(TWX_BOARD_ERROR "missing host marker ${TWX_BOARD_LANE}")
          break()
        endif()
      else()
        set(TWX_BOARD_RECEIPT "CTest ${TWX_BOARD_LANE}")
      endif()
      list(APPEND TWX_BOARD_ROWS "${TWX_BOARD_LANE}|${TWX_BOARD_SUITE}|${TWX_BOARD_RECEIPT}")
    endforeach()
    set(${OUT_ROWS} "${TWX_BOARD_ROWS}" PARENT_SCOPE)
    set(${OUT_ERROR} "${TWX_BOARD_ERROR}" PARENT_SCOPE)
  endfunction()
  function(twx_board_platform IS_UNIX OUT_ROWS OUT_COUNTS)
    set(UNIX "${IS_UNIX}")
    include("${TWX_MATRIX_REQUIRED_FILE}")
    twx_assert_required_counts()
    twx_board_rows("${TWX_REQUIRED_TESTS}" "${TWX_REQUIRED_HOST_TESTS}"
      "${TWX_REQUIRED_LIBRETRO_TESTS}" "${TWX_REQUIRED_HOST_MARKERS}" ROWS ERROR)
    if(NOT ERROR STREQUAL "")
      message(FATAL_ERROR "BOARD_MATRIX_INVENTORY_INVALID: ${ERROR}")
    endif()
    set(CORE_COUNT 0)
    set(CONSUMER_COUNT 0)
    foreach(ENTRY IN LISTS TWX_REQUIRED_TESTS)
      if(ENTRY MATCHES "\\|core$")
        math(EXPR CORE_COUNT "${CORE_COUNT}+1")
      elseif(ENTRY MATCHES "\\|consumer$")
        math(EXPR CONSUMER_COUNT "${CONSUMER_COUNT}+1")
      endif()
    endforeach()
    list(LENGTH TWX_REQUIRED_HOST_TESTS HOST_COUNT)
    list(LENGTH TWX_REQUIRED_LIBRETRO_TESTS LIBRETRO_COUNT)
    math(EXPR COMBINED_COUNT "${CONSUMER_COUNT}+${HOST_COUNT}")
    set(${OUT_ROWS} "${ROWS}" PARENT_SCOPE)
    set(${OUT_COUNTS} "${CORE_COUNT}/${CONSUMER_COUNT}/${HOST_COUNT}/${COMBINED_COUNT}/${LIBRETRO_COUNT}" PARENT_SCOPE)
  endfunction()
  twx_board_platform(ON TWX_BOARD_UNIX_ROWS TWX_BOARD_UNIX_COUNTS)
  twx_board_platform(OFF TWX_BOARD_OTHER_ROWS TWX_BOARD_OTHER_COUNTS)
  set(TWX_BOARD_ROWS ${TWX_BOARD_UNIX_ROWS})
  foreach(TWX_BOARD_ROW IN LISTS TWX_BOARD_OTHER_ROWS)
    if(NOT TWX_BOARD_ROW IN_LIST TWX_BOARD_ROWS)
      list(APPEND TWX_BOARD_ROWS "${TWX_BOARD_ROW}")
    endif()
  endforeach()
  string(FIND "${TWX_MATRIX_DOCUMENT}" "## Board inventory coverage\n" TWX_BOARD_START)
  if(TWX_BOARD_START EQUAL -1)
    message(FATAL_ERROR "BOARD_MATRIX_MISSING: board inventory coverage section")
  endif()
  string(SUBSTRING "${TWX_MATRIX_DOCUMENT}" ${TWX_BOARD_START} -1 TWX_BOARD_SECTION)
  string(SUBSTRING "${TWX_BOARD_SECTION}" 3 -1 TWX_BOARD_TAIL)
  string(FIND "${TWX_BOARD_TAIL}" "\n## " TWX_BOARD_END)
  if(NOT TWX_BOARD_END EQUAL -1)
    math(EXPR TWX_BOARD_END "${TWX_BOARD_END} + 3")
    string(SUBSTRING "${TWX_BOARD_SECTION}" 0 ${TWX_BOARD_END} TWX_BOARD_SECTION)
  endif()
  twx_validate_beacon_matrix("${TWX_BOARD_SECTION}" "${TWX_BOARD_ROWS}" TWX_BOARD_ERROR TRUE)
  if(NOT TWX_BOARD_ERROR STREQUAL "")
    message(FATAL_ERROR "BOARD_MATRIX_INVALID: ${TWX_BOARD_ERROR}")
  endif()
  # Remove the actual row, keeping a prose mention and a longer lookalike.
  set(TWX_SC_ROW "| `superchip_f8sc` | `core` | `SC_GUEST_PASS board=f8sc` |")
  string(REPLACE "${TWX_SC_ROW}\n" "" TWX_SC_OMITTED "${TWX_BOARD_SECTION}")
  if(TWX_SC_OMITTED STREQUAL TWX_BOARD_SECTION)
    message(FATAL_ERROR "BOARD_MATRIX_CONTROL_INVALID: superchip_f8sc row absent")
  endif()
  string(APPEND TWX_SC_OMITTED "\nProse mentions `superchip_f8sc`.\n| `superchip_f8sc_longer` | `core` | `lookalike` |\n")
  twx_validate_beacon_matrix("${TWX_SC_OMITTED}" "${TWX_BOARD_ROWS}" TWX_SC_ERROR TRUE)
  if(NOT TWX_SC_ERROR STREQUAL "identity table is missing lane superchip_f8sc")
    message(FATAL_ERROR "BOARD_MATRIX_OMISSION_ACCEPTED: expected missing superchip_f8sc, got '${TWX_SC_ERROR}'")
  endif()
  message(STATUS "BOARD_MATRIX_OMISSION_PASS lane=superchip_f8sc")
  # Mutate real rows and compare the named diagnostic, not merely a failure.
  string(REPLACE "${TWX_SC_ROW}" "${TWX_SC_ROW}\n${TWX_SC_ROW}" TWX_BOARD_DUPLICATE "${TWX_BOARD_SECTION}")
  twx_validate_beacon_matrix("${TWX_BOARD_DUPLICATE}" "${TWX_BOARD_ROWS}" TWX_BOARD_CONTROL_ERROR TRUE)
  if(NOT TWX_BOARD_CONTROL_ERROR STREQUAL "identity table repeats lane superchip_f8sc")
    message(FATAL_ERROR "BOARD_MATRIX_CONTROL_FAILED: duplicate: ${TWX_BOARD_CONTROL_ERROR}")
  endif()
  string(REPLACE "${TWX_SC_ROW}" "| `superchip_f8sc` | `consumer` | `SC_GUEST_PASS board=f8sc` |" TWX_BOARD_WRONG_SUITE "${TWX_BOARD_SECTION}")
  twx_validate_beacon_matrix("${TWX_BOARD_WRONG_SUITE}" "${TWX_BOARD_ROWS}" TWX_BOARD_CONTROL_ERROR TRUE)
  if(NOT TWX_BOARD_CONTROL_ERROR STREQUAL "superchip_f8sc suite or expected receipt differs")
    message(FATAL_ERROR "BOARD_MATRIX_CONTROL_FAILED: suite: ${TWX_BOARD_CONTROL_ERROR}")
  endif()
  function(twx_board_platform_controls IS_UNIX BASE_ROWS BASE_COUNTS)
    set(UNIX "${IS_UNIX}")
    include("${TWX_MATRIX_REQUIRED_FILE}")
    list(REMOVE_ITEM TWX_REQUIRED_TESTS "superchip_f8sc|core")
    twx_board_rows("${TWX_REQUIRED_TESTS}" "${TWX_REQUIRED_HOST_TESTS}" "${TWX_REQUIRED_LIBRETRO_TESTS}" "${TWX_REQUIRED_HOST_MARKERS}" MUTATED ERROR)
    if(NOT ERROR STREQUAL "" OR "superchip_f8sc|core|SC_GUEST_PASS board=f8sc" IN_LIST MUTATED)
      message(FATAL_ERROR "BOARD_MATRIX_CONTROL_FAILED: inventory omission ${IS_UNIX}: ${ERROR}")
    endif()
    twx_validate_beacon_matrix("${TWX_BOARD_SECTION}" "${MUTATED}" ERROR TRUE)
    if(NOT ERROR STREQUAL "identity table contains unexpected lane superchip_f8sc")
      message(FATAL_ERROR "BOARD_MATRIX_CONTROL_FAILED: inventory omission diagnosis ${IS_UNIX}: ${ERROR}")
    endif()
    list(APPEND TWX_REQUIRED_TESTS "superchip_f8sc|core" "superchip_f8sc|core")
    twx_board_rows("${TWX_REQUIRED_TESTS}" "${TWX_REQUIRED_HOST_TESTS}" "${TWX_REQUIRED_LIBRETRO_TESTS}" "${TWX_REQUIRED_HOST_MARKERS}" MUTATED ERROR)
    if(NOT ERROR STREQUAL "duplicate inventory lane superchip_f8sc")
      message(FATAL_ERROR "BOARD_MATRIX_CONTROL_FAILED: inventory duplicate ${IS_UNIX}: ${ERROR}")
    endif()
    include("${TWX_MATRIX_REQUIRED_FILE}")
    list(REMOVE_ITEM TWX_REQUIRED_TESTS "superchip_f8sc|core")
    list(APPEND TWX_REQUIRED_TESTS "superchip_f8sc|consumer")
    twx_board_rows("${TWX_REQUIRED_TESTS}" "${TWX_REQUIRED_HOST_TESTS}" "${TWX_REQUIRED_LIBRETRO_TESTS}" "${TWX_REQUIRED_HOST_MARKERS}" MUTATED ERROR)
    if(NOT ERROR STREQUAL "" OR "superchip_f8sc|core|SC_GUEST_PASS board=f8sc" IN_LIST MUTATED)
      message(FATAL_ERROR "BOARD_MATRIX_CONTROL_FAILED: inventory suite ${IS_UNIX}: ${ERROR}")
    endif()
    twx_validate_beacon_matrix("${TWX_BOARD_SECTION}" "${MUTATED}" ERROR TRUE)
    if(NOT ERROR STREQUAL "identity table contains unexpected lane superchip_f8sc")
      message(FATAL_ERROR "BOARD_MATRIX_CONTROL_FAILED: inventory suite diagnosis ${IS_UNIX}: ${ERROR}")
    endif()
    if(IS_UNIX)
      if(NOT "installed_sdl3_state_files" IN_LIST TWX_REQUIRED_HOST_TESTS)
        message(FATAL_ERROR "BOARD_MATRIX_CONTROL_FAILED: UNIX-only host missing")
      endif()
      list(REMOVE_ITEM TWX_REQUIRED_HOST_TESTS installed_sdl3_state_files)
    else()
      if("installed_sdl3_state_files" IN_LIST TWX_REQUIRED_HOST_TESTS)
        message(FATAL_ERROR "BOARD_MATRIX_CONTROL_FAILED: UNIX-only host present off UNIX")
      endif()
      list(APPEND TWX_REQUIRED_HOST_TESTS installed_sdl3_state_files)
    endif()
    list(LENGTH TWX_REQUIRED_HOST_TESTS MUTATED_HOST_COUNT)
    string(REPLACE "/" ";" COUNT_FIELDS "${BASE_COUNTS}")
    list(GET COUNT_FIELDS 2 EXPECTED_HOST_COUNT)
    if(MUTATED_HOST_COUNT EQUAL EXPECTED_HOST_COUNT)
      message(FATAL_ERROR "BOARD_MATRIX_CONTROL_FAILED: platform perturbation ${IS_UNIX}")
    endif()
  endfunction()
  twx_board_platform_controls(ON "${TWX_BOARD_UNIX_ROWS}" "${TWX_BOARD_UNIX_COUNTS}")
  twx_board_platform_controls(OFF "${TWX_BOARD_OTHER_ROWS}" "${TWX_BOARD_OTHER_COUNTS}")
  function(twx_board_totals SECTION PLATFORM COUNTS OUT_ERROR)
    set(ROW "| `${PLATFORM}` | `${COUNTS}` |")
    string(FIND "${SECTION}" "${ROW}" POSITION)
    if(POSITION EQUAL -1)
      set(${OUT_ERROR} "missing total ${PLATFORM} ${COUNTS}" PARENT_SCOPE)
    else()
      set(${OUT_ERROR} "" PARENT_SCOPE)
    endif()
  endfunction()
  foreach(TWX_BOARD_PLATFORM IN ITEMS UNIX non-UNIX)
    if(TWX_BOARD_PLATFORM STREQUAL "UNIX")
      set(TWX_BOARD_COUNTS "${TWX_BOARD_UNIX_COUNTS}")
    else()
      set(TWX_BOARD_COUNTS "${TWX_BOARD_OTHER_COUNTS}")
    endif()
    twx_board_totals("${TWX_BOARD_SECTION}" "${TWX_BOARD_PLATFORM}" "${TWX_BOARD_COUNTS}" TWX_BOARD_TOTAL_ERROR)
    if(NOT TWX_BOARD_TOTAL_ERROR STREQUAL "")
      message(FATAL_ERROR "BOARD_MATRIX_TOTAL_MISMATCH: ${TWX_BOARD_TOTAL_ERROR}")
    endif()
    set(TWX_BOARD_TOTAL_ROW "| `${TWX_BOARD_PLATFORM}` | `${TWX_BOARD_COUNTS}` |")
    string(REPLACE "${TWX_BOARD_TOTAL_ROW}" "| `${TWX_BOARD_PLATFORM}` | `0/0/0/0/0` |" TWX_BOARD_STALE "${TWX_BOARD_SECTION}")
    twx_board_totals("${TWX_BOARD_STALE}" "${TWX_BOARD_PLATFORM}" "${TWX_BOARD_COUNTS}" TWX_BOARD_TOTAL_ERROR)
    if(NOT TWX_BOARD_TOTAL_ERROR STREQUAL "missing total ${TWX_BOARD_PLATFORM} ${TWX_BOARD_COUNTS}")
      message(FATAL_ERROR "BOARD_MATRIX_CONTROL_FAILED: stale total ${TWX_BOARD_PLATFORM}: ${TWX_BOARD_TOTAL_ERROR}")
    endif()
  endforeach()
  message(STATUS "BOARD_MATRIX_PASS unix=${TWX_BOARD_UNIX_COUNTS} non_unix=${TWX_BOARD_OTHER_COUNTS} (core/consumer/host/combined/libretro)")
  message(STATUS "BOARD_MATRIX_CONTROLS_PASS: omission duplicate suite totals and platform")
  string(FIND "${TWX_MATRIX_DOCUMENT}" "## Control matrix for banked cartridges, the F8 game and host selection" TWX_MATRIX_START)
  if(TWX_MATRIX_START EQUAL -1)
    message(FATAL_ERROR "DOCUMENTATION_FIELD_MISSING: qualification lacks the control matrix section")
  endif()
  string(SUBSTRING "${TWX_MATRIX_DOCUMENT}" ${TWX_MATRIX_START} -1 TWX_MATRIX_SECTION)
  string(SUBSTRING "${TWX_MATRIX_SECTION}" 3 -1 TWX_MATRIX_TAIL)
  string(FIND "${TWX_MATRIX_TAIL}" "\n## " TWX_MATRIX_NEXT)
  if(NOT TWX_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_MATRIX_NEXT "${TWX_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_MATRIX_SECTION}" 0 ${TWX_MATRIX_NEXT} TWX_MATRIX_SECTION)
  endif()
  if(NOT DEFINED TWX_MATRIX_REQUIRED_FILE)
    set(TWX_MATRIX_REQUIRED_FILE "${TWX_PROJECT_ROOT}/tests/required-tests.cmake")
  endif()
  file(READ "${TWX_MATRIX_REQUIRED_FILE}" TWX_MATRIX_INVENTORY)
  foreach(TWX_MATRIX_LANE IN LISTS TWX_MATRIX_LANES)
    string(FIND "${TWX_MATRIX_SECTION}" "`${TWX_MATRIX_LANE}`" TWX_MATRIX_IN_DOC)
    string(FIND "${TWX_MATRIX_INVENTORY}" "\"${TWX_MATRIX_LANE}|core\"" TWX_MATRIX_IN_CORE)
    if(TWX_MATRIX_IN_CORE EQUAL -1)
      string(FIND "${TWX_MATRIX_INVENTORY}" "\"${TWX_MATRIX_LANE}|consumer\"" TWX_MATRIX_IN_CORE)
    endif()
    string(REGEX MATCH "set\\(TWX_REQUIRED_HOST_TESTS[^)]*[( ]${TWX_MATRIX_LANE}[ )]" TWX_MATRIX_IN_HOST "${TWX_MATRIX_INVENTORY}")
    if(TWX_MATRIX_IN_DOC EQUAL -1)
      message(FATAL_ERROR "INVENTORY_MATRIX_MISSING: ${TWX_MATRIX_LANE} is not named in the control matrix")
    endif()
    if(TWX_MATRIX_IN_CORE EQUAL -1 AND "${TWX_MATRIX_IN_HOST}" STREQUAL "")
      message(FATAL_ERROR "INVENTORY_MATRIX_MISSING: ${TWX_MATRIX_LANE} is not in the required inventory")
    endif()
  endforeach()

  # All seven E0 cases must appear in this section and exactly once as core.
  foreach(TWX_E0_LANE IN ITEMS cartridge_banked_e0_tracer cartridge_banked_e0_matrix
      cartridge_banked_e0_snapshot e0_guest e0_control_startup e0_control_neighbor e0_control_fixed)
    string(FIND "${TWX_MATRIX_SECTION}" "`${TWX_E0_LANE}`" TWX_E0_DOC_POSITION)
    string(REGEX MATCHALL "\"${TWX_E0_LANE}[|]core\"" TWX_E0_ROWS "${TWX_MATRIX_INVENTORY}")
    list(LENGTH TWX_E0_ROWS TWX_E0_ROW_COUNT)
    if(TWX_E0_DOC_POSITION EQUAL -1 OR NOT TWX_E0_ROW_COUNT EQUAL 1)
      message(FATAL_ERROR "INVENTORY_MATRIX_MISSING: ${TWX_E0_LANE} must be documented and registered once as core")
    endif()
  endforeach()
  foreach(TWX_E0_RECEIPT IN ITEMS
      "E0_TRACER_PASS startup=456 fixed=7 reset=456"
      "E0_MATRIX_PASS aliases=8 banks=8 selectors=3 directions=2"
      "E0_SNAPSHOT_PASS profiles=3 legacy=1-7 continuation=96"
      "E0_GUEST_PASS board=e0-8k clocks=300 fetches=27 hotspot_data=3"
      "E0_CONTROL_REJECTED model=startup field=80"
      "E0_CONTROL_REJECTED model=neighbor field=8A"
      "E0_CONTROL_REJECTED model=fixed field=8B")
    string(FIND "${TWX_MATRIX_SECTION}" "${TWX_E0_RECEIPT}" TWX_E0_RECEIPT_POSITION)
    if(TWX_E0_RECEIPT_POSITION EQUAL -1)
      message(FATAL_ERROR "DOCUMENTATION_FIELD_MISSING: E0 matrix lacks ${TWX_E0_RECEIPT}")
    endif()
  endforeach()

  # Phase 24 lanes have their own matrix section so neither it nor the banked/F8
  # section can satisfy the other. Every named lane must be backticked in that
  # section and registered as core, consumer or host.
  set(TWX_PHASE24_MATRIX_LANES
    installed_object_probe installed_object_probe_wrong_expectation
    installed_object_probe_no_progress installed_object_probe_unsupported_stop
    installed_object_probe_wrong_sample
    installed_sdl3_object_picture installed_sdl3_object_picture_wrong_pixel
    installed_sdl3_object_picture_missing_readback
    installed_sdl3_object_picture_stale_frame
    missingno_manifest_verify missingno_admission missingno_selftest
    missingno_manifest_wrong_digest missingno_manifest_missing_file
    missingno_manifest_extra_file missingno_license_altered
    missingno_notice_missing missingno_notice_private
    missingno_screenshot_rejected missingno_selftest_wrong_verdict
    missingno_selftest_missing_image missingno_selftest_bad_digest
    missingno_selftest_no_progress missingno_selftest_unsupported_stop)
  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md"
    TWX_PHASE24_MATRIX_DOCUMENT)
  string(FIND "${TWX_PHASE24_MATRIX_DOCUMENT}"
    "## Phase 24 installed evidence and external cross-check matrix"
    TWX_PHASE24_MATRIX_START)
  if(TWX_PHASE24_MATRIX_START EQUAL -1)
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification lacks the Phase 24 matrix section")
  endif()
  string(SUBSTRING "${TWX_PHASE24_MATRIX_DOCUMENT}"
    ${TWX_PHASE24_MATRIX_START} -1 TWX_PHASE24_MATRIX_SECTION)
  string(SUBSTRING "${TWX_PHASE24_MATRIX_SECTION}" 3 -1
    TWX_PHASE24_MATRIX_TAIL)
  string(FIND "${TWX_PHASE24_MATRIX_TAIL}" "\n## " TWX_PHASE24_MATRIX_NEXT)
  if(NOT TWX_PHASE24_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_PHASE24_MATRIX_NEXT "${TWX_PHASE24_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_PHASE24_MATRIX_SECTION}" 0
      ${TWX_PHASE24_MATRIX_NEXT} TWX_PHASE24_MATRIX_SECTION)
  endif()
  file(READ "${TWX_MATRIX_REQUIRED_FILE}" TWX_PHASE24_MATRIX_INVENTORY)
  foreach(TWX_PHASE24_LANE IN LISTS TWX_PHASE24_MATRIX_LANES)
    string(FIND "${TWX_PHASE24_MATRIX_SECTION}" "`${TWX_PHASE24_LANE}`"
      TWX_PHASE24_IN_DOC)
    string(FIND "${TWX_PHASE24_MATRIX_INVENTORY}"
      "\"${TWX_PHASE24_LANE}|core\"" TWX_PHASE24_IN_CORE)
    if(TWX_PHASE24_IN_CORE EQUAL -1)
      string(FIND "${TWX_PHASE24_MATRIX_INVENTORY}"
        "\"${TWX_PHASE24_LANE}|consumer\"" TWX_PHASE24_IN_CORE)
    endif()
    string(REGEX MATCH
      "set\\(TWX_REQUIRED_HOST_TESTS[^)]*[^A-Za-z0-9_]${TWX_PHASE24_LANE}[^A-Za-z0-9_]"
      TWX_PHASE24_IN_HOST "${TWX_PHASE24_MATRIX_INVENTORY}")
    if(TWX_PHASE24_IN_HOST STREQUAL "")
      string(REGEX MATCH
        "list\\(APPEND TWX_REQUIRED_HOST_TESTS[^)]*[^A-Za-z0-9_]${TWX_PHASE24_LANE}[^A-Za-z0-9_]"
        TWX_PHASE24_IN_HOST "${TWX_PHASE24_MATRIX_INVENTORY}")
    endif()
    if(TWX_PHASE24_IN_DOC EQUAL -1)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE24_LANE} is not named in the Phase 24 matrix")
    endif()
    if(TWX_PHASE24_IN_CORE EQUAL -1 AND "${TWX_PHASE24_IN_HOST}" STREQUAL "")
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE24_LANE} is not in the required inventory")
    endif()
  endforeach()

  # Phase 26 diagnostics lanes have their own matrix section so no other
  # section can satisfy them. Every named lane must be backticked there and
  # registered as core or host in the fail-closed inventory.
  set(TWX_PHASE26_MATRIX_LANES
    diagnostics_api_layout diagnostics_first_fault
    diagnostics_wrong_stop_site diagnostics_missing_capture
    diagnostics_ring_wrap diagnostics_overflow_sequence
    diagnostics_canary_bounds diagnostics_bit_identity
    diagnostics_snapshot_isolation diagnostics_no_allocation
    installed_sdl3_first_fault)
  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md"
    TWX_PHASE26_MATRIX_DOCUMENT)
  string(FIND "${TWX_PHASE26_MATRIX_DOCUMENT}"
    "## Phase 26 first-fault diagnostics matrix"
    TWX_PHASE26_MATRIX_START)
  if(TWX_PHASE26_MATRIX_START EQUAL -1)
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification lacks the Phase 26 matrix section")
  endif()
  string(SUBSTRING "${TWX_PHASE26_MATRIX_DOCUMENT}"
    ${TWX_PHASE26_MATRIX_START} -1 TWX_PHASE26_MATRIX_SECTION)
  string(SUBSTRING "${TWX_PHASE26_MATRIX_SECTION}" 3 -1
    TWX_PHASE26_MATRIX_TAIL)
  string(FIND "${TWX_PHASE26_MATRIX_TAIL}" "\n## " TWX_PHASE26_MATRIX_NEXT)
  if(NOT TWX_PHASE26_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_PHASE26_MATRIX_NEXT "${TWX_PHASE26_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_PHASE26_MATRIX_SECTION}" 0
      ${TWX_PHASE26_MATRIX_NEXT} TWX_PHASE26_MATRIX_SECTION)
  endif()
  file(READ "${TWX_MATRIX_REQUIRED_FILE}" TWX_PHASE26_MATRIX_INVENTORY)
  foreach(TWX_PHASE26_LANE IN LISTS TWX_PHASE26_MATRIX_LANES)
    string(FIND "${TWX_PHASE26_MATRIX_SECTION}" "`${TWX_PHASE26_LANE}`"
      TWX_PHASE26_IN_DOC)
    string(FIND "${TWX_PHASE26_MATRIX_INVENTORY}"
      "\"${TWX_PHASE26_LANE}|core\"" TWX_PHASE26_IN_CORE)
    if(TWX_PHASE26_IN_CORE EQUAL -1)
      string(FIND "${TWX_PHASE26_MATRIX_INVENTORY}"
        "\"${TWX_PHASE26_LANE}|consumer\"" TWX_PHASE26_IN_CORE)
    endif()
    string(REGEX MATCH
      "set\\(TWX_REQUIRED_HOST_TESTS[^)]*[^A-Za-z0-9_]${TWX_PHASE26_LANE}[^A-Za-z0-9_]"
      TWX_PHASE26_IN_HOST "${TWX_PHASE26_MATRIX_INVENTORY}")
    if(TWX_PHASE26_IN_HOST STREQUAL "")
      string(REGEX MATCH
        "list\\(APPEND TWX_REQUIRED_HOST_TESTS[^)]*[^A-Za-z0-9_]${TWX_PHASE26_LANE}[^A-Za-z0-9_]"
        TWX_PHASE26_IN_HOST "${TWX_PHASE26_MATRIX_INVENTORY}")
    endif()
    if(TWX_PHASE26_IN_DOC EQUAL -1)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE26_LANE} is not named in the Phase 26 matrix")
    endif()
    if(TWX_PHASE26_IN_CORE EQUAL -1 AND "${TWX_PHASE26_IN_HOST}" STREQUAL "")
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE26_LANE} is not in the required inventory")
    endif()
  endforeach()

  # Phase 29 registers the remaining v0.7 lane delta: the Phase 25 owner-launch
  # host lane, the Phase 27 no-new-lane disposition, and the deterministic
  # pacing lane. The two Phase 28 wall-clock lanes stay outside the fail-closed
  # inventory under PACE-04 and are asserted absent from the manifest, never
  # from this gate file (whose own literals would self-match).
  set(TWX_PHASE29_MATRIX_LANES
    installed_sdl3_owner_launch_controls snapshot_domains installed_sdl3_pacing)
  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md"
    TWX_PHASE29_MATRIX_DOCUMENT)
  string(FIND "${TWX_PHASE29_MATRIX_DOCUMENT}"
    "## Phase 25-28 lane registration and v0.7 control matrix"
    TWX_PHASE29_MATRIX_START)
  if(TWX_PHASE29_MATRIX_START EQUAL -1)
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification lacks the Phase 25-28 lane registration and v0.7 control matrix section")
  endif()
  string(SUBSTRING "${TWX_PHASE29_MATRIX_DOCUMENT}"
    ${TWX_PHASE29_MATRIX_START} -1 TWX_PHASE29_MATRIX_SECTION)
  string(SUBSTRING "${TWX_PHASE29_MATRIX_SECTION}" 3 -1
    TWX_PHASE29_MATRIX_TAIL)
  string(FIND "${TWX_PHASE29_MATRIX_TAIL}" "\n## " TWX_PHASE29_MATRIX_NEXT)
  if(NOT TWX_PHASE29_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_PHASE29_MATRIX_NEXT "${TWX_PHASE29_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_PHASE29_MATRIX_SECTION}" 0
      ${TWX_PHASE29_MATRIX_NEXT} TWX_PHASE29_MATRIX_SECTION)
  endif()
  foreach(TWX_PHASE29_FIELD IN ITEMS "12 required" "2 excluded" "PACE-04")
    string(FIND "${TWX_PHASE29_MATRIX_SECTION}" "${TWX_PHASE29_FIELD}"
      TWX_PHASE29_FIELD_POSITION)
    if(TWX_PHASE29_FIELD_POSITION EQUAL -1)
      message(FATAL_ERROR
        "DOCUMENTATION_FIELD_MISSING: qualification Phase 29 section lacks '${TWX_PHASE29_FIELD}'")
    endif()
  endforeach()
  # Parse the manifest's CMake lists rather than searching its raw text: a
  # commented-out registration or a prose mention must not satisfy the presence
  # check, and a comment that names an excluded lane must not trip the exclusion
  # check. The manifest is included here so these are the effective lists.
  # installed_sdl3_owner_launch_controls is registered only under if(UNIX) in
  # the manifest because the copied launcher is POSIX sh. A non-UNIX host
  # correctly omits it from the effective host list, so there the document row
  # is required but the inventory entry is not.
  set(TWX_PHASE29_UNIX_ONLY_LANES installed_sdl3_owner_launch_controls)
  include("${TWX_MATRIX_REQUIRED_FILE}")
  # The documentation-only lane loads the same manifest, so the live count
  # assertion runs here too and the doc gate cannot drift from the inventory.
  twx_assert_required_counts()
  foreach(TWX_PHASE29_LANE IN LISTS TWX_PHASE29_MATRIX_LANES)
    string(FIND "${TWX_PHASE29_MATRIX_SECTION}" "`${TWX_PHASE29_LANE}`"
      TWX_PHASE29_IN_DOC)
    if(TWX_PHASE29_IN_DOC EQUAL -1)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE29_LANE} is not named in the Phase 29 matrix")
    endif()
    if(NOT UNIX AND TWX_PHASE29_LANE IN_LIST TWX_PHASE29_UNIX_ONLY_LANES)
      continue()
    endif()
    if("${TWX_PHASE29_LANE}|core" IN_LIST TWX_REQUIRED_TESTS OR
       "${TWX_PHASE29_LANE}|consumer" IN_LIST TWX_REQUIRED_TESTS OR
       TWX_PHASE29_LANE IN_LIST TWX_REQUIRED_HOST_TESTS)
      set(TWX_PHASE29_IN_INVENTORY TRUE)
    else()
      set(TWX_PHASE29_IN_INVENTORY FALSE)
    endif()
    if(NOT TWX_PHASE29_IN_INVENTORY)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE29_LANE} is not in the required inventory")
    endif()
  endforeach()
  foreach(TWX_PHASE29_EXCLUDED_LANE IN ITEMS
      opt_in_sdl3_paced_lane opt_in_sdl3_paced_starve_control)
    if("${TWX_PHASE29_EXCLUDED_LANE}|core" IN_LIST TWX_REQUIRED_TESTS OR
       "${TWX_PHASE29_EXCLUDED_LANE}|consumer" IN_LIST TWX_REQUIRED_TESTS OR
       TWX_PHASE29_EXCLUDED_LANE IN_LIST TWX_REQUIRED_HOST_TESTS)
      message(FATAL_ERROR
        "INVENTORY_EXCLUSION_VIOLATION: ${TWX_PHASE29_EXCLUDED_LANE} must stay outside the fail-closed inventory")
    endif()
    string(FIND "${TWX_PHASE29_MATRIX_SECTION}"
      "`${TWX_PHASE29_EXCLUDED_LANE}`" TWX_PHASE29_EXCLUDED_IN_DOC)
    if(TWX_PHASE29_EXCLUDED_IN_DOC EQUAL -1)
      message(FATAL_ERROR
        "DOCUMENTATION_FIELD_MISSING: ${TWX_PHASE29_EXCLUDED_LANE} exclusion is not recorded")
    endif()
  endforeach()

  # Phase 30 lanes have their own matrix section so no other section can
  # satisfy them. Every lane must be backticked there and registered either as
  # a platform-independent core lane or in the separate Linux-only libretro
  # inventory. The section must also state the exact arithmetic and that the
  # Linux lane is build and qualification evidence only.
  set(TWX_PHASE30_MATRIX_LANES
    libretro_api_contract
    libretro_api_contract_missing_export
    libretro_api_contract_extra_export
    libretro_api_contract_forbidden_needed
    libretro_api_contract_forbidden_dynamic_entry
    libretro_api_contract_wrong_class
    libretro_api_contract_wrong_machine
    libretro_api_contract_glibc_too_new
    libretro_dlopen_lifecycle
    libretro_dlopen_lifecycle_wrong_expectation
    libretro_mapper_options
    libretro_mapper_options_auto_present
    libretro_mapper_options_accepted_wrong_size
    libretro_mapper_options_applied_live_change
    libretro_include_guard
    libretro_include_guard_forbidden_include
    libretro_include_guard_baseline_drift
    libretro_include_guard_baseline_missing_file
    libretro_inventory)
  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md"
    TWX_PHASE30_MATRIX_DOCUMENT)
  string(FIND "${TWX_PHASE30_MATRIX_DOCUMENT}"
    "## Phase 30 libretro build lane and control matrix"
    TWX_PHASE30_MATRIX_START)
  if(TWX_PHASE30_MATRIX_START EQUAL -1)
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification lacks the Phase 30 matrix section")
  endif()
  string(SUBSTRING "${TWX_PHASE30_MATRIX_DOCUMENT}"
    ${TWX_PHASE30_MATRIX_START} -1 TWX_PHASE30_MATRIX_SECTION)
  string(SUBSTRING "${TWX_PHASE30_MATRIX_SECTION}" 3 -1
    TWX_PHASE30_MATRIX_TAIL)
  string(FIND "${TWX_PHASE30_MATRIX_TAIL}" "\n## " TWX_PHASE30_MATRIX_NEXT)
  if(NOT TWX_PHASE30_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_PHASE30_MATRIX_NEXT "${TWX_PHASE30_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_PHASE30_MATRIX_SECTION}" 0
      ${TWX_PHASE30_MATRIX_NEXT} TWX_PHASE30_MATRIX_SECTION)
  endif()
  foreach(TWX_PHASE30_LANE IN LISTS TWX_PHASE30_MATRIX_LANES)
    string(FIND "${TWX_PHASE30_MATRIX_SECTION}" "`${TWX_PHASE30_LANE}`"
      TWX_PHASE30_IN_DOC)
    if(TWX_PHASE30_IN_DOC EQUAL -1)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE30_LANE} is not named in the Phase 30 matrix")
    endif()
    if("${TWX_PHASE30_LANE}|core" IN_LIST TWX_REQUIRED_TESTS OR
       TWX_PHASE30_LANE IN_LIST TWX_REQUIRED_LIBRETRO_TESTS OR
       TWX_PHASE30_LANE IN_LIST TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS)
      set(TWX_PHASE30_IN_INVENTORY TRUE)
    else()
      set(TWX_PHASE30_IN_INVENTORY FALSE)
    endif()
    if(NOT TWX_PHASE30_IN_INVENTORY)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE30_LANE} is not in the required inventory")
    endif()
  endforeach()
  foreach(TWX_PHASE30_FIELD IN ITEMS
      "19 Phase 30 lanes"
      "fourteen Linux-only"
      "186 required core lanes"
      "never performance evidence")
    string(FIND "${TWX_PHASE30_MATRIX_SECTION}" "${TWX_PHASE30_FIELD}"
      TWX_PHASE30_FIELD_POSITION)
    if(TWX_PHASE30_FIELD_POSITION EQUAL -1)
      message(FATAL_ERROR
        "DOCUMENTATION_FIELD_MISSING: qualification Phase 30 section lacks '${TWX_PHASE30_FIELD}'")
    endif()
  endforeach()

  # Phase 31 lanes have their own matrix section so no other section can
  # satisfy them. Every lane must be backticked there and registered in the
  # separate Linux-only libretro inventory. The section must also state the
  # exact arithmetic, the no-pacing proof and that the Linux lane is build and
  # qualification evidence only.
  set(TWX_PHASE31_MATRIX_LANES
    libretro_video_frame
    libretro_video_frame_partial
    libretro_video_frame_two_frames
    libretro_video_frame_wrong_hash
    libretro_video_rgb565
    libretro_video_rgb565_wrong_truncation
    libretro_video_fallback
    libretro_video_fallback_unbounded)
  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md"
    TWX_PHASE31_MATRIX_DOCUMENT)
  string(FIND "${TWX_PHASE31_MATRIX_DOCUMENT}"
    "## Phase 31 video frame and bounded retro_run matrix"
    TWX_PHASE31_MATRIX_START)
  if(TWX_PHASE31_MATRIX_START EQUAL -1)
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification lacks the Phase 31 matrix section")
  endif()
  string(SUBSTRING "${TWX_PHASE31_MATRIX_DOCUMENT}"
    ${TWX_PHASE31_MATRIX_START} -1 TWX_PHASE31_MATRIX_SECTION)
  string(SUBSTRING "${TWX_PHASE31_MATRIX_SECTION}" 3 -1
    TWX_PHASE31_MATRIX_TAIL)
  string(FIND "${TWX_PHASE31_MATRIX_TAIL}" "\n## " TWX_PHASE31_MATRIX_NEXT)
  if(NOT TWX_PHASE31_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_PHASE31_MATRIX_NEXT "${TWX_PHASE31_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_PHASE31_MATRIX_SECTION}" 0
      ${TWX_PHASE31_MATRIX_NEXT} TWX_PHASE31_MATRIX_SECTION)
  endif()
  foreach(TWX_PHASE31_LANE IN LISTS TWX_PHASE31_MATRIX_LANES)
    string(FIND "${TWX_PHASE31_MATRIX_SECTION}" "`${TWX_PHASE31_LANE}`"
      TWX_PHASE31_IN_DOC)
    if(TWX_PHASE31_IN_DOC EQUAL -1)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE31_LANE} is not named in the Phase 31 matrix")
    endif()
    if(TWX_PHASE31_LANE IN_LIST TWX_REQUIRED_LIBRETRO_TESTS OR
       TWX_PHASE31_LANE IN_LIST TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS)
      set(TWX_PHASE31_IN_INVENTORY TRUE)
    else()
      set(TWX_PHASE31_IN_INVENTORY FALSE)
    endif()
    if(NOT TWX_PHASE31_IN_INVENTORY)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE31_LANE} is not in the required inventory")
    endif()
  endforeach()
  foreach(TWX_PHASE31_FIELD IN ITEMS
      "8 Phase 31 lanes"
      "186 required core lanes"
      "never performance evidence"
      "LIBRETRO_NO_PACING_PASS: files="
      "LIBRETRO_NO_PACING_CONTROL_PASS")
    string(FIND "${TWX_PHASE31_MATRIX_SECTION}" "${TWX_PHASE31_FIELD}"
      TWX_PHASE31_FIELD_POSITION)
    if(TWX_PHASE31_FIELD_POSITION EQUAL -1)
      message(FATAL_ERROR
        "DOCUMENTATION_FIELD_MISSING: qualification Phase 31 section lacks '${TWX_PHASE31_FIELD}'")
    endif()
  endforeach()

  # Phase 32 lanes have their own matrix section so no other section can
  # satisfy them. Every lane must be backticked there and registered in the
  # separate Linux-only libretro inventory. The section must also state the
  # exact lane count, the unchanged 186 core lanes, the 801.031314 arithmetic,
  # the files=6 no-pacing proof and that the Linux lane is build and
  # qualification evidence only.
  set(TWX_PHASE32_MATRIX_LANES
    libretro_audio_frame
    libretro_audio_frame_duplicated_swap
    libretro_audio_frame_wrong_scale
    libretro_audio_frame_dropped_sample
    libretro_audio_frame_duplicated_sample
    libretro_audio_frame_state_reset
    libretro_audio_lifecycle
    libretro_audio_lifecycle_missing_stop_silence
    libretro_audio_lifecycle_audio_after_stop
    libretro_audio_lifecycle_null_callback)
  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md"
    TWX_PHASE32_MATRIX_DOCUMENT)
  string(FIND "${TWX_PHASE32_MATRIX_DOCUMENT}"
    "## Phase 32 48 kHz stereo audio matrix"
    TWX_PHASE32_MATRIX_START)
  if(TWX_PHASE32_MATRIX_START EQUAL -1)
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification lacks the Phase 32 matrix section")
  endif()
  string(SUBSTRING "${TWX_PHASE32_MATRIX_DOCUMENT}"
    ${TWX_PHASE32_MATRIX_START} -1 TWX_PHASE32_MATRIX_SECTION)
  string(SUBSTRING "${TWX_PHASE32_MATRIX_SECTION}" 3 -1
    TWX_PHASE32_MATRIX_TAIL)
  string(FIND "${TWX_PHASE32_MATRIX_TAIL}" "\n## " TWX_PHASE32_MATRIX_NEXT)
  if(NOT TWX_PHASE32_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_PHASE32_MATRIX_NEXT "${TWX_PHASE32_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_PHASE32_MATRIX_SECTION}" 0
      ${TWX_PHASE32_MATRIX_NEXT} TWX_PHASE32_MATRIX_SECTION)
  endif()
  foreach(TWX_PHASE32_LANE IN LISTS TWX_PHASE32_MATRIX_LANES)
    string(FIND "${TWX_PHASE32_MATRIX_SECTION}" "`${TWX_PHASE32_LANE}`"
      TWX_PHASE32_IN_DOC)
    if(TWX_PHASE32_IN_DOC EQUAL -1)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE32_LANE} is not named in the Phase 32 matrix")
    endif()
    if(TWX_PHASE32_LANE IN_LIST TWX_REQUIRED_LIBRETRO_TESTS OR
       TWX_PHASE32_LANE IN_LIST TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS)
      set(TWX_PHASE32_IN_INVENTORY TRUE)
    else()
      set(TWX_PHASE32_IN_INVENTORY FALSE)
    endif()
    if(NOT TWX_PHASE32_IN_INVENTORY)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE32_LANE} is not in the required inventory")
    endif()
  endforeach()
  foreach(TWX_PHASE32_FIELD IN ITEMS
      "10 Phase 32 lanes"
      "186 required core lanes"
      "never performance evidence"
      "LIBRETRO_NO_PACING_PASS: files=6"
      "LIBRETRO_NO_PACING_CONTROL_PASS"
      "801")
    string(FIND "${TWX_PHASE32_MATRIX_SECTION}" "${TWX_PHASE32_FIELD}"
      TWX_PHASE32_FIELD_POSITION)
    if(TWX_PHASE32_FIELD_POSITION EQUAL -1)
      message(FATAL_ERROR
        "DOCUMENTATION_FIELD_MISSING: qualification Phase 32 section lacks '${TWX_PHASE32_FIELD}'")
    endif()
  endforeach()

  # Phase 33 lanes have their own matrix section so no other section can
  # satisfy them. Every lane must be backticked there and registered in the
  # separate Linux-only libretro inventory. The section must also state the
  # exact lane count, the unchanged 186 core lanes, the seven-control packed
  # code, the files=6 no-pacing proof and that the Linux lane is build and
  # qualification evidence only.
  set(TWX_PHASE33_MATRIX_LANES
    libretro_input_contract
    libretro_input_contract_swapped_reset_select
    libretro_input_contract_extra_descriptor
    libretro_input_contract_missing_descriptor
    libretro_input_contract_polled_twice
    libretro_input_contract_mid_frame_change
    libretro_input_contract_missing_callbacks
    libretro_input_contract_none_device
    libretro_input_reset
    libretro_input_reset_start_reboots)
  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md"
    TWX_PHASE33_MATRIX_DOCUMENT)
  string(FIND "${TWX_PHASE33_MATRIX_DOCUMENT}"
    "## Phase 33 RetroPad input matrix"
    TWX_PHASE33_MATRIX_START)
  if(TWX_PHASE33_MATRIX_START EQUAL -1)
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification lacks the Phase 33 matrix section")
  endif()
  string(SUBSTRING "${TWX_PHASE33_MATRIX_DOCUMENT}"
    ${TWX_PHASE33_MATRIX_START} -1 TWX_PHASE33_MATRIX_SECTION)
  string(SUBSTRING "${TWX_PHASE33_MATRIX_SECTION}" 3 -1
    TWX_PHASE33_MATRIX_TAIL)
  string(FIND "${TWX_PHASE33_MATRIX_TAIL}" "\n## " TWX_PHASE33_MATRIX_NEXT)
  if(NOT TWX_PHASE33_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_PHASE33_MATRIX_NEXT "${TWX_PHASE33_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_PHASE33_MATRIX_SECTION}" 0
      ${TWX_PHASE33_MATRIX_NEXT} TWX_PHASE33_MATRIX_SECTION)
  endif()
  foreach(TWX_PHASE33_LANE IN LISTS TWX_PHASE33_MATRIX_LANES)
    string(FIND "${TWX_PHASE33_MATRIX_SECTION}" "`${TWX_PHASE33_LANE}`"
      TWX_PHASE33_IN_DOC)
    if(TWX_PHASE33_IN_DOC EQUAL -1)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE33_LANE} is not named in the Phase 33 matrix")
    endif()
    if(TWX_PHASE33_LANE IN_LIST TWX_REQUIRED_LIBRETRO_TESTS OR
       TWX_PHASE33_LANE IN_LIST TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS)
      set(TWX_PHASE33_IN_INVENTORY TRUE)
    else()
      set(TWX_PHASE33_IN_INVENTORY FALSE)
    endif()
    if(NOT TWX_PHASE33_IN_INVENTORY)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE33_LANE} is not in the required inventory")
    endif()
  endforeach()
  foreach(TWX_PHASE33_FIELD IN ITEMS
      "10 Phase 33 lanes"
      "186 required core lanes"
      "never performance evidence"
      "LIBRETRO_NO_PACING_PASS: files=6"
      "LIBRETRO_NO_PACING_CONTROL_PASS"
      "0x3F")
    string(FIND "${TWX_PHASE33_MATRIX_SECTION}" "${TWX_PHASE33_FIELD}"
      TWX_PHASE33_FIELD_POSITION)
    if(TWX_PHASE33_FIELD_POSITION EQUAL -1)
      message(FATAL_ERROR
        "DOCUMENTATION_FIELD_MISSING: qualification Phase 33 section lacks '${TWX_PHASE33_FIELD}'")
    endif()
  endforeach()

  # Phase 34 lanes have their own matrix section so no other section can satisfy
  # them. Every lane must be backticked there and registered in the separate
  # Linux-only libretro inventory. The section must also state the exact lane
  # count, the paired release/sanitized counts at inventory 49, the unchanged 186
  # core lanes, the files=6 no-pacing proof and that the Linux lane is build and
  # qualification evidence only.
  set(TWX_PHASE34_MATRIX_LANES
    libretro_beacon_f6_route
    libretro_beacon_f4_route
    libretro_beacon_wrong_mapper_f6
    libretro_beacon_wrong_mapper_f4
    libretro_beacon_missing_image
    libretro_beacon_bad_input_mapping_f6
    libretro_beacon_bad_input_mapping_f4)
  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md"
    TWX_PHASE34_MATRIX_DOCUMENT)
  string(FIND "${TWX_PHASE34_MATRIX_DOCUMENT}"
    "## Phase 34 headless Beacon Relay route matrix"
    TWX_PHASE34_MATRIX_START)
  if(TWX_PHASE34_MATRIX_START EQUAL -1)
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification lacks the Phase 34 matrix section")
  endif()
  string(SUBSTRING "${TWX_PHASE34_MATRIX_DOCUMENT}"
    ${TWX_PHASE34_MATRIX_START} -1 TWX_PHASE34_MATRIX_SECTION)
  string(SUBSTRING "${TWX_PHASE34_MATRIX_SECTION}" 3 -1
    TWX_PHASE34_MATRIX_TAIL)
  string(FIND "${TWX_PHASE34_MATRIX_TAIL}" "\n## " TWX_PHASE34_MATRIX_NEXT)
  if(NOT TWX_PHASE34_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_PHASE34_MATRIX_NEXT "${TWX_PHASE34_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_PHASE34_MATRIX_SECTION}" 0
      ${TWX_PHASE34_MATRIX_NEXT} TWX_PHASE34_MATRIX_SECTION)
  endif()
  foreach(TWX_PHASE34_LANE IN LISTS TWX_PHASE34_MATRIX_LANES)
    string(FIND "${TWX_PHASE34_MATRIX_SECTION}" "`${TWX_PHASE34_LANE}`"
      TWX_PHASE34_IN_DOC)
    if(TWX_PHASE34_IN_DOC EQUAL -1)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE34_LANE} is not named in the Phase 34 matrix")
    endif()
    if(TWX_PHASE34_LANE IN_LIST TWX_REQUIRED_LIBRETRO_TESTS OR
       TWX_PHASE34_LANE IN_LIST TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS)
      set(TWX_PHASE34_IN_INVENTORY TRUE)
    else()
      set(TWX_PHASE34_IN_INVENTORY FALSE)
    endif()
    if(NOT TWX_PHASE34_IN_INVENTORY)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE34_LANE} is not in the required inventory")
    endif()
  endforeach()
  # The documented counts are load-bearing evidence, so assert them against the
  # actual list lengths. A later lane addition/removal or stale arithmetic in the
  # document then fails closed here instead of drifting silently.
  list(LENGTH TWX_PHASE34_MATRIX_LANES TWX_PHASE34_LANE_COUNT)
  if(NOT TWX_PHASE34_LANE_COUNT EQUAL 7)
    message(FATAL_ERROR
      "INVENTORY_MATRIX_MISSING: Phase 34 lane list has ${TWX_PHASE34_LANE_COUNT}, expected 7")
  endif()
  list(LENGTH TWX_REQUIRED_LIBRETRO_TESTS TWX_REQUIRED_LIBRETRO_COUNT)
  # Phase 35 added 25 lanes (nine core-info, nine packaging, seven
  # release-workflow), raising the inventory from 49 to 74. Phase 36 adds seven
  # triage lanes, raising it to 81. Phase 39 adds the combined SDL3/libretro
  # audio parity lane and its wrong-sample control, raising it to 83. Phase 40
  # adds 16 lanes (four savestate, two core-info controls, three latency, three
  # run-ahead depth and four run-ahead controls), raising it to 99. Phase 41
  # adds two lanes (the title control-12 proof and the triage content-byte
  # control), raising it to 101. Phase 42 adds three lanes (the palette option
  # lane and its pal-value and machine-changed controls), raising it to 104.
  # The savestate PCM-vacuity control is now a required lane, raising it to 105.
  # Phase 43 adds the two zero-allocation lanes (the in-process retro_run lane
  # and its injection control), raising it to 107, plus the no-op-replay
  # progress control, raising it to 108. Phase 53 adds the two legacy-extent
  # savestate lanes, raising it to 114. Phase 59 adds the two PAL audio parity
  # lanes (the direct-adapter lane and its wrong-sample control), raising it to
  # 116. Phase 60 adds the region-option lane and the PAL stop-silence control,
  # raising it to 118, then the wrong-fps, post-load-change and auto region
  # controls, raising it to 121. Phase 67.1 adds the restore continuity lane,
  # raising it to 122, then the changed board-state lane and its
  # skipped-restore control, raising it to 124.
  # The Phase 34 section keeps its historical
  # 49-lane statement; the live count is asserted here and again by the Phase
  # 35, Phase 36 and Phase 41 blocks.
  if(NOT TWX_REQUIRED_LIBRETRO_COUNT EQUAL 124)
    message(FATAL_ERROR
      "INVENTORY_MATRIX_MISSING: required libretro inventory has ${TWX_REQUIRED_LIBRETRO_COUNT}, expected 124")
  endif()
  foreach(TWX_PHASE34_FIELD IN ITEMS
      "7 Phase 34 lanes"
      "49 required libretro lanes"
      "186 required core lanes"
      "LIBRETRO_NO_PACING_PASS: files=6"
      "never performance evidence"
      "49"
      "75")
    string(FIND "${TWX_PHASE34_MATRIX_SECTION}" "${TWX_PHASE34_FIELD}"
      TWX_PHASE34_FIELD_POSITION)
    if(TWX_PHASE34_FIELD_POSITION EQUAL -1)
      message(FATAL_ERROR
        "DOCUMENTATION_FIELD_MISSING: qualification Phase 34 section lacks '${TWX_PHASE34_FIELD}'")
    endif()
  endforeach()

  # Phase 35 lanes have their own matrix section so no other section can satisfy
  # them. Every lane must be backticked there and registered in the separate
  # Linux-only libretro inventory. The section must also state the exact lane
  # count, the raised 73-lane inventory, the unchanged 186 core and 131
  # installed consumer/host lanes, the release identity and the three positive
  # markers. The count assertions are load-bearing evidence: a later lane
  # addition/removal or stale arithmetic fails closed here.
  set(TWX_PHASE35_MATRIX_LANES
    libretro_core_info_contract
    libretro_core_info_contract_wrong_basename
    libretro_core_info_contract_missing_field
    libretro_core_info_contract_wrong_license
    libretro_core_info_contract_wrong_core_options_version
    libretro_core_info_contract_wrong_savestate
    libretro_core_info_contract_duplicate_key
    libretro_core_info_contract_unquoted_value
    libretro_core_info_contract_adapter_drift
    libretro_packaging_contract
    libretro_packaging_contract_missing_version
    libretro_packaging_contract_missing_commit
    libretro_packaging_contract_bad_epoch
    libretro_packaging_contract_bad_commit
    libretro_packaging_contract_bad_version
    libretro_packaging_contract_changed_epoch
    libretro_packaging_contract_tampered_member
    libretro_packaging_contract_extra_member
    libretro_release_workflow
    libretro_release_workflow_two_publishers
    libretro_release_workflow_missing_needs
    libretro_release_workflow_missing_tag_guard
    libretro_release_workflow_missing_concurrency
    libretro_release_workflow_missing_file_tool
    libretro_release_workflow_missing_package_step)
  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md"
    TWX_PHASE35_MATRIX_DOCUMENT)
  string(FIND "${TWX_PHASE35_MATRIX_DOCUMENT}"
    "## Phase 35 packaging and prerelease publication matrix"
    TWX_PHASE35_MATRIX_START)
  if(TWX_PHASE35_MATRIX_START EQUAL -1)
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification lacks the Phase 35 matrix section")
  endif()
  string(SUBSTRING "${TWX_PHASE35_MATRIX_DOCUMENT}"
    ${TWX_PHASE35_MATRIX_START} -1 TWX_PHASE35_MATRIX_SECTION)
  string(SUBSTRING "${TWX_PHASE35_MATRIX_SECTION}" 3 -1
    TWX_PHASE35_MATRIX_TAIL)
  string(FIND "${TWX_PHASE35_MATRIX_TAIL}" "\n## " TWX_PHASE35_MATRIX_NEXT)
  if(NOT TWX_PHASE35_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_PHASE35_MATRIX_NEXT "${TWX_PHASE35_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_PHASE35_MATRIX_SECTION}" 0
      ${TWX_PHASE35_MATRIX_NEXT} TWX_PHASE35_MATRIX_SECTION)
  endif()
  foreach(TWX_PHASE35_LANE IN LISTS TWX_PHASE35_MATRIX_LANES)
    string(FIND "${TWX_PHASE35_MATRIX_SECTION}" "`${TWX_PHASE35_LANE}`"
      TWX_PHASE35_IN_DOC)
    if(TWX_PHASE35_IN_DOC EQUAL -1)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE35_LANE} is not named in the Phase 35 matrix")
    endif()
    if(TWX_PHASE35_LANE IN_LIST TWX_REQUIRED_LIBRETRO_TESTS OR
       TWX_PHASE35_LANE IN_LIST TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS)
      set(TWX_PHASE35_IN_INVENTORY TRUE)
    else()
      set(TWX_PHASE35_IN_INVENTORY FALSE)
    endif()
    if(NOT TWX_PHASE35_IN_INVENTORY)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE35_LANE} is not in the required inventory")
    endif()
  endforeach()
  list(LENGTH TWX_PHASE35_MATRIX_LANES TWX_PHASE35_LANE_COUNT)
  if(NOT TWX_PHASE35_LANE_COUNT EQUAL 25)
    message(FATAL_ERROR
      "INVENTORY_MATRIX_MISSING: Phase 35 lane list has ${TWX_PHASE35_LANE_COUNT}, expected 25")
  endif()
  list(LENGTH TWX_REQUIRED_LIBRETRO_TESTS TWX_REQUIRED_LIBRETRO_COUNT)
  if(NOT TWX_REQUIRED_LIBRETRO_COUNT EQUAL 124)
    message(FATAL_ERROR
      "INVENTORY_MATRIX_MISSING: required libretro inventory has ${TWX_REQUIRED_LIBRETRO_COUNT}, expected 124")
  endif()
  foreach(TWX_PHASE35_FIELD IN ITEMS
      "25 Phase 35 lanes"
      "74 required libretro lanes"
      "186 required core lanes"
      "131 installed consumer and host lanes"
      "never performance evidence"
      "v0.8.0-preview.1"
      "twx_libretro.info"
      "SHA256SUMS"
      "ES-DE-COMMAND.txt"
      "Apache-2.0"
      "LIBRETRO_INFO_PASS"
      "LIBRETRO_PACKAGING_PASS"
      "LIBRETRO_RELEASE_WORKFLOW_PASS")
    string(FIND "${TWX_PHASE35_MATRIX_SECTION}" "${TWX_PHASE35_FIELD}"
      TWX_PHASE35_FIELD_POSITION)
    if(TWX_PHASE35_FIELD_POSITION EQUAL -1)
      message(FATAL_ERROR
        "DOCUMENTATION_FIELD_MISSING: qualification Phase 35 section lacks '${TWX_PHASE35_FIELD}'")
    endif()
  endforeach()

  # Phase 36 triage lanes have their own matrix section so no other section can
  # satisfy them. Every lane must be backticked there and registered in the
  # separate Linux-only libretro inventory. The section must also state the exact
  # lane count, the raised 81-lane inventory, the unchanged 186 core and 131
  # installed consumer/host lanes, the measured pacing literals, the three
  # evidence classes and that the Linux lane is build and qualification evidence
  # only. The count assertions are load-bearing evidence: a later lane
  # addition/removal or stale arithmetic fails closed here.
  set(TWX_PHASE36_MATRIX_LANES
    libretro_triage_contract
    libretro_triage_contract_missing_field
    libretro_triage_contract_private_path
    libretro_triage_contract_wrong_mapper
    libretro_triage_contract_missing_evidence_class
    libretro_triage_contract_missing_citation
    libretro_triage_contract_stale_pacing)
  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md"
    TWX_PHASE36_MATRIX_DOCUMENT)
  string(FIND "${TWX_PHASE36_MATRIX_DOCUMENT}"
    "## Phase 36 deck repro triage matrix"
    TWX_PHASE36_MATRIX_START)
  if(TWX_PHASE36_MATRIX_START EQUAL -1)
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification lacks the Phase 36 matrix section")
  endif()
  string(SUBSTRING "${TWX_PHASE36_MATRIX_DOCUMENT}"
    ${TWX_PHASE36_MATRIX_START} -1 TWX_PHASE36_MATRIX_SECTION)
  string(SUBSTRING "${TWX_PHASE36_MATRIX_SECTION}" 3 -1
    TWX_PHASE36_MATRIX_TAIL)
  string(FIND "${TWX_PHASE36_MATRIX_TAIL}" "\n## " TWX_PHASE36_MATRIX_NEXT)
  if(NOT TWX_PHASE36_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_PHASE36_MATRIX_NEXT "${TWX_PHASE36_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_PHASE36_MATRIX_SECTION}" 0
      ${TWX_PHASE36_MATRIX_NEXT} TWX_PHASE36_MATRIX_SECTION)
  endif()
  foreach(TWX_PHASE36_LANE IN LISTS TWX_PHASE36_MATRIX_LANES)
    string(FIND "${TWX_PHASE36_MATRIX_SECTION}" "`${TWX_PHASE36_LANE}`"
      TWX_PHASE36_IN_DOC)
    if(TWX_PHASE36_IN_DOC EQUAL -1)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE36_LANE} is not named in the Phase 36 matrix")
    endif()
    if(TWX_PHASE36_LANE IN_LIST TWX_REQUIRED_LIBRETRO_TESTS OR
       TWX_PHASE36_LANE IN_LIST TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS)
      set(TWX_PHASE36_IN_INVENTORY TRUE)
    else()
      set(TWX_PHASE36_IN_INVENTORY FALSE)
    endif()
    if(NOT TWX_PHASE36_IN_INVENTORY)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE36_LANE} is not in the required inventory")
    endif()
  endforeach()
  list(LENGTH TWX_PHASE36_MATRIX_LANES TWX_PHASE36_LANE_COUNT)
  if(NOT TWX_PHASE36_LANE_COUNT EQUAL 7)
    message(FATAL_ERROR
      "INVENTORY_MATRIX_MISSING: Phase 36 lane list has ${TWX_PHASE36_LANE_COUNT}, expected 7")
  endif()
  list(LENGTH TWX_REQUIRED_LIBRETRO_TESTS TWX_REQUIRED_LIBRETRO_COUNT)
  if(NOT TWX_REQUIRED_LIBRETRO_COUNT EQUAL 124)
    message(FATAL_ERROR
      "INVENTORY_MATRIX_MISSING: required libretro inventory has ${TWX_REQUIRED_LIBRETRO_COUNT}, expected 124")
  endif()
  foreach(TWX_PHASE36_FIELD IN ITEMS
      "7 Phase 36 lanes"
      "81 required libretro lanes"
      "186 required core lanes"
      "131 installed consumer and host lanes"
      "59.922743"
      "801.031314"
      "768"
      "824"
      "owner-observed"
      "measured"
      "derived"
      "never performance evidence")
    string(FIND "${TWX_PHASE36_MATRIX_SECTION}" "${TWX_PHASE36_FIELD}"
      TWX_PHASE36_FIELD_POSITION)
    if(TWX_PHASE36_FIELD_POSITION EQUAL -1)
      message(FATAL_ERROR
        "DOCUMENTATION_FIELD_MISSING: qualification Phase 36 section lacks '${TWX_PHASE36_FIELD}'")
    endif()
  endforeach()

  # Phase 41 playable-title unblocks lanes have their own matrix section so no
  # other section can satisfy them. Every lane must be backticked there and
  # registered in the fail-closed inventory. The section must also state the
  # current 201/131/101 inventory, so a stale count fails closed here.
  set(TWX_PHASE41_MATRIX_LANES
    title_pc_trace
    title_silent_loop_classifier
    title_replay_manifest
    libretro_title_control_12
    libretro_triage_contract_content_byte)
  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md"
    TWX_PHASE41_MATRIX_DOCUMENT)
  string(FIND "${TWX_PHASE41_MATRIX_DOCUMENT}"
    "## Phase 41 playable-title unblocks matrix"
    TWX_PHASE41_MATRIX_START)
  if(TWX_PHASE41_MATRIX_START EQUAL -1)
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification lacks the Phase 41 matrix section")
  endif()
  string(SUBSTRING "${TWX_PHASE41_MATRIX_DOCUMENT}"
    ${TWX_PHASE41_MATRIX_START} -1 TWX_PHASE41_MATRIX_SECTION)
  string(SUBSTRING "${TWX_PHASE41_MATRIX_SECTION}" 3 -1
    TWX_PHASE41_MATRIX_TAIL)
  string(FIND "${TWX_PHASE41_MATRIX_TAIL}" "\n## " TWX_PHASE41_MATRIX_NEXT)
  if(NOT TWX_PHASE41_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_PHASE41_MATRIX_NEXT "${TWX_PHASE41_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_PHASE41_MATRIX_SECTION}" 0
      ${TWX_PHASE41_MATRIX_NEXT} TWX_PHASE41_MATRIX_SECTION)
  endif()
  foreach(TWX_PHASE41_LANE IN LISTS TWX_PHASE41_MATRIX_LANES)
    string(FIND "${TWX_PHASE41_MATRIX_SECTION}" "`${TWX_PHASE41_LANE}`"
      TWX_PHASE41_IN_DOC)
    if(TWX_PHASE41_IN_DOC EQUAL -1)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE41_LANE} is not named in the Phase 41 matrix")
    endif()
    if("${TWX_PHASE41_LANE}|core" IN_LIST TWX_REQUIRED_TESTS OR
       TWX_PHASE41_LANE IN_LIST TWX_REQUIRED_LIBRETRO_TESTS)
      set(TWX_PHASE41_IN_INVENTORY TRUE)
    else()
      set(TWX_PHASE41_IN_INVENTORY FALSE)
    endif()
    if(NOT TWX_PHASE41_IN_INVENTORY)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE41_LANE} is not in the required inventory")
    endif()
  endforeach()
  list(LENGTH TWX_PHASE41_MATRIX_LANES TWX_PHASE41_LANE_COUNT)
  if(NOT TWX_PHASE41_LANE_COUNT EQUAL 5)
    message(FATAL_ERROR
      "INVENTORY_MATRIX_MISSING: Phase 41 lane list has ${TWX_PHASE41_LANE_COUNT}, expected 5")
  endif()
  foreach(TWX_PHASE41_FIELD IN ITEMS
      "201 required core lanes"
      "131 installed consumer and host lanes"
      "101 required libretro lanes")
    string(FIND "${TWX_PHASE41_MATRIX_SECTION}" "${TWX_PHASE41_FIELD}"
      TWX_PHASE41_FIELD_POSITION)
    if(TWX_PHASE41_FIELD_POSITION EQUAL -1)
      message(FATAL_ERROR
        "DOCUMENTATION_FIELD_MISSING: qualification Phase 41 section lacks '${TWX_PHASE41_FIELD}'")
    endif()
  endforeach()

  # Phase 42 video presentation lanes have their own matrix section so no other
  # section can satisfy them. Every lane must be backticked there and registered
  # in one of the three fail-closed inventories: the core/consumer list, the host
  # list or the Linux-only libretro list. The section must also state the current
  # 229/136/112 required inventory, so a stale count fails closed here.
  set(TWX_PHASE42_MATRIX_LANES
    palette_doc_check
    palette_doc_drift_entry
    palette_doc_drift_count
    palette_doc_drift_rgb
    installed_sdl3_palette
    installed_sdl3_palette_drift
    installed_sdl3_palette_native_index
    installed_sdl3_palette_machine_unchanged
    libretro_palette_option
    libretro_palette_option_pal_value
    libretro_palette_option_machine_changed)
  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md"
    TWX_PHASE42_MATRIX_DOCUMENT)
  string(FIND "${TWX_PHASE42_MATRIX_DOCUMENT}"
    "## Phase 42 video presentation matrix"
    TWX_PHASE42_MATRIX_START)
  if(TWX_PHASE42_MATRIX_START EQUAL -1)
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification lacks the Phase 42 matrix section")
  endif()
  string(SUBSTRING "${TWX_PHASE42_MATRIX_DOCUMENT}"
    ${TWX_PHASE42_MATRIX_START} -1 TWX_PHASE42_MATRIX_SECTION)
  string(SUBSTRING "${TWX_PHASE42_MATRIX_SECTION}" 3 -1
    TWX_PHASE42_MATRIX_TAIL)
  string(FIND "${TWX_PHASE42_MATRIX_TAIL}" "\n## " TWX_PHASE42_MATRIX_NEXT)
  if(NOT TWX_PHASE42_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_PHASE42_MATRIX_NEXT "${TWX_PHASE42_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_PHASE42_MATRIX_SECTION}" 0
      ${TWX_PHASE42_MATRIX_NEXT} TWX_PHASE42_MATRIX_SECTION)
  endif()
  foreach(TWX_PHASE42_LANE IN LISTS TWX_PHASE42_MATRIX_LANES)
    string(FIND "${TWX_PHASE42_MATRIX_SECTION}" "`${TWX_PHASE42_LANE}`"
      TWX_PHASE42_IN_DOC)
    if(TWX_PHASE42_IN_DOC EQUAL -1)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE42_LANE} is not named in the Phase 42 matrix")
    endif()
    if("${TWX_PHASE42_LANE}|core" IN_LIST TWX_REQUIRED_TESTS OR
       TWX_PHASE42_LANE IN_LIST TWX_REQUIRED_HOST_TESTS OR
       TWX_PHASE42_LANE IN_LIST TWX_REQUIRED_LIBRETRO_TESTS)
      set(TWX_PHASE42_IN_INVENTORY TRUE)
    else()
      set(TWX_PHASE42_IN_INVENTORY FALSE)
    endif()
    if(NOT TWX_PHASE42_IN_INVENTORY)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE42_LANE} is not in the required inventory")
    endif()
  endforeach()
  list(LENGTH TWX_PHASE42_MATRIX_LANES TWX_PHASE42_LANE_COUNT)
  if(NOT TWX_PHASE42_LANE_COUNT EQUAL 11)
    message(FATAL_ERROR
      "INVENTORY_MATRIX_MISSING: Phase 42 lane list has ${TWX_PHASE42_LANE_COUNT}, expected 11")
  endif()
  foreach(TWX_PHASE42_FIELD IN ITEMS
      "274 required core lanes"
      "144 installed consumer and host lanes"
      "124 required libretro lanes")
    string(FIND "${TWX_PHASE42_MATRIX_SECTION}" "${TWX_PHASE42_FIELD}"
      TWX_PHASE42_FIELD_POSITION)
    if(TWX_PHASE42_FIELD_POSITION EQUAL -1)
      message(FATAL_ERROR
        "DOCUMENTATION_FIELD_MISSING: qualification Phase 42 section lacks '${TWX_PHASE42_FIELD}'")
    endif()
  endforeach()

  # Phase 43 determinism, work and pacing lanes have their own matrix section so
  # no other section can satisfy them. Every lane must be backticked there and
  # registered in exactly one of the three fail-closed inventories. The section
  # must also state the current 230/137/114 required inventory, so a stale count
  # fails closed here.
  set(TWX_PHASE43_MATRIX_LANES
    determinism_lint
    determinism_lint_host_symbol
    determinism_lint_writable_global
    determinism_lint_floating_point
    determinism_lint_symbols
    determinism_lint_refusals
    zero_allocation_advance
    zero_allocation_injection
    work_ratchet
    work_ratchet_observe
    work_ratchet_raise
    work_ratchet_refuse
    libretro_zero_allocation
    libretro_zero_allocation_injection
    libretro_zero_allocation_no_progress
    installed_sdl3_pacing_starved_clock)
  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md"
    TWX_PHASE43_MATRIX_DOCUMENT)
  string(FIND "${TWX_PHASE43_MATRIX_DOCUMENT}"
    "## Phase 43 determinism, work and pacing matrix"
    TWX_PHASE43_MATRIX_START)
  if(TWX_PHASE43_MATRIX_START EQUAL -1)
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification lacks the Phase 43 matrix section")
  endif()
  string(SUBSTRING "${TWX_PHASE43_MATRIX_DOCUMENT}"
    ${TWX_PHASE43_MATRIX_START} -1 TWX_PHASE43_MATRIX_SECTION)
  string(SUBSTRING "${TWX_PHASE43_MATRIX_SECTION}" 3 -1
    TWX_PHASE43_MATRIX_TAIL)
  string(FIND "${TWX_PHASE43_MATRIX_TAIL}" "\n## " TWX_PHASE43_MATRIX_NEXT)
  if(NOT TWX_PHASE43_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_PHASE43_MATRIX_NEXT "${TWX_PHASE43_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_PHASE43_MATRIX_SECTION}" 0
      ${TWX_PHASE43_MATRIX_NEXT} TWX_PHASE43_MATRIX_SECTION)
  endif()
  foreach(TWX_PHASE43_LANE IN LISTS TWX_PHASE43_MATRIX_LANES)
    string(FIND "${TWX_PHASE43_MATRIX_SECTION}" "`${TWX_PHASE43_LANE}`"
      TWX_PHASE43_IN_DOC)
    if(TWX_PHASE43_IN_DOC EQUAL -1)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE43_LANE} is not named in the Phase 43 matrix")
    endif()
    if("${TWX_PHASE43_LANE}|core" IN_LIST TWX_REQUIRED_TESTS OR
       TWX_PHASE43_LANE IN_LIST TWX_REQUIRED_HOST_TESTS OR
       TWX_PHASE43_LANE IN_LIST TWX_REQUIRED_LIBRETRO_TESTS)
      set(TWX_PHASE43_IN_INVENTORY TRUE)
    elseif(NOT UNIX AND TWX_PHASE43_LANE MATCHES "^determinism_lint")
      # required-tests.cmake registers the determinism lint lanes only on UNIX
      # hosts because they need nm and objdump, so the Windows inventory is
      # exact without them. The matrix must still name them, which the check
      # above already enforces.
      set(TWX_PHASE43_IN_INVENTORY TRUE)
    else()
      set(TWX_PHASE43_IN_INVENTORY FALSE)
    endif()
    if(NOT TWX_PHASE43_IN_INVENTORY)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE43_LANE} is not in the required inventory")
    endif()
  endforeach()
  list(LENGTH TWX_PHASE43_MATRIX_LANES TWX_PHASE43_LANE_COUNT)
  if(NOT TWX_PHASE43_LANE_COUNT EQUAL 16)
    message(FATAL_ERROR
      "INVENTORY_MATRIX_MISSING: Phase 43 lane list has ${TWX_PHASE43_LANE_COUNT}, expected 16")
  endif()
  foreach(TWX_PHASE43_FIELD IN ITEMS
      "274 required core lanes"
      "144 installed consumer and host lanes"
      "124 required libretro lanes")
    string(FIND "${TWX_PHASE43_MATRIX_SECTION}" "${TWX_PHASE43_FIELD}"
      TWX_PHASE43_FIELD_POSITION)
    if(TWX_PHASE43_FIELD_POSITION EQUAL -1)
      message(FATAL_ERROR
        "DOCUMENTATION_FIELD_MISSING: qualification Phase 43 section lacks '${TWX_PHASE43_FIELD}'")
    endif()
  endforeach()

  # Phase 45 compatibility sweep lanes have their own matrix section so no other
  # section can satisfy them. The classifier lane must be backticked there and
  # registered in the core fail-closed inventory. The section must also state
  # the current 229/136/112 required inventory, so a stale count fails closed
  # here.
  set(TWX_PHASE45_MATRIX_LANES
    title_sweep_classifier)
  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md"
    TWX_PHASE45_MATRIX_DOCUMENT)
  string(FIND "${TWX_PHASE45_MATRIX_DOCUMENT}"
    "## Phase 45 compatibility sweep matrix"
    TWX_PHASE45_MATRIX_START)
  if(TWX_PHASE45_MATRIX_START EQUAL -1)
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification lacks the Phase 45 matrix section")
  endif()
  string(SUBSTRING "${TWX_PHASE45_MATRIX_DOCUMENT}"
    ${TWX_PHASE45_MATRIX_START} -1 TWX_PHASE45_MATRIX_SECTION)
  string(SUBSTRING "${TWX_PHASE45_MATRIX_SECTION}" 3 -1
    TWX_PHASE45_MATRIX_TAIL)
  string(FIND "${TWX_PHASE45_MATRIX_TAIL}" "\n## " TWX_PHASE45_MATRIX_NEXT)
  if(NOT TWX_PHASE45_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_PHASE45_MATRIX_NEXT "${TWX_PHASE45_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_PHASE45_MATRIX_SECTION}" 0
      ${TWX_PHASE45_MATRIX_NEXT} TWX_PHASE45_MATRIX_SECTION)
  endif()
  foreach(TWX_PHASE45_LANE IN LISTS TWX_PHASE45_MATRIX_LANES)
    string(FIND "${TWX_PHASE45_MATRIX_SECTION}" "`${TWX_PHASE45_LANE}`"
      TWX_PHASE45_IN_DOC)
    if(TWX_PHASE45_IN_DOC EQUAL -1)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE45_LANE} is not named in the Phase 45 matrix")
    endif()
    if("${TWX_PHASE45_LANE}|core" IN_LIST TWX_REQUIRED_TESTS)
      set(TWX_PHASE45_IN_INVENTORY TRUE)
    else()
      set(TWX_PHASE45_IN_INVENTORY FALSE)
    endif()
    if(NOT TWX_PHASE45_IN_INVENTORY)
      message(FATAL_ERROR
        "INVENTORY_MATRIX_MISSING: ${TWX_PHASE45_LANE} is not in the required inventory")
    endif()
  endforeach()
  list(LENGTH TWX_PHASE45_MATRIX_LANES TWX_PHASE45_LANE_COUNT)
  if(NOT TWX_PHASE45_LANE_COUNT EQUAL 1)
    message(FATAL_ERROR
      "INVENTORY_MATRIX_MISSING: Phase 45 lane list has ${TWX_PHASE45_LANE_COUNT}, expected 1")
  endif()
  foreach(TWX_PHASE45_FIELD IN ITEMS
      "274 required core lanes"
      "144 installed consumer and host lanes"
      "124 required libretro lanes"
      "SWEEP_CONTROLS_PASSED"
      "SWEEP_PASSED")
    string(FIND "${TWX_PHASE45_MATRIX_SECTION}" "${TWX_PHASE45_FIELD}"
      TWX_PHASE45_FIELD_POSITION)
    if(TWX_PHASE45_FIELD_POSITION EQUAL -1)
      message(FATAL_ERROR
        "DOCUMENTATION_FIELD_MISSING: qualification Phase 45 section lacks '${TWX_PHASE45_FIELD}'")
    endif()
  endforeach()

  # Phase 45 SWEEP-04: the authored baseline is this run's observation, so the
  # gate asserts only its shape. The section must carry the report fields, a
  # count/total form beside the counts, and the not-a-rate sentence; no measured
  # count is hardcoded here, because the counts move with the authored roster.
  set(TWX_PHASE45_BASELINE_HEADING
    "## Phase 45 authored compatibility sweep baseline")
  string(FIND "${TWX_PHASE45_MATRIX_DOCUMENT}"
    "${TWX_PHASE45_BASELINE_HEADING}" TWX_PHASE45_BASELINE_START)
  if(TWX_PHASE45_BASELINE_START EQUAL -1)
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification lacks the Phase 45 authored baseline section")
  endif()
  string(SUBSTRING "${TWX_PHASE45_MATRIX_DOCUMENT}"
    ${TWX_PHASE45_BASELINE_START} -1 TWX_PHASE45_BASELINE_SECTION)
  string(SUBSTRING "${TWX_PHASE45_BASELINE_SECTION}" 3 -1
    TWX_PHASE45_BASELINE_TAIL)
  string(FIND "${TWX_PHASE45_BASELINE_TAIL}" "\n## "
    TWX_PHASE45_BASELINE_NEXT)
  if(NOT TWX_PHASE45_BASELINE_NEXT EQUAL -1)
    math(EXPR TWX_PHASE45_BASELINE_NEXT
      "${TWX_PHASE45_BASELINE_NEXT} + 3")
    string(SUBSTRING "${TWX_PHASE45_BASELINE_SECTION}" 0
      ${TWX_PHASE45_BASELINE_NEXT} TWX_PHASE45_BASELINE_SECTION)
  endif()
  foreach(TWX_PHASE45_BASELINE_FIELD IN ITEMS
      "SWEEP_REPORT" "RUNG:" "FAULT:" "LARGEST_FAULT:"
      "not a compatibility rate")
    string(FIND "${TWX_PHASE45_BASELINE_SECTION}"
      "${TWX_PHASE45_BASELINE_FIELD}" TWX_PHASE45_BASELINE_POSITION)
    if(TWX_PHASE45_BASELINE_POSITION EQUAL -1)
      message(FATAL_ERROR
        "DOCUMENTATION_FIELD_MISSING: qualification Phase 45 authored baseline section lacks '${TWX_PHASE45_BASELINE_FIELD}'")
    endif()
  endforeach()
  if(NOT TWX_PHASE45_BASELINE_SECTION MATCHES "[0-9]+/[0-9]+")
    message(FATAL_ERROR
      "DOCUMENTATION_FIELD_MISSING: qualification Phase 45 authored baseline section has no count/total form")
  endif()

  # Beacon rows use an independent expected case set, then compare against the
  # effective CMake lists loaded above so list(APPEND) host registrations and
  # marker maps cannot disappear from both the document and the manifest check.
  set(TWX_BEACON_MATRIX_ROWS
    "beacon_relay_model|core|BEACON_MODEL_PASS: f6-16k and f4-32k routes, raster and PCM anchors"
    "beacon_relay_model_wrong_state|core|ORACLE_MISMATCH: beacon state field=cursor"
    "beacon_relay_model_wrong_raster|core|ORACLE_MISMATCH: beacon raster field=first_collection_pixel"
    "beacon_relay_model_wrong_pcm|core|ORACLE_MISMATCH: beacon pcm field=row140_sample"
    "beacon_relay_f6_route|core|BEACON_ROUTE_PASS"
    "beacon_relay_f4_route|core|BEACON_ROUTE_PASS"
    "beacon_relay_layout_controls|core|BEACON_LAYOUT_CONTROLS_PASS"
    "beacon_relay_content_controls|core|BEACON_CONTENT_CONTROLS_PASS"
    "beacon_route_control_classifier|core|BEACON_CONTROL_CLASSIFIER_PASS"
    "installed_beacon_native_f6_route|consumer|BEACON_NATIVE_ROUTE_PASS: board=f6-16k stages=4"
    "installed_beacon_native_f4_route|consumer|BEACON_NATIVE_ROUTE_PASS: board=f4-32k stages=8"
    "installed_sdl3_beacon_f6_route|host|SDL3_BEACON_F6_PASS: board=f6-16k stages=4"
    "installed_sdl3_beacon_f4_route|host|SDL3_BEACON_F4_PASS: board=f4-32k stages=8"
    "installed_sdl3_beacon_stalled_progress|host|INSTALLED_SDL3_BEACON_STALLED_PROGRESS_PASS: NO_PROGRESS: board=f6-16k checkpoint=title idle inverse rational host clock did not drain exactly the requested chunk"
    "installed_sdl3_beacon_wrong_state|host|INSTALLED_SDL3_BEACON_WRONG_STATE_PASS: STATE_MISMATCH: board=f6-16k checkpoint=fresh title start frame=<n> cell=1 expected=0x01 actual=0x00"
    "installed_sdl3_beacon_wrong_picture|host|INSTALLED_SDL3_BEACON_WRONG_PICTURE_PASS: PICTURE_MISMATCH: board=f6-16k checkpoint=active stage 1 fresh full-crop readback differs at source pixel (74,35)"
    "installed_sdl3_beacon_wrong_audio|host|INSTALLED_SDL3_BEACON_WRONG_AUDIO_PASS: PCM_MISMATCH: board=f6-16k checkpoint=fourth-frame cue submitted sample index=<n> differs from independent interval/filter model"
    "installed_sdl3_beacon_missing_picture|host|INSTALLED_SDL3_BEACON_MISSING_PICTURE_PASS: MISSING_OUTPUT: board=f4-32k checkpoint=active stage 1 checkpoint did not perform one fresh readback and real present"
    "installed_sdl3_beacon_missing_audio|host|INSTALLED_SDL3_BEACON_MISSING_AUDIO_PASS: MISSING_OUTPUT: board=f4-32k checkpoint=collection cue bounded cue PCM was not captured contiguously before SDL submission")
  set(TWX_BEACON_F6_TARGETS 03 01 09 0e)
  set(TWX_BEACON_F6_MUTATIONS 04 02 0a 0f)
  set(TWX_BEACON_F4_TARGETS 02 01 06 04 0b 08 0d 07)
  set(TWX_BEACON_F4_MUTATIONS 03 02 07 05 0c 09 0e 08)
  foreach(TWX_BEACON_BANK RANGE 0 3)
    list(GET TWX_BEACON_F6_TARGETS ${TWX_BEACON_BANK} TWX_BEACON_EXPECTED_TARGET)
    list(GET TWX_BEACON_F6_MUTATIONS ${TWX_BEACON_BANK} TWX_BEACON_ACTUAL_TARGET)
    set(TWX_BEACON_LANE "installed_beacon_native_f6_target_bank${TWX_BEACON_BANK}")
    string(TOUPPER "${TWX_BEACON_LANE}" TWX_BEACON_RECEIPT)
    list(APPEND TWX_BEACON_MATRIX_ROWS
      "${TWX_BEACON_LANE}|consumer|${TWX_BEACON_RECEIPT}_PASS: TARGET_MISMATCH: board=f6-16k frame=<n> cell=3 expected=0x${TWX_BEACON_EXPECTED_TARGET} actual=0x${TWX_BEACON_ACTUAL_TARGET}")
  endforeach()
  foreach(TWX_BEACON_BANK RANGE 0 7)
    list(GET TWX_BEACON_F4_TARGETS ${TWX_BEACON_BANK} TWX_BEACON_EXPECTED_TARGET)
    list(GET TWX_BEACON_F4_MUTATIONS ${TWX_BEACON_BANK} TWX_BEACON_ACTUAL_TARGET)
    set(TWX_BEACON_LANE "installed_beacon_native_f4_target_bank${TWX_BEACON_BANK}")
    string(TOUPPER "${TWX_BEACON_LANE}" TWX_BEACON_RECEIPT)
    list(APPEND TWX_BEACON_MATRIX_ROWS
      "${TWX_BEACON_LANE}|consumer|${TWX_BEACON_RECEIPT}_PASS: TARGET_MISMATCH: board=f4-32k frame=<n> cell=3 expected=0x${TWX_BEACON_EXPECTED_TARGET} actual=0x${TWX_BEACON_ACTUAL_TARGET}")
  endforeach()
  foreach(TWX_BEACON_TRANSITION IN ITEMS
      "f6|redirect|61|62" "f6|missing|61|60"
      "f4|redirect|41|42" "f4|missing|41|40")
    string(REPLACE "|" ";" TWX_BEACON_TRANSITION_FIELDS "${TWX_BEACON_TRANSITION}")
    list(GET TWX_BEACON_TRANSITION_FIELDS 0 TWX_BEACON_FAMILY)
    list(GET TWX_BEACON_TRANSITION_FIELDS 1 TWX_BEACON_KIND)
    list(GET TWX_BEACON_TRANSITION_FIELDS 2 TWX_BEACON_EXPECTED_MARKER)
    list(GET TWX_BEACON_TRANSITION_FIELDS 3 TWX_BEACON_ACTUAL_MARKER)
    if(TWX_BEACON_FAMILY STREQUAL "f6")
      set(TWX_BEACON_BOARD f6-16k)
    else()
      set(TWX_BEACON_BOARD f4-32k)
    endif()
    set(TWX_BEACON_LANE "installed_beacon_native_${TWX_BEACON_FAMILY}_transition_${TWX_BEACON_KIND}")
    string(TOUPPER "${TWX_BEACON_LANE}" TWX_BEACON_RECEIPT)
    list(APPEND TWX_BEACON_MATRIX_ROWS
      "${TWX_BEACON_LANE}|consumer|${TWX_BEACON_RECEIPT}_PASS: BANK_MISMATCH: board=${TWX_BEACON_BOARD} frame=<n> cell=4 expected=0x${TWX_BEACON_EXPECTED_MARKER} actual=0x${TWX_BEACON_ACTUAL_MARKER}")
  endforeach()
  list(LENGTH TWX_BEACON_MATRIX_ROWS TWX_BEACON_EXPECTED_ROW_COUNT)
  if(NOT TWX_BEACON_EXPECTED_ROW_COUNT EQUAL 35)
    message(FATAL_ERROR
      "DOCUMENTATION_BEACON_CASE_SET: expected 35 locked rows, constructed ${TWX_BEACON_EXPECTED_ROW_COUNT}")
  endif()

  set(TWX_BEACON_HOST_MARKERS
    "installed_sdl3_beacon_f6_route|SDL3_BEACON_F6_PASS"
    "installed_sdl3_beacon_f4_route|SDL3_BEACON_F4_PASS"
    "installed_sdl3_beacon_stalled_progress|INSTALLED_SDL3_BEACON_STALLED_PROGRESS_PASS"
    "installed_sdl3_beacon_wrong_state|INSTALLED_SDL3_BEACON_WRONG_STATE_PASS"
    "installed_sdl3_beacon_wrong_picture|INSTALLED_SDL3_BEACON_WRONG_PICTURE_PASS"
    "installed_sdl3_beacon_wrong_audio|INSTALLED_SDL3_BEACON_WRONG_AUDIO_PASS"
    "installed_sdl3_beacon_missing_picture|INSTALLED_SDL3_BEACON_MISSING_PICTURE_PASS"
    "installed_sdl3_beacon_missing_audio|INSTALLED_SDL3_BEACON_MISSING_AUDIO_PASS")
  # Exercise parser failure modes without touching the project document: a
  # conflicting duplicate, an unexpected identity, and prose/fenced text
  # cannot satisfy a missing row.
  set(TWX_BEACON_CONTROL_EXPECTED_ROWS
    "control_alpha|core|CONTROL_ALPHA_PASS"
    "control_beta|host|CONTROL_BETA_PASS")
  set(TWX_BEACON_CONTROL_TABLE
    "| Exact identity | Required suite | Expected receipt or diagnostic |\n|---|---|---|\n| `control_alpha` | core | `CONTROL_ALPHA_PASS` |\n| `control_beta` | SDL3 host | `CONTROL_BETA_PASS` |")
  twx_validate_beacon_matrix("${TWX_BEACON_CONTROL_TABLE}"
    "${TWX_BEACON_CONTROL_EXPECTED_ROWS}" TWX_BEACON_CONTROL_ERROR)
  if(NOT TWX_BEACON_CONTROL_ERROR STREQUAL "")
    message(FATAL_ERROR "DOCUMENTATION_BEACON_CONTROL: valid table rejected: ${TWX_BEACON_CONTROL_ERROR}")
  endif()
  foreach(TWX_BEACON_CONTROL_CASE IN ITEMS
      conflicting-duplicate unexpected-lane prose-impostor fenced-impostor
      indented-fence-impostor)
    set(TWX_BEACON_CONTROL_DOCUMENT "${TWX_BEACON_CONTROL_TABLE}")
    if(TWX_BEACON_CONTROL_CASE STREQUAL "conflicting-duplicate")
      string(APPEND TWX_BEACON_CONTROL_DOCUMENT
        "\n| `control_alpha` | SDL3 host | `WRONG_RECEIPT` |")
    elseif(TWX_BEACON_CONTROL_CASE STREQUAL "unexpected-lane")
      string(APPEND TWX_BEACON_CONTROL_DOCUMENT
        "\n| `control_extra` | core | `CONTROL_EXTRA_PASS` |")
    elseif(TWX_BEACON_CONTROL_CASE STREQUAL "prose-impostor")
      string(REPLACE "| `control_beta` | SDL3 host | `CONTROL_BETA_PASS` |"
        "" TWX_BEACON_CONTROL_DOCUMENT "${TWX_BEACON_CONTROL_DOCUMENT}")
      string(APPEND TWX_BEACON_CONTROL_DOCUMENT
        "\n\n| `control_beta` | SDL3 host | `CONTROL_BETA_PASS` |")
    elseif(TWX_BEACON_CONTROL_CASE STREQUAL "fenced-impostor")
      set(TWX_BEACON_CONTROL_DOCUMENT
        "```text\n```not-a-closer\n${TWX_BEACON_CONTROL_TABLE}\n```")
    elseif(TWX_BEACON_CONTROL_CASE STREQUAL "indented-fence-impostor")
      set(TWX_BEACON_CONTROL_DOCUMENT
        "```text\n    ```\n${TWX_BEACON_CONTROL_TABLE}\n```")
    endif()
    twx_validate_beacon_matrix("${TWX_BEACON_CONTROL_DOCUMENT}"
      "${TWX_BEACON_CONTROL_EXPECTED_ROWS}" TWX_BEACON_CONTROL_ERROR)
    if(TWX_BEACON_CONTROL_ERROR STREQUAL "")
      message(FATAL_ERROR
        "DOCUMENTATION_BEACON_CONTROL: ${TWX_BEACON_CONTROL_CASE} was accepted")
    endif()
  endforeach()

  file(READ "${TWX_PROJECT_ROOT}/docs/qualification.md" TWX_BEACON_MATRIX_DOCUMENT)
  string(FIND "${TWX_BEACON_MATRIX_DOCUMENT}"
    "## Beacon Relay route and control matrix" TWX_BEACON_MATRIX_START)
  if(TWX_BEACON_MATRIX_START EQUAL -1)
    message(FATAL_ERROR "DOCUMENTATION_BEACON_MATRIX_MISSING: qualification matrix section is absent")
  endif()
  string(SUBSTRING "${TWX_BEACON_MATRIX_DOCUMENT}" ${TWX_BEACON_MATRIX_START} -1
    TWX_BEACON_MATRIX_SECTION)
  string(SUBSTRING "${TWX_BEACON_MATRIX_SECTION}" 3 -1 TWX_BEACON_MATRIX_TAIL)
  string(FIND "${TWX_BEACON_MATRIX_TAIL}" "\n## " TWX_BEACON_MATRIX_NEXT)
  if(NOT TWX_BEACON_MATRIX_NEXT EQUAL -1)
    math(EXPR TWX_BEACON_MATRIX_NEXT "${TWX_BEACON_MATRIX_NEXT} + 3")
    string(SUBSTRING "${TWX_BEACON_MATRIX_SECTION}" 0 ${TWX_BEACON_MATRIX_NEXT}
      TWX_BEACON_MATRIX_SECTION)
  endif()
  foreach(TWX_BEACON_EXPECTED_ROW IN LISTS TWX_BEACON_MATRIX_ROWS)
    string(REPLACE "|" ";" TWX_BEACON_ROW_FIELDS "${TWX_BEACON_EXPECTED_ROW}")
    list(GET TWX_BEACON_ROW_FIELDS 0 TWX_BEACON_LANE)
    list(GET TWX_BEACON_ROW_FIELDS 1 TWX_BEACON_SUITE)
    list(GET TWX_BEACON_ROW_FIELDS 2 TWX_BEACON_EXPECTATION)
    if(TWX_BEACON_SUITE STREQUAL "host")
      set(TWX_BEACON_DOC_SUITE "SDL3 host")
      list(FIND TWX_REQUIRED_HOST_TESTS "${TWX_BEACON_LANE}" TWX_BEACON_IN_INVENTORY)
      if(TWX_BEACON_IN_INVENTORY EQUAL -1)
        message(FATAL_ERROR "INVENTORY_BEACON_MISSING: ${TWX_BEACON_LANE} is absent from required host tests")
      endif()
      set(TWX_BEACON_EXPECTED_MARKER "")
      foreach(TWX_BEACON_MARKER_ENTRY IN LISTS TWX_BEACON_HOST_MARKERS)
        string(REPLACE "|" ";" TWX_BEACON_MARKER_FIELDS "${TWX_BEACON_MARKER_ENTRY}")
        list(GET TWX_BEACON_MARKER_FIELDS 0 TWX_BEACON_MARKER_LANE)
        if(TWX_BEACON_MARKER_LANE STREQUAL TWX_BEACON_LANE)
          list(GET TWX_BEACON_MARKER_FIELDS 1 TWX_BEACON_EXPECTED_MARKER)
        endif()
      endforeach()
      if(TWX_BEACON_EXPECTED_MARKER STREQUAL "")
        message(FATAL_ERROR "INVENTORY_BEACON_MARKER_MISSING: no independent marker for ${TWX_BEACON_LANE}")
      endif()
      list(FIND TWX_REQUIRED_HOST_MARKERS
        "${TWX_BEACON_LANE}|${TWX_BEACON_EXPECTED_MARKER}" TWX_BEACON_MARKER_INDEX)
      if(TWX_BEACON_MARKER_INDEX EQUAL -1)
        message(FATAL_ERROR "INVENTORY_BEACON_MARKER_MISSING: ${TWX_BEACON_LANE} lacks ${TWX_BEACON_EXPECTED_MARKER}")
      endif()
    else()
      set(TWX_BEACON_DOC_SUITE "${TWX_BEACON_SUITE}")
      list(FIND TWX_REQUIRED_TESTS
        "${TWX_BEACON_LANE}|${TWX_BEACON_SUITE}" TWX_BEACON_IN_INVENTORY)
      if(TWX_BEACON_IN_INVENTORY EQUAL -1)
        message(FATAL_ERROR "INVENTORY_BEACON_MISSING: ${TWX_BEACON_LANE}|${TWX_BEACON_SUITE} is absent from required tests")
      endif()
    endif()
  endforeach()
  twx_validate_beacon_matrix("${TWX_BEACON_MATRIX_SECTION}"
    "${TWX_BEACON_MATRIX_ROWS}" TWX_BEACON_MATRIX_ERROR)
  if(NOT TWX_BEACON_MATRIX_ERROR STREQUAL "")
    message(FATAL_ERROR "DOCUMENTATION_BEACON_MATRIX_INVALID: ${TWX_BEACON_MATRIX_ERROR}")
  endif()
  set(TWX_PHASE66_ROWS
    "cartridge_banked_info|core|ok 1 - info"
    "installed_sdl3_files|host|SDL3_FILES_PASS"
    "installed_sdl3_events|host|SDL3_EVENTS_PASS"
    "libretro_mapper_options|libretro|LIBRETRO_MAPPER_OPTIONS_PASS"
    "libretro_mapper_options_auto_present|libretro|LIBRETRO_MAPPER_CONTROL_AUTO_PRESENT_PASS"
    "libretro_mapper_options_accepted_wrong_size|libretro|LIBRETRO_MAPPER_CONTROL_ACCEPTED_WRONG_SIZE_PASS"
    "libretro_mapper_options_applied_live_change|libretro|LIBRETRO_MAPPER_CONTROL_APPLIED_LIVE_CHANGE_PASS"
    "host_board_parity|core|HOST_BOARD_PARITY_PASS boards=9 surfaces=19"
    "host_board_parity_controls|core|HOST_BOARD_PARITY_CONTROLS_PASS surfaces=19")
  string(FIND "${TWX_BEACON_MATRIX_DOCUMENT}" "## Phase 66 host selection matrix" TWX_PHASE66_START)
  if(TWX_PHASE66_START EQUAL -1)
    message(FATAL_ERROR "DOCUMENTATION_PHASE66_MATRIX_MISSING")
  endif()
  string(SUBSTRING "${TWX_BEACON_MATRIX_DOCUMENT}" ${TWX_PHASE66_START} -1 TWX_PHASE66_SECTION)
  string(SUBSTRING "${TWX_PHASE66_SECTION}" 3 -1 TWX_PHASE66_TAIL)
  string(FIND "${TWX_PHASE66_TAIL}" "\n## " TWX_PHASE66_END)
  if(NOT TWX_PHASE66_END EQUAL -1)
    math(EXPR TWX_PHASE66_END "${TWX_PHASE66_END}+3")
    string(SUBSTRING "${TWX_PHASE66_SECTION}" 0 ${TWX_PHASE66_END} TWX_PHASE66_SECTION)
  endif()
  twx_validate_beacon_matrix("${TWX_PHASE66_SECTION}" "${TWX_PHASE66_ROWS}" TWX_PHASE66_ERROR)
  if(NOT TWX_PHASE66_ERROR STREQUAL "")
    message(FATAL_ERROR "DOCUMENTATION_PHASE66_MATRIX_INVALID: ${TWX_PHASE66_ERROR}")
  endif()
  foreach(TWX_PHASE66_ROW IN LISTS TWX_PHASE66_ROWS)
    string(REPLACE "|" ";" TWX_PHASE66_FIELDS "${TWX_PHASE66_ROW}")
    list(GET TWX_PHASE66_FIELDS 0 TWX_PHASE66_LANE)
    list(GET TWX_PHASE66_FIELDS 1 TWX_PHASE66_SUITE)
    list(GET TWX_PHASE66_FIELDS 2 TWX_PHASE66_RECEIPT)
    if(TWX_PHASE66_SUITE STREQUAL "core")
      set(TWX_PHASE66_ENTRY "${TWX_PHASE66_LANE}|core")
      set(TWX_PHASE66_INVENTORY "${TWX_REQUIRED_TESTS}")
    elseif(TWX_PHASE66_SUITE STREQUAL "host")
      set(TWX_PHASE66_ENTRY "${TWX_PHASE66_LANE}|${TWX_PHASE66_RECEIPT}")
      set(TWX_PHASE66_INVENTORY "${TWX_REQUIRED_HOST_MARKERS}")
    else()
      set(TWX_PHASE66_ENTRY "${TWX_PHASE66_LANE}")
      set(TWX_PHASE66_INVENTORY "${TWX_REQUIRED_LIBRETRO_TESTS}")
    endif()
    set(TWX_PHASE66_COUNT 0)
    foreach(TWX_PHASE66_ITEM IN LISTS TWX_PHASE66_INVENTORY)
      if(TWX_PHASE66_ITEM STREQUAL TWX_PHASE66_ENTRY)
        math(EXPR TWX_PHASE66_COUNT "${TWX_PHASE66_COUNT}+1")
      endif()
    endforeach()
    if(NOT TWX_PHASE66_COUNT EQUAL 1)
      message(FATAL_ERROR "INVENTORY_PHASE66_INVALID: ${TWX_PHASE66_ENTRY} count=${TWX_PHASE66_COUNT}")
    endif()
  endforeach()
  message(STATUS "DOCUMENTATION_BEACON_CONTROLS_OK: conflicting duplicate, unexpected, prose, false-close, and indented-fence rows rejected")
  message(STATUS "DOCUMENTATION_FIELDS_OK: native API, fit record, and fixture provenance")
  return()
endif()

include("${TWX_PROJECT_ROOT}/scripts/verify-required-tests.cmake")
twx_load_required_manifest(
  "${TWX_PROJECT_ROOT}/tests/required-tests.cmake"
  TWX_REQUIRED_CORE_TESTS TWX_REQUIRED_CONSUMER_TESTS)

# The loader keeps the full manifest in its own function scope and propagates
# only the core and consumer name lists, so include the manifest again here to
# expose TWX_REQUIRED_TESTS, TWX_REQUIRED_HOST_TESTS and
# TWX_REQUIRED_LIBRETRO_TESTS to the live count assertion (REL-03).
include("${TWX_PROJECT_ROOT}/tests/required-tests.cmake")
twx_assert_required_counts()

function(twx_write_control_inventory BUILD_DIR PROPERTY_TEXT)
  file(MAKE_DIRECTORY "${BUILD_DIR}")
  file(WRITE "${BUILD_DIR}/CTestTestfile.cmake"
    "add_test([=[control_required]=] [=[${CMAKE_COMMAND}]=] [=[-E]=] [=[true]=])\n${PROPERTY_TEXT}\n")
endfunction()

if(DEFINED TWX_CHECK_CONTROL AND NOT "${TWX_CHECK_CONTROL}" STREQUAL "")
  if(NOT "${TWX_CHECK_CONTROL}" MATCHES
      "^(wrong-oracle|missing-required|disabled-required|skipped-required|filtered-required|zero-result|crash-failure|harness-failure|inventory-count)$")
    message(FATAL_ERROR "CONTROL_INVALID: unsupported control name")
  endif()
  if(NOT DEFINED TWX_CHECK_CONTROL_DEPTH OR NOT TWX_CHECK_CONTROL_DEPTH EQUAL 1)
    message(FATAL_ERROR "HARNESS_FAILURE: gate-control recursion guard rejected depth")
  endif()
  if(NOT DEFINED TWX_CHECK_CONTROL_DIR OR "${TWX_CHECK_CONTROL_DIR}" STREQUAL "")
    set(TWX_CHECK_CONTROL_DIR "${TWX_PROJECT_ROOT}/build/check-controls")
  endif()
  file(MAKE_DIRECTORY "${TWX_CHECK_CONTROL_DIR}")
  file(REAL_PATH "${TWX_CHECK_CONTROL_DIR}" TWX_CONTROL_BASE_REAL)
  string(RANDOM LENGTH 24 ALPHABET 0123456789abcdef TWX_CONTROL_TOKEN)
  set(CONTROL_CASE_DIR
    "${TWX_CONTROL_BASE_REAL}/twx-control-${TWX_CHECK_CONTROL}-${TWX_CONTROL_TOKEN}")
  if(EXISTS "${CONTROL_CASE_DIR}" OR IS_SYMLINK "${CONTROL_CASE_DIR}")
    message(FATAL_ERROR "HARNESS_FAILURE: unique gate-control path already exists")
  endif()
  file(MAKE_DIRECTORY "${CONTROL_CASE_DIR}")
  file(REAL_PATH "${CONTROL_CASE_DIR}" CONTROL_CASE_DIR)
  set(TWX_CONTROL_BASE_PATH "${TWX_CONTROL_BASE_REAL}")
  cmake_path(IS_PREFIX TWX_CONTROL_BASE_PATH
    "${CONTROL_CASE_DIR}" NORMALIZE TWX_CONTROL_IS_WITHIN_BASE)
  if(NOT TWX_CONTROL_IS_WITHIN_BASE OR
     CONTROL_CASE_DIR STREQUAL TWX_CONTROL_BASE_REAL)
    message(FATAL_ERROR "HARNESS_FAILURE: gate-control path escaped its task root")
  endif()
  set(TWX_CONTROL_OWNER_MARKER "${CONTROL_CASE_DIR}/.twx-check-owner")
  file(WRITE "${TWX_CONTROL_OWNER_MARKER}" "${TWX_CONTROL_TOKEN}\n")

  if(TWX_CHECK_CONTROL STREQUAL "wrong-oracle")
    if(DEFINED TWX_CHECK_NEGATIVE_EXE AND EXISTS "${TWX_CHECK_NEGATIVE_EXE}")
      set(NEGATIVE_EXE "${TWX_CHECK_NEGATIVE_EXE}")
    else()
      set(NEGATIVE_EXE "")
      foreach(EXE_DIR
          "${TWX_CORE_BUILD}/tests"
          "${TWX_CORE_BUILD}/tests/Release"
          "${TWX_CORE_BUILD}/tests/Debug"
          "${TWX_CORE_BUILD}/tests/RelWithDebInfo"
          "${TWX_CORE_BUILD}/tests/MinSizeRel")
        if(EXISTS "${EXE_DIR}/negative_controls${TWX_EXECUTABLE_SUFFIX}")
          set(NEGATIVE_EXE "${EXE_DIR}/negative_controls${TWX_EXECUTABLE_SUFFIX}")
          break()
        endif()
      endforeach()
    endif()
    if(DEFINED TWX_CHECK_DIAGNOSTIC_IMAGE AND EXISTS "${TWX_CHECK_DIAGNOSTIC_IMAGE}")
      set(CONTROL_IMAGE "${TWX_CHECK_DIAGNOSTIC_IMAGE}")
    else()
      set(CONTROL_IMAGE "${TWX_CORE_BUILD}/tests/negative-controls/diagnostic.bin")
    endif()
    if(NEGATIVE_EXE STREQUAL "" OR NOT EXISTS "${CONTROL_IMAGE}")
      message(FATAL_ERROR "HARNESS_FAILURE: wrong-oracle control lacks its built executable or fixture")
    endif()
    execute_process(
      COMMAND "${NEGATIVE_EXE}" --wrong-oracle "${CONTROL_IMAGE}"
      RESULT_VARIABLE CONTROL_RESULT
      OUTPUT_VARIABLE CONTROL_OUTPUT
      ERROR_VARIABLE CONTROL_ERROR
    )
    set(CONTROL_OUTPUT "${CONTROL_OUTPUT}${CONTROL_ERROR}")
    if(CONTROL_RESULT EQUAL 0 OR
       NOT CONTROL_OUTPUT MATCHES "ORACLE_MISMATCH" OR
       CONTROL_OUTPUT MATCHES "CHECK PASSED")
      message(FATAL_ERROR "HARNESS_FAILURE: wrong oracle was not rejected: ${CONTROL_OUTPUT}")
    endif()
    twx_remove_owned_tree("${CONTROL_CASE_DIR}" "${TWX_CONTROL_BASE_REAL}"
      "${TWX_CONTROL_OWNER_MARKER}" "${TWX_CONTROL_TOKEN}")
    message(FATAL_ERROR "ORACLE_MISMATCH: controlled wrong marker was rejected")
  elseif(TWX_CHECK_CONTROL STREQUAL "missing-required")
    twx_write_control_inventory("${CONTROL_CASE_DIR}/missing" "")
    file(WRITE "${CONTROL_CASE_DIR}/missing/CTestTestfile.cmake"
      "add_test([=[registered_control]=] [=[${CMAKE_COMMAND}]=] [=[-E]=] [=[true]=])\n")
    twx_classify_ctest_inventory("${CONTROL_CASE_DIR}/missing" controlled
      CONTROL_CLASS CONTROL_DETAIL CONTROL_COUNT deliberately_missing)
    if(NOT CONTROL_CLASS STREQUAL "INVENTORY_MISSING")
      message(FATAL_ERROR "HARNESS_FAILURE: missing-lane control yielded ${CONTROL_CLASS}: ${CONTROL_DETAIL}")
    endif()
    twx_remove_owned_tree("${CONTROL_CASE_DIR}" "${TWX_CONTROL_BASE_REAL}"
      "${TWX_CONTROL_OWNER_MARKER}" "${TWX_CONTROL_TOKEN}")
    message(FATAL_ERROR "INVENTORY_MISSING: deliberately_missing was absent from the independent inventory")
  elseif(TWX_CHECK_CONTROL STREQUAL "disabled-required")
    twx_write_control_inventory("${CONTROL_CASE_DIR}/disabled"
      "set_tests_properties([=[control_required]=] PROPERTIES DISABLED TRUE)")
    twx_classify_ctest_inventory("${CONTROL_CASE_DIR}/disabled" controlled
      CONTROL_CLASS CONTROL_DETAIL CONTROL_COUNT control_required)
    if(NOT CONTROL_CLASS STREQUAL "INVENTORY_DISABLED")
      message(FATAL_ERROR "HARNESS_FAILURE: disabled-lane control yielded ${CONTROL_CLASS}: ${CONTROL_DETAIL}")
    endif()
    twx_remove_owned_tree("${CONTROL_CASE_DIR}" "${TWX_CONTROL_BASE_REAL}"
      "${TWX_CONTROL_OWNER_MARKER}" "${TWX_CONTROL_TOKEN}")
    message(FATAL_ERROR "INVENTORY_DISABLED: control_required was disabled")
  elseif(TWX_CHECK_CONTROL STREQUAL "skipped-required")
    twx_write_control_inventory("${CONTROL_CASE_DIR}/skip-return"
      "set_tests_properties([=[control_required]=] PROPERTIES SKIP_RETURN_CODE 77)")
    twx_classify_ctest_inventory("${CONTROL_CASE_DIR}/skip-return" controlled
      RETURN_CLASS RETURN_DETAIL RETURN_COUNT control_required)
    twx_write_control_inventory("${CONTROL_CASE_DIR}/skip-regex"
      "set_tests_properties([=[control_required]=] PROPERTIES SKIP_REGULAR_EXPRESSION [=[skip me]=])")
    twx_classify_ctest_inventory("${CONTROL_CASE_DIR}/skip-regex" controlled
      REGEX_CLASS REGEX_DETAIL REGEX_COUNT control_required)
    if(NOT RETURN_CLASS STREQUAL "INVENTORY_SKIPPED" OR
       NOT REGEX_CLASS STREQUAL "INVENTORY_SKIPPED")
      message(FATAL_ERROR
        "HARNESS_FAILURE: skip controls yielded ${RETURN_CLASS} (${RETURN_DETAIL}) and ${REGEX_CLASS} (${REGEX_DETAIL})")
    endif()
    twx_remove_owned_tree("${CONTROL_CASE_DIR}" "${TWX_CONTROL_BASE_REAL}"
      "${TWX_CONTROL_OWNER_MARKER}" "${TWX_CONTROL_TOKEN}")
    message(FATAL_ERROR "INVENTORY_SKIPPED: skip-return-code and skip-regex lanes were both rejected")
  elseif(TWX_CHECK_CONTROL STREQUAL "filtered-required" OR
         TWX_CHECK_CONTROL STREQUAL "zero-result")
    set(FILTER_CONTROL_DIR "${CONTROL_CASE_DIR}/${TWX_CHECK_CONTROL}")
    twx_write_control_inventory("${FILTER_CONTROL_DIR}" "")
    file(WRITE "${FILTER_CONTROL_DIR}/CTestTestfile.cmake"
      "add_test([=[control_required]=] [=[${CMAKE_COMMAND}]=] [=[-E]=] [=[true]=])\nadd_test([=[control_optional]=] [=[${CMAKE_COMMAND}]=] [=[-E]=] [=[true]=])\n")
    if(TWX_CHECK_CONTROL STREQUAL "filtered-required")
      set(FILTER_REGEX "^control_required$")
    else()
      set(FILTER_REGEX "^absent_lane$")
    endif()
    execute_process(
      COMMAND "${TWX_CTEST_EXECUTABLE}" --test-dir "${FILTER_CONTROL_DIR}"
        --output-on-failure --verbose -R "${FILTER_REGEX}"
      RESULT_VARIABLE FILTER_RESULT
      OUTPUT_VARIABLE FILTER_OUTPUT
      ERROR_VARIABLE FILTER_ERROR
    )
    twx_classify_ctest_results("${FILTER_RESULT}"
      "${FILTER_OUTPUT}${FILTER_ERROR}" "${TWX_CHECK_CONTROL}" 2
      FILTER_CLASS FILTER_DETAIL FILTER_PASS_COUNT
      control_required control_optional)
    if(NOT FILTER_CLASS STREQUAL "INVENTORY_NOT_RUN")
      message(FATAL_ERROR
        "HARNESS_FAILURE: ${TWX_CHECK_CONTROL} yielded ${FILTER_CLASS}: ${FILTER_DETAIL}")
    endif()
    twx_remove_owned_tree("${CONTROL_CASE_DIR}" "${TWX_CONTROL_BASE_REAL}"
      "${TWX_CONTROL_OWNER_MARKER}" "${TWX_CONTROL_TOKEN}")
    message(FATAL_ERROR "INVENTORY_NOT_RUN: ${TWX_CHECK_CONTROL} control was rejected")
  elseif(TWX_CHECK_CONTROL STREQUAL "crash-failure")
    if(NOT DEFINED TWX_CHECK_NEGATIVE_EXE OR
       NOT EXISTS "${TWX_CHECK_NEGATIVE_EXE}")
      message(FATAL_ERROR "HARNESS_FAILURE: crash control executable is unavailable")
    endif()
    execute_process(
      COMMAND "${TWX_CHECK_NEGATIVE_EXE}" --control crash
      WORKING_DIRECTORY "${CONTROL_CASE_DIR}"
      RESULT_VARIABLE CRASH_RESULT
      OUTPUT_VARIABLE CRASH_OUTPUT
      ERROR_VARIABLE CRASH_ERROR
    )
    twx_classify_ctest_results("${CRASH_RESULT}"
      "${CRASH_OUTPUT}${CRASH_ERROR}" crash 1
      CRASH_CLASS CRASH_DETAIL CRASH_PASS_COUNT control_crash)
    if(NOT CRASH_CLASS STREQUAL "HARNESS_CRASH")
      message(FATAL_ERROR
        "HARNESS_FAILURE: child crash yielded ${CRASH_CLASS}: ${CRASH_DETAIL}")
    endif()
    twx_remove_owned_tree("${CONTROL_CASE_DIR}" "${TWX_CONTROL_BASE_REAL}"
      "${TWX_CONTROL_OWNER_MARKER}" "${TWX_CONTROL_TOKEN}")
    message(FATAL_ERROR "HARNESS_CRASH: deliberately crashed child was classified")
  elseif(TWX_CHECK_CONTROL STREQUAL "harness-failure")
    execute_process(
      COMMAND "${CMAKE_COMMAND}" -E false
      RESULT_VARIABLE FAILURE_RESULT
      OUTPUT_VARIABLE FAILURE_OUTPUT
      ERROR_VARIABLE FAILURE_ERROR
    )
    execute_process(
      COMMAND "${CMAKE_COMMAND}" -E sleep 2
      RESULT_VARIABLE TIMEOUT_RESULT
      OUTPUT_VARIABLE TIMEOUT_OUTPUT
      ERROR_VARIABLE TIMEOUT_ERROR
      TIMEOUT 0.1
    )
    if(FAILURE_RESULT EQUAL 0)
      message(FATAL_ERROR "HARNESS_FAILURE: nonzero child unexpectedly succeeded")
    endif()
    if(NOT "${TIMEOUT_RESULT}" MATCHES "timeout")
      message(FATAL_ERROR "HARNESS_FAILURE: timeout child was not classified: ${TIMEOUT_RESULT}")
    endif()
    twx_remove_owned_tree("${CONTROL_CASE_DIR}" "${TWX_CONTROL_BASE_REAL}"
      "${TWX_CONTROL_OWNER_MARKER}" "${TWX_CONTROL_TOKEN}")
    message(FATAL_ERROR "HARNESS_FAILURE: child exit was caught; HARNESS_TIMEOUT: bounded timeout was caught")
  elseif(TWX_CHECK_CONTROL STREQUAL "inventory-count")
    # Remove one registered core lane from a private manifest copy and require
    # the live assertion to fail closed. The manifest has no include guard, so a
    # direct include re-reads the mutated lists in this scope;
    # twx_load_required_manifest would keep them in its own function scope and
    # hide the mutation (T-50-03).
    set(CONTROL_MANIFEST "${CONTROL_CASE_DIR}/required-tests.cmake")
    file(READ "${TWX_PROJECT_ROOT}/tests/required-tests.cmake"
      CONTROL_MANIFEST_TEXT)
    string(REPLACE "\"fixture_layout_validation|core\"" ""
      CONTROL_MUTATED_TEXT "${CONTROL_MANIFEST_TEXT}")
    if(CONTROL_MUTATED_TEXT STREQUAL CONTROL_MANIFEST_TEXT)
      twx_remove_owned_tree("${CONTROL_CASE_DIR}" "${TWX_CONTROL_BASE_REAL}"
        "${TWX_CONTROL_OWNER_MARKER}" "${TWX_CONTROL_TOKEN}")
      message(FATAL_ERROR
        "HARNESS_FAILURE: inventory-count control could not remove a core lane")
    endif()
    file(WRITE "${CONTROL_MANIFEST}" "${CONTROL_MUTATED_TEXT}")
    include("${CONTROL_MANIFEST}")
    twx_remove_owned_tree("${CONTROL_CASE_DIR}" "${TWX_CONTROL_BASE_REAL}"
      "${TWX_CONTROL_OWNER_MARKER}" "${TWX_CONTROL_TOKEN}")
    twx_assert_required_counts()
    message(FATAL_ERROR
      "HARNESS_FAILURE: count control did not reject a removed lane")
  else()
    message(FATAL_ERROR "HARNESS_FAILURE: unknown TWX_CHECK_CONTROL=${TWX_CHECK_CONTROL}")
  endif()
  return()
endif()

# Measured, not guessed: the slowest stage observed locally (consumer CTest)
# was 11.4 s on a warm Darwin host; a cold hosted runner is several times
# slower, so 300 s leaves a wide but still bounded margin under the job
# timeout. Re-measure from a CI run before changing it again.
set(TWX_STAGE_TIMEOUT_SECONDS 300)

function(twx_run_timed_stage LABEL)
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E time ${ARGN}
    RESULT_VARIABLE STAGE_RESULT
    OUTPUT_VARIABLE STAGE_OUTPUT
    ERROR_VARIABLE STAGE_ERROR
    TIMEOUT ${TWX_STAGE_TIMEOUT_SECONDS}
  )
  message(STATUS "STAGE ${LABEL}:\n${STAGE_OUTPUT}${STAGE_ERROR}")
  if(NOT "${STAGE_RESULT}" STREQUAL "0")
    message(FATAL_ERROR "HARNESS_FAILURE: ${LABEL} failed (${STAGE_RESULT})")
  endif()
endfunction()

# A timed stage whose captured output must carry every listed marker. The
# arguments before the literal "--" are required markers; the rest is the
# command. A stage that exits zero but never printed a marker fails here, so a
# sweep that silently did not run cannot pass the check (T-45-15).
function(twx_run_marked_stage LABEL)
  set(TWX_MARKED_MARKERS "")
  set(TWX_MARKED_COMMAND "")
  set(TWX_MARKED_SEPARATOR_SEEN FALSE)
  foreach(TWX_MARKED_ARGUMENT IN LISTS ARGN)
    if(TWX_MARKED_SEPARATOR_SEEN)
      list(APPEND TWX_MARKED_COMMAND "${TWX_MARKED_ARGUMENT}")
    elseif(TWX_MARKED_ARGUMENT STREQUAL "--")
      set(TWX_MARKED_SEPARATOR_SEEN TRUE)
    else()
      list(APPEND TWX_MARKED_MARKERS "${TWX_MARKED_ARGUMENT}")
    endif()
  endforeach()
  if(NOT TWX_MARKED_MARKERS OR NOT TWX_MARKED_COMMAND)
    message(FATAL_ERROR
      "HARNESS_FAILURE: marked stage needs a marker and a command")
  endif()
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E time ${TWX_MARKED_COMMAND}
    RESULT_VARIABLE STAGE_RESULT
    OUTPUT_VARIABLE STAGE_OUTPUT
    ERROR_VARIABLE STAGE_ERROR
    TIMEOUT ${TWX_STAGE_TIMEOUT_SECONDS}
  )
  set(TWX_MARKED_OUTPUT "${STAGE_OUTPUT}${STAGE_ERROR}")
  message(STATUS "STAGE ${LABEL}:\n${TWX_MARKED_OUTPUT}")
  if(NOT "${STAGE_RESULT}" STREQUAL "0")
    message(FATAL_ERROR "HARNESS_FAILURE: ${LABEL} failed (${STAGE_RESULT})")
  endif()
  foreach(TWX_MARKED_MARKER IN LISTS TWX_MARKED_MARKERS)
    string(FIND "${TWX_MARKED_OUTPUT}" "${TWX_MARKED_MARKER}"
      TWX_MARKED_POSITION)
    if(TWX_MARKED_POSITION EQUAL -1)
      message(FATAL_ERROR
        "HARNESS_FAILURE: a required stage marker was absent from the output")
    endif()
  endforeach()
endfunction()

# REL-03 public-tree gate. The gate is the publication guard: it refuses a
# tracked .planning/ path, a .gitmodules pointer, an archive entry or a
# home/private locator. Running it from the canonical check means CI and local
# full runs enforce it, not only the pre-push hook and the publish script.
function(twx_run_public_tree_gate)
  execute_process(
    COMMAND sh "${TWX_PROJECT_ROOT}/scripts/check-public-tree.sh"
    WORKING_DIRECTORY "${TWX_PROJECT_ROOT}"
    RESULT_VARIABLE TWX_PUBLIC_TREE_RESULT
    OUTPUT_VARIABLE TWX_PUBLIC_TREE_OUTPUT
    ERROR_VARIABLE TWX_PUBLIC_TREE_ERROR
  )
  set(TWX_PUBLIC_TREE_TEXT "${TWX_PUBLIC_TREE_OUTPUT}${TWX_PUBLIC_TREE_ERROR}")
  if(NOT "${TWX_PUBLIC_TREE_RESULT}" STREQUAL "0")
    message(FATAL_ERROR "PUBLIC_TREE_FAIL: ${TWX_PUBLIC_TREE_TEXT}")
  endif()
  string(FIND "${TWX_PUBLIC_TREE_TEXT}" "check-public-tree: clean"
    TWX_PUBLIC_TREE_CLEAN_POSITION)
  if(TWX_PUBLIC_TREE_CLEAN_POSITION EQUAL -1)
    message(FATAL_ERROR
      "PUBLIC_TREE_FAIL: the gate exited 0 without its clean marker: ${TWX_PUBLIC_TREE_TEXT}")
  endif()
  message(STATUS "PUBLIC_TREE_PASS: check-public-tree: clean")
endfunction()

# The planted control proves the positive gate is not vacuous. A throwaway git
# init repo holds a staged .planning/control, so the gate's first rule must
# fire; the real index and object store are never touched. The temp tree is
# removed on every path, including each setup-failure branch (T-50-02).
function(twx_run_public_tree_control OUT_RESULT OUT_OUTPUT)
  set(TWX_PUBLIC_CONTROL "${TWX_CHECK_ROOT}/public-tree-control")
  file(MAKE_DIRECTORY "${TWX_PUBLIC_CONTROL}/.planning")
  file(WRITE "${TWX_PUBLIC_CONTROL}/.planning/control" "")
  execute_process(
    COMMAND "${TWX_GIT_EXECUTABLE}" init -q
    WORKING_DIRECTORY "${TWX_PUBLIC_CONTROL}"
    RESULT_VARIABLE TWX_PUBLIC_INIT_RESULT
    OUTPUT_VARIABLE TWX_PUBLIC_INIT_OUTPUT
    ERROR_VARIABLE TWX_PUBLIC_INIT_ERROR
  )
  if(NOT "${TWX_PUBLIC_INIT_RESULT}" STREQUAL "0")
    file(REMOVE_RECURSE "${TWX_PUBLIC_CONTROL}")
    message(FATAL_ERROR
      "HARNESS_FAILURE: public-tree control could not initialize a temp repo: ${TWX_PUBLIC_INIT_OUTPUT}${TWX_PUBLIC_INIT_ERROR}")
  endif()
  execute_process(
    COMMAND "${TWX_GIT_EXECUTABLE}" add -f .planning/control
    WORKING_DIRECTORY "${TWX_PUBLIC_CONTROL}"
    RESULT_VARIABLE TWX_PUBLIC_ADD_RESULT
    OUTPUT_VARIABLE TWX_PUBLIC_ADD_OUTPUT
    ERROR_VARIABLE TWX_PUBLIC_ADD_ERROR
  )
  if(NOT "${TWX_PUBLIC_ADD_RESULT}" STREQUAL "0")
    file(REMOVE_RECURSE "${TWX_PUBLIC_CONTROL}")
    message(FATAL_ERROR
      "HARNESS_FAILURE: public-tree control could not stage .planning/control: ${TWX_PUBLIC_ADD_OUTPUT}${TWX_PUBLIC_ADD_ERROR}")
  endif()
  execute_process(
    COMMAND sh "${TWX_PROJECT_ROOT}/scripts/check-public-tree.sh"
    WORKING_DIRECTORY "${TWX_PUBLIC_CONTROL}"
    RESULT_VARIABLE TWX_PUBLIC_CONTROL_RESULT
    OUTPUT_VARIABLE TWX_PUBLIC_CONTROL_OUTPUT
    ERROR_VARIABLE TWX_PUBLIC_CONTROL_ERROR
  )
  set(TWX_PUBLIC_CONTROL_TEXT
    "${TWX_PUBLIC_CONTROL_OUTPUT}${TWX_PUBLIC_CONTROL_ERROR}")
  file(REMOVE_RECURSE "${TWX_PUBLIC_CONTROL}")
  set(${OUT_RESULT} "${TWX_PUBLIC_CONTROL_RESULT}" PARENT_SCOPE)
  set(${OUT_OUTPUT} "${TWX_PUBLIC_CONTROL_TEXT}" PARENT_SCOPE)
endfunction()

cmake_host_system_information(RESULT TWX_HOST_PLATFORM QUERY OS_PLATFORM)
execute_process(
  COMMAND "${TWX_CTEST_EXECUTABLE}" --version
  RESULT_VARIABLE TWX_CTEST_VERSION_RESULT
  OUTPUT_VARIABLE TWX_CTEST_VERSION_OUTPUT
  ERROR_VARIABLE TWX_CTEST_VERSION_ERROR
  OUTPUT_STRIP_TRAILING_WHITESPACE
)
if(NOT TWX_CTEST_VERSION_RESULT EQUAL 0 OR
   NOT TWX_CTEST_VERSION_OUTPUT MATCHES "ctest version [^\r\n]+")
  message(FATAL_ERROR
    "HARNESS_FAILURE: unable to identify CTest: ${TWX_CTEST_VERSION_OUTPUT}${TWX_CTEST_VERSION_ERROR}")
endif()
string(REGEX MATCH "ctest version [^\r\n]+" TWX_CTEST_VERSION
  "${TWX_CTEST_VERSION_OUTPUT}")
message(STATUS
  "ENVIRONMENT: CMake ${CMAKE_VERSION}; ${TWX_CTEST_VERSION}; host ${CMAKE_HOST_SYSTEM_NAME}/${TWX_HOST_PLATFORM}; sanitizers ${TWX_ENABLE_SANITIZERS}")
message(STATUS
  "NOT EXECUTED: CMake 3.21 minimum-version lane; Linux GCC/Clang; Windows MSVC; remote CI; physical hardware")
find_program(TWX_GIT_EXECUTABLE NAMES git)
if(TWX_GIT_EXECUTABLE)
  execute_process(
    COMMAND "${TWX_GIT_EXECUTABLE}" -C "${TWX_PROJECT_ROOT}" rev-parse HEAD
    RESULT_VARIABLE TWX_SOURCE_REVISION_RESULT
    OUTPUT_VARIABLE TWX_SOURCE_REVISION
    OUTPUT_STRIP_TRAILING_WHITESPACE
  )
  if(TWX_SOURCE_REVISION_RESULT EQUAL 0)
    message(STATUS "SOURCE_BASE: ${TWX_SOURCE_REVISION}")
  endif()
endif()
# Record the complete realized code/build/oracle surface rather than HEAD alone:
# local changes and same-commit script edits must not hide behind a source base.
file(GLOB_RECURSE TWX_SOURCE_ID_FILES RELATIVE "${TWX_PROJECT_ROOT}"
  "${TWX_PROJECT_ROOT}/src/*.c" "${TWX_PROJECT_ROOT}/src/*.h"
  "${TWX_PROJECT_ROOT}/include/*.h" "${TWX_PROJECT_ROOT}/hosts/sdl3/*.c"
  "${TWX_PROJECT_ROOT}/hosts/sdl3/*.h" "${TWX_PROJECT_ROOT}/hosts/sdl3/CMakeLists.txt"
  "${TWX_PROJECT_ROOT}/hosts/libretro/*.c" "${TWX_PROJECT_ROOT}/hosts/libretro/*.h"
  "${TWX_PROJECT_ROOT}/hosts/libretro/CMakeLists.txt"
  "${TWX_PROJECT_ROOT}/hosts/libretro/*.info"
  "${TWX_PROJECT_ROOT}/scripts/*.cmake" "${TWX_PROJECT_ROOT}/scripts/*.sh"
  "${TWX_PROJECT_ROOT}/tests/*.c"
  "${TWX_PROJECT_ROOT}/tests/*.h" "${TWX_PROJECT_ROOT}/tests/*.cmake"
  "${TWX_PROJECT_ROOT}/tests/*CMakeLists.txt" "${TWX_PROJECT_ROOT}/tests/*.asm"
  "${TWX_PROJECT_ROOT}/tests/*.sh"
  "${TWX_PROJECT_ROOT}/.github/workflows/*.yml"
  "${TWX_PROJECT_ROOT}/.gitattributes")
list(APPEND TWX_SOURCE_ID_FILES CMakeLists.txt)
list(SORT TWX_SOURCE_ID_FILES)
set(TWX_SOURCE_IDENTITY "")
foreach(TWX_SOURCE_ID_FILE IN LISTS TWX_SOURCE_ID_FILES)
  file(SHA256 "${TWX_PROJECT_ROOT}/${TWX_SOURCE_ID_FILE}"
    TWX_SOURCE_ID_SHA256)
  message(STATUS
    "SOURCE_FILE: ${TWX_SOURCE_ID_FILE} sha256=${TWX_SOURCE_ID_SHA256}")
  string(APPEND TWX_SOURCE_IDENTITY "${TWX_SOURCE_ID_FILE}:${TWX_SOURCE_ID_SHA256}\n")
endforeach()
string(SHA256 TWX_SOURCE_TREE_SHA256 "${TWX_SOURCE_IDENTITY}")
message(STATUS "SOURCE_TREE_SHA256: ${TWX_SOURCE_TREE_SHA256}")

file(MAKE_DIRECTORY "${TWX_BUILD_ROOT}")
if(IS_SYMLINK "${TWX_BUILD_ROOT}")
  message(FATAL_ERROR "HARNESS_FAILURE: check build parent is a symlink")
endif()
file(REAL_PATH "${TWX_BUILD_ROOT}" TWX_BUILD_ROOT_REAL)
if(TWX_BUILD_ROOT_REAL STREQUAL "/" OR
   TWX_BUILD_ROOT_REAL STREQUAL TWX_PROJECT_ROOT)
  message(FATAL_ERROR "HARNESS_FAILURE: check build parent is too broad")
endif()
if(EXISTS "${TWX_CHECK_ROOT}" OR IS_SYMLINK "${TWX_CHECK_ROOT}")
  message(FATAL_ERROR "HARNESS_FAILURE: unique check directory already exists")
endif()
file(MAKE_DIRECTORY "${TWX_CHECK_ROOT}")
file(REAL_PATH "${TWX_CHECK_ROOT}" TWX_CHECK_ROOT_REAL)
set(TWX_BUILD_ROOT_PATH "${TWX_BUILD_ROOT_REAL}")
cmake_path(IS_PREFIX TWX_BUILD_ROOT_PATH
  "${TWX_CHECK_ROOT_REAL}" NORMALIZE TWX_CHECK_ROOT_IS_WITHIN_BUILD)
if(NOT TWX_CHECK_ROOT_IS_WITHIN_BUILD OR
   TWX_CHECK_ROOT_REAL STREQUAL TWX_BUILD_ROOT_REAL)
  message(FATAL_ERROR "HARNESS_FAILURE: check directory escaped the project build root")
endif()
set(TWX_CHECK_OWNER_MARKER "${TWX_CHECK_ROOT_REAL}/.twx-check-owner")
file(WRITE "${TWX_CHECK_OWNER_MARKER}" "${TWX_CHECK_TOKEN}\n")
file(MAKE_DIRECTORY "${TWX_FIXTURE_DIR}" "${TWX_PROBE_FIXTURE_DIR}")

# REL-03: run the public-tree gate whenever Git is available, after the unique
# check root is created and ownership-marked so the control tree cannot trip the
# later uniqueness guard. A missing Git checkout is an explicit skip, never a
# clean claim (T-50-01, T-50-02). The documentation-only branch returns before
# this point, so the gate runs in full mode only.
set(TWX_PUBLIC_TREE_GIT_AVAILABLE FALSE)
if(TWX_GIT_EXECUTABLE)
  execute_process(
    COMMAND "${TWX_GIT_EXECUTABLE}" -C "${TWX_PROJECT_ROOT}"
      rev-parse --show-toplevel
    RESULT_VARIABLE TWX_PUBLIC_TREE_GIT_RESULT
    OUTPUT_QUIET
    ERROR_QUIET
  )
  if(TWX_PUBLIC_TREE_GIT_RESULT EQUAL 0)
    set(TWX_PUBLIC_TREE_GIT_AVAILABLE TRUE)
  endif()
endif()
if(TWX_PUBLIC_TREE_GIT_AVAILABLE)
  twx_run_public_tree_gate()
  twx_run_public_tree_control(TWX_PUBLIC_TREE_CONTROL_RESULT
    TWX_PUBLIC_TREE_CONTROL_OUTPUT)
  if("${TWX_PUBLIC_TREE_CONTROL_RESULT}" STREQUAL "0")
    message(FATAL_ERROR
      "PUBLIC_TREE_CONTROL_FAIL: the gate accepted a tracked .planning path")
  endif()
  string(FIND "${TWX_PUBLIC_TREE_CONTROL_OUTPUT}"
    "error: .planning/ is tracked by the public tree"
    TWX_PUBLIC_TREE_CONTROL_POSITION)
  if(TWX_PUBLIC_TREE_CONTROL_POSITION EQUAL -1)
    message(FATAL_ERROR
      "PUBLIC_TREE_CONTROL_FAIL: unexpected diagnostic: ${TWX_PUBLIC_TREE_CONTROL_OUTPUT}")
  endif()
  message(STATUS "PUBLIC_TREE_CONTROL_PASS: tracked .planning path rejected")
else()
  message(STATUS "SKIPPED: public-tree gate requires a git checkout")
endif()

set(TWX_GAME2048_WORK_DIR "${TWX_CHECK_ROOT}/game2048")
set(TWX_GAME2048_REPORT "${TWX_GAME2048_WORK_DIR}/admission-report.cmake")
set(TWX_GAME2048_CONTROLS_ROOT "${TWX_CHECK_ROOT}/game2048-controls")
set(TWX_DASM_PROVISION_PREFIX "${TWX_CHECK_ROOT}/dasm-tool")
set(TWX_DASM_PROVISION_CONTROLS_ROOT
  "${TWX_CHECK_ROOT}/dasm-provision-controls")
set(TWX_DASM_PROVISION_REPORT
  "${TWX_CHECK_ROOT}/dasm-provision-report.cmake")
twx_run_timed_stage("fresh DASM provisioning and adversarial controls"
  "${CMAKE_COMMAND}"
  "-DTWX_PROVISION_CONTROL=run"
  "-DTWX_GAME2048_ROOT=${TWX_PROJECT_ROOT}"
  "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
  "-DTWX_DASM_PREFIX=${TWX_DASM_PROVISION_PREFIX}"
  "-DTWX_PROVISION_TEST_ROOT=${TWX_DASM_PROVISION_CONTROLS_ROOT}"
  "-DTWX_PROVISION_REPORT=${TWX_DASM_PROVISION_REPORT}"
  -P "${TWX_PROJECT_ROOT}/tests/provision_dasm_controls.cmake"
)
if(NOT EXISTS "${TWX_DASM_PROVISION_REPORT}" OR
   IS_DIRECTORY "${TWX_DASM_PROVISION_REPORT}" OR
   IS_SYMLINK "${TWX_DASM_PROVISION_REPORT}")
  message(FATAL_ERROR
    "HARNESS_FAILURE: required DASM provisioning controls report is absent")
endif()
include("${TWX_DASM_PROVISION_REPORT}")
if(NOT TWX_PROVISION_CONTROLS_PASSED OR
   NOT TWX_PROVISION_ARCHIVE_SHA256 STREQUAL
     TWX_EXPECTED_DASM_ARCHIVE_SHA256 OR
   NOT TWX_PROVISION_PREFIX STREQUAL TWX_DASM_PROVISION_PREFIX)
  message(FATAL_ERROR
    "HARNESS_FAILURE: DASM provisioning control report does not match the canonical archive/prefix")
endif()
file(SHA256 "${TWX_PROVISION_EXECUTABLE}" TWX_PROVISION_ACTUAL_EXECUTABLE_SHA256)
if(NOT TWX_PROVISION_ACTUAL_EXECUTABLE_SHA256 STREQUAL
    TWX_PROVISION_EXECUTABLE_SHA256)
  message(FATAL_ERROR
    "CONTENT_DASM_PROVENANCE_INVALID: controlled DASM executable changed after provisioning")
endif()
set(TWX_GAME2048_DASM_PREFIX "${TWX_PROVISION_PREFIX}")
set(TWX_GAME2048_DASM_EXECUTABLE "${TWX_PROVISION_EXECUTABLE}")
set(TWX_GAME2048_DASM_PROVENANCE "${TWX_PROVISION_PROVENANCE}")
twx_run_timed_stage("game2048 content admission"
  "${CMAKE_COMMAND}"
  "-DTWX_GAME2048_ROOT=${TWX_PROJECT_ROOT}"
  "-DTWX_GAME2048_SOURCE_DIR=${TWX_PROJECT_ROOT}/tests/fixtures/game2048"
  "-DTWX_DASM_EXECUTABLE=${TWX_GAME2048_DASM_EXECUTABLE}"
  "-DTWX_DASM_PROVENANCE=${TWX_GAME2048_DASM_PROVENANCE}"
  "-DTWX_GAME2048_WORK_DIR=${TWX_GAME2048_WORK_DIR}"
  -P "${TWX_PROJECT_ROOT}/scripts/build-game2048.cmake"
)
include("${TWX_GAME2048_REPORT}")
set(TWX_SCENARIO_WORK_DIR "${TWX_CHECK_ROOT}/scenarios")
set(TWX_SCENARIO_REPORT "${TWX_SCENARIO_WORK_DIR}/scenario-admission-report.cmake")
twx_run_timed_stage("finite scenario admission using the same tool and baseline"
  "${CMAKE_COMMAND}"
  "-DTWX_GAME2048_ROOT=${TWX_PROJECT_ROOT}"
  "-DTWX_DASM_EXECUTABLE=${TWX_GAME2048_DASM_EXECUTABLE}"
  "-DTWX_DASM_PROVENANCE=${TWX_GAME2048_DASM_PROVENANCE}"
  "-DTWX_GAME2048_BASELINE_REPORT=${TWX_GAME2048_REPORT}"
  "-DTWX_SCENARIO_WORK_DIR=${TWX_SCENARIO_WORK_DIR}"
  -P "${TWX_PROJECT_ROOT}/scripts/build-game2048-scenarios.cmake")
include("${TWX_SCENARIO_REPORT}")
set(TWX_F8GAME_WORK_DIR "${TWX_CHECK_ROOT}/f8game")
set(TWX_F8GAME_REPORT "${TWX_F8GAME_WORK_DIR}/admission-report.cmake")
set(TWX_F8GAME_CONTROLS_ROOT "${TWX_CHECK_ROOT}/f8game-controls")
twx_run_timed_stage("f8game content admission"
  "${CMAKE_COMMAND}"
  "-DTWX_F8GAME_ROOT=${TWX_PROJECT_ROOT}"
  "-DTWX_DASM_EXECUTABLE=${TWX_GAME2048_DASM_EXECUTABLE}"
  "-DTWX_DASM_PROVENANCE=${TWX_GAME2048_DASM_PROVENANCE}"
  "-DTWX_F8GAME_WORK_DIR=${TWX_F8GAME_WORK_DIR}"
  -P "${TWX_PROJECT_ROOT}/scripts/build-f8game.cmake")
include("${TWX_F8GAME_REPORT}")

# Phase 56: the authored PAL diagnostic is admitted with the same already
# verified DASM tool and provenance, after the f8game stage. The builder
# assembles twice, compares the two clean builds, pins every output digest and
# runs the structural layout verifier before it writes the report.
set(TWX_PAL_DIAG_WORK_DIR "${TWX_CHECK_ROOT}/pal-diagnostic")
set(TWX_PAL_DIAG_REPORT "${TWX_PAL_DIAG_WORK_DIR}/admission-report.cmake")
set(TWX_PAL_DIAG_CONTROLS_ROOT "${TWX_CHECK_ROOT}/pal-diagnostic-controls")
twx_run_timed_stage("PAL diagnostic content admission"
  "${CMAKE_COMMAND}"
  "-DTWX_PAL_DIAG_ROOT=${TWX_PROJECT_ROOT}"
  "-DTWX_DASM_EXECUTABLE=${TWX_GAME2048_DASM_EXECUTABLE}"
  "-DTWX_DASM_PROVENANCE=${TWX_GAME2048_DASM_PROVENANCE}"
  "-DTWX_PAL_DIAG_WORK_DIR=${TWX_PAL_DIAG_WORK_DIR}"
  -P "${TWX_PROJECT_ROOT}/scripts/build-pal-diagnostic.cmake")
include("${TWX_PAL_DIAG_REPORT}")

set(TWX_BEACON_F6_WORK_DIR "${TWX_CHECK_ROOT}/beacon-relay/f6-16k")
set(TWX_BEACON_F6_REPORT "${TWX_BEACON_F6_WORK_DIR}/admission-report.cmake")
set(TWX_BEACON_F4_WORK_DIR "${TWX_CHECK_ROOT}/beacon-relay/f4-32k")
set(TWX_BEACON_F4_REPORT "${TWX_BEACON_F4_WORK_DIR}/admission-report.cmake")
set(TWX_BEACON_LAYOUT_CONTROLS_ROOT
  "${TWX_CHECK_ROOT}/beacon-relay-controls/layout")
set(TWX_BEACON_CONTENT_CONTROLS_ROOT
  "${TWX_CHECK_ROOT}/beacon-relay-controls/content")
file(MAKE_DIRECTORY "${TWX_CHECK_ROOT}/beacon-relay"
  "${TWX_CHECK_ROOT}/beacon-relay-controls")
twx_run_timed_stage("Beacon Relay F6/16K admitted fixture stage"
  "${CMAKE_COMMAND}"
  "-DTWX_BEACON_BOARD=f6-16k"
  "-DTWX_BEACON_WORK_DIR=${TWX_BEACON_F6_WORK_DIR}"
  "-DTWX_DASM_EXECUTABLE=${TWX_GAME2048_DASM_EXECUTABLE}"
  "-DTWX_DASM_PROVENANCE=${TWX_GAME2048_DASM_PROVENANCE}"
  -P "${TWX_PROJECT_ROOT}/scripts/build-beacon-relay.cmake")
include("${TWX_BEACON_F6_REPORT}")
if(NOT TWX_BEACON_REPORT_ADMITTED OR
   NOT TWX_BEACON_REPORT_BOARD STREQUAL "f6-16k")
  message(FATAL_ERROR "CONTENT_IDENTITY_INVALID: F6 admission report does not identify the explicit F6 board")
endif()
set(TWX_BEACON_F6_IMAGE "${TWX_BEACON_REPORT_IMAGE}")
set(TWX_BEACON_F6_LISTING "${TWX_BEACON_REPORT_LISTING}")
set(TWX_BEACON_F6_SYMBOLS "${TWX_BEACON_REPORT_SYMBOLS}")
set(TWX_BEACON_F6_ADMITTED_BOARD "${TWX_BEACON_REPORT_BOARD}")
set(TWX_BEACON_F6_ADMITTED_SIZE "${TWX_BEACON_REPORT_IMAGE_SIZE}")
set(TWX_BEACON_F6_ADMITTED_IMAGE_SHA256 "${TWX_BEACON_REPORT_IMAGE_SHA256}")
set(TWX_BEACON_F6_ADMITTED_CONTRACT_SHA256 "${TWX_BEACON_REPORT_CONTRACT_SHA256}")
set(TWX_BEACON_F6_ADMITTED_MODEL_SHA256 "${TWX_BEACON_REPORT_MODEL_SHA256}")
twx_run_timed_stage("Beacon Relay F4/32K admitted fixture stage"
  "${CMAKE_COMMAND}"
  "-DTWX_BEACON_BOARD=f4-32k"
  "-DTWX_BEACON_WORK_DIR=${TWX_BEACON_F4_WORK_DIR}"
  "-DTWX_DASM_EXECUTABLE=${TWX_GAME2048_DASM_EXECUTABLE}"
  "-DTWX_DASM_PROVENANCE=${TWX_GAME2048_DASM_PROVENANCE}"
  -P "${TWX_PROJECT_ROOT}/scripts/build-beacon-relay.cmake")
include("${TWX_BEACON_F4_REPORT}")
if(NOT TWX_BEACON_REPORT_ADMITTED OR
   NOT TWX_BEACON_REPORT_BOARD STREQUAL "f4-32k")
  message(FATAL_ERROR "CONTENT_IDENTITY_INVALID: F4 admission report does not identify the explicit F4 board")
endif()
set(TWX_BEACON_F4_IMAGE "${TWX_BEACON_REPORT_IMAGE}")
set(TWX_BEACON_F4_LISTING "${TWX_BEACON_REPORT_LISTING}")
set(TWX_BEACON_F4_SYMBOLS "${TWX_BEACON_REPORT_SYMBOLS}")
set(TWX_BEACON_F4_ADMITTED_BOARD "${TWX_BEACON_REPORT_BOARD}")
set(TWX_BEACON_F4_ADMITTED_SIZE "${TWX_BEACON_REPORT_IMAGE_SIZE}")
set(TWX_BEACON_F4_ADMITTED_IMAGE_SHA256 "${TWX_BEACON_REPORT_IMAGE_SHA256}")
set(TWX_BEACON_F4_ADMITTED_CONTRACT_SHA256 "${TWX_BEACON_REPORT_CONTRACT_SHA256}")
set(TWX_BEACON_F4_ADMITTED_MODEL_SHA256 "${TWX_BEACON_REPORT_MODEL_SHA256}")
message(STATUS
  "BEACON_FIXTURE_PROVISIONING: one shared fresh DASM tool; two timed board stages")

twx_run_timed_stage("core configure"
  "${CMAKE_COMMAND}"
  -S "${TWX_PROJECT_ROOT}"
  -B "${TWX_CORE_BUILD}"
  -DBUILD_TESTING=ON
  -DCMAKE_BUILD_TYPE=Release
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
  "-DTWX_ENABLE_SANITIZERS=${TWX_ENABLE_SANITIZERS}"
  "-DTWX_ENABLE_IO_COUNTERS=${TWX_ENABLE_IO_COUNTERS}"
  "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
  "-DTWX_GAME2048_REPORT=${TWX_GAME2048_REPORT}"
  "-DTWX_SCENARIO_REPORT=${TWX_SCENARIO_REPORT}"
  "-DTWX_GAME2048_TOOL=${TWX_GAME2048_DASM_EXECUTABLE}"
  "-DTWX_GAME2048_PROVENANCE=${TWX_GAME2048_DASM_PROVENANCE}"
  "-DTWX_DASM_PROVISION_REPORT=${TWX_DASM_PROVISION_REPORT}"
  "-DTWX_GAME2048_CONTROLS_ROOT=${TWX_GAME2048_CONTROLS_ROOT}"
  "-DTWX_GAME2048_IMAGE=${TWX_GAME2048_IMAGE}"
  "-DTWX_GAME2048_LISTING=${TWX_GAME2048_LISTING}"
  "-DTWX_GAME2048_SYMBOLS=${TWX_GAME2048_SYMBOLS}"
  "-DTWX_F8GAME_REPORT=${TWX_F8GAME_REPORT}"
  "-DTWX_F8GAME_CONTROLS_ROOT=${TWX_F8GAME_CONTROLS_ROOT}"
  "-DTWX_F8GAME_IMAGE=${TWX_F8GAME_IMAGE}"
  "-DTWX_F8GAME_LISTING=${TWX_F8GAME_LISTING}"
  "-DTWX_F8GAME_SYMBOLS=${TWX_F8GAME_SYMBOLS}"
  "-DTWX_BEACON_F6_IMAGE=${TWX_BEACON_F6_IMAGE}"
  "-DTWX_BEACON_F6_LISTING=${TWX_BEACON_F6_LISTING}"
  "-DTWX_BEACON_F6_SYMBOLS=${TWX_BEACON_F6_SYMBOLS}"
  "-DTWX_BEACON_F6_REPORT=${TWX_BEACON_F6_REPORT}"
  "-DTWX_BEACON_F4_IMAGE=${TWX_BEACON_F4_IMAGE}"
  "-DTWX_BEACON_F4_LISTING=${TWX_BEACON_F4_LISTING}"
  "-DTWX_BEACON_F4_SYMBOLS=${TWX_BEACON_F4_SYMBOLS}"
  "-DTWX_BEACON_F4_REPORT=${TWX_BEACON_F4_REPORT}"
  "-DTWX_BEACON_LAYOUT_CONTROLS_ROOT=${TWX_BEACON_LAYOUT_CONTROLS_ROOT}"
  "-DTWX_BEACON_CONTENT_CONTROLS_ROOT=${TWX_BEACON_CONTENT_CONTROLS_ROOT}"
  "-DTWX_PAL_DIAG_REPORT=${TWX_PAL_DIAG_REPORT}"
  "-DTWX_PAL_DIAG_IMAGE=${TWX_PAL_DIAG_IMAGE}"
  "-DTWX_PAL_DIAG_LISTING=${TWX_PAL_DIAG_LISTING}"
  "-DTWX_PAL_DIAG_SYMBOLS=${TWX_PAL_DIAG_SYMBOLS}"
  "-DTWX_PAL_DIAG_CONTROLS_ROOT=${TWX_PAL_DIAG_CONTROLS_ROOT}"
  "-DTWX_PAL_DIAG_ROOT=${TWX_PROJECT_ROOT}"
)
twx_run_timed_stage("core build"
  "${CMAKE_COMMAND}" --build "${TWX_CORE_BUILD}" --config Release --parallel
)
if(TWX_PERF_HANDOFF)
  include("${TWX_PROJECT_ROOT}/scripts/perf-artifact-identity.cmake")
  file(STRINGS "${TWX_CORE_BUILD}/CMakeCache.txt" COMPILER REGEX "^CMAKE_C_COMPILER:FILEPATH=")
  string(REPLACE "CMAKE_C_COMPILER:FILEPATH=" "" COMPILER "${COMPILER}")
  twx_perf_production_identity("${COMPILER}" IDENTITY)
  file(WRITE "${TWX_CORE_BUILD}/.twx-production-identity" "${IDENTITY}")
endif()

file(STRINGS "${TWX_CORE_BUILD}/CMakeCache.txt" TWX_TOOLCHAIN_RECORD
  REGEX "^(CMAKE_GENERATOR|CMAKE_C_COMPILER_ID|CMAKE_C_COMPILER_VERSION|CMAKE_BUILD_TYPE|TWX_ENABLE_SANITIZERS):[^=]+=")
foreach(TWX_TOOLCHAIN_LINE IN LISTS TWX_TOOLCHAIN_RECORD)
  message(STATUS "TOOLCHAIN: ${TWX_TOOLCHAIN_LINE}")
endforeach()
set(TWX_CORE_COMPILE_METADATA "${TWX_CORE_BUILD}/compile_commands.json")
if(NOT EXISTS "${TWX_CORE_COMPILE_METADATA}")
  message(FATAL_ERROR
    "QUALIFICATION_METADATA_UNAVAILABLE: core compile_commands.json was not emitted")
endif()
file(STRINGS "${TWX_CORE_COMPILE_METADATA}" TWX_PUBLIC_CORE_COMPILE_LINES
  REGEX "\"command\".*twentysixhundo.dir/src/twx_api.c")
file(READ "${TWX_CORE_COMPILE_METADATA}" TWX_ALL_CORE_COMMANDS)
if(TWX_ALL_CORE_COMMANDS MATCHES "SDL")
  message(FATAL_ERROR "PACKAGE_METADATA_LEAK: native core build acquired SDL")
endif()
if(TWX_ALL_CORE_COMMANDS MATCHES "CMakeFiles/twx_title_replay[.]dir")
  message(FATAL_ERROR
    "PACKAGE_METADATA_LEAK: native core build acquired the title replay harness")
endif()
if(NOT TWX_PUBLIC_CORE_COMPILE_LINES)
  message(FATAL_ERROR
    "QUALIFICATION_METADATA_UNAVAILABLE: public core compile command was not found")
endif()
foreach(TWX_CORE_COMPILE_LINE IN LISTS TWX_PUBLIC_CORE_COMPILE_LINES)
  if(NOT TWX_CORE_COMPILE_LINE MATCHES "(-std=c17|/std:c17)")
    message(FATAL_ERROR
      "QUALIFICATION_C_STANDARD_MISMATCH: public core was not compiled as C17")
  endif()
  if(TWX_ENABLE_SANITIZERS AND
     NOT TWX_CORE_COMPILE_LINE MATCHES "-fsanitize=address,undefined")
    message(FATAL_ERROR
      "QUALIFICATION_SANITIZER_MISSING: public core compile omitted ASan/UBSan")
  endif()
endforeach()
message(STATUS
  "QUALIFICATION_FLAGS: public core C17 verified; sanitizers ${TWX_ENABLE_SANITIZERS}")
file(GLOB_RECURSE TWX_CORE_ARTIFACTS LIST_DIRECTORIES FALSE
  "${TWX_CORE_BUILD}/*libtwentysixhundo.a"
  "${TWX_CORE_BUILD}/*twentysixhundo.lib")
if(NOT TWX_CORE_ARTIFACTS)
  message(FATAL_ERROR "QUALIFICATION_ARTIFACT_MISSING: core archive was not located")
endif()
foreach(TWX_CORE_ARTIFACT IN LISTS TWX_CORE_ARTIFACTS)
  file(SHA256 "${TWX_CORE_ARTIFACT}" TWX_CORE_ARTIFACT_SHA256)
  file(RELATIVE_PATH TWX_CORE_ARTIFACT_RELATIVE
    "${TWX_CORE_BUILD}" "${TWX_CORE_ARTIFACT}")
  message(STATUS
    "QUALIFICATION_ARTIFACT: core ${TWX_CORE_ARTIFACT_RELATIVE} sha256=${TWX_CORE_ARTIFACT_SHA256}")
endforeach()

twx_run_timed_stage("boot fixture generation"
  "${TWX_CORE_BUILD}/bin/diagnostic_recipe${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_FIXTURE}" boot
)
twx_run_timed_stage("boot-variant fixture generation"
  "${TWX_CORE_BUILD}/bin/diagnostic_recipe${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_VARIANT_FIXTURE}" boot-variant
)
foreach(TWX_IMAGE IN ITEMS "${TWX_FIXTURE}" "${TWX_VARIANT_FIXTURE}")
  file(SIZE "${TWX_IMAGE}" TWX_IMAGE_SIZE)
  if(NOT TWX_IMAGE_SIZE EQUAL 4096)
    message(FATAL_ERROR "fixture ${TWX_IMAGE} has ${TWX_IMAGE_SIZE} bytes, expected 4096")
  endif()
endforeach()

execute_process(
  COMMAND "${TWX_CORE_BUILD}/bin/diagnostic_recipe${TWX_EXECUTABLE_SUFFIX}"
    --list-variants
  RESULT_VARIABLE TWX_VARIANT_LIST_RESULT
  OUTPUT_VARIABLE TWX_VARIANT_LIST_OUTPUT
  ERROR_VARIABLE TWX_VARIANT_LIST_ERROR
)
if(NOT TWX_VARIANT_LIST_RESULT EQUAL 0)
  message(FATAL_ERROR
    "FIXTURE_DISCOVERY_FAILURE: diagnostic_recipe --list-variants failed: ${TWX_VARIANT_LIST_ERROR}")
endif()
string(REPLACE "\r\n" "\n" TWX_VARIANT_LIST_OUTPUT "${TWX_VARIANT_LIST_OUTPUT}")
string(STRIP "${TWX_VARIANT_LIST_OUTPUT}" TWX_VARIANT_LIST_OUTPUT)
string(REPLACE "\n" ";" TWX_DISCOVERED_VARIANTS "${TWX_VARIANT_LIST_OUTPUT}")
set(TWX_EXPECTED_PROBE_VARIANTS
  boot boot-variant input input-variant console console-variant
  riot-ports riot-ports-variant riot-timer riot-timer-variant
  timed-wsync timed-wsync-variant audio audio-variant stack edge
  object-probe frame-probe audio-probe frame-stall input-probe latency-probe
  openbus-frame openbus-input openbus-rmw-frame openbus-audio
  openbus-read-mask openbus-alias openbus-riot-decode openbus-cart-chain
  f8-reset-any f8 f6-reset-any f6 f4-reset-any f4)
if(NOT TWX_DISCOVERED_VARIANTS STREQUAL TWX_EXPECTED_PROBE_VARIANTS)
  message(FATAL_ERROR
    "FIXTURE_DISCOVERY_FAILURE: listed variants '${TWX_DISCOVERED_VARIANTS}' do not match the bounded inventory '${TWX_EXPECTED_PROBE_VARIANTS}'")
endif()
set(TWX_EXTENT_KEYS "")
foreach(TWX_EXTENT_ENTRY IN LISTS TWX_PROBE_EXTENTS)
  if(NOT TWX_EXTENT_ENTRY MATCHES "^([^=]+)=([0-9]+)$")
    message(FATAL_ERROR "FIXTURE_EXTENT_INVALID: ${TWX_EXTENT_ENTRY}")
  endif()
  list(APPEND TWX_EXTENT_KEYS "${CMAKE_MATCH_1}")
endforeach()
if(NOT TWX_EXTENT_KEYS STREQUAL TWX_EXPECTED_PROBE_VARIANTS)
  message(FATAL_ERROR "FIXTURE_EXTENT_INVALID: keys do not match the exact fixture inventory")
endif()

file(SHA256 "${TWX_PROJECT_ROOT}/tests/fixtures/diagnostic_recipe.c"
  TWX_CURRENT_RECIPE_SHA256)
file(READ "${TWX_PROJECT_ROOT}/tests/fixtures/PROVENANCE.md"
  TWX_PROVENANCE_TEXT)
foreach(TWX_VARIANT IN LISTS TWX_DISCOVERED_VARIANTS)
  set(TWX_PROBE_IMAGE "${TWX_PROBE_FIXTURE_DIR}/${TWX_VARIANT}.bin")
  twx_run_timed_stage("${TWX_VARIANT} probe fixture generation"
    "${TWX_CORE_BUILD}/bin/diagnostic_recipe${TWX_EXECUTABLE_SUFFIX}"
    "${TWX_PROBE_IMAGE}" "${TWX_VARIANT}"
  )
  file(SIZE "${TWX_PROBE_IMAGE}" TWX_PROBE_SIZE)
  twx_probe_extent("${TWX_VARIANT}" "${TWX_PROBE_EXTENTS}" TWX_PROBE_EXPECTED_SIZE)
  twx_probe_extent_matches("${TWX_VARIANT}" "${TWX_PROBE_EXTENTS}" "${TWX_PROBE_SIZE}" TWX_PROBE_SIZE_MATCH)
  if(NOT TWX_PROBE_SIZE_MATCH)
    message(FATAL_ERROR
      "FIXTURE_IDENTITY_MISMATCH: ${TWX_VARIANT} probe has ${TWX_PROBE_SIZE} bytes, expected ${TWX_PROBE_EXPECTED_SIZE}")
  endif()
  file(SHA256 "${TWX_PROBE_IMAGE}" TWX_PROBE_SHA256)
  message(STATUS
    "FIXTURE_ARTIFACT: ${TWX_VARIANT} bytes=${TWX_PROBE_SIZE} sha256=${TWX_PROBE_SHA256}")
  set(TWX_PROBE_IDENTITY_ROW
    "| ${TWX_VARIANT} | ${TWX_CURRENT_RECIPE_SHA256} | ${TWX_PROBE_SHA256} |")
  string(FIND "${TWX_PROVENANCE_TEXT}" "${TWX_PROBE_IDENTITY_ROW}"
    TWX_PROBE_IDENTITY_POSITION)
  if(TWX_PROBE_IDENTITY_POSITION EQUAL -1)
    message(FATAL_ERROR
      "FIXTURE_IDENTITY_MISMATCH: ${TWX_VARIANT} source/image identity is absent from PROVENANCE.md")
  endif()
endforeach()

file(GLOB TWX_PROBE_FILES RELATIVE "${TWX_PROBE_FIXTURE_DIR}"
  "${TWX_PROBE_FIXTURE_DIR}/*")
list(SORT TWX_PROBE_FILES)
set(TWX_EXPECTED_PROBE_FILES
  boot-variant.bin boot.bin console.bin console-variant.bin input.bin
  input-variant.bin riot-ports.bin riot-ports-variant.bin riot-timer.bin
  riot-timer-variant.bin timed-wsync.bin timed-wsync-variant.bin
  audio.bin audio-variant.bin stack.bin edge.bin object-probe.bin
  frame-probe.bin audio-probe.bin frame-stall.bin input-probe.bin
  latency-probe.bin openbus-frame.bin openbus-input.bin
  openbus-rmw-frame.bin openbus-audio.bin openbus-read-mask.bin
  openbus-alias.bin openbus-riot-decode.bin openbus-cart-chain.bin
  f8-reset-any.bin f8.bin
  f6-reset-any.bin f6.bin f4-reset-any.bin f4.bin)
list(SORT TWX_EXPECTED_PROBE_FILES)
if(NOT TWX_PROBE_FILES STREQUAL TWX_EXPECTED_PROBE_FILES)
  message(FATAL_ERROR
    "FIXTURE_INVENTORY_MISMATCH: generated probe inventory '${TWX_PROBE_FILES}' differs from '${TWX_EXPECTED_PROBE_FILES}'")
endif()

# Phase 45 SWEEP-03: the authored sweep is a canonical stage on a dedicated
# driver build. The harness option is never set on the SDL-free core build, so
# the core build keeps its source identity and stays harness-free (Pitfall 9).
set(TWX_SWEEP_BUILD "${TWX_CHECK_ROOT}/sweep-driver")
set(TWX_SWEEP_EXE
  "${TWX_SWEEP_BUILD}/tests/titles/twx_title_replay${TWX_EXECUTABLE_SUFFIX}")
set(TWX_SWEEP_RECIPE
  "${TWX_SWEEP_BUILD}/bin/diagnostic_recipe${TWX_EXECUTABLE_SUFFIX}")
set(TWX_SWEEP_FIXTURE_DIR "${TWX_CHECK_ROOT}/sweep-fixtures")
set(TWX_SWEEP_WORK "${TWX_CHECK_ROOT}/sweep-work")
set(TWX_SWEEP_REPORT "${TWX_CHECK_ROOT}/sweep-report.txt")
set(TWX_SWEEP_CONTROLS_DIR "${TWX_CHECK_ROOT}/sweep-controls")
# Phase 51 gap-closure D-01: the per-program bound is a liveness limit, not a
# performance assertion. Regular mode keeps the measured 10 s (the slowest
# authored program took 0.69 s); sanitized mode resolves 60 s because ASan+UBSan
# overhead made the first remote tag run exceed 10 s at input-probe.a26. The
# correctness checks, fault taxonomy and controls are unchanged (D-02).
include("${TWX_PROJECT_ROOT}/scripts/sweep-bound.cmake")
twx_resolve_sweep_timeout(TWX_SWEEP_TIMEOUT "${TWX_ENABLE_SANITIZERS}")
message(STATUS
  "SWEEP_TIMEOUT_BOUND: ${TWX_SWEEP_TIMEOUT} mode=${TWX_ENABLE_SANITIZERS}")

twx_run_timed_stage("dedicated title replay driver configure"
  "${CMAKE_COMMAND}" -S "${TWX_PROJECT_ROOT}" -B "${TWX_SWEEP_BUILD}"
  -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
  -DTWX_BUILD_TITLE_REPLAY_HARNESS=ON -DTWX_ENABLE_SDL3_HOST=OFF
  "-DTWX_ENABLE_SANITIZERS=${TWX_ENABLE_SANITIZERS}"
  "-DTWX_ENABLE_IO_COUNTERS=${TWX_ENABLE_IO_COUNTERS}")
twx_run_timed_stage("dedicated title replay driver build"
  "${CMAKE_COMMAND}" --build "${TWX_SWEEP_BUILD}" --config Release
  --target twx_title_replay diagnostic_recipe --parallel)

# The caller owns and pre-creates the fixture directory; the script authors the
# authored roster into it only when it is empty.
file(MAKE_DIRECTORY "${TWX_SWEEP_FIXTURE_DIR}")

twx_run_marked_stage("authored compatibility sweep"
  SWEEP_PASSED SWEEP_KEYED_ROUNDTRIP_PASS --
  "${CMAKE_COMMAND}"
  "-DTWX_SWEEP_EXE=${TWX_SWEEP_EXE}"
  "-DTWX_SWEEP_RECIPE=${TWX_SWEEP_RECIPE}"
  "-DTWX_SWEEP_FIXTURE_DIR=${TWX_SWEEP_FIXTURE_DIR}"
  "-DTWX_SWEEP_WORK=${TWX_SWEEP_WORK}"
  "-DTWX_SWEEP_REPORT=${TWX_SWEEP_REPORT}"
  -DTWX_SWEEP_MODE=authored
  -DTWX_SWEEP_CALL_CAP=400
  "-DTWX_SWEEP_TIMEOUT=${TWX_SWEEP_TIMEOUT}"
  -DTWX_SWEEP_EXPECTED=strict
  -DTWX_SWEEP_ROUNDTRIP=ON
  -P "${TWX_PROJECT_ROOT}/scripts/sweep.cmake")

# The planted, zero, drop, expected, ratchet-drop, rise, refused-authored,
# timeout, sentinel, nonzero-exit and invalid-receipt controls run as one
# guarded parent invocation. The planted, rise and sentinel controls exit zero
# with SWEEP_CONTROLS_PASSED; every other control exits nonzero, so a timeout
# can never be read as a pass.
file(MAKE_DIRECTORY "${TWX_SWEEP_CONTROLS_DIR}"
  "${TWX_SWEEP_CONTROLS_DIR}/zero"
  "${TWX_SWEEP_CONTROLS_DIR}/drop"
  "${TWX_SWEEP_CONTROLS_DIR}/planted"
  "${TWX_SWEEP_CONTROLS_DIR}/refused"
  "${TWX_SWEEP_CONTROLS_DIR}/timeout")

function(twx_author_sweep_control_fixture DIR GUEST)
  # The optional third argument selects the image extension; it defaults to a26
  # so the drop and timeout fixtures are unchanged. The planted control passes
  # bin to prove a .bin-named image with a matching manifest is admitted with
  # identity=digest and mapper_source=declared.
  set(TWX_CONTROL_EXT "a26")
  if(ARGC GREATER 2 AND NOT "${ARGV2}" STREQUAL "")
    set(TWX_CONTROL_EXT "${ARGV2}")
  endif()
  execute_process(
    COMMAND "${TWX_SWEEP_RECIPE}" "${DIR}/${GUEST}.${TWX_CONTROL_EXT}" "${GUEST}"
    RESULT_VARIABLE TWX_CONTROL_RECIPE_RESULT
    OUTPUT_VARIABLE TWX_CONTROL_RECIPE_OUTPUT
    ERROR_VARIABLE TWX_CONTROL_RECIPE_ERROR
    TIMEOUT 60
  )
  if(NOT "${TWX_CONTROL_RECIPE_RESULT}" STREQUAL "0")
    message(FATAL_ERROR
      "HARNESS_FAILURE: a sweep control fixture could not be generated")
  endif()
  file(SHA256 "${DIR}/${GUEST}.${TWX_CONTROL_EXT}" TWX_CONTROL_GUEST_SHA256)
  file(SIZE "${DIR}/${GUEST}.${TWX_CONTROL_EXT}" TWX_CONTROL_GUEST_SIZE)
  file(WRITE "${DIR}/${GUEST}.manifest"
    "title=${GUEST}\n"
    "mapper=unbanked-4k\n"
    "image=${GUEST}.${TWX_CONTROL_EXT}\n"
    "extent=${TWX_CONTROL_GUEST_SIZE}\n"
    "sha256=${TWX_CONTROL_GUEST_SHA256}\n"
    "chunk=228\n"
    "call_cap=400\n")
endfunction()

# The planted control must land in exactly one fault group, so its directory
# holds only the frame-stall guest. Drop and timeout each hold the frame-probe
# guest; zero is an empty directory.
twx_author_sweep_control_fixture(
  "${TWX_SWEEP_CONTROLS_DIR}/planted" frame-stall bin)
twx_author_sweep_control_fixture(
  "${TWX_SWEEP_CONTROLS_DIR}/drop" frame-probe)
twx_author_sweep_control_fixture(
  "${TWX_SWEEP_CONTROLS_DIR}/timeout" frame-probe)

# The refused-authored control holds one wrong-size image whose basename matches
# a frozen authored row (frame-probe). With no manifest, extent inference
# refuses it, so the driver writes class=refused fault=refused:extent while
# still carrying the row's expected class and fault. The rank comparison must
# report a drop (or an equal-rank mismatch), never a harness invalid-receipt
# failure.
string(REPEAT "A" 100 TWX_SWEEP_REFUSED_BYTES)
file(WRITE "${TWX_SWEEP_CONTROLS_DIR}/refused/frame-probe.a26"
  "${TWX_SWEEP_REFUSED_BYTES}")

twx_run_marked_stage("compatibility sweep controls"
  SWEEP_CONTROLS_PASSED SWEEP_KEYED_CONTROLS_PASSED --
  "${CMAKE_COMMAND}"
  "-DTWX_SWEEP_EXE=${TWX_SWEEP_EXE}"
  "-DTWX_SWEEP_FIXTURE_DIR=${TWX_SWEEP_FIXTURE_DIR}"
  "-DTWX_SWEEP_WORK=${TWX_SWEEP_CONTROLS_DIR}/work"
  "-DTWX_SWEEP_REPORT=${TWX_SWEEP_CONTROLS_DIR}/report.txt"
  -DTWX_SWEEP_MODE=authored
  -DTWX_SWEEP_EXPECTED=strict
  -DTWX_SWEEP_CONTROL=planted
  -DTWX_SWEEP_CONTROL_DEPTH=0
  -DTWX_SWEEP_ROUNDTRIP_IN_AUTHORED_STAGE=ON
  "-DTWX_SWEEP_ZERO_FIXTURE_DIR=${TWX_SWEEP_CONTROLS_DIR}/zero"
  "-DTWX_SWEEP_DROP_FIXTURE_DIR=${TWX_SWEEP_CONTROLS_DIR}/drop"
  "-DTWX_SWEEP_PLANTED_FIXTURE_DIR=${TWX_SWEEP_CONTROLS_DIR}/planted"
  "-DTWX_SWEEP_REFUSED_FIXTURE_DIR=${TWX_SWEEP_CONTROLS_DIR}/refused"
  "-DTWX_SWEEP_TIMEOUT_FIXTURE_DIR=${TWX_SWEEP_CONTROLS_DIR}/timeout"
  -P "${TWX_PROJECT_ROOT}/scripts/sweep.cmake")

set(ENV{TWX_DIAGNOSTIC_PROBE_DIR} "${TWX_PROBE_FIXTURE_DIR}")
twx_check_ctest_inventory("${TWX_CORE_BUILD}" core ${TWX_REQUIRED_CORE_TESTS})

if(CMAKE_HOST_WIN32)
  set(TWX_TEMP_PARENT "$ENV{TEMP}")
else()
  set(TWX_TEMP_PARENT "$ENV{TMPDIR}")
  if(TWX_TEMP_PARENT STREQUAL "")
    set(TWX_TEMP_PARENT "/tmp")
  endif()
endif()
if(TWX_TEMP_PARENT STREQUAL "" OR NOT IS_DIRECTORY "${TWX_TEMP_PARENT}")
  message(FATAL_ERROR "HARNESS_FAILURE: no writable host temporary directory is available")
endif()
file(REAL_PATH "${TWX_TEMP_PARENT}" TWX_TEMP_PARENT_REAL)
set(TWX_TEMP_PARENT_PATH "${TWX_TEMP_PARENT_REAL}")
set(TWX_EXTERNAL_ROOT
  "${TWX_TEMP_PARENT_REAL}/twentysixhundo-01-04-${TWX_CHECK_TOKEN}")
set(TWX_PROJECT_ROOT_PATH "${TWX_PROJECT_ROOT}")
cmake_path(IS_PREFIX TWX_PROJECT_ROOT_PATH
  "${TWX_EXTERNAL_ROOT}" NORMALIZE TWX_EXTERNAL_PATH_IS_IN_PROJECT)
if(TWX_EXTERNAL_PATH_IS_IN_PROJECT OR
   TWX_EXTERNAL_ROOT STREQUAL TWX_PROJECT_ROOT)
  message(FATAL_ERROR "HARNESS_FAILURE: temporary work directory is inside the source/build tree")
endif()
if(EXISTS "${TWX_EXTERNAL_ROOT}" OR IS_SYMLINK "${TWX_EXTERNAL_ROOT}")
  message(FATAL_ERROR "HARNESS_FAILURE: unique consumer temporary directory already exists")
endif()
file(MAKE_DIRECTORY "${TWX_EXTERNAL_ROOT}")
file(REAL_PATH "${TWX_EXTERNAL_ROOT}" TWX_EXTERNAL_ROOT_REAL)
cmake_path(IS_PREFIX TWX_TEMP_PARENT_PATH
  "${TWX_EXTERNAL_ROOT_REAL}" NORMALIZE TWX_EXTERNAL_IS_WITHIN_TEMP)
if(NOT TWX_EXTERNAL_IS_WITHIN_TEMP OR
   TWX_EXTERNAL_ROOT_REAL STREQUAL TWX_TEMP_PARENT_REAL)
  message(FATAL_ERROR "HARNESS_FAILURE: temporary work directory escaped its selected parent")
endif()
cmake_path(IS_PREFIX TWX_PROJECT_ROOT_PATH
  "${TWX_EXTERNAL_ROOT_REAL}" NORMALIZE TWX_EXTERNAL_IS_IN_PROJECT)
if(TWX_EXTERNAL_IS_IN_PROJECT OR
   TWX_EXTERNAL_ROOT_REAL STREQUAL TWX_PROJECT_ROOT)
  message(FATAL_ERROR "HARNESS_FAILURE: temporary work directory is inside the source/build tree")
endif()
set(TWX_EXTERNAL_ROOT "${TWX_EXTERNAL_ROOT_REAL}")
set(TWX_EXTERNAL_OWNER_MARKER "${TWX_EXTERNAL_ROOT}/.twx-check-owner")
file(WRITE "${TWX_EXTERNAL_OWNER_MARKER}" "${TWX_CHECK_TOKEN}\n")
set(TWX_INSTALL_STAGE "${TWX_EXTERNAL_ROOT}/install-stage")
set(TWX_INSTALL_RELOCATED "${TWX_EXTERNAL_ROOT}/install-relocated")

twx_run_timed_stage("core install"
  "${CMAKE_COMMAND}" --install "${TWX_CORE_BUILD}"
  --prefix "${TWX_INSTALL_STAGE}" --config Release
)
twx_run_timed_stage("install relocation"
  "${CMAKE_COMMAND}" -E rename "${TWX_INSTALL_STAGE}" "${TWX_INSTALL_RELOCATED}"
)
if(NOT IS_DIRECTORY "${TWX_INSTALL_RELOCATED}" OR
   EXISTS "${TWX_INSTALL_STAGE}")
  message(FATAL_ERROR "relocated install is missing or original install prefix remains")
endif()
if(TWX_PERF_HANDOFF)
  # Installation may run ranlib (macOS), changing archive index metadata.
  # Timing consumes this exact relocated installed artifact, not the build copy.
  file(SHA256 "${TWX_INSTALL_RELOCATED}/lib/libtwentysixhundo.a" HASH)
  file(WRITE "${TWX_CORE_BUILD}/.twx-archive-identity" "${HASH}")
endif()

set(TWX_EXPORTS_FILE
  "${TWX_INSTALL_RELOCATED}/lib/cmake/twentysixhundo/twentysixhundoTargets.cmake")
if(NOT EXISTS "${TWX_EXPORTS_FILE}")
  message(FATAL_ERROR "installed exported target metadata is missing")
endif()
file(READ "${TWX_EXPORTS_FILE}" TWX_EXPORTS_TEXT)
string(FIND "${TWX_EXPORTS_TEXT}" "${TWX_PROJECT_ROOT}" TWX_EXPORT_SOURCE_LEAK)
if(NOT TWX_EXPORT_SOURCE_LEAK EQUAL -1)
  message(FATAL_ERROR "PACKAGE_METADATA_LEAK: exported target contains the source/build root")
endif()
string(FIND "${TWX_EXPORTS_TEXT}" "-fsanitize" TWX_EXPORT_SANITIZER_LEAK)
if(TWX_EXPORTS_TEXT MATCHES "SDL")
  message(FATAL_ERROR "PACKAGE_METADATA_LEAK: native export acquired SDL requirements")
endif()
file(READ "${TWX_INSTALL_RELOCATED}/include/twentysixhundo/twentysixhundo.h" TWX_PUBLIC_HEADER_TEXT)
if(TWX_PUBLIC_HEADER_TEXT MATCHES "SDL")
  message(FATAL_ERROR "PACKAGE_METADATA_LEAK: native public header acquired SDL")
endif()
if(NOT TWX_EXPORT_SANITIZER_LEAK EQUAL -1)
  message(FATAL_ERROR
    "PACKAGE_METADATA_LEAK: private sanitizer flags reached the installed core")
endif()
message(STATUS "PACKAGE_METADATA_AUDIT: installed target export contains no source/build root")

set(TWX_EXTERNAL_SOURCE "${TWX_EXTERNAL_ROOT}/source")
set(TWX_EXTERNAL_CONSUMER_SOURCE "${TWX_EXTERNAL_SOURCE}/consumer")
set(TWX_EXTERNAL_CONSUMER_BUILD "${TWX_EXTERNAL_ROOT}/build")
file(MAKE_DIRECTORY "${TWX_EXTERNAL_CONSUMER_SOURCE}" "${TWX_EXTERNAL_SOURCE}/fixtures")
twx_run_timed_stage("external consumer source copy"
  "${CMAKE_COMMAND}" -E copy
  "${TWX_PROJECT_ROOT}/tests/consumer/CMakeLists.txt"
  "${TWX_PROJECT_ROOT}/tests/consumer/main.c"
  "${TWX_PROJECT_ROOT}/tests/consumer/game2048.c"
  "${TWX_PROJECT_ROOT}/tests/consumer/game2048_play.c"
  "${TWX_PROJECT_ROOT}/tests/consumer/cpu_stack.c"
  "${TWX_PROJECT_ROOT}/tests/consumer/cpu_edge.c"
  "${TWX_PROJECT_ROOT}/tests/consumer/object_probe.c"
  "${TWX_PROJECT_ROOT}/tests/consumer/fseries.c"
  "${TWX_PROJECT_ROOT}/tests/consumer/f8game_play.c"
  "${TWX_PROJECT_ROOT}/tests/consumer/beacon_relay_play.c"
  "${TWX_PROJECT_ROOT}/tests/consumer/snapshot_continue.c"
  "${TWX_PROJECT_ROOT}/tests/consumer/open_bus.c"
  "${TWX_PROJECT_ROOT}/tests/consumer/package_version.cmake"
  "${TWX_PROJECT_ROOT}/tests/consumer/game2048_play_controls.cmake"
  "${TWX_PROJECT_ROOT}/tests/consumer/game2048_controls.cmake"
  "${TWX_PROJECT_ROOT}/tests/consumer/input_controls.cmake"
  "${TWX_PROJECT_ROOT}/tests/consumer/console_controls.cmake"
  "${TWX_PROJECT_ROOT}/tests/consumer/beacon_relay_run.cmake"
  "${TWX_PROJECT_ROOT}/tests/consumer/beacon_relay_control.cmake"
  "${TWX_EXTERNAL_CONSUMER_SOURCE}"
)
twx_run_timed_stage("independent oracle and fixture copy"
  "${CMAKE_COMMAND}" -E copy
  "${TWX_PROJECT_ROOT}/tests/fixtures/diagnostic_expectations.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/game2048_expectations.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/game2048_play_expectations.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/game2048_play_oracle.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/stack_guest_expectations.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/edge_guest_expectations.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/tia_object_probe_expectations.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/tia_object_probe_video_expectations.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/fseries_guest_expectations.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/snapshot_continue_fixture.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/f8game_contract.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/f8game_expectations.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/f8game_oracle.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/game2048_video_expectations.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/game2048_host_expectations.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/palette_expectations.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/palette_pal_expectations.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/game2048_scenario_expectations.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/tia_audio_model.h"
  "${TWX_EXTERNAL_SOURCE}/fixtures"
)
file(MAKE_DIRECTORY "${TWX_EXTERNAL_SOURCE}/fixtures/beacon_relay")
twx_run_timed_stage("independent Beacon Relay oracle copy"
  "${CMAKE_COMMAND}" -E copy
  "${TWX_PROJECT_ROOT}/tests/fixtures/beacon_relay/route_contract.h"
  "${TWX_PROJECT_ROOT}/tests/fixtures/beacon_relay/route_model.h"
  "${TWX_EXTERNAL_SOURCE}/fixtures/beacon_relay"
)
set(TWX_EXTERNAL_PROBE_SOURCES ${TWX_EXPECTED_PROBE_FILES})
list(TRANSFORM TWX_EXTERNAL_PROBE_SOURCES
  PREPEND "${TWX_PROBE_FIXTURE_DIR}/")
twx_run_timed_stage("admitted fixture copy"
  "${CMAKE_COMMAND}" -E copy
  "${TWX_FIXTURE}" "${TWX_VARIANT_FIXTURE}"
  "${TWX_GAME2048_IMAGE}"
  "${TWX_SCENARIO_2048_ATTAINED_IMAGE}"
  "${TWX_SCENARIO_NO_MOVES_IMAGE}"
  "${TWX_F8GAME_IMAGE}"
  ${TWX_EXTERNAL_PROBE_SOURCES}
  "${TWX_EXTERNAL_ROOT}"
)
set(TWX_EXTERNAL_BOOT_IMAGE "${TWX_EXTERNAL_ROOT}/diagnostic.bin")
set(TWX_EXTERNAL_GAME2048_IMAGE "${TWX_EXTERNAL_ROOT}/game2048.bin")
set(TWX_EXTERNAL_VARIANT_IMAGE "${TWX_EXTERNAL_ROOT}/diagnostic-variant.bin")
set(TWX_EXTERNAL_AUDIO_IMAGE "${TWX_EXTERNAL_ROOT}/audio.bin")
set(TWX_EXTERNAL_AUDIO_VARIANT_IMAGE "${TWX_EXTERNAL_ROOT}/audio-variant.bin")
set(TWX_EXTERNAL_BEACON_F6_DIR "${TWX_EXTERNAL_ROOT}/beacon-relay/f6-16k")
set(TWX_EXTERNAL_BEACON_F4_DIR "${TWX_EXTERNAL_ROOT}/beacon-relay/f4-32k")
file(MAKE_DIRECTORY "${TWX_EXTERNAL_BEACON_F6_DIR}"
  "${TWX_EXTERNAL_BEACON_F4_DIR}")
set(TWX_EXTERNAL_BEACON_F6_IMAGE
  "${TWX_EXTERNAL_BEACON_F6_DIR}/beacon_relay.bin")
set(TWX_EXTERNAL_BEACON_F4_IMAGE
  "${TWX_EXTERNAL_BEACON_F4_DIR}/beacon_relay.bin")
twx_run_timed_stage("admitted Beacon Relay F6 consumer image copy"
  "${CMAKE_COMMAND}" -E copy "${TWX_BEACON_F6_IMAGE}"
  "${TWX_EXTERNAL_BEACON_F6_IMAGE}")
twx_run_timed_stage("admitted Beacon Relay F4 consumer image copy"
  "${CMAKE_COMMAND}" -E copy "${TWX_BEACON_F4_IMAGE}"
  "${TWX_EXTERNAL_BEACON_F4_IMAGE}")
file(SIZE "${TWX_EXTERNAL_BEACON_F6_IMAGE}" TWX_EXTERNAL_BEACON_F6_SIZE)
file(SIZE "${TWX_EXTERNAL_BEACON_F4_IMAGE}" TWX_EXTERNAL_BEACON_F4_SIZE)
file(SHA256 "${TWX_EXTERNAL_BEACON_F6_IMAGE}" TWX_EXTERNAL_BEACON_F6_SHA256)
file(SHA256 "${TWX_EXTERNAL_BEACON_F4_IMAGE}" TWX_EXTERNAL_BEACON_F4_SHA256)
if(NOT TWX_EXTERNAL_BEACON_F6_SIZE STREQUAL TWX_BEACON_F6_ADMITTED_SIZE OR
   NOT TWX_EXTERNAL_BEACON_F6_SHA256 STREQUAL TWX_BEACON_F6_ADMITTED_IMAGE_SHA256)
  message(FATAL_ERROR "CONTENT_IDENTITY_INVALID: copied F6 image differs from its admission report")
endif()
if(NOT TWX_EXTERNAL_BEACON_F4_SIZE STREQUAL TWX_BEACON_F4_ADMITTED_SIZE OR
   NOT TWX_EXTERNAL_BEACON_F4_SHA256 STREQUAL TWX_BEACON_F4_ADMITTED_IMAGE_SHA256)
  message(FATAL_ERROR "CONTENT_IDENTITY_INVALID: copied F4 image differs from its admission report")
endif()
file(SHA256 "${TWX_EXTERNAL_SOURCE}/fixtures/beacon_relay/route_contract.h"
  TWX_EXTERNAL_BEACON_CONTRACT_SHA256)
file(SHA256 "${TWX_EXTERNAL_SOURCE}/fixtures/beacon_relay/route_model.h"
  TWX_EXTERNAL_BEACON_MODEL_SHA256)
if(NOT TWX_EXTERNAL_BEACON_CONTRACT_SHA256 STREQUAL TWX_BEACON_F6_ADMITTED_CONTRACT_SHA256 OR
   NOT TWX_EXTERNAL_BEACON_CONTRACT_SHA256 STREQUAL TWX_BEACON_F4_ADMITTED_CONTRACT_SHA256 OR
   NOT TWX_EXTERNAL_BEACON_MODEL_SHA256 STREQUAL TWX_BEACON_F6_ADMITTED_MODEL_SHA256 OR
   NOT TWX_EXTERNAL_BEACON_MODEL_SHA256 STREQUAL TWX_BEACON_F4_ADMITTED_MODEL_SHA256)
  message(FATAL_ERROR "CONTENT_IDENTITY_INVALID: copied Beacon Relay oracle differs from its admission reports")
endif()
get_filename_component(TWX_EXTERNAL_BEACON_F6_REAL "${TWX_EXTERNAL_BEACON_F6_IMAGE}" REALPATH)
get_filename_component(TWX_EXTERNAL_BEACON_F4_REAL "${TWX_EXTERNAL_BEACON_F4_IMAGE}" REALPATH)
if(TWX_EXTERNAL_BEACON_F6_REAL STREQUAL TWX_EXTERNAL_BEACON_F4_REAL OR
   TWX_EXTERNAL_BEACON_F6_REAL STREQUAL TWX_BEACON_F6_IMAGE OR
   TWX_EXTERNAL_BEACON_F4_REAL STREQUAL TWX_BEACON_F4_IMAGE)
  message(FATAL_ERROR "HARNESS_FAILURE: external Beacon board inputs are not distinct copies")
endif()
file(WRITE "${TWX_EXTERNAL_ROOT}/scenario-identities.cmake"
  "set(TWX_ATTAINED_SHA256 ${TWX_SCENARIO_2048_ATTAINED_IMAGE_SHA256})\n"
  "set(TWX_NO_MOVES_SHA256 ${TWX_SCENARIO_NO_MOVES_IMAGE_SHA256})\n"
  "set(TWX_BASELINE_SHA256 ${TWX_GAME2048_IMAGE_SHA256})\n")

if(TWX_BUILD_HOST)
  file(MAKE_DIRECTORY "${TWX_EXTERNAL_SOURCE}/scripts")
  file(COPY "${TWX_PROJECT_ROOT}/scripts/verify-required-tests.cmake"
    "${TWX_PROJECT_ROOT}/scripts/perf-paths.cmake"
    "${TWX_PROJECT_ROOT}/scripts/perf-snapshot-report.cmake"
    "${TWX_PROJECT_ROOT}/scripts/launch-beacon-relay.sh"
    "${TWX_PROJECT_ROOT}/scripts/check.cmake" "${TWX_PROJECT_ROOT}/scripts/qualify.cmake"
    DESTINATION "${TWX_EXTERNAL_SOURCE}/scripts")
  file(COPY "${TWX_PROJECT_ROOT}/tests/required-tests.cmake"
    DESTINATION "${TWX_EXTERNAL_SOURCE}/tests")
  file(COPY "${TWX_PROJECT_ROOT}/hosts/sdl3" DESTINATION "${TWX_EXTERNAL_SOURCE}/hosts")
  if(IS_DIRECTORY "${TWX_PROJECT_ROOT}/tests/host")
    file(COPY "${TWX_PROJECT_ROOT}/tests/host" DESTINATION "${TWX_EXTERNAL_SOURCE}/tests")
  endif()
  # The relocated tests/host sources include the shared portable stat helper by
  # relative path, so stage it alongside them.
  file(COPY "${TWX_PROJECT_ROOT}/tests/portable_stat.h"
    DESTINATION "${TWX_EXTERNAL_SOURCE}/tests")
  # The SDL3 host's PCM lane builds the authored fixture recipe so its host
  # advance runs over the real "audio-probe" guest. Stage that recipe and its
  # two headers into the relocated tree at the path the host project includes.
  file(MAKE_DIRECTORY "${TWX_EXTERNAL_SOURCE}/tests/fixtures")
  file(COPY "${TWX_PROJECT_ROOT}/tests/fixtures/diagnostic_recipe.c"
    "${TWX_PROJECT_ROOT}/tests/fixtures/diagnostic_recipe_internal.h"
    "${TWX_PROJECT_ROOT}/tests/fixtures/diagnostic_expectations.h"
    "${TWX_PROJECT_ROOT}/tests/fixtures/restore_guest.h"
    "${TWX_PROJECT_ROOT}/tests/fixtures/board_state_guest.h"
    DESTINATION "${TWX_EXTERNAL_SOURCE}/tests/fixtures")
  file(MAKE_DIRECTORY "${TWX_EXTERNAL_SOURCE}/tests/perf")
  file(COPY "${TWX_PROJECT_ROOT}/tests/perf/game2048_perf.c" "${TWX_PROJECT_ROOT}/tests/perf/game2048_controls.cmake" "${TWX_PROJECT_ROOT}/tests/perf/launch_probe.c"
    DESTINATION "${TWX_EXTERNAL_SOURCE}/tests/perf")
endif()

twx_run_timed_stage("external consumer configure"
  "${CMAKE_COMMAND}"
  -S "${TWX_EXTERNAL_CONSUMER_SOURCE}"
  -B "${TWX_EXTERNAL_CONSUMER_BUILD}"
  -DCMAKE_BUILD_TYPE=Release
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
  "-DTWX_BUILD_HOST=${TWX_BUILD_HOST}"
  "-DTWX_HEADLESS_SOURCE=${TWX_PROJECT_ROOT}"
  "-DTWX_PACKAGE_PREFIX=${TWX_INSTALL_RELOCATED}"
  "-DTWX_DIAGNOSTIC_IMAGE=${TWX_EXTERNAL_BOOT_IMAGE}"
  "-DTWX_DIAGNOSTIC_VARIANT_IMAGE=${TWX_EXTERNAL_VARIANT_IMAGE}"
  "-DTWX_DIAGNOSTIC_AUDIO_IMAGE=${TWX_EXTERNAL_AUDIO_IMAGE}"
  "-DTWX_DIAGNOSTIC_AUDIO_VARIANT_IMAGE=${TWX_EXTERNAL_AUDIO_VARIANT_IMAGE}"
  "-DTWX_CPU_STACK_IMAGE=${TWX_EXTERNAL_ROOT}/stack.bin"
  "-DTWX_CPU_EDGE_IMAGE=${TWX_EXTERNAL_ROOT}/edge.bin"
  "-DTWX_OBJECT_PROBE_IMAGE=${TWX_EXTERNAL_ROOT}/object-probe.bin"
  "-DTWX_FSERIES_IMAGE_DIR=${TWX_EXTERNAL_ROOT}"
  "-DTWX_F8GAME_IMAGE=${TWX_EXTERNAL_ROOT}/f8game.bin"
  "-DTWX_BEACON_F6_IMAGE=${TWX_EXTERNAL_BEACON_F6_IMAGE}"
  "-DTWX_BEACON_F4_IMAGE=${TWX_EXTERNAL_BEACON_F4_IMAGE}"
  "-DTWX_GAME2048_IMAGE=${TWX_EXTERNAL_GAME2048_IMAGE}"
  "-DTWX_GAME2048_ATTAINED_IMAGE=${TWX_EXTERNAL_ROOT}/2048-attained.bin"
  "-DTWX_GAME2048_NO_MOVES_IMAGE=${TWX_EXTERNAL_ROOT}/no-moves.bin"
  "-DTWX_SCENARIO_IDENTITIES=${TWX_EXTERNAL_ROOT}/scenario-identities.cmake"
  "-DTWX_DIAGNOSTIC_IMAGE=${TWX_EXTERNAL_BOOT_IMAGE}"
  "-DTWX_ORIGINAL_PROJECT_ROOT=${TWX_PROJECT_ROOT}"
  "-DTWX_ENABLE_SANITIZERS=${TWX_ENABLE_SANITIZERS}"
  -DCMAKE_FIND_USE_PACKAGE_REGISTRY=FALSE
  -DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=FALSE
)
twx_run_timed_stage("external consumer build"
  "${CMAKE_COMMAND}" --build "${TWX_EXTERNAL_CONSUMER_BUILD}" --config Release --parallel
)
file(GLOB_RECURSE TWX_CONSUMER_ARTIFACTS LIST_DIRECTORIES FALSE
  "${TWX_EXTERNAL_CONSUMER_BUILD}/twx_installed_consumer${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/*/twx_installed_consumer${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/twx_game2048_consumer${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/*/twx_game2048_consumer${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/twx_game2048_play${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/*/twx_game2048_play${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/twx_f8game_play${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/*/twx_f8game_play${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/twx_beacon_relay_play${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/*/twx_beacon_relay_play${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/twx_cpu_stack_consumer${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/*/twx_cpu_stack_consumer${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/twx_cpu_edge_consumer${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/*/twx_cpu_edge_consumer${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/twx_object_probe_consumer${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/*/twx_object_probe_consumer${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/twx_fseries_consumer${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/*/twx_fseries_consumer${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/twx_snapshot_continue${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/*/twx_snapshot_continue${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/twx_installed_open_bus${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/*/twx_installed_open_bus${TWX_EXECUTABLE_SUFFIX}")
file(GLOB_RECURSE TWX_BEACON_ROUTE_ARTIFACTS LIST_DIRECTORIES FALSE
  "${TWX_EXTERNAL_CONSUMER_BUILD}/twx_beacon_relay_play${TWX_EXECUTABLE_SUFFIX}"
  "${TWX_EXTERNAL_CONSUMER_BUILD}/*/twx_beacon_relay_play${TWX_EXECUTABLE_SUFFIX}")
list(LENGTH TWX_BEACON_ROUTE_ARTIFACTS TWX_BEACON_ROUTE_ARTIFACT_COUNT)
if(NOT TWX_BEACON_ROUTE_ARTIFACT_COUNT EQUAL 1)
  message(FATAL_ERROR
    "QUALIFICATION_ARTIFACT_MISSING: expected one independently built Beacon route executable, found ${TWX_BEACON_ROUTE_ARTIFACT_COUNT}")
endif()
list(GET TWX_BEACON_ROUTE_ARTIFACTS 0 TWX_BEACON_ROUTE_ARTIFACT)
if(NOT EXISTS "${TWX_BEACON_ROUTE_ARTIFACT}")
  message(FATAL_ERROR "QUALIFICATION_ARTIFACT_MISSING: Beacon route executable is absent")
endif()
file(SHA256 "${TWX_BEACON_ROUTE_ARTIFACT}" TWX_BEACON_ROUTE_ARTIFACT_SHA256)
file(RELATIVE_PATH TWX_BEACON_ROUTE_ARTIFACT_RELATIVE
  "${TWX_EXTERNAL_CONSUMER_BUILD}" "${TWX_BEACON_ROUTE_ARTIFACT}")
message(STATUS
  "QUALIFICATION_ARTIFACT: consumer ${TWX_BEACON_ROUTE_ARTIFACT_RELATIVE} sha256=${TWX_BEACON_ROUTE_ARTIFACT_SHA256}")
list(FIND TWX_CONSUMER_ARTIFACTS "${TWX_BEACON_ROUTE_ARTIFACT}" TWX_BEACON_ROUTE_ARTIFACT_IN_AGGREGATE)
if(TWX_BEACON_ROUTE_ARTIFACT_IN_AGGREGATE EQUAL -1)
  message(FATAL_ERROR "QUALIFICATION_ARTIFACT_MISSING: Beacon route executable is absent from the consumer inventory")
endif()
if(TWX_BUILD_HOST)
  file(STRINGS "${TWX_EXTERNAL_CONSUMER_BUILD}/sdl3/host-targets.txt" TWX_HOST_TARGETS)
  file(STRINGS "${TWX_EXTERNAL_CONSUMER_BUILD}/sdl3/sdl-includes.txt" TWX_SDL_INCLUDES)
  if(NOT TWX_HOST_TARGETS)
    message(FATAL_ERROR "PACKAGE_METADATA_UNAVAILABLE: host executable inventory empty")
  endif()
  foreach(TWX_HOST_TARGET IN LISTS TWX_HOST_TARGETS)
    set(TWX_HOST_ARTIFACT "${TWX_EXTERNAL_CONSUMER_BUILD}/sdl3/${TWX_HOST_TARGET}${TWX_EXECUTABLE_SUFFIX}")
    if(NOT EXISTS "${TWX_HOST_ARTIFACT}")
      message(FATAL_ERROR "QUALIFICATION_ARTIFACT_MISSING: ${TWX_HOST_TARGET}")
    endif()
    list(APPEND TWX_CONSUMER_ARTIFACTS "${TWX_HOST_ARTIFACT}")
  endforeach()
endif()
if(NOT TWX_CONSUMER_ARTIFACTS)
  message(FATAL_ERROR "QUALIFICATION_ARTIFACT_MISSING: installed consumer executable was not located")
endif()
foreach(TWX_CONSUMER_ARTIFACT IN LISTS TWX_CONSUMER_ARTIFACTS)
  file(SHA256 "${TWX_CONSUMER_ARTIFACT}" TWX_CONSUMER_ARTIFACT_SHA256)
  file(RELATIVE_PATH TWX_CONSUMER_ARTIFACT_RELATIVE
    "${TWX_EXTERNAL_CONSUMER_BUILD}" "${TWX_CONSUMER_ARTIFACT}")
  message(STATUS
    "QUALIFICATION_ARTIFACT: consumer ${TWX_CONSUMER_ARTIFACT_RELATIVE} sha256=${TWX_CONSUMER_ARTIFACT_SHA256}")
endforeach()

set(TWX_COMPILE_METADATA
  "${TWX_EXTERNAL_CONSUMER_BUILD}/compile_commands.json")
if(EXISTS "${TWX_COMPILE_METADATA}")
  file(READ "${TWX_COMPILE_METADATA}" TWX_COMPILE_METADATA_TEXT)
  # The recorded command lines use the generator's path spelling. Windows may
  # see JSON-escaped backslashes (`D:\\a\\...`) or the MSYS POSIX form
  # (`/d/a/...`), and host paths are case-insensitive there. Normalize both
  # sides before comparing so the leak and relocated-include checks test real
  # paths on every host instead of silently matching nothing.
  string(REPLACE "\\\\" "/" TWX_COMPILE_METADATA_TEXT "${TWX_COMPILE_METADATA_TEXT}")
  string(REPLACE "\\" "/" TWX_COMPILE_METADATA_TEXT "${TWX_COMPILE_METADATA_TEXT}")
  string(TOLOWER "${TWX_COMPILE_METADATA_TEXT}" TWX_COMPILE_METADATA_NORMALIZED)
  function(twx_compile_path_forms PATH OUT_NATIVE OUT_POSIX)
    string(TOLOWER "${PATH}" _native)
    if(_native MATCHES "^([a-z]):/(.*)$")
      set(_posix "/${CMAKE_MATCH_1}/${CMAKE_MATCH_2}")
    else()
      set(_posix "${_native}")
    endif()
    set(${OUT_NATIVE} "${_native}" PARENT_SCOPE)
    set(${OUT_POSIX} "${_posix}" PARENT_SCOPE)
  endfunction()
  twx_compile_path_forms("${TWX_PROJECT_ROOT}"
    TWX_COMPILE_ROOT_NATIVE TWX_COMPILE_ROOT_POSIX)
  twx_compile_path_forms("${TWX_INSTALL_RELOCATED}/include"
    TWX_COMPILE_INCLUDE_NATIVE TWX_COMPILE_INCLUDE_POSIX)
  string(FIND "${TWX_COMPILE_METADATA_NORMALIZED}" "${TWX_COMPILE_ROOT_NATIVE}"
    TWX_COMPILE_SOURCE_LEAK)
  if(TWX_COMPILE_SOURCE_LEAK EQUAL -1)
    string(FIND "${TWX_COMPILE_METADATA_NORMALIZED}" "${TWX_COMPILE_ROOT_POSIX}"
      TWX_COMPILE_SOURCE_LEAK)
  endif()
  string(FIND "${TWX_COMPILE_METADATA_NORMALIZED}" "${TWX_COMPILE_INCLUDE_NATIVE}"
    TWX_COMPILE_INSTALLED_INCLUDE)
  if(TWX_COMPILE_INSTALLED_INCLUDE EQUAL -1)
    string(FIND "${TWX_COMPILE_METADATA_NORMALIZED}"
      "${TWX_COMPILE_INCLUDE_POSIX}" TWX_COMPILE_INSTALLED_INCLUDE)
  endif()
  if(NOT TWX_COMPILE_SOURCE_LEAK EQUAL -1)
    message(FATAL_ERROR "PACKAGE_METADATA_LEAK: consumer compile commands contain the source/build root")
  endif()
  if(TWX_COMPILE_INSTALLED_INCLUDE EQUAL -1)
    string(FIND "${TWX_COMPILE_METADATA_NORMALIZED}" "include"
      TWX_COMPILE_INCLUDE_WORD)
    if(TWX_COMPILE_INCLUDE_WORD EQUAL -1)
      set(TWX_COMPILE_INCLUDE_WORD 0)
    else()
      math(EXPR TWX_COMPILE_INCLUDE_WORD "${TWX_COMPILE_INCLUDE_WORD} - 200")
      if(TWX_COMPILE_INCLUDE_WORD LESS 0)
        set(TWX_COMPILE_INCLUDE_WORD 0)
      endif()
    endif()
    string(LENGTH "${TWX_COMPILE_METADATA_NORMALIZED}" TWX_COMPILE_METADATA_LENGTH)
    math(EXPR TWX_COMPILE_EXCERPT_END "${TWX_COMPILE_INCLUDE_WORD} + 400")
    if(TWX_COMPILE_EXCERPT_END GREATER TWX_COMPILE_METADATA_LENGTH)
      math(EXPR TWX_COMPILE_EXCERPT_LENGTH
        "${TWX_COMPILE_METADATA_LENGTH} - ${TWX_COMPILE_INCLUDE_WORD}")
    else()
      set(TWX_COMPILE_EXCERPT_LENGTH 400)
    endif()
    if(TWX_COMPILE_EXCERPT_LENGTH GREATER 0)
      string(SUBSTRING "${TWX_COMPILE_METADATA_NORMALIZED}"
        ${TWX_COMPILE_INCLUDE_WORD} ${TWX_COMPILE_EXCERPT_LENGTH}
        TWX_COMPILE_METADATA_EXCERPT)
    else()
      set(TWX_COMPILE_METADATA_EXCERPT "")
    endif()
    message(FATAL_ERROR
      "PACKAGE_METADATA_INVALID: consumer compile commands omit the relocated public include directory\nExpected ${TWX_COMPILE_INCLUDE_NATIVE} (or ${TWX_COMPILE_INCLUDE_POSIX})\nExcerpt: ${TWX_COMPILE_METADATA_EXCERPT}")
  endif()
  set(TWX_AUDIT_TARGETS
      "main.c|twx_installed_consumer"
      "game2048.c|twx_game2048_consumer"
      "game2048_play.c|twx_game2048_play"
      "f8game_play.c|twx_f8game_play"
      "beacon_relay_play.c|twx_beacon_relay_play"
      "cpu_stack.c|twx_cpu_stack_consumer"
      "cpu_edge.c|twx_cpu_edge_consumer"
      "object_probe.c|twx_object_probe_consumer"
      "fseries.c|twx_fseries_consumer"
      "snapshot_continue.c|twx_snapshot_continue"
      "open_bus.c|twx_installed_open_bus")
  if(TWX_BUILD_HOST)
    foreach(TWX_HOST_TARGET IN LISTS TWX_HOST_TARGETS)
      list(APPEND TWX_AUDIT_TARGETS "all|${TWX_HOST_TARGET}")
    endforeach()
  endif()
  foreach(TWX_CONSUMER_SOURCE_TARGET IN LISTS TWX_AUDIT_TARGETS)
    string(REPLACE "|" ";" TWX_SOURCE_TARGET_FIELDS
      "${TWX_CONSUMER_SOURCE_TARGET}")
    list(GET TWX_SOURCE_TARGET_FIELDS 0 TWX_CONSUMER_SOURCE)
    list(GET TWX_SOURCE_TARGET_FIELDS 1 TWX_CONSUMER_TARGET)
    file(STRINGS "${TWX_COMPILE_METADATA}" TWX_TARGET_COMPILE_LINES
      REGEX "\\\"command\\\".*CMakeFiles/${TWX_CONSUMER_TARGET}.dir")
    if(NOT TWX_TARGET_COMPILE_LINES)
      message(FATAL_ERROR
        "PACKAGE_METADATA_UNAVAILABLE: compile command for ${TWX_CONSUMER_TARGET} is absent")
    endif()
    foreach(TWX_TARGET_COMPILE_LINE IN LISTS TWX_TARGET_COMPILE_LINES)
      # Compare path spellings through the same normalization the relocated
      # include audit uses, so Windows escaped or MSYS forms match too.
      string(REPLACE "\\\\" "/" TWX_TARGET_COMPILE_NORMALIZED
        "${TWX_TARGET_COMPILE_LINE}")
      string(REPLACE "\\" "/" TWX_TARGET_COMPILE_NORMALIZED
        "${TWX_TARGET_COMPILE_NORMALIZED}")
      string(TOLOWER "${TWX_TARGET_COMPILE_NORMALIZED}"
        TWX_TARGET_COMPILE_NORMALIZED)
      twx_compile_path_forms("${TWX_EXTERNAL_CONSUMER_SOURCE}/beacon_relay_play.c"
        TWX_BEACON_ROUTE_SOURCE_NATIVE TWX_BEACON_ROUTE_SOURCE_POSIX)
      if(TWX_CONSUMER_TARGET STREQUAL "twx_beacon_relay_play")
        string(FIND "${TWX_TARGET_COMPILE_NORMALIZED}"
          "${TWX_BEACON_ROUTE_SOURCE_NATIVE}"
          TWX_BEACON_ROUTE_SOURCE_POSITION)
        if(TWX_BEACON_ROUTE_SOURCE_POSITION EQUAL -1)
          string(FIND "${TWX_TARGET_COMPILE_NORMALIZED}"
            "${TWX_BEACON_ROUTE_SOURCE_POSIX}"
            TWX_BEACON_ROUTE_SOURCE_POSITION)
        endif()
        if(TWX_BEACON_ROUTE_SOURCE_POSITION EQUAL -1)
          message(FATAL_ERROR
            "PACKAGE_METADATA_INVALID: Beacon route target was not compiled from its relocated consumer source")
        endif()
      endif()
      if(NOT TWX_CONSUMER_TARGET STREQUAL "twx_sdl3_launch_probe" AND
         NOT TWX_CONSUMER_TARGET STREQUAL "twx_sdl3_driver_probe")
        string(FIND "${TWX_TARGET_COMPILE_NORMALIZED}"
          "${TWX_COMPILE_INCLUDE_NATIVE}" INSTALLED_POSITION)
        if(INSTALLED_POSITION EQUAL -1)
          string(FIND "${TWX_TARGET_COMPILE_NORMALIZED}"
            "${TWX_COMPILE_INCLUDE_POSIX}" INSTALLED_POSITION)
        endif()
        if(INSTALLED_POSITION EQUAL -1)
          message(FATAL_ERROR "PACKAGE_METADATA_INVALID: ${TWX_CONSUMER_TARGET} omits installed headers")
        endif()
        if(TWX_CONSUMER_TARGET MATCHES "^twx_sdl3_")
          set(SDL_INCLUDE_FOUND FALSE)
          foreach(SDL_INCLUDE IN LISTS TWX_SDL_INCLUDES)
            twx_compile_path_forms("${SDL_INCLUDE}"
              SDL_INCLUDE_NATIVE SDL_INCLUDE_POSIX)
            string(FIND "${TWX_TARGET_COMPILE_NORMALIZED}"
              "${SDL_INCLUDE_NATIVE}" SDL_INCLUDE_POSITION)
            if(SDL_INCLUDE_POSITION EQUAL -1)
              string(FIND "${TWX_TARGET_COMPILE_NORMALIZED}"
                "${SDL_INCLUDE_POSIX}" SDL_INCLUDE_POSITION)
            endif()
            if(NOT SDL_INCLUDE_POSITION EQUAL -1)
              set(SDL_INCLUDE_FOUND TRUE)
            endif()
          endforeach()
          if(NOT SDL_INCLUDE_FOUND)
            message(FATAL_ERROR "PACKAGE_METADATA_INVALID: ${TWX_CONSUMER_TARGET} omits system SDL headers")
          endif()
        endif()
      endif()
      string(FIND "${TWX_TARGET_COMPILE_NORMALIZED}" "-std=c17" TWX_C17_FLAG_POSITION)
      string(FIND "${TWX_TARGET_COMPILE_NORMALIZED}" "/std:c17" TWX_MSVC_C17_FLAG_POSITION)
      if(TWX_C17_FLAG_POSITION EQUAL -1 AND
         TWX_MSVC_C17_FLAG_POSITION EQUAL -1)
        message(FATAL_ERROR
          "QUALIFICATION_C_STANDARD_MISMATCH: ${TWX_CONSUMER_TARGET} compile command omits C17: ${TWX_TARGET_COMPILE_LINE}")
      endif()
      string(FIND "${TWX_TARGET_COMPILE_NORMALIZED}" "-fsanitize=address,undefined"
        TWX_COMPILE_SANITIZER_POSITION)
      if(TWX_ENABLE_SANITIZERS AND TWX_COMPILE_SANITIZER_POSITION EQUAL -1)
        message(FATAL_ERROR
          "QUALIFICATION_SANITIZER_MISSING: ${TWX_CONSUMER_TARGET} compile omitted ASan/UBSan")
      endif()
    endforeach()
  endforeach()
  message(STATUS "PACKAGE_METADATA_AUDIT: all installed consumer targets use relocated headers and required C17/sanitizer flags")
else()
  message(FATAL_ERROR
    "PACKAGE_METADATA_UNAVAILABLE: ${CMAKE_GENERATOR} did not emit required compile_commands.json")
endif()

set(TWX_LINK_TARGETS twx_installed_consumer twx_game2048_consumer twx_game2048_play twx_f8game_play twx_beacon_relay_play twx_cpu_stack_consumer twx_cpu_edge_consumer twx_object_probe_consumer twx_fseries_consumer twx_snapshot_continue twx_installed_open_bus)
if(TWX_BUILD_HOST)
  list(APPEND TWX_LINK_TARGETS ${TWX_HOST_TARGETS})
endif()
foreach(TWX_CONSUMER_TARGET IN LISTS TWX_LINK_TARGETS)
  set(TWX_LINK_METADATA "")
  foreach(TWX_LINK_CANDIDATE IN ITEMS
      "${TWX_EXTERNAL_CONSUMER_BUILD}/CMakeFiles/${TWX_CONSUMER_TARGET}.dir/link.txt"
      "${TWX_EXTERNAL_CONSUMER_BUILD}/sdl3/CMakeFiles/${TWX_CONSUMER_TARGET}.dir/link.txt"
      "${TWX_EXTERNAL_CONSUMER_BUILD}/CMakeFiles/Release/${TWX_CONSUMER_TARGET}.dir/link.txt")
    if(EXISTS "${TWX_LINK_CANDIDATE}")
      list(APPEND TWX_LINK_METADATA "${TWX_LINK_CANDIDATE}")
    endif()
  endforeach()
  if(NOT TWX_LINK_METADATA)
    # The MSYS Makefiles generator inlines the link command in build.make
    # instead of writing a link.txt script. Keep the recipe lines that name
    # this target; they carry the real link command line.
    set(TWX_BUILD_MAKE
      "${TWX_EXTERNAL_CONSUMER_BUILD}/CMakeFiles/${TWX_CONSUMER_TARGET}.dir/build.make")
    if(EXISTS "${TWX_BUILD_MAKE}")
      file(READ "${TWX_BUILD_MAKE}" TWX_BUILD_MAKE_TEXT)
      string(REPLACE "\r" "" TWX_BUILD_MAKE_TEXT "${TWX_BUILD_MAKE_TEXT}")
      string(REPLACE "\n" ";" TWX_BUILD_MAKE_LINES "${TWX_BUILD_MAKE_TEXT}")
      set(TWX_LINK_RULE_TEXT "")
      set(TWX_IN_LINK_RULE FALSE)
      foreach(TWX_BUILD_MAKE_LINE IN LISTS TWX_BUILD_MAKE_LINES)
        if(TWX_IN_LINK_RULE)
          if(TWX_BUILD_MAKE_LINE MATCHES "^\t")
            string(APPEND TWX_LINK_RULE_TEXT "${TWX_BUILD_MAKE_LINE}\n")
          else()
            set(TWX_IN_LINK_RULE FALSE)
          endif()
        elseif(TWX_BUILD_MAKE_LINE MATCHES
               "^([^\t]*/)?${TWX_CONSUMER_TARGET}${TWX_EXECUTABLE_SUFFIX}:")
          set(TWX_IN_LINK_RULE TRUE)
        endif()
      endforeach()
      if(NOT TWX_LINK_RULE_TEXT STREQUAL "")
        set(TWX_LINK_RULE_FILE
          "${TWX_EXTERNAL_CONSUMER_BUILD}/CMakeFiles/${TWX_CONSUMER_TARGET}.dir/.twx-link-rule.txt")
        file(WRITE "${TWX_LINK_RULE_FILE}" "${TWX_LINK_RULE_TEXT}")
        list(APPEND TWX_LINK_METADATA "${TWX_LINK_RULE_FILE}")
      endif()
    endif()
  endif()
  if(NOT TWX_LINK_METADATA)
    file(GLOB TWX_LINK_DIAGNOSTIC
      "${TWX_EXTERNAL_CONSUMER_BUILD}/CMakeFiles/${TWX_CONSUMER_TARGET}.dir/*")
    message(FATAL_ERROR
      "PACKAGE_METADATA_UNAVAILABLE: link metadata for ${TWX_CONSUMER_TARGET} was not emitted\nCandidate directory contents: ${TWX_LINK_DIAGNOSTIC}")
  endif()
  foreach(TWX_LINK_FILE IN LISTS TWX_LINK_METADATA)
    file(READ "${TWX_LINK_FILE}" TWX_LINK_TEXT)
    string(REPLACE "\\\\" "/" TWX_LINK_NORMALIZED "${TWX_LINK_TEXT}")
    string(REPLACE "\\" "/" TWX_LINK_NORMALIZED "${TWX_LINK_NORMALIZED}")
    string(TOLOWER "${TWX_LINK_NORMALIZED}" TWX_LINK_NORMALIZED)
    twx_compile_path_forms("${TWX_PROJECT_ROOT}"
      TWX_LINK_ROOT_NATIVE TWX_LINK_ROOT_POSIX)
    twx_compile_path_forms("${TWX_INSTALL_RELOCATED}/lib"
      TWX_LINK_LIBRARY_NATIVE TWX_LINK_LIBRARY_POSIX)
    string(FIND "${TWX_LINK_NORMALIZED}" "${TWX_LINK_ROOT_NATIVE}"
      TWX_LINK_SOURCE_LEAK)
    if(TWX_LINK_SOURCE_LEAK EQUAL -1)
      string(FIND "${TWX_LINK_NORMALIZED}" "${TWX_LINK_ROOT_POSIX}"
        TWX_LINK_SOURCE_LEAK)
    endif()
    string(FIND "${TWX_LINK_NORMALIZED}" "${TWX_LINK_LIBRARY_NATIVE}"
      TWX_LINK_RELOCATED_LIBRARY)
    if(TWX_LINK_RELOCATED_LIBRARY EQUAL -1)
      string(FIND "${TWX_LINK_NORMALIZED}" "${TWX_LINK_LIBRARY_POSIX}"
        TWX_LINK_RELOCATED_LIBRARY)
    endif()
    if(NOT TWX_LINK_SOURCE_LEAK EQUAL -1)
      message(FATAL_ERROR "PACKAGE_METADATA_LEAK: ${TWX_CONSUMER_TARGET} link line contains the source/build root")
    endif()
    if(TWX_LINK_RELOCATED_LIBRARY EQUAL -1 AND
       NOT TWX_CONSUMER_TARGET STREQUAL "twx_sdl3_launch_probe" AND
       NOT TWX_CONSUMER_TARGET STREQUAL "twx_sdl3_driver_probe")
      message(FATAL_ERROR "PACKAGE_METADATA_INVALID: ${TWX_CONSUMER_TARGET} link line omits the relocated package library")
    endif()
    if(TWX_CONSUMER_TARGET STREQUAL "twx_beacon_relay_play" AND
       TWX_LINK_TEXT MATCHES "(libSDL3|SDL3[.]lib)")
      message(FATAL_ERROR "PACKAGE_METADATA_INVALID: Beacon route consumer acquired SDL linkage")
    endif()
    if(TWX_CONSUMER_TARGET MATCHES "^twx_sdl3_" AND
       NOT TWX_CONSUMER_TARGET STREQUAL "twx_sdl3_launch_probe" AND
       NOT TWX_CONSUMER_TARGET STREQUAL "twx_sdl3_driver_probe" AND
       NOT TWX_LINK_TEXT MATCHES "(libSDL3|SDL3[.]lib)")
      message(FATAL_ERROR "PACKAGE_METADATA_INVALID: host target omits system SDL3 linkage")
    endif()
    string(FIND "${TWX_LINK_TEXT}" "-fsanitize=address,undefined"
      TWX_LINK_SANITIZER_POSITION)
    if(TWX_ENABLE_SANITIZERS AND TWX_LINK_SANITIZER_POSITION EQUAL -1)
      message(FATAL_ERROR
        "QUALIFICATION_SANITIZER_MISSING: ${TWX_CONSUMER_TARGET} link omitted ASan/UBSan")
    endif()
  endforeach()
endforeach()
message(STATUS "PACKAGE_METADATA_AUDIT: all installed consumer targets link the relocated static library with matching sanitizer flags")

# Every consumer input is external too; remove the original probe path before
# execution so the relocated test cannot accidentally depend on that path.
file(RENAME "${TWX_GAME2048_WORK_DIR}" "${TWX_CHECK_ROOT_REAL}/retired-game2048")
file(RENAME "${TWX_SCENARIO_WORK_DIR}" "${TWX_CHECK_ROOT_REAL}/retired-scenarios")
file(RENAME "${TWX_F8GAME_WORK_DIR}" "${TWX_CHECK_ROOT_REAL}/retired-f8game")
file(RENAME "${TWX_BEACON_F6_WORK_DIR}" "${TWX_CHECK_ROOT_REAL}/retired-beacon-f6")
file(RENAME "${TWX_BEACON_F4_WORK_DIR}" "${TWX_CHECK_ROOT_REAL}/retired-beacon-f4")
file(RENAME "${TWX_PROBE_FIXTURE_DIR}" "${TWX_CHECK_ROOT_REAL}/retired-probes")
set(ENV{TWX_DIAGNOSTIC_PROBE_DIR} "${TWX_EXTERNAL_ROOT}")
if(TWX_BUILD_HOST)
  include("${TWX_PROJECT_ROOT}/tests/required-tests.cmake")
  list(APPEND TWX_REQUIRED_CONSUMER_TESTS ${TWX_REQUIRED_HOST_TESTS})
endif()
twx_check_ctest_inventory(
  "${TWX_EXTERNAL_CONSUMER_BUILD}" consumer ${TWX_REQUIRED_CONSUMER_TESTS})
unset(ENV{TWX_DIAGNOSTIC_PROBE_DIR})

if(TWX_PERF_HANDOFF)
  if(TWX_ENABLE_SANITIZERS OR NOT TWX_BUILD_HOST)
    message(FATAL_ERROR "PERF_ARTIFACT_INVALID: handoff needs uninstrumented Release host")
  endif()
  message(STATUS "PERF_ARTIFACT_HANDOFF: one admission/tool/install/external build retained")
  return()
endif()
twx_remove_owned_tree("${TWX_EXTERNAL_ROOT}" "${TWX_TEMP_PARENT_REAL}"
  "${TWX_EXTERNAL_OWNER_MARKER}" "${TWX_CHECK_TOKEN}")
twx_remove_owned_tree("${TWX_CHECK_ROOT_REAL}" "${TWX_BUILD_ROOT_REAL}"
  "${TWX_CHECK_OWNER_MARKER}" "${TWX_CHECK_TOKEN}")
if(TWX_ENABLE_SDL3_HOST)
  message(STATUS "FULL_HOST_CHECK_PASSED")
elseif(TWX_BUILD_HOST)
  message(STATUS "HOST_FOCUSED_CHECK_PASSED: ${TWX_HOST_FOCUSED_LANE}")
else()
  message(STATUS "CHECK PASSED")
endif()
