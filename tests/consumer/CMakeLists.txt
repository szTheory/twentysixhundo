cmake_minimum_required(VERSION 3.21)
project(twentysixhundo_installed_consumer LANGUAGES C)

include(CTest)
option(TWX_ENABLE_SANITIZERS
  "Instrument this installed-consumer executable with AddressSanitizer and UBSan"
  OFF
)

if(NOT DEFINED TWX_PACKAGE_PREFIX OR NOT IS_DIRECTORY "${TWX_PACKAGE_PREFIX}")
  message(FATAL_ERROR "TWX_PACKAGE_PREFIX must name the relocated install")
endif()
if(NOT DEFINED TWX_DIAGNOSTIC_IMAGE OR NOT EXISTS "${TWX_DIAGNOSTIC_IMAGE}")
  message(FATAL_ERROR "TWX_DIAGNOSTIC_IMAGE must name the authored boot fixture")
endif()
if(NOT DEFINED TWX_DIAGNOSTIC_VARIANT_IMAGE OR
   NOT EXISTS "${TWX_DIAGNOSTIC_VARIANT_IMAGE}")
  message(FATAL_ERROR "TWX_DIAGNOSTIC_VARIANT_IMAGE must name the authored boot-variant fixture")
endif()
if(NOT DEFINED TWX_DIAGNOSTIC_AUDIO_IMAGE OR
   NOT EXISTS "${TWX_DIAGNOSTIC_AUDIO_IMAGE}")
  message(FATAL_ERROR "TWX_DIAGNOSTIC_AUDIO_IMAGE must name the authored audio fixture")
endif()
if(NOT DEFINED TWX_DIAGNOSTIC_AUDIO_VARIANT_IMAGE OR
   NOT EXISTS "${TWX_DIAGNOSTIC_AUDIO_VARIANT_IMAGE}")
  message(FATAL_ERROR "TWX_DIAGNOSTIC_AUDIO_VARIANT_IMAGE must name the authored audio-variant fixture")
endif()
if(NOT DEFINED TWX_CPU_STACK_IMAGE OR NOT EXISTS "${TWX_CPU_STACK_IMAGE}")
  message(FATAL_ERROR "TWX_CPU_STACK_IMAGE must name the authored stack-guest fixture")
endif()
if(NOT DEFINED TWX_CPU_EDGE_IMAGE OR NOT EXISTS "${TWX_CPU_EDGE_IMAGE}")
  message(FATAL_ERROR "TWX_CPU_EDGE_IMAGE must name the authored edge-guest fixture")
endif()
if(NOT DEFINED TWX_OBJECT_PROBE_IMAGE OR NOT EXISTS "${TWX_OBJECT_PROBE_IMAGE}")
  message(FATAL_ERROR "TWX_OBJECT_PROBE_IMAGE must name the authored object-probe fixture")
endif()
if(NOT DEFINED TWX_FSERIES_IMAGE_DIR OR
   NOT IS_DIRECTORY "${TWX_FSERIES_IMAGE_DIR}")
  message(FATAL_ERROR "TWX_FSERIES_IMAGE_DIR must name the directory of authored F-series probe images")
endif()
set(TWX_FSERIES_BOARDS f8 f6 f4)
foreach(BOARD IN LISTS TWX_FSERIES_BOARDS)
  foreach(IMAGE "${BOARD}.bin" "${BOARD}-reset-any.bin")
    if(NOT EXISTS "${TWX_FSERIES_IMAGE_DIR}/${IMAGE}")
      message(FATAL_ERROR "missing authored F-series image ${IMAGE}")
    endif()
  endforeach()
endforeach()
if(NOT DEFINED TWX_F8GAME_IMAGE OR NOT EXISTS "${TWX_F8GAME_IMAGE}")
  message(FATAL_ERROR "TWX_F8GAME_IMAGE must name the admitted two-bank F8 guest image")
endif()
if(NOT DEFINED TWX_GAME2048_IMAGE OR NOT EXISTS "${TWX_GAME2048_IMAGE}")
  message(FATAL_ERROR "TWX_GAME2048_IMAGE must name the admitted 2 KiB cartridge")
endif()
if(NOT DEFINED TWX_ORIGINAL_PROJECT_ROOT OR
   NOT IS_DIRECTORY "${TWX_ORIGINAL_PROJECT_ROOT}")
  message(FATAL_ERROR "TWX_ORIGINAL_PROJECT_ROOT must name the source tree under test")
endif()

file(REAL_PATH "${TWX_ORIGINAL_PROJECT_ROOT}" TWX_REAL_PROJECT_ROOT)
set(TWX_BEACON_REAL_F6_IMAGE "")
set(TWX_BEACON_REAL_F4_IMAGE "")
foreach(TWX_BEACON_BOARD IN ITEMS F6 F4)
  set(TWX_BEACON_IMAGE_VARIABLE "TWX_BEACON_${TWX_BEACON_BOARD}_IMAGE")
  if(NOT DEFINED ${TWX_BEACON_IMAGE_VARIABLE} OR
     NOT EXISTS "${${TWX_BEACON_IMAGE_VARIABLE}}" OR
     IS_DIRECTORY "${${TWX_BEACON_IMAGE_VARIABLE}}")
    message(FATAL_ERROR
      "${TWX_BEACON_IMAGE_VARIABLE} must name its admitted external image")
  endif()
  file(REAL_PATH "${${TWX_BEACON_IMAGE_VARIABLE}}"
    TWX_BEACON_REAL_${TWX_BEACON_BOARD}_IMAGE)
  cmake_path(IS_PREFIX TWX_REAL_PROJECT_ROOT
    "${TWX_BEACON_REAL_${TWX_BEACON_BOARD}_IMAGE}" NORMALIZE
    TWX_BEACON_${TWX_BEACON_BOARD}_IMAGE_INSIDE_PROJECT)
  if(TWX_BEACON_${TWX_BEACON_BOARD}_IMAGE_INSIDE_PROJECT)
    message(FATAL_ERROR
      "${TWX_BEACON_IMAGE_VARIABLE} resolves inside the original project root")
  endif()
endforeach()
if(TWX_BEACON_REAL_F6_IMAGE STREQUAL TWX_BEACON_REAL_F4_IMAGE)
  message(FATAL_ERROR "F6 and F4 Beacon inputs must be distinct external files")
endif()

file(REAL_PATH "${CMAKE_SOURCE_DIR}" TWX_REAL_CONSUMER_SOURCE)
file(REAL_PATH "${CMAKE_BINARY_DIR}" TWX_REAL_CONSUMER_BUILD)
cmake_path(IS_PREFIX TWX_REAL_PROJECT_ROOT "${TWX_REAL_CONSUMER_SOURCE}"
  NORMALIZE TWX_SOURCE_IS_INSIDE_PROJECT)
cmake_path(IS_PREFIX TWX_REAL_PROJECT_ROOT "${TWX_REAL_CONSUMER_BUILD}"
  NORMALIZE TWX_BUILD_IS_INSIDE_PROJECT)
if(TWX_SOURCE_IS_INSIDE_PROJECT OR TWX_BUILD_IS_INSIDE_PROJECT)
  set(TWX_CONSUMER_PATHS_RELOCATED 0)
else()
  set(TWX_CONSUMER_PATHS_RELOCATED 1)
endif()

find_package(twentysixhundo 0.3.0 EXACT CONFIG REQUIRED
  PATHS "${TWX_PACKAGE_PREFIX}"
  NO_DEFAULT_PATH
)
foreach(PREDECESSOR 0.2.0 0.1.0)
  find_package(twentysixhundo ${PREDECESSOR} EXACT CONFIG QUIET
    PATHS "${TWX_PACKAGE_PREFIX}"
    NO_DEFAULT_PATH
  )
  if(twentysixhundo_FOUND)
    message(FATAL_ERROR
      "relocated package incorrectly accepted the predecessor ${PREDECESSOR} EXACT request")
  endif()
endforeach()
message(STATUS
  "PACKAGE_VERSION_PASS: accepts 0.3.0 EXACT and rejects 0.2.0 EXACT and 0.1.0 EXACT")

add_executable(twx_installed_consumer main.c)
set_target_properties(twx_installed_consumer PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_link_libraries(twx_installed_consumer PRIVATE twentysixhundo::core)
target_compile_definitions(twx_installed_consumer PRIVATE
  "TWX_CONSUMER_PATHS_RELOCATED=${TWX_CONSUMER_PATHS_RELOCATED}"
)

add_executable(twx_game2048_consumer game2048.c)
set_target_properties(twx_game2048_consumer PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_link_libraries(twx_game2048_consumer PRIVATE twentysixhundo::core)
target_compile_definitions(twx_game2048_consumer PRIVATE
  "TWX_CONSUMER_PATHS_RELOCATED=${TWX_CONSUMER_PATHS_RELOCATED}"
)
add_executable(twx_cpu_stack_consumer cpu_stack.c)
set_target_properties(twx_cpu_stack_consumer PROPERTIES
  C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_link_libraries(twx_cpu_stack_consumer PRIVATE twentysixhundo::core)
target_compile_definitions(twx_cpu_stack_consumer PRIVATE
  "TWX_CONSUMER_PATHS_RELOCATED=${TWX_CONSUMER_PATHS_RELOCATED}")
add_executable(twx_cpu_edge_consumer cpu_edge.c)
set_target_properties(twx_cpu_edge_consumer PROPERTIES
  C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_link_libraries(twx_cpu_edge_consumer PRIVATE twentysixhundo::core)
target_compile_definitions(twx_cpu_edge_consumer PRIVATE
  "TWX_CONSUMER_PATHS_RELOCATED=${TWX_CONSUMER_PATHS_RELOCATED}")
add_executable(twx_object_probe_consumer object_probe.c)
set_target_properties(twx_object_probe_consumer PROPERTIES
  C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_link_libraries(twx_object_probe_consumer PRIVATE twentysixhundo::core)
target_compile_definitions(twx_object_probe_consumer PRIVATE
  "TWX_CONSUMER_PATHS_RELOCATED=${TWX_CONSUMER_PATHS_RELOCATED}")
add_executable(twx_fseries_consumer fseries.c)
set_target_properties(twx_fseries_consumer PROPERTIES
  C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_link_libraries(twx_fseries_consumer PRIVATE twentysixhundo::core)
target_compile_definitions(twx_fseries_consumer PRIVATE
  "TWX_CONSUMER_PATHS_RELOCATED=${TWX_CONSUMER_PATHS_RELOCATED}")
add_executable(twx_f8game_play f8game_play.c)
set_target_properties(twx_f8game_play PROPERTIES
  C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_link_libraries(twx_f8game_play PRIVATE twentysixhundo::core)
target_compile_definitions(twx_f8game_play PRIVATE
  "TWX_CONSUMER_PATHS_RELOCATED=${TWX_CONSUMER_PATHS_RELOCATED}")
add_executable(twx_beacon_relay_play beacon_relay_play.c)
set_target_properties(twx_beacon_relay_play PROPERTIES
  C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_link_libraries(twx_beacon_relay_play PRIVATE twentysixhundo::core)
target_compile_definitions(twx_beacon_relay_play PRIVATE
  "TWX_CONSUMER_PATHS_RELOCATED=${TWX_CONSUMER_PATHS_RELOCATED}")
add_executable(twx_game2048_play game2048_play.c)
set_target_properties(twx_game2048_play PROPERTIES
  C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_link_libraries(twx_game2048_play PRIVATE twentysixhundo::core)
target_compile_definitions(twx_game2048_play PRIVATE
  "TWX_CONSUMER_PATHS_RELOCATED=${TWX_CONSUMER_PATHS_RELOCATED}")
add_executable(twx_snapshot_continue snapshot_continue.c)
set_target_properties(twx_snapshot_continue PROPERTIES
  C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_link_libraries(twx_snapshot_continue PRIVATE twentysixhundo::core)
target_compile_definitions(twx_snapshot_continue PRIVATE
  "TWX_CONSUMER_PATHS_RELOCATED=${TWX_CONSUMER_PATHS_RELOCATED}")
# Phase 54 LADDER-04: the Release-build lane that observes an unmodeled read
# through the public API. It links the production package only and never
# defines TWX_TEST_TRACE, so a test-only latch cannot satisfy it.
add_executable(twx_installed_open_bus open_bus.c)
set_target_properties(twx_installed_open_bus PROPERTIES
  C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_link_libraries(twx_installed_open_bus PRIVATE twentysixhundo::core)
if(TWX_ENABLE_SANITIZERS)
  if(NOT CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    message(FATAL_ERROR
      "TWX_ENABLE_SANITIZERS=ON is unsupported with C compiler ${CMAKE_C_COMPILER_ID}")
  endif()
  include(CheckCCompilerFlag)
  set(CMAKE_REQUIRED_LINK_OPTIONS -fsanitize=address,undefined)
  check_c_compiler_flag("-fsanitize=address,undefined"
    TWX_CONSUMER_HAS_ADDRESS_AND_UNDEFINED_SANITIZERS)
  unset(CMAKE_REQUIRED_LINK_OPTIONS)
  if(NOT TWX_CONSUMER_HAS_ADDRESS_AND_UNDEFINED_SANITIZERS)
    message(FATAL_ERROR
      "TWX_ENABLE_SANITIZERS=ON is unsupported because ${CMAKE_C_COMPILER_ID} cannot compile and link with -fsanitize=address,undefined")
  endif()
  target_compile_options(twx_installed_consumer PRIVATE
    -fsanitize=address,undefined
    -fno-omit-frame-pointer
  )
  target_link_options(twx_installed_consumer PRIVATE
    -fsanitize=address,undefined
  )
  target_compile_options(twx_game2048_consumer PRIVATE
    -fsanitize=address,undefined
    -fno-omit-frame-pointer
  )
  target_link_options(twx_game2048_consumer PRIVATE
    -fsanitize=address,undefined
  )
  target_compile_options(twx_game2048_play PRIVATE
    -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_game2048_play PRIVATE -fsanitize=address,undefined)
  target_compile_options(twx_snapshot_continue PRIVATE
    -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_snapshot_continue PRIVATE
    -fsanitize=address,undefined)
  target_compile_options(twx_installed_open_bus PRIVATE
    -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_installed_open_bus PRIVATE
    -fsanitize=address,undefined)
  target_compile_options(twx_cpu_stack_consumer PRIVATE
    -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_cpu_stack_consumer PRIVATE
    -fsanitize=address,undefined)
  target_compile_options(twx_cpu_edge_consumer PRIVATE
    -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_cpu_edge_consumer PRIVATE
    -fsanitize=address,undefined)
  target_compile_options(twx_object_probe_consumer PRIVATE
    -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_object_probe_consumer PRIVATE
    -fsanitize=address,undefined)
  target_compile_options(twx_fseries_consumer PRIVATE
    -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_fseries_consumer PRIVATE
    -fsanitize=address,undefined)
  target_compile_options(twx_f8game_play PRIVATE
    -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_f8game_play PRIVATE
    -fsanitize=address,undefined)
  target_compile_options(twx_beacon_relay_play PRIVATE
    -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_beacon_relay_play PRIVATE
    -fsanitize=address,undefined)
endif()

set(TWX_GAME2048_PLAY_CONTROLS
  wrong-board wrong-spawn wrong-score no-progress missing-output harness-failure timeout wrong-pixel wrong-audio tail-changed scenario-branch scenario-score scenario-audio score-preservation stuck-input isolation lifecycle-missing-output)
foreach(SCENARIO ATTAINED NO_MOVES)
  if(NOT EXISTS "${TWX_GAME2048_${SCENARIO}_IMAGE}")
    message(FATAL_ERROR "missing admitted ${SCENARIO} image")
  endif()
endforeach()
if(NOT EXISTS "${TWX_SCENARIO_IDENTITIES}")
  message(FATAL_ERROR "missing externally staged admission identities")
endif()
include("${TWX_SCENARIO_IDENTITIES}")
foreach(SCENARIO ATTAINED NO_MOVES)
  file(SHA256 "${TWX_GAME2048_${SCENARIO}_IMAGE}" ACTUAL_SCENARIO_SHA256)
  if(NOT ACTUAL_SCENARIO_SHA256 STREQUAL TWX_${SCENARIO}_SHA256)
    message(FATAL_ERROR "externally staged ${SCENARIO} differs from admission")
  endif()
endforeach()
file(SHA256 "${TWX_GAME2048_IMAGE}" ACTUAL_BASELINE_SHA256)
if(NOT ACTUAL_BASELINE_SHA256 STREQUAL TWX_BASELINE_SHA256)
  message(FATAL_ERROR "externally staged baseline differs from admission")
endif()
add_test(NAME installed_game2048_attained
  COMMAND twx_game2048_play "${TWX_GAME2048_ATTAINED_IMAGE}" --case attained)
add_test(NAME installed_game2048_no_moves
  COMMAND twx_game2048_play "${TWX_GAME2048_NO_MOVES_IMAGE}" --case no-moves)
set_tests_properties(installed_game2048_attained installed_game2048_no_moves PROPERTIES TIMEOUT 30)
add_test(NAME installed_game2048_lifecycle
  COMMAND twx_game2048_play "${TWX_GAME2048_IMAGE}" --case lifecycle
    "${TWX_GAME2048_ATTAINED_IMAGE}" "${TWX_GAME2048_NO_MOVES_IMAGE}" "${TWX_DIAGNOSTIC_IMAGE}")
set_tests_properties(installed_game2048_lifecycle PROPERTIES TIMEOUT 30)
add_test(NAME installed_game2048_natural
  COMMAND twx_game2048_play "${TWX_GAME2048_IMAGE}" --case natural)
add_test(NAME installed_game2048_play_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_GAME2048_PLAY_CONSUMER=$<TARGET_FILE:twx_game2048_play>"
    "-DTWX_GAME2048_IMAGE=${TWX_GAME2048_IMAGE}"
    "-DTWX_GAME2048_ATTAINED_IMAGE=${TWX_GAME2048_ATTAINED_IMAGE}"
    "-DTWX_GAME2048_NO_MOVES_IMAGE=${TWX_GAME2048_NO_MOVES_IMAGE}"
    "-DTWX_DIAGNOSTIC_IMAGE=${TWX_DIAGNOSTIC_IMAGE}"
    "-DTWX_GAME2048_PLAY_CONTROLS=${TWX_GAME2048_PLAY_CONTROLS}"
    "-DTWX_ENABLE_SANITIZERS=${TWX_ENABLE_SANITIZERS}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/game2048_play_controls.cmake")
set_tests_properties(installed_game2048_natural PROPERTIES TIMEOUT 30)
# The controls lane runs every control in turn; under ASan+UBSan on CI the
# subprocesses are slower, so the total bound follows the sanitizer mode and
# stays below the canonical check's 300-second stage bound.
if(TWX_ENABLE_SANITIZERS)
  set(TWX_GAME2048_PLAY_CONTROLS_LANE_TIMEOUT 120)
else()
  set(TWX_GAME2048_PLAY_CONTROLS_LANE_TIMEOUT 30)
endif()
set_tests_properties(installed_game2048_play_controls PROPERTIES
  TIMEOUT ${TWX_GAME2048_PLAY_CONTROLS_LANE_TIMEOUT})

add_test(NAME installed_cpu_stack_guest
  COMMAND twx_cpu_stack_consumer "${TWX_CPU_STACK_IMAGE}")
set_tests_properties(installed_cpu_stack_guest PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "CPU_STACK_PASS"
  FAIL_REGULAR_EXPRESSION "ORACLE_MISMATCH")
foreach(CONTROL IN ITEMS
    "wrong_expectation|wrong-expectation|ORACLE_MISMATCH: RAM offset"
    "no_progress|no-progress|ORACLE_MISMATCH: no progress"
    "unsupported_stop|unsupported-stop|ORACLE_MISMATCH: unsupported stop")
  string(REPLACE "|" ";" CONTROL_FIELDS "${CONTROL}")
  list(GET CONTROL_FIELDS 0 CONTROL_SUFFIX)
  list(GET CONTROL_FIELDS 1 CONTROL_NAME)
  list(GET CONTROL_FIELDS 2 CONTROL_MESSAGE)
  add_test(NAME installed_cpu_stack_guest_${CONTROL_SUFFIX}
    COMMAND twx_cpu_stack_consumer "${TWX_CPU_STACK_IMAGE}"
      --control "${CONTROL_NAME}")
  set_tests_properties(installed_cpu_stack_guest_${CONTROL_SUFFIX} PROPERTIES
    TIMEOUT 10 PASS_REGULAR_EXPRESSION "${CONTROL_MESSAGE}")
endforeach()

add_test(NAME installed_cpu_edge_guest
  COMMAND twx_cpu_edge_consumer "${TWX_CPU_EDGE_IMAGE}")
set_tests_properties(installed_cpu_edge_guest PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "CPU_EDGE_PASS"
  FAIL_REGULAR_EXPRESSION "ORACLE_MISMATCH")
foreach(CONTROL IN ITEMS
    "wrong_expectation|wrong-expectation|ORACLE_MISMATCH: RAM offset"
    "no_progress|no-progress|ORACLE_MISMATCH: no progress"
    "unsupported_stop|unsupported-stop|ORACLE_MISMATCH: unsupported stop")
  string(REPLACE "|" ";" CONTROL_FIELDS "${CONTROL}")
  list(GET CONTROL_FIELDS 0 CONTROL_SUFFIX)
  list(GET CONTROL_FIELDS 1 CONTROL_NAME)
  list(GET CONTROL_FIELDS 2 CONTROL_MESSAGE)
  add_test(NAME installed_cpu_edge_guest_${CONTROL_SUFFIX}
    COMMAND twx_cpu_edge_consumer "${TWX_CPU_EDGE_IMAGE}"
      --control "${CONTROL_NAME}")
  set_tests_properties(installed_cpu_edge_guest_${CONTROL_SUFFIX} PROPERTIES
    TIMEOUT 10 PASS_REGULAR_EXPRESSION "${CONTROL_MESSAGE}")
endforeach()

add_test(NAME installed_object_probe
  COMMAND twx_object_probe_consumer "${TWX_OBJECT_PROBE_IMAGE}")
set_tests_properties(installed_object_probe PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "OBJECT_PROBE_PASS"
  FAIL_REGULAR_EXPRESSION "ORACLE_MISMATCH")
foreach(CONTROL IN ITEMS
    "wrong_expectation|wrong-expectation|ORACLE_MISMATCH: RAM offset"
    "no_progress|no-progress|ORACLE_MISMATCH: no progress"
    "unsupported_stop|unsupported-stop|ORACLE_MISMATCH: unsupported stop"
    "wrong_sample|wrong-sample|ORACLE_MISMATCH: raw sample")
  string(REPLACE "|" ";" CONTROL_FIELDS "${CONTROL}")
  list(GET CONTROL_FIELDS 0 CONTROL_SUFFIX)
  list(GET CONTROL_FIELDS 1 CONTROL_NAME)
  list(GET CONTROL_FIELDS 2 CONTROL_MESSAGE)
  add_test(NAME installed_object_probe_${CONTROL_SUFFIX}
    COMMAND twx_object_probe_consumer "${TWX_OBJECT_PROBE_IMAGE}"
      --control "${CONTROL_NAME}")
  set_tests_properties(installed_object_probe_${CONTROL_SUFFIX} PROPERTIES
    TIMEOUT 10 PASS_REGULAR_EXPRESSION "${CONTROL_MESSAGE}")
endforeach()

foreach(BOARD IN LISTS TWX_FSERIES_BOARDS)
  add_test(NAME installed_fseries_${BOARD}_reset_any
    COMMAND twx_fseries_consumer
      "${TWX_FSERIES_IMAGE_DIR}/${BOARD}-reset-any.bin" ${BOARD} reset-any)
  set_tests_properties(installed_fseries_${BOARD}_reset_any PROPERTIES
    TIMEOUT 10
    PASS_REGULAR_EXPRESSION "FSERIES_PASS"
    FAIL_REGULAR_EXPRESSION "ORACLE_MISMATCH")
  add_test(NAME installed_fseries_${BOARD}_reset_any_wrong_expectation
    COMMAND twx_fseries_consumer
      "${TWX_FSERIES_IMAGE_DIR}/${BOARD}-reset-any.bin" ${BOARD} reset-any
      --control wrong-expectation)
  set_tests_properties(installed_fseries_${BOARD}_reset_any_wrong_expectation
    PROPERTIES TIMEOUT 10 PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH: RAM offset")
  add_test(NAME installed_fseries_${BOARD}_main
    COMMAND twx_fseries_consumer
      "${TWX_FSERIES_IMAGE_DIR}/${BOARD}.bin" ${BOARD} main)
  set_tests_properties(installed_fseries_${BOARD}_main PROPERTIES
    TIMEOUT 10
    PASS_REGULAR_EXPRESSION "FSERIES_PASS"
    FAIL_REGULAR_EXPRESSION "ORACLE_MISMATCH")
  foreach(CONTROL IN ITEMS
      "wrong_expectation|wrong-expectation|ORACLE_MISMATCH: RAM offset"
      "no_progress|no-progress|ORACLE_MISMATCH: no progress"
      "unsupported_stop|unsupported-stop|ORACLE_MISMATCH: unsupported stop"
      "wrong_board|wrong-board|ORACLE_MISMATCH: load status"
      "bank0_vector|bank0-vector|ORACLE_MISMATCH: starting bank marker expected 0xa5 actual 0xee")
    string(REPLACE "|" ";" CONTROL_FIELDS "${CONTROL}")
    list(GET CONTROL_FIELDS 0 CONTROL_SUFFIX)
    list(GET CONTROL_FIELDS 1 CONTROL_NAME)
    list(GET CONTROL_FIELDS 2 CONTROL_MESSAGE)
    add_test(NAME installed_fseries_${BOARD}_main_${CONTROL_SUFFIX}
      COMMAND twx_fseries_consumer "${TWX_FSERIES_IMAGE_DIR}/${BOARD}.bin"
        ${BOARD} main --control "${CONTROL_NAME}")
    set_tests_properties(installed_fseries_${BOARD}_main_${CONTROL_SUFFIX}
      PROPERTIES TIMEOUT 10 PASS_REGULAR_EXPRESSION "${CONTROL_MESSAGE}")
  endforeach()
endforeach()

add_test(NAME installed_fseries_replace
  COMMAND twx_fseries_consumer replace
    "${TWX_FSERIES_IMAGE_DIR}/f8.bin" "${TWX_FSERIES_IMAGE_DIR}/f6.bin"
    "${TWX_FSERIES_IMAGE_DIR}/f4.bin")
set_tests_properties(installed_fseries_replace PROPERTIES
  TIMEOUT 20
  PASS_REGULAR_EXPRESSION "FSERIES_PASS mode=replace"
  FAIL_REGULAR_EXPRESSION "ORACLE_MISMATCH")
add_test(NAME installed_fseries_replace_wrong_expectation
  COMMAND twx_fseries_consumer replace
    "${TWX_FSERIES_IMAGE_DIR}/f8.bin" "${TWX_FSERIES_IMAGE_DIR}/f6.bin"
    "${TWX_FSERIES_IMAGE_DIR}/f4.bin" --control wrong-expectation)
set_tests_properties(installed_fseries_replace_wrong_expectation PROPERTIES
  TIMEOUT 20 PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH: RAM offset")

add_test(NAME installed_f8game_boot
  COMMAND twx_f8game_play "${TWX_F8GAME_IMAGE}" --case boot)
set_tests_properties(installed_f8game_boot PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "F8GAME_PASS case=boot"
  FAIL_REGULAR_EXPRESSION "ORACLE_MISMATCH")
add_test(NAME installed_f8game_boot_no_switch
  COMMAND twx_f8game_play "${TWX_F8GAME_IMAGE}" --case boot
    --control no-switch)
set_tests_properties(installed_f8game_boot_no_switch PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION
  "ORACLE_MISMATCH: bank signature LOGICBANK expected 0xb0 actual 0x00")
add_test(NAME installed_f8game_frames
  COMMAND twx_f8game_play "${TWX_F8GAME_IMAGE}" --case frames)
set_tests_properties(installed_f8game_frames PROPERTIES
  TIMEOUT 20
  PASS_REGULAR_EXPRESSION "F8GAME_PASS case=frames"
  FAIL_REGULAR_EXPRESSION "ORACLE_MISMATCH")
add_test(NAME installed_f8game_frames_wrong_expectation
  COMMAND twx_f8game_play "${TWX_F8GAME_IMAGE}" --case frames
    --control wrong-expectation)
set_tests_properties(installed_f8game_frames_wrong_expectation PROPERTIES
  TIMEOUT 20
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH: frame length call 0")

add_test(NAME installed_f8game_replay
  COMMAND twx_f8game_play "${TWX_F8GAME_IMAGE}" --case replay)
set_tests_properties(installed_f8game_replay PROPERTIES
  TIMEOUT 60
  PASS_REGULAR_EXPRESSION "F8GAME_PASS case=replay"
  FAIL_REGULAR_EXPRESSION
  "ORACLE_MISMATCH|PIXEL_MISMATCH|AUDIO_MISMATCH|MISSING_OUTPUT")
add_test(NAME installed_f8game_replay_wrong_expectation
  COMMAND twx_f8game_play "${TWX_F8GAME_IMAGE}" --case replay
    --control wrong-expectation)
set_tests_properties(installed_f8game_replay_wrong_expectation PROPERTIES
  TIMEOUT 60
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH: RAM cell")
add_test(NAME installed_f8game_replay_no_progress
  COMMAND twx_f8game_play "${TWX_F8GAME_IMAGE}" --case replay
    --control no-progress)
set_tests_properties(installed_f8game_replay_no_progress PROPERTIES
  TIMEOUT 60
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH: no progress")
add_test(NAME installed_f8game_replay_unsupported_stop
  COMMAND twx_f8game_play "${TWX_F8GAME_IMAGE}" --case replay
    --control unsupported-stop)
set_tests_properties(installed_f8game_replay_unsupported_stop PROPERTIES
  TIMEOUT 60
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH: unsupported stop")
add_test(NAME installed_f8game_replay_no_switch
  COMMAND twx_f8game_play "${TWX_F8GAME_IMAGE}" --case replay
    --control no-switch)
set_tests_properties(installed_f8game_replay_no_switch PROPERTIES
  TIMEOUT 60
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH: bank signature LOGICBANK expected 0xb0 actual 0x00")
add_test(NAME installed_f8game_replay_missing_output
  COMMAND twx_f8game_play "${TWX_F8GAME_IMAGE}" --case replay
    --control missing-output)
set_tests_properties(installed_f8game_replay_missing_output PROPERTIES
  TIMEOUT 60
  PASS_REGULAR_EXPRESSION "MISSING_OUTPUT: full raw A/V prefix required")
add_test(NAME installed_f8game_replay_wrong_pixel
  COMMAND twx_f8game_play "${TWX_F8GAME_IMAGE}" --case replay
    --control wrong-pixel)
set_tests_properties(installed_f8game_replay_wrong_pixel PROPERTIES
  TIMEOUT 60
  PASS_REGULAR_EXPRESSION "PIXEL_MISMATCH: frame")
add_test(NAME installed_f8game_replay_wrong_audio
  COMMAND twx_f8game_play "${TWX_F8GAME_IMAGE}" --case replay
    --control wrong-audio)
set_tests_properties(installed_f8game_replay_wrong_audio PROPERTIES
  TIMEOUT 60
  PASS_REGULAR_EXPRESSION "AUDIO_MISMATCH: frame")

add_test(NAME installed_package_version
  COMMAND "${CMAKE_COMMAND}" "-DTWX_PACKAGE_PREFIX=${TWX_PACKAGE_PREFIX}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/package_version.cmake"
)
add_test(NAME installed_package_version_wrong_request
  COMMAND "${CMAKE_COMMAND}" "-DTWX_PACKAGE_PREFIX=${TWX_PACKAGE_PREFIX}"
    -DTWX_PACKAGE_CONTROL=accept-0.2.0
    -P "${CMAKE_CURRENT_SOURCE_DIR}/package_version.cmake"
)
set_tests_properties(installed_package_version PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION
  "PACKAGE_VERSION_PASS: accepts 0.3.0 EXACT and rejects 0.2.0 EXACT and 0.1.0 EXACT")
set_tests_properties(installed_package_version_wrong_request PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH: package version 0.2.0 field=accept")

add_test(NAME guest_boot_progress
  COMMAND twx_installed_consumer
    "${TWX_DIAGNOSTIC_IMAGE}"
    "${TWX_DIAGNOSTIC_VARIANT_IMAGE}"
    --case boot
)
add_test(NAME installed_relocated_consumer
  COMMAND twx_installed_consumer
    "${TWX_DIAGNOSTIC_IMAGE}"
    "${TWX_DIAGNOSTIC_VARIANT_IMAGE}"
    --case installed
)
add_test(NAME installed_game2048_prefix
  COMMAND twx_game2048_consumer "${TWX_GAME2048_IMAGE}"
    "${TWX_DIAGNOSTIC_IMAGE}"
)
foreach(TWX_CONTINUE_PROFILE IN ITEMS diagnostic color)
  if(TWX_CONTINUE_PROFILE STREQUAL "diagnostic")
    set(TWX_CONTINUE_PROFILE_TOKEN diagnostic)
    set(TWX_CONTINUE_PROFILE_LANE diag)
  else()
    set(TWX_CONTINUE_PROFILE_TOKEN color)
    set(TWX_CONTINUE_PROFILE_LANE color)
  endif()
  foreach(TWX_CONTINUE_BOARD IN ITEMS 2k 4k f8 f6 f4)
    set(TWX_CONTINUE_TEST
      "installed_snapshot_continue_${TWX_CONTINUE_PROFILE_LANE}_${TWX_CONTINUE_BOARD}")
    add_test(NAME "${TWX_CONTINUE_TEST}"
      COMMAND twx_snapshot_continue
        "${TWX_CONTINUE_PROFILE_TOKEN}" "${TWX_CONTINUE_BOARD}")
    set_tests_properties("${TWX_CONTINUE_TEST}" PROPERTIES
      TIMEOUT 10
      LABELS consumer)
  endforeach()
endforeach()
add_test(NAME installed_snapshot_continue_skip_restore
  COMMAND twx_snapshot_continue diagnostic 4k --skip-restore
)
set_tests_properties(installed_snapshot_continue_skip_restore PROPERTIES
  TIMEOUT 10
  LABELS consumer)
add_test(NAME installed_open_bus_read COMMAND twx_installed_open_bus)
set_tests_properties(installed_open_bus_read PROPERTIES
  TIMEOUT 10
  LABELS consumer
  PASS_REGULAR_EXPRESSION "INSTALLED_OPEN_BUS_READ_PASS"
  FAIL_REGULAR_EXPRESSION "INSTALLED_OPEN_BUS_READ_FAIL")
add_test(NAME installed_game2048_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_GAME2048_CONTROL_CONSUMER=$<TARGET_FILE:twx_game2048_consumer>"
    "-DTWX_GAME2048_IMAGE=${TWX_GAME2048_IMAGE}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/game2048_controls.cmake"
)
add_test(NAME P2_input_directions
  COMMAND twx_installed_consumer
    "${TWX_DIAGNOSTIC_IMAGE}"
    "${TWX_DIAGNOSTIC_VARIANT_IMAGE}"
    --case directions
)
add_test(NAME P2_input_fire
  COMMAND twx_installed_consumer
    "${TWX_DIAGNOSTIC_IMAGE}"
    "${TWX_DIAGNOSTIC_VARIANT_IMAGE}"
    --case fire
)
add_test(NAME P2_input_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_INPUT_CONTROL_CONSUMER=$<TARGET_FILE:twx_installed_consumer>"
    "-DTWX_DIAGNOSTIC_IMAGE=${TWX_DIAGNOSTIC_IMAGE}"
    "-DTWX_DIAGNOSTIC_VARIANT_IMAGE=${TWX_DIAGNOSTIC_VARIANT_IMAGE}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/input_controls.cmake"
)
add_test(NAME input_riot_raster
  COMMAND twx_installed_consumer
    "${TWX_DIAGNOSTIC_IMAGE}"
    "${TWX_DIAGNOSTIC_VARIANT_IMAGE}"
    --case input
)
add_test(NAME console_lifecycle
  COMMAND twx_installed_consumer
    "${TWX_DIAGNOSTIC_IMAGE}"
    "${TWX_DIAGNOSTIC_VARIANT_IMAGE}"
    --case console
)
add_test(NAME P2_console_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_CONSOLE_CONTROL_CONSUMER=$<TARGET_FILE:twx_installed_consumer>"
    "-DTWX_DIAGNOSTIC_IMAGE=${TWX_DIAGNOSTIC_IMAGE}"
    "-DTWX_DIAGNOSTIC_VARIANT_IMAGE=${TWX_DIAGNOSTIC_VARIANT_IMAGE}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/console_controls.cmake"
)
add_test(NAME P2_riot_ram_ports
  COMMAND twx_installed_consumer
    "${TWX_DIAGNOSTIC_IMAGE}"
    "${TWX_DIAGNOSTIC_VARIANT_IMAGE}"
    --case riot-ports
)
add_test(NAME P2_riot_ram_ports_wrong_ddr
  COMMAND twx_installed_consumer
    "${TWX_DIAGNOSTIC_IMAGE}"
    "${TWX_DIAGNOSTIC_VARIANT_IMAGE}"
    --case riot-ports wrong-ddr
)
add_test(NAME timed_tia_edges
  COMMAND twx_installed_consumer
    "${TWX_DIAGNOSTIC_IMAGE}"
    "${TWX_DIAGNOSTIC_VARIANT_IMAGE}"
    --case timed
)
add_test(NAME installed_audio_acceptance
  COMMAND twx_installed_consumer
    "${TWX_DIAGNOSTIC_IMAGE}"
    "${TWX_DIAGNOSTIC_VARIANT_IMAGE}"
    --case audio
    "${TWX_DIAGNOSTIC_AUDIO_IMAGE}"
    "${TWX_DIAGNOSTIC_AUDIO_VARIANT_IMAGE}"
)
add_test(NAME P2_timing_controls
  COMMAND twx_installed_consumer
    "${TWX_DIAGNOSTIC_IMAGE}"
    "${TWX_DIAGNOSTIC_VARIANT_IMAGE}"
    --case timed controls
)
set_tests_properties(
  guest_boot_progress
  installed_relocated_consumer
  installed_game2048_prefix
  installed_snapshot_continue_diag_2k
  installed_snapshot_continue_diag_4k
  installed_snapshot_continue_diag_f8
  installed_snapshot_continue_diag_f6
  installed_snapshot_continue_diag_f4
  installed_snapshot_continue_color_2k
  installed_snapshot_continue_color_4k
  installed_snapshot_continue_color_f8
  installed_snapshot_continue_color_f6
  installed_snapshot_continue_color_f4
  installed_game2048_controls
  P2_input_directions
  P2_input_fire
  P2_input_controls
  input_riot_raster
  console_lifecycle
  P2_console_controls
  P2_riot_ram_ports
  P2_riot_ram_ports_wrong_ddr
  timed_tia_edges
  installed_audio_acceptance
  P2_timing_controls
  PROPERTIES TIMEOUT 10
)
set_tests_properties(P2_riot_ram_ports_wrong_ddr PROPERTIES
  PASS_REGULAR_EXPRESSION
    "ORACLE_MISMATCH: RIOT data/direction readback offset=0x73 actual=0x05 expected=0x04"
)
set_tests_properties(P2_timing_controls PROPERTIES
  PASS_REGULAR_EXPRESSION
    "CONTROL_PASS: shifted-color wrong-vblank wrong-vsync frozen-timer all-four-observed; ineffective-control-rejected"
)
add_test(NAME installed_beacon_native_f6_route
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_BEACON_RELAY_CONSUMER=$<TARGET_FILE:twx_beacon_relay_play>"
    "-DTWX_BEACON_BOARD=f6-16k"
    "-DTWX_BEACON_IMAGE=${TWX_BEACON_F6_IMAGE}"
    "-DTWX_BEACON_EXPECTED_STAGES=4"
    "-DTWX_BEACON_EXPECTED_CHECKPOINTS=4"
    "-DTWX_BEACON_EXPECTED_ROUTE_FRAMES=49"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/beacon_relay_run.cmake"
)
set_tests_properties(installed_beacon_native_f6_route PROPERTIES TIMEOUT 15)
add_test(NAME installed_beacon_native_f4_route
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_BEACON_RELAY_CONSUMER=$<TARGET_FILE:twx_beacon_relay_play>"
    "-DTWX_BEACON_BOARD=f4-32k"
    "-DTWX_BEACON_IMAGE=${TWX_BEACON_F4_IMAGE}"
    "-DTWX_BEACON_EXPECTED_STAGES=8"
    "-DTWX_BEACON_EXPECTED_CHECKPOINTS=8"
    "-DTWX_BEACON_EXPECTED_ROUTE_FRAMES=75"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/beacon_relay_run.cmake"
)
set_tests_properties(installed_beacon_native_f4_route PROPERTIES TIMEOUT 15)

set(TWX_BEACON_CONTROL_ROOT
  "${CMAKE_CURRENT_BINARY_DIR}/beacon-relay-controls")
file(MAKE_DIRECTORY "${TWX_BEACON_CONTROL_ROOT}")
add_test(NAME installed_beacon_native_f6_target_bank0
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_BEACON_RELAY_CONSUMER=$<TARGET_FILE:twx_beacon_relay_play>"
    "-DTWX_BEACON_CONTROL_KIND=native"
    "-DTWX_BEACON_BOARD=f6-16k"
    "-DTWX_BEACON_IMAGE=${TWX_BEACON_F6_IMAGE}"
    "-DTWX_BEACON_CONTROL_CASE=target-bank0"
    "-DTWX_BEACON_CONTROL_LANE=installed_beacon_native_f6_target_bank0"
    "-DTWX_BEACON_SCRATCH_PARENT=${TWX_BEACON_CONTROL_ROOT}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/beacon_relay_control.cmake")
set_tests_properties(installed_beacon_native_f6_target_bank0 PROPERTIES
  TIMEOUT 15)

function(twx_add_beacon_native_control TEST_NAME BOARD CONTROL_CASE IMAGE)
  add_test(NAME "${TEST_NAME}"
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_BEACON_RELAY_CONSUMER=$<TARGET_FILE:twx_beacon_relay_play>"
      "-DTWX_BEACON_CONTROL_KIND=native"
      "-DTWX_BEACON_BOARD=${BOARD}"
      "-DTWX_BEACON_IMAGE=${IMAGE}"
      "-DTWX_BEACON_CONTROL_CASE=${CONTROL_CASE}"
      "-DTWX_BEACON_CONTROL_LANE=${TEST_NAME}"
      "-DTWX_BEACON_SCRATCH_PARENT=${TWX_BEACON_CONTROL_ROOT}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/beacon_relay_control.cmake")
  set_tests_properties("${TEST_NAME}" PROPERTIES TIMEOUT 15)
endfunction()

foreach(TWX_BEACON_BANK RANGE 1 3)
  twx_add_beacon_native_control(
    "installed_beacon_native_f6_target_bank${TWX_BEACON_BANK}"
    f6-16k "target-bank${TWX_BEACON_BANK}" "${TWX_BEACON_F6_IMAGE}")
endforeach()
foreach(TWX_BEACON_BANK RANGE 0 7)
  twx_add_beacon_native_control(
    "installed_beacon_native_f4_target_bank${TWX_BEACON_BANK}"
    f4-32k "target-bank${TWX_BEACON_BANK}" "${TWX_BEACON_F4_IMAGE}")
endforeach()
twx_add_beacon_native_control(installed_beacon_native_f6_transition_redirect
  f6-16k transition-redirect "${TWX_BEACON_F6_IMAGE}")
twx_add_beacon_native_control(installed_beacon_native_f6_transition_missing
  f6-16k transition-missing "${TWX_BEACON_F6_IMAGE}")
twx_add_beacon_native_control(installed_beacon_native_f4_transition_redirect
  f4-32k transition-redirect "${TWX_BEACON_F4_IMAGE}")
twx_add_beacon_native_control(installed_beacon_native_f4_transition_missing
  f4-32k transition-missing "${TWX_BEACON_F4_IMAGE}")

if(TWX_BUILD_HOST)
  set(TWX_BEACON_CONTROL_SCRIPT
    "${CMAKE_CURRENT_SOURCE_DIR}/beacon_relay_control.cmake")
  set(TWX_BEACON_ROUTE_SCRIPT
    "${CMAKE_CURRENT_SOURCE_DIR}/beacon_relay_run.cmake")
  add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../hosts/sdl3" sdl3)
endif()
