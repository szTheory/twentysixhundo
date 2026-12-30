cmake_minimum_required(VERSION 3.21)
project(twentysixhundo_sdl3_host LANGUAGES C)
include(CTest)
if(NOT DEFINED TWX_PACKAGE_PREFIX OR NOT IS_DIRECTORY "${TWX_PACKAGE_PREFIX}")
  message(FATAL_ERROR "TWX_PACKAGE_PREFIX must name the relocated install")
endif()
option(TWX_ENABLE_PACED_LANE
  "Build and register the opt-in wall-clock paced host lane"
  OFF)
add_executable(twx_sdl3_presentation ../../tests/host/presentation.c host.c rom.c state_file.c presentation.c)
set_target_properties(twx_sdl3_presentation PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_include_directories(twx_sdl3_presentation PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(twx_sdl3_presentation PRIVATE twentysixhundo::core SDL3::SDL3)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_presentation PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_presentation PRIVATE -fsanitize=address,undefined)
endif()
if(BUILD_TESTING AND DEFINED TWX_GAME2048_IMAGE)
  add_test(NAME installed_sdl3_presentation COMMAND twx_sdl3_presentation "${TWX_GAME2048_IMAGE}")
  set_tests_properties(installed_sdl3_presentation PROPERTIES TIMEOUT 15
    PASS_REGULAR_EXPRESSION "SDL3_PRESENTATION_PASS:")
endif()
add_executable(twx_sdl3_source_pixels ../../tests/host/source_pixels.c host.c rom.c state_file.c presentation.c)
set_target_properties(twx_sdl3_source_pixels PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_include_directories(twx_sdl3_source_pixels PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(twx_sdl3_source_pixels PRIVATE twentysixhundo::core SDL3::SDL3)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_source_pixels PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_source_pixels PRIVATE -fsanitize=address,undefined)
endif()
if(BUILD_TESTING AND DEFINED TWX_GAME2048_IMAGE AND DEFINED TWX_GAME2048_NO_MOVES_IMAGE)
  add_test(NAME installed_sdl3_source_pixels COMMAND twx_sdl3_source_pixels
    "${TWX_GAME2048_IMAGE}" "${TWX_GAME2048_NO_MOVES_IMAGE}")
  set_tests_properties(installed_sdl3_source_pixels PROPERTIES TIMEOUT 15
    PASS_REGULAR_EXPRESSION "SDL3_SOURCE_PIXELS_PASS:")
endif()
add_executable(twx_sdl3_palette ../../tests/host/palette.c presentation.c)
set_target_properties(twx_sdl3_palette PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_include_directories(twx_sdl3_palette PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(twx_sdl3_palette PRIVATE twentysixhundo::core SDL3::SDL3)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_palette PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_palette PRIVATE -fsanitize=address,undefined)
endif()
if(BUILD_TESTING)
  add_test(NAME installed_sdl3_palette COMMAND twx_sdl3_palette)
  set_tests_properties(installed_sdl3_palette PROPERTIES TIMEOUT 15
    PASS_REGULAR_EXPRESSION "SDL3_PALETTE_PASS:"
    FAIL_REGULAR_EXPRESSION "PALETTE_MISMATCH|NATIVE_INDEX_MISMATCH|HARNESS_FAILURE")
  add_test(NAME installed_sdl3_palette_drift COMMAND twx_sdl3_palette --control palette-drift)
  set_tests_properties(installed_sdl3_palette_drift PROPERTIES TIMEOUT 15
    PASS_REGULAR_EXPRESSION "SDL3_PALETTE_DRIFT_PASS:")
  add_test(NAME installed_sdl3_palette_native_index COMMAND twx_sdl3_palette --control native-index)
  set_tests_properties(installed_sdl3_palette_native_index PROPERTIES TIMEOUT 15
    PASS_REGULAR_EXPRESSION "SDL3_PALETTE_NATIVE_INDEX_PASS:")
  add_test(NAME installed_sdl3_palette_machine_unchanged COMMAND twx_sdl3_palette --control machine-unchanged)
  set_tests_properties(installed_sdl3_palette_machine_unchanged PROPERTIES TIMEOUT 15
    PASS_REGULAR_EXPRESSION "SDL3_PALETTE_MACHINE_UNCHANGED_PASS:")
endif()
add_executable(twx_sdl3_palette_pal ../../tests/host/palette_pal.c presentation.c)
set_target_properties(twx_sdl3_palette_pal PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_include_directories(twx_sdl3_palette_pal PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/fixtures"
  "${CMAKE_CURRENT_SOURCE_DIR}/../../fixtures")
target_link_libraries(twx_sdl3_palette_pal PRIVATE twentysixhundo::core SDL3::SDL3)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_palette_pal PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_palette_pal PRIVATE -fsanitize=address,undefined)
endif()
if(BUILD_TESTING)
  add_test(NAME installed_sdl3_palette_pal COMMAND twx_sdl3_palette_pal)
  set_tests_properties(installed_sdl3_palette_pal PROPERTIES TIMEOUT 15
    PASS_REGULAR_EXPRESSION "SDL3_PALETTE_PAL_PASS:"
    FAIL_REGULAR_EXPRESSION "PALETTE_PAL_MISMATCH|HARNESS_FAILURE")
  add_test(NAME installed_sdl3_palette_pal_drift COMMAND twx_sdl3_palette_pal --control palette-drift)
  set_tests_properties(installed_sdl3_palette_pal_drift PROPERTIES TIMEOUT 15
    PASS_REGULAR_EXPRESSION "SDL3_PALETTE_PAL_DRIFT_PASS:")
  add_test(NAME installed_sdl3_palette_pal_native_index COMMAND twx_sdl3_palette_pal --control native-index)
  set_tests_properties(installed_sdl3_palette_pal_native_index PROPERTIES TIMEOUT 15
    PASS_REGULAR_EXPRESSION "SDL3_PALETTE_PAL_NATIVE_INDEX_PASS:")
endif()
add_executable(twx_sdl3_pal_presentation ../../tests/host/pal_presentation.c presentation.c)
set_target_properties(twx_sdl3_pal_presentation PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_include_directories(twx_sdl3_pal_presentation PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/fixtures"
  "${CMAKE_CURRENT_SOURCE_DIR}/../../fixtures")
target_link_libraries(twx_sdl3_pal_presentation PRIVATE twentysixhundo::core SDL3::SDL3)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_pal_presentation PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_pal_presentation PRIVATE -fsanitize=address,undefined)
endif()
if(BUILD_TESTING)
  add_test(NAME installed_sdl3_pal_presentation COMMAND twx_sdl3_pal_presentation)
  set_tests_properties(installed_sdl3_pal_presentation PROPERTIES TIMEOUT 15
    PASS_REGULAR_EXPRESSION "SDL3_PAL_PRESENTATION_PASS:"
    FAIL_REGULAR_EXPRESSION "PAL_PRESENTATION_MISMATCH|HARNESS_FAILURE")
  add_test(NAME installed_sdl3_pal_presentation_controls COMMAND twx_sdl3_pal_presentation --control all)
  set_tests_properties(installed_sdl3_pal_presentation_controls PROPERTIES TIMEOUT 15
    PASS_REGULAR_EXPRESSION "SDL3_PAL_PRESENTATION_CONTROLS_PASS:")
endif()
add_executable(twx_sdl3_object_picture ../../tests/host/object_picture.c app.c host.c rom.c state_file.c presentation.c video.c)
set_target_properties(twx_sdl3_object_picture PROPERTIES
  C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_include_directories(twx_sdl3_object_picture PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/../../fixtures"
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/fixtures")
target_link_libraries(twx_sdl3_object_picture PRIVATE twentysixhundo::core SDL3::SDL3)
if(UNIX)
  # glibc keeps floorf in a separate libm DSO; macOS folds it into libSystem.
  target_link_libraries(twx_sdl3_object_picture PRIVATE m)
endif()
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_object_picture PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_object_picture PRIVATE -fsanitize=address,undefined)
endif()
if(BUILD_TESTING AND DEFINED TWX_OBJECT_PROBE_IMAGE)
  add_test(NAME installed_sdl3_object_picture COMMAND twx_sdl3_object_picture "${TWX_OBJECT_PROBE_IMAGE}")
  set_tests_properties(installed_sdl3_object_picture PROPERTIES TIMEOUT 15
    ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy"
    PASS_REGULAR_EXPRESSION "SDL3_OBJECT_PICTURE_PASS: frame=0 pixels=30720 controls=3 synthetic input software picture"
    FAIL_REGULAR_EXPRESSION "HARNESS_FAILURE|SDL3_OBJECT_PICTURE_(WRONG_PIXEL|MISSING_READBACK|STALE_FRAME)_PASS")
  foreach(CONTROL IN ITEMS
      "wrong_pixel|wrong-pixel|SDL3_OBJECT_PICTURE_WRONG_PIXEL_PASS: PICTURE_MISMATCH: source pixel \\(74,35\\)"
      "missing_readback|missing-readback|SDL3_OBJECT_PICTURE_MISSING_READBACK_PASS: MISSING_OUTPUT: no fresh readback and present"
      "stale_frame|stale-frame|SDL3_OBJECT_PICTURE_STALE_FRAME_PASS: STATE_MISMATCH: stale publication")
    string(REPLACE "|" ";" CONTROL_FIELDS "${CONTROL}")
    list(GET CONTROL_FIELDS 0 CONTROL_SUFFIX)
    list(GET CONTROL_FIELDS 1 CONTROL_NAME)
    list(GET CONTROL_FIELDS 2 CONTROL_MESSAGE)
    add_test(NAME installed_sdl3_object_picture_${CONTROL_SUFFIX}
      COMMAND twx_sdl3_object_picture "${TWX_OBJECT_PROBE_IMAGE}"
        --control "${CONTROL_NAME}")
    set_tests_properties(installed_sdl3_object_picture_${CONTROL_SUFFIX} PROPERTIES
      TIMEOUT 15
      ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy"
      PASS_REGULAR_EXPRESSION "${CONTROL_MESSAGE}"
      FAIL_REGULAR_EXPRESSION "HARNESS_FAILURE")
  endforeach()
endif()
if(UNIX)
  add_executable(twx_sdl3_first_fault ../../tests/host/first_fault.c host.c rom.c state_file.c presentation.c)
  set_target_properties(twx_sdl3_first_fault PROPERTIES
    C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
  target_include_directories(twx_sdl3_first_fault PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(twx_sdl3_first_fault PRIVATE twentysixhundo::core SDL3::SDL3)
  if(TWX_ENABLE_SANITIZERS)
    target_compile_options(twx_sdl3_first_fault PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(twx_sdl3_first_fault PRIVATE -fsanitize=address,undefined)
  endif()
  if(BUILD_TESTING)
    add_test(NAME installed_sdl3_first_fault COMMAND twx_sdl3_first_fault)
    set_tests_properties(installed_sdl3_first_fault PROPERTIES TIMEOUT 15
      ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy"
      PASS_REGULAR_EXPRESSION "SDL3_FIRST_FAULT_PASS:.*SDL3_PAL_TO_NTSC_REFUSAL_PASS")
  endif()
endif()
find_package(twentysixhundo 0.3.0 EXACT CONFIG REQUIRED
  PATHS "${TWX_PACKAGE_PREFIX}" NO_DEFAULT_PATH)
find_package(SDL3 3.2 CONFIG REQUIRED COMPONENTS SDL3-shared)
add_executable(twx_sdl3_driver_probe driver_probe.c)
set_target_properties(twx_sdl3_driver_probe PROPERTIES
  C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_link_libraries(twx_sdl3_driver_probe PRIVATE SDL3::SDL3)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_driver_probe PRIVATE
    -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_driver_probe PRIVATE -fsanitize=address,undefined)
endif()
message(STATUS "HOST_SDL_SDK: ${SDL3_VERSION}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/sdl-includes.txt"
  CONTENT "$<JOIN:$<TARGET_PROPERTY:SDL3::Headers,INTERFACE_INCLUDE_DIRECTORIES>,\n>\n")
if(UNIX)
  add_executable(twx_sdl3_launch_probe ../../tests/perf/launch_probe.c)
  set_target_properties(twx_sdl3_launch_probe PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
endif()
add_executable(twx_sdl3_perf ../../tests/perf/game2048_perf.c app.c host.c rom.c state_file.c presentation.c video.c)
set_target_properties(twx_sdl3_perf PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_include_directories(twx_sdl3_perf PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../../fixtures" "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/fixtures")
target_link_libraries(twx_sdl3_perf PRIVATE twentysixhundo::core SDL3::SDL3)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_perf PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_perf PRIVATE -fsanitize=address,undefined)
endif()
if(BUILD_TESTING AND DEFINED TWX_GAME2048_IMAGE)
  add_test(NAME installed_sdl3_perf_controls COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PERF_EXE=$<TARGET_FILE:twx_sdl3_perf>" "-DTWX_GAME2048_IMAGE=${TWX_GAME2048_IMAGE}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/perf/game2048_controls.cmake")
  set_tests_properties(installed_sdl3_perf_controls PROPERTIES TIMEOUT 60
    ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy" PASS_REGULAR_EXPRESSION "PERF_CONTROLS_PASS:")
endif()
foreach(TARGET twx_sdl3_host twx_sdl3_tracer)
  add_executable(${TARGET} main.c app.c host.c rom.c state_file.c presentation.c video.c)
  set_target_properties(${TARGET} PROPERTIES
    C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
  target_link_libraries(${TARGET} PRIVATE twentysixhundo::core SDL3::SDL3)
  if(TWX_ENABLE_SANITIZERS)
    target_compile_options(${TARGET} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(${TARGET} PRIVATE -fsanitize=address,undefined)
  endif()
endforeach()
target_compile_definitions(twx_sdl3_tracer PRIVATE TWX_HOST_TEST=1)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/host/contexts.c")
  add_executable(twx_sdl3_contexts ../../tests/host/contexts.c host.c rom.c state_file.c presentation.c)
  set_target_properties(twx_sdl3_contexts PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
  target_include_directories(twx_sdl3_contexts PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(twx_sdl3_contexts PRIVATE twentysixhundo::core SDL3::SDL3)
  if(TWX_ENABLE_SANITIZERS)
    target_compile_options(twx_sdl3_contexts PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(twx_sdl3_contexts PRIVATE -fsanitize=address,undefined)
  endif()
endif()
add_executable(twx_sdl3_video ../../tests/host/video.c video.c host.c rom.c state_file.c presentation.c)
set_target_properties(twx_sdl3_video PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_include_directories(twx_sdl3_video PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(twx_sdl3_video PRIVATE twentysixhundo::core SDL3::SDL3)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_video PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_video PRIVATE -fsanitize=address,undefined)
endif()
if(BUILD_TESTING AND DEFINED TWX_GAME2048_IMAGE)
  add_test(NAME installed_sdl3_video COMMAND twx_sdl3_video "${TWX_GAME2048_IMAGE}")
  set_tests_properties(installed_sdl3_video PROPERTIES TIMEOUT 15
    ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy"
    PASS_REGULAR_EXPRESSION "SDL3_VIDEO_PASS:")
endif()
if(BUILD_TESTING AND DEFINED TWX_GAME2048_IMAGE)
  add_test(NAME installed_sdl3_tracer COMMAND twx_sdl3_tracer
    --rom "${TWX_GAME2048_IMAGE}" --board unbanked-2k)
  set_tests_properties(installed_sdl3_tracer PROPERTIES TIMEOUT 15
    ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy"
    PASS_REGULAR_EXPRESSION "SDL3_TRACER_PASS: complete-frame PCM events cleanup")
endif()
if(BUILD_TESTING AND TARGET twx_sdl3_contexts AND DEFINED TWX_HEADLESS_SOURCE)
  add_test(NAME installed_sdl3_build_controls COMMAND "${CMAKE_COMMAND}"
    "-DTWX_HOST_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}"
    "-DTWX_HEADLESS_SOURCE=${TWX_HEADLESS_SOURCE}"
    "-DTWX_PACKAGE_PREFIX=${TWX_PACKAGE_PREFIX}"
    "-DTWX_HOST_CONTEXTS=$<TARGET_FILE:twx_sdl3_contexts>"
    "-DTWX_GAME2048_IMAGE=${TWX_GAME2048_IMAGE}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/host/build_controls.cmake")
  set_tests_properties(installed_sdl3_build_controls PROPERTIES TIMEOUT 60
    ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy"
    PASS_REGULAR_EXPRESSION "SDL3_BUILD_CONTROLS_PASS: exact package SDL headless contexts prefix ownership")
endif()
if(BUILD_TESTING AND UNIX AND TARGET twx_sdl3_driver_probe)
  add_test(NAME installed_sdl3_owner_launch_controls COMMAND "${CMAKE_COMMAND}"
    "-DTWX_LAUNCHER=${CMAKE_CURRENT_SOURCE_DIR}/../../scripts/launch-beacon-relay.sh"
    "-DTWX_DRIVER_PROBE=$<TARGET_FILE:twx_sdl3_driver_probe>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/host/owner_launch_controls.cmake")
  set_tests_properties(installed_sdl3_owner_launch_controls PROPERTIES TIMEOUT 60
    ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy"
    PASS_REGULAR_EXPRESSION "SDL3_OWNER_LAUNCH_CONTROLS_PASS:")
endif()

add_executable(twx_sdl3_files ../../tests/host/files.c host.c rom.c state_file.c presentation.c)
set_target_properties(twx_sdl3_files PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_include_directories(twx_sdl3_files PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(twx_sdl3_files PRIVATE twentysixhundo::core SDL3::SDL3)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_files PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_files PRIVATE -fsanitize=address,undefined)
endif()
if(BUILD_TESTING AND DEFINED TWX_GAME2048_IMAGE)
  if(NOT DEFINED TWX_F8GAME_IMAGE OR NOT EXISTS "${TWX_F8GAME_IMAGE}")
    message(FATAL_ERROR "TWX_F8GAME_IMAGE must name the admitted F8 game image")
  endif()
  add_test(NAME installed_sdl3_files COMMAND twx_sdl3_files "${TWX_GAME2048_IMAGE}" "${TWX_F8GAME_IMAGE}")
  set_tests_properties(installed_sdl3_files PROPERTIES TIMEOUT 15 PASS_REGULAR_EXPRESSION "SDL3_FILES_PASS:")
endif()

add_executable(twx_sdl3_controls ../../tests/host/controls.c host.c rom.c state_file.c presentation.c)
set_target_properties(twx_sdl3_controls PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_include_directories(twx_sdl3_controls PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(twx_sdl3_controls PRIVATE twentysixhundo::core SDL3::SDL3)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_controls PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_controls PRIVATE -fsanitize=address,undefined)
endif()
if(BUILD_TESTING AND DEFINED TWX_GAME2048_IMAGE)
  add_test(NAME installed_sdl3_controls COMMAND twx_sdl3_controls "${TWX_GAME2048_IMAGE}")
  set_tests_properties(installed_sdl3_controls PROPERTIES TIMEOUT 15 PASS_REGULAR_EXPRESSION "SDL3_CONTROLS_PASS:")
endif()

add_executable(twx_sdl3_events ../../tests/host/events.c app.c host.c rom.c state_file.c presentation.c video.c)
set_target_properties(twx_sdl3_events PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_include_directories(twx_sdl3_events PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(twx_sdl3_events PRIVATE twentysixhundo::core SDL3::SDL3)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_events PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_events PRIVATE -fsanitize=address,undefined)
endif()

if(BUILD_TESTING AND UNIX)
  add_executable(twx_sdl3_state_files ../../tests/host/state_files.c state_file.c)
  set_target_properties(twx_sdl3_state_files PROPERTIES
    C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
  target_include_directories(twx_sdl3_state_files PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(twx_sdl3_state_files PRIVATE twentysixhundo::core SDL3::SDL3)
  if(TWX_ENABLE_SANITIZERS)
    target_compile_options(twx_sdl3_state_files PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(twx_sdl3_state_files PRIVATE -fsanitize=address,undefined)
  endif()
  add_test(NAME installed_sdl3_state_files COMMAND twx_sdl3_state_files)
  set_tests_properties(installed_sdl3_state_files PROPERTIES TIMEOUT 15
    PASS_REGULAR_EXPRESSION "SDL3_STATE_FILE_REPLACEMENT_PASS:")

  # Changed SuperChip RAM and E0 selectors through F6 save and F7 resume.
  add_executable(twx_sdl3_board_state ../../tests/host/board_state.c host.c rom.c state_file.c presentation.c)
  set_target_properties(twx_sdl3_board_state PROPERTIES
    C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
  target_include_directories(twx_sdl3_board_state PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../fixtures"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/fixtures")
  target_link_libraries(twx_sdl3_board_state PRIVATE twentysixhundo::core SDL3::SDL3)
  if(TWX_ENABLE_SANITIZERS)
    target_compile_options(twx_sdl3_board_state PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(twx_sdl3_board_state PRIVATE -fsanitize=address,undefined)
  endif()
  add_test(NAME installed_sdl3_board_state COMMAND twx_sdl3_board_state)
  set_tests_properties(installed_sdl3_board_state PROPERTIES TIMEOUT 30
    PASS_REGULAR_EXPRESSION "SDL3_BOARD_STATE_PASS:"
    FAIL_REGULAR_EXPRESSION "SDL3_BOARD_STATE_MISMATCH")
  add_test(NAME installed_sdl3_board_state_skipped_restore
    COMMAND twx_sdl3_board_state --control skip-restore)
  set_tests_properties(installed_sdl3_board_state_skipped_restore PROPERTIES TIMEOUT 30
    PASS_REGULAR_EXPRESSION "SDL3_BOARD_STATE_SKIPPED_RESTORE_PASS:"
    FAIL_REGULAR_EXPRESSION "SDL3_BOARD_STATE_MISMATCH")
endif()
if(BUILD_TESTING AND DEFINED TWX_GAME2048_IMAGE AND DEFINED TWX_GAME2048_NO_MOVES_IMAGE)
  add_test(NAME installed_sdl3_events COMMAND "${CMAKE_COMMAND}"
    "-DTWX_TEST_HOST=$<TARGET_FILE:twx_sdl3_tracer>"
    "-DTWX_TEST_EVENTS=$<TARGET_FILE:twx_sdl3_events>"
    "-DTWX_GAME_IMAGE=${TWX_GAME2048_IMAGE}"
    "-DTWX_GAME2048_NO_MOVES_IMAGE=${TWX_GAME2048_NO_MOVES_IMAGE}"
    "-DTWX_F8_IMAGE=${TWX_F8GAME_IMAGE}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/host/cli.cmake")
  set_tests_properties(installed_sdl3_events PROPERTIES TIMEOUT 15
    ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy"
    PASS_REGULAR_EXPRESSION "SDL3_EVENTS_PASS:")
endif()

add_executable(twx_sdl3_f8game ../../tests/host/f8game.c app.c host.c rom.c state_file.c presentation.c video.c)
set_target_properties(twx_sdl3_f8game PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_include_directories(twx_sdl3_f8game PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../../fixtures" "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/fixtures")
target_link_libraries(twx_sdl3_f8game PRIVATE twentysixhundo::core SDL3::SDL3)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_f8game PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_f8game PRIVATE -fsanitize=address,undefined)
endif()
if(BUILD_TESTING AND DEFINED TWX_F8GAME_IMAGE)
  add_test(NAME installed_sdl3_f8game COMMAND twx_sdl3_f8game "${TWX_F8GAME_IMAGE}")
  set_tests_properties(installed_sdl3_f8game PROPERTIES TIMEOUT 60
    ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy" PASS_REGULAR_EXPRESSION "SDL3_F8GAME_PASS:")
endif()

add_executable(twx_sdl3_beacon_relay ../../tests/host/beacon_relay.c app.c host.c rom.c state_file.c presentation.c video.c)
set_target_properties(twx_sdl3_beacon_relay PROPERTIES
  C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_include_directories(twx_sdl3_beacon_relay PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/../../fixtures"
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/fixtures")
target_link_libraries(twx_sdl3_beacon_relay PRIVATE twentysixhundo::core SDL3::SDL3)
if(UNIX)
  # glibc keeps floorf/sqrt/floor in a separate libm DSO; macOS folds it into libSystem.
  target_link_libraries(twx_sdl3_beacon_relay PRIVATE m)
endif()
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_beacon_relay PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_beacon_relay PRIVATE -fsanitize=address,undefined)
endif()
if(BUILD_TESTING AND DEFINED TWX_BEACON_F6_IMAGE)
  if(NOT DEFINED TWX_BEACON_ROUTE_SCRIPT OR
     NOT EXISTS "${TWX_BEACON_ROUTE_SCRIPT}")
    message(FATAL_ERROR
      "BEACON_ROUTE_FAILURE: consumer project did not stage its strict route script path")
  endif()
  add_test(NAME installed_sdl3_beacon_f6_route
    COMMAND "${CMAKE_COMMAND}"
      -DTWX_BEACON_ROUTE_KIND=sdl3
      "-DTWX_BEACON_RELAY_CONSUMER=$<TARGET_FILE:twx_sdl3_beacon_relay>"
      -DTWX_BEACON_BOARD=f6-16k
      "-DTWX_BEACON_IMAGE=${TWX_BEACON_F6_IMAGE}"
      -P "${TWX_BEACON_ROUTE_SCRIPT}")
  set_tests_properties(installed_sdl3_beacon_f6_route PROPERTIES TIMEOUT 60
    ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
endif()
if(BUILD_TESTING AND DEFINED TWX_BEACON_F4_IMAGE)
  if(NOT DEFINED TWX_BEACON_ROUTE_SCRIPT OR
     NOT EXISTS "${TWX_BEACON_ROUTE_SCRIPT}")
    message(FATAL_ERROR
      "BEACON_ROUTE_FAILURE: consumer project did not stage its strict route script path")
  endif()
  add_test(NAME installed_sdl3_beacon_f4_route
    COMMAND "${CMAKE_COMMAND}"
      -DTWX_BEACON_ROUTE_KIND=sdl3
      "-DTWX_BEACON_RELAY_CONSUMER=$<TARGET_FILE:twx_sdl3_beacon_relay>"
      -DTWX_BEACON_BOARD=f4-32k
      "-DTWX_BEACON_IMAGE=${TWX_BEACON_F4_IMAGE}"
      -P "${TWX_BEACON_ROUTE_SCRIPT}")
  set_tests_properties(installed_sdl3_beacon_f4_route PROPERTIES TIMEOUT 60
    ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
endif()

if(BUILD_TESTING AND DEFINED TWX_BEACON_F6_IMAGE AND
   DEFINED TWX_BEACON_F4_IMAGE)
  if(NOT DEFINED TWX_BEACON_CONTROL_SCRIPT OR
     NOT EXISTS "${TWX_BEACON_CONTROL_SCRIPT}")
    message(FATAL_ERROR
      "BEACON_CONTROL_FAILURE: consumer project did not stage its SDL control script path")
  endif()
  set(TWX_BEACON_CONTROL_ROOT
    "${CMAKE_CURRENT_BINARY_DIR}/beacon-relay-controls")
  file(MAKE_DIRECTORY "${TWX_BEACON_CONTROL_ROOT}")

  function(twx_add_sdl3_beacon_control TEST_NAME BOARD CONTROL_CASE IMAGE)
    add_test(NAME "${TEST_NAME}"
      COMMAND "${CMAKE_COMMAND}"
        "-DTWX_BEACON_RELAY_CONSUMER=$<TARGET_FILE:twx_sdl3_beacon_relay>"
        "-DTWX_BEACON_CONTROL_KIND=sdl3"
        "-DTWX_BEACON_BOARD=${BOARD}"
        "-DTWX_BEACON_IMAGE=${IMAGE}"
        "-DTWX_BEACON_CONTROL_CASE=${CONTROL_CASE}"
        "-DTWX_BEACON_CONTROL_LANE=${TEST_NAME}"
        "-DTWX_BEACON_SCRATCH_PARENT=${TWX_BEACON_CONTROL_ROOT}"
        -P "${TWX_BEACON_CONTROL_SCRIPT}")
    set_tests_properties("${TEST_NAME}" PROPERTIES TIMEOUT 60
      ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
  endfunction()

  twx_add_sdl3_beacon_control(installed_sdl3_beacon_stalled_progress
    f6-16k stalled-progress "${TWX_BEACON_F6_IMAGE}")
  twx_add_sdl3_beacon_control(installed_sdl3_beacon_wrong_state
    f6-16k wrong-state "${TWX_BEACON_F6_IMAGE}")
  twx_add_sdl3_beacon_control(installed_sdl3_beacon_wrong_picture
    f6-16k wrong-picture "${TWX_BEACON_F6_IMAGE}")
  twx_add_sdl3_beacon_control(installed_sdl3_beacon_wrong_audio
    f6-16k wrong-audio "${TWX_BEACON_F6_IMAGE}")
  twx_add_sdl3_beacon_control(installed_sdl3_beacon_missing_picture
    f4-32k missing-picture "${TWX_BEACON_F4_IMAGE}")
  twx_add_sdl3_beacon_control(installed_sdl3_beacon_missing_audio
    f4-32k missing-audio "${TWX_BEACON_F4_IMAGE}")
endif()

add_executable(twx_sdl3_pcm ../../tests/host/pcm.c ../../tests/fixtures/diagnostic_recipe.c host.c rom.c state_file.c presentation.c)
set_target_properties(twx_sdl3_pcm PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_compile_definitions(twx_sdl3_pcm PRIVATE TWX_FIXTURE_NO_MAIN=1)
target_include_directories(twx_sdl3_pcm PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../../fixtures" "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/fixtures")
target_link_libraries(twx_sdl3_pcm PRIVATE twentysixhundo::core SDL3::SDL3)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_pcm PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_pcm PRIVATE -fsanitize=address,undefined)
endif()
if(BUILD_TESTING)
  add_test(NAME installed_sdl3_pcm COMMAND "${CMAKE_COMMAND}" "-DTWX_PCM=$<TARGET_FILE:twx_sdl3_pcm>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/host/pcm_controls.cmake")
  set_tests_properties(installed_sdl3_pcm PROPERTIES TIMEOUT 15 PASS_REGULAR_EXPRESSION "SDL3_PCM_PASS:")
endif()

add_executable(twx_sdl3_pacing ../../tests/host/pacing.c host.c rom.c state_file.c presentation.c)
set_target_properties(twx_sdl3_pacing PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_include_directories(twx_sdl3_pacing PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(twx_sdl3_pacing PRIVATE twentysixhundo::core SDL3::SDL3)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_pacing PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_pacing PRIVATE -fsanitize=address,undefined)
endif()
if(BUILD_TESTING)
  add_test(NAME installed_sdl3_pacing COMMAND twx_sdl3_pacing)
  set_tests_properties(installed_sdl3_pacing PROPERTIES TIMEOUT 15 PASS_REGULAR_EXPRESSION "SDL3_PACING_PASS:")
  add_test(NAME installed_sdl3_pacing_starved_clock COMMAND twx_sdl3_pacing --control starved-clock)
  set_tests_properties(installed_sdl3_pacing_starved_clock PROPERTIES TIMEOUT 15
    PASS_REGULAR_EXPRESSION "SDL3_PACING_STARVED_CLOCK_PASS")
endif()

if(TWX_ENABLE_PACED_LANE)
  add_executable(twx_sdl3_paced_lane ../../tests/host/paced_lane.c
    app.c host.c rom.c state_file.c presentation.c video.c)
  set_target_properties(twx_sdl3_paced_lane PROPERTIES
    C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
  target_compile_definitions(twx_sdl3_paced_lane PRIVATE TWX_HOST_TEST=1)
  target_include_directories(twx_sdl3_paced_lane PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(twx_sdl3_paced_lane PRIVATE twentysixhundo::core SDL3::SDL3)
  if(TWX_ENABLE_SANITIZERS)
    target_compile_options(twx_sdl3_paced_lane PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(twx_sdl3_paced_lane PRIVATE -fsanitize=address,undefined)
  endif()
  if(BUILD_TESTING AND DEFINED TWX_GAME2048_IMAGE AND NOT TWX_ENABLE_SANITIZERS)
    add_test(NAME opt_in_sdl3_paced_lane COMMAND twx_sdl3_paced_lane
      --rom "${TWX_GAME2048_IMAGE}" --board unbanked-2k)
    set_tests_properties(opt_in_sdl3_paced_lane PROPERTIES TIMEOUT 180
      ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy"
      PASS_REGULAR_EXPRESSION "SDL3_PACED_PASS:")
    add_test(NAME opt_in_sdl3_paced_starve_control COMMAND twx_sdl3_paced_lane
      --rom "${TWX_GAME2048_IMAGE}" --board unbanked-2k --expect-fail)
    set_tests_properties(opt_in_sdl3_paced_starve_control PROPERTIES TIMEOUT 120
      ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy;TWX_PACED_STARVE=2"
      PASS_REGULAR_EXPRESSION "SDL3_PACED_STARVE_PASS:"
      FAIL_REGULAR_EXPRESSION "HARNESS_FAILURE")
  endif()
endif()

add_executable(twx_sdl3_audio_queue ../../tests/host/audio_queue.c app.c video.c host.c rom.c state_file.c presentation.c)
set_target_properties(twx_sdl3_audio_queue PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_include_directories(twx_sdl3_audio_queue PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(twx_sdl3_audio_queue PRIVATE twentysixhundo::core SDL3::SDL3)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_sdl3_audio_queue PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(twx_sdl3_audio_queue PRIVATE -fsanitize=address,undefined)
endif()
if(BUILD_TESTING)
  add_test(NAME installed_sdl3_audio_queue COMMAND twx_sdl3_audio_queue)
  set_tests_properties(installed_sdl3_audio_queue PROPERTIES TIMEOUT 15 ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy" PASS_REGULAR_EXPRESSION "SDL3_AUDIO_QUEUE_PASS:")
endif()

if(BUILD_TESTING)
  add_test(NAME installed_sdl3_inventory_controls COMMAND "${CMAKE_COMMAND}"
    "-DTWX_INVENTORY_MODULE=${CMAKE_CURRENT_SOURCE_DIR}/../../scripts/verify-required-tests.cmake"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/host/inventory_controls.cmake")
  set_tests_properties(installed_sdl3_inventory_controls PROPERTIES TIMEOUT 15
    PASS_REGULAR_EXPRESSION "SDL3_INVENTORY_CONTROLS_PASS:")
  get_property(HOST_TESTS DIRECTORY PROPERTY TESTS)
  # Apply the dummy-driver default only where a test has not set its own
  # environment, so an explicit test-only variable is never discarded.
  foreach(HOST_TEST IN LISTS HOST_TESTS)
    get_test_property("${HOST_TEST}" ENVIRONMENT HOST_TEST_ENVIRONMENT)
    if(NOT HOST_TEST_ENVIRONMENT OR HOST_TEST_ENVIRONMENT STREQUAL "NOTFOUND")
      set_tests_properties("${HOST_TEST}" PROPERTIES
        ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy")
    endif()
  endforeach()
endif()

# Enumerate every executable, including the standalone process guard, for the
# staged compile/link/artifact audit. Future targets cannot silently escape it.
get_property(HOST_TARGETS DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
set(HOST_TARGET_INVENTORY "")
foreach(HOST_TARGET IN LISTS HOST_TARGETS)
  get_target_property(HOST_TYPE ${HOST_TARGET} TYPE)
  if(HOST_TYPE STREQUAL "EXECUTABLE")
    string(APPEND HOST_TARGET_INVENTORY "${HOST_TARGET}\n")
    if(HOST_TARGET STREQUAL "twx_sdl3_launch_probe" AND TWX_ENABLE_SANITIZERS)
      target_compile_options(${HOST_TARGET} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(${HOST_TARGET} PRIVATE -fsanitize=address,undefined)
    endif()
  endif()
endforeach()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/host-targets.txt" "${HOST_TARGET_INVENTORY}")
