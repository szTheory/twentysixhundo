# Linux x86_64 libretro core. Included from the root CMakeLists.txt only when
# TWX_BUILD_LIBRETRO is ON and the target is Linux/x86_64.

file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/libretro.h" TWX_LIBRETRO_HEADER_SHA256)
if(NOT TWX_LIBRETRO_HEADER_SHA256 STREQUAL
    "469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da")
  message(FATAL_ERROR
    "LIBRETRO_HEADER_DIGEST: expected 469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da, got ${TWX_LIBRETRO_HEADER_SHA256}")
endif()

add_library(twx_libretro MODULE libretro.c core_options.c mapper.c video.c
  audio.c ../../hosts/sdl3/presentation.c)
target_link_libraries(twx_libretro PRIVATE twentysixhundo)
target_include_directories(twx_libretro PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/include"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3")
set_target_properties(twx_libretro PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
  POSITION_INDEPENDENT_CODE YES
  PREFIX ""
  NO_SONAME TRUE)
target_compile_options(twx_libretro PRIVATE -fvisibility=hidden)
target_link_options(twx_libretro PRIVATE
  -Wl,--no-undefined
  -Wl,--exclude-libs,ALL)
target_compile_definitions(twx_libretro PRIVATE TWX_LIBRETRO_VERSION="0.13.0")
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro PRIVATE ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro PRIVATE ${TWX_SANITIZER_LINK_OPTIONS})
endif()

# The lifecycle harness dlopens the real module. It links only ${CMAKE_DL_LIBS}
# so a direct link cannot hide export or lifecycle defects.
add_executable(twx_libretro_dlopen_lifecycle
  ../../tests/libretro/dlopen_lifecycle.c
  ../../tests/libretro/harness_common.c)
set_target_properties(twx_libretro_dlopen_lifecycle PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_dlopen_lifecycle PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_dlopen_lifecycle PRIVATE ${CMAKE_DL_LIBS})
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_dlopen_lifecycle PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_dlopen_lifecycle PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
  target_compile_definitions(twx_libretro_dlopen_lifecycle PRIVATE
    TWX_HARNESS_SANITIZED=1)
endif()
# The mapper harness models a frontend's core-option callbacks and dlopens the
# real module and links a separate native core for independent snapshots.
add_executable(twx_libretro_mapper_options
  ../../tests/libretro/mapper_options.c
  ../../tests/libretro/harness_common.c)
set_target_properties(twx_libretro_mapper_options PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_mapper_options PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_mapper_options PRIVATE ${CMAKE_DL_LIBS} twentysixhundo)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_mapper_options PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_mapper_options PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
  target_compile_definitions(twx_libretro_mapper_options PRIVATE
    TWX_HARNESS_SANITIZED=1)
endif()

# The palette-option harness models a frontend's core-option callbacks and
# dlopens the real module, so it links only ${CMAKE_DL_LIBS}. It builds the
# authored frame-probe guest to prove the option changes no machine state. The
# SDL-free presentation source and the core are linked as an independent
# reference so the lane can also compare two genuinely different palette
# selections over identical machines.
add_executable(twx_libretro_palette_option
  ../../tests/libretro/palette_option.c
  ../../tests/libretro/harness_common.c
  ../../tests/fixtures/diagnostic_recipe.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_palette_option PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_palette_option PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_palette_option PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
target_compile_definitions(twx_libretro_palette_option PRIVATE
  TWX_FIXTURE_NO_MAIN=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_palette_option PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_palette_option PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
  target_compile_definitions(twx_libretro_palette_option PRIVATE
    TWX_HARNESS_SANITIZED=1)
endif()

# The region-option harness models a frontend's core-option callbacks and
# dlopens the real module. It builds the authored frame-probe guest and proves
# the twx_region shapes, the load capture, retro_get_region and the 160x228 PAL
# submission. It links the SDL-free presentation source and the core exactly as
# the palette lane does.
add_executable(twx_libretro_region_option
  ../../tests/libretro/region_option.c
  ../../tests/libretro/harness_common.c
  ../../tests/fixtures/diagnostic_recipe.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_region_option PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_region_option PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_region_option PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
target_compile_definitions(twx_libretro_region_option PRIVATE
  TWX_FIXTURE_NO_MAIN=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_region_option PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_region_option PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
  target_compile_definitions(twx_libretro_region_option PRIVATE
    TWX_HARNESS_SANITIZED=1)
endif()

# The video frame harness dlopens the real module and links the static core
# plus the SDL-free presentation source as an independent reference. It copies
# the submitted frame across the ABI boundary and drives the authored
# frame-probe guest.
add_executable(twx_libretro_video_frame
  ../../tests/libretro/video_frame.c
  ../../tests/libretro/harness_common.c
  ../../tests/fixtures/diagnostic_recipe.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_video_frame PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_video_frame PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_video_frame PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
target_compile_definitions(twx_libretro_video_frame PRIVATE
  TWX_FIXTURE_NO_MAIN=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_video_frame PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_video_frame PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()

# The never-VSYNC fallback harness dlopens the real module and links the static
# core plus the SDL-free presentation source as an independent reference. It
# drives the authored frame-stall guest and asserts the bounded stop, the single
# path-free diagnostic and the zero-frame publication.
add_executable(twx_libretro_video_fallback
  ../../tests/libretro/video_fallback.c
  ../../tests/libretro/harness_common.c
  ../../tests/fixtures/diagnostic_recipe.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_video_fallback PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_video_fallback PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_video_fallback PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
target_compile_definitions(twx_libretro_video_fallback PRIVATE
  TWX_FIXTURE_NO_MAIN=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_video_fallback PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_video_fallback PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()

# The control-12 harness dlopens the real module and links the static core plus
# the SDL-free presentation source as an independent reference. It drives the
# authored control-12 guest (AUDC0 = $0C at volume 8) through one uncounted
# anchor call and eight counted publishing calls, asserting one published frame
# and one nonzero audio batch per counted call with no adapter diagnostic.
add_executable(twx_libretro_title_control_12
  ../../tests/libretro/title_control_12.c
  ../../tests/libretro/harness_common.c
  ../../tests/fixtures/diagnostic_recipe.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_title_control_12 PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_title_control_12 PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_title_control_12 PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
target_compile_definitions(twx_libretro_title_control_12 PRIVATE
  TWX_FIXTURE_NO_MAIN=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_title_control_12 PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_title_control_12 PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()

# The audio frame harness dlopens the real module and links the static core
# plus the SDL-free presentation source as an independent reference. It drives
# the authored non-silent audio-probe guest and asserts the Phase 32 cadence: one
# interleaved int16 stereo batch per publishing call, none otherwise, with the
# frame count equal to the live reference's per-call mono sample count.
add_executable(twx_libretro_audio_frame
  ../../tests/libretro/audio_frame.c
  ../../tests/libretro/harness_common.c
  ../../tests/fixtures/diagnostic_recipe.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_audio_frame PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_audio_frame PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/src"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_audio_frame PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
target_compile_definitions(twx_libretro_audio_frame PRIVATE
  TWX_FIXTURE_NO_MAIN=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_audio_frame PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_audio_frame PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()

# The savestate harness dlopens the real module and links the static core so
# the reference save is the real native format-8 encoder. It drives the authored
# frame-probe guest and proves the three callbacks delegate over the frozen
# 692-byte wire: 0/false before load, 692/true after load, an untouched canary
# past the prefix and a byte-identical re-save after restore.
add_executable(twx_libretro_savestate
  ../../tests/libretro/savestate.c
  ../../tests/libretro/harness_common.c
  ../../tests/fixtures/diagnostic_recipe.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_savestate PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_savestate PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/src"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_savestate PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
target_compile_definitions(twx_libretro_savestate PRIVATE
  TWX_FIXTURE_NO_MAIN=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_savestate PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_savestate PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()

# The run-ahead harness dlopens the real module and links the static core plus
# the SDL-free presentation source as an independent reference. It drives the
# RetroArch single-instance model at depths 1-3: save the 692-byte snapshot, run
# speculative frames whose output is discarded, restore, run the real frame, and
# compare its pixels, audio batch and post-call state against an uninterrupted
# reference call. A second rollback must reproduce the first result.
add_executable(twx_libretro_runahead
  ../../tests/libretro/runahead.c
  ../../tests/libretro/harness_common.c
  ../../tests/fixtures/diagnostic_recipe.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_runahead PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_runahead PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_runahead PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
target_compile_definitions(twx_libretro_runahead PRIVATE
  TWX_FIXTURE_NO_MAIN=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_runahead PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_runahead PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()

# The restore continuity harness dlopens the real module and links the static
# core plus the SDL-free presentation source as an independent reference. It
# loads states made from authored guests into sessions whose presentation does
# not match them and requires that publication continues with no stop.
add_executable(twx_libretro_restore_continuity
  ../../tests/libretro/restore_continuity.c
  ../../tests/libretro/harness_common.c
  ../../tests/fixtures/diagnostic_recipe.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_restore_continuity PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_restore_continuity PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_restore_continuity PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
target_compile_definitions(twx_libretro_restore_continuity PRIVATE
  TWX_FIXTURE_NO_MAIN=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_restore_continuity PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_restore_continuity PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()

# Changed SuperChip RAM and E0 selectors through the real module: a
# serialize/reload/unserialize round trip and a native-API mid-run snapshot,
# each with a control that skips the restore.
add_executable(twx_libretro_board_state
  ../../tests/libretro/board_state.c
  ../../tests/libretro/harness_common.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_board_state PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_board_state PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_board_state PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_board_state PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_board_state PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()

# One combined SDL3/libretro int16 parity lane. It dlopens the real module and
# also compiles the real SDL3 host sources (host.c, rom.c, state_file.c and
# presentation.c) so the same lane drives both adapters and compares their int16
# PCM sample-exact. The Linux lane image has no SDL3 development package, so a
# minimal test-only shim supplies the three file-lifecycle declarations and the
# scancode names host.c compiles; none is on the audio path. The shim is never
# installed or linked into the SDL3 application.
add_executable(twx_libretro_audio_parity
  ../../tests/libretro/audio_parity.c
  ../../tests/libretro/harness_common.c
  ../../tests/libretro/sdl3_shim/sdl3_shim.c
  ../../tests/fixtures/diagnostic_recipe.c
  ../../hosts/sdl3/host.c
  ../../hosts/sdl3/rom.c
  ../../hosts/sdl3/state_file.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_audio_parity PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_audio_parity PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/libretro/sdl3_shim"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/src"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_audio_parity PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
target_compile_definitions(twx_libretro_audio_parity PRIVATE
  TWX_FIXTURE_NO_MAIN=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_audio_parity PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_audio_parity PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()

# Phase 43 EFF-02: the in-process retro_run zero-allocation lane. It compiles
# the tracked adapter sources against the instrumented test core (the real
# module hides its symbols and links the production core, so the private
# twx_test_allocation_* hooks are not reachable through dlsym) and drives a
# fixed frame-probe replay with direct retro_* addresses. It links the test
# core, so it exists only when testing is enabled.
if(BUILD_TESTING)
add_executable(twx_libretro_zero_allocation
  ../../tests/libretro/zero_allocation.c
  ../../tests/libretro/harness_common.c
  ../../tests/fixtures/diagnostic_recipe.c
  libretro.c
  core_options.c
  mapper.c
  video.c
  audio.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_zero_allocation PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_zero_allocation PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/src"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_zero_allocation PRIVATE
  ${CMAKE_DL_LIBS} twx_test_core)
target_compile_definitions(twx_libretro_zero_allocation PRIVATE
  TWX_FIXTURE_NO_MAIN=1
  TWX_TEST_TRACE=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_zero_allocation PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_zero_allocation PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()
endif()

# Phase 59 PAL-AUD-03: the direct-adapter PAL int16 parity lane. It compiles the
# real adapter sources (libretro.c, audio.c and friends) against the
# instrumented test core and drives twx_libretro_audio_accumulate /
# twx_libretro_audio_submit_frame directly, then compares to a real twx_host PAL
# capture. It does not dlopen the module (libretro.c still hardcodes NTSC at
# load; region selection is Phase 60). It links the test core, so it exists only
# when testing is enabled.
if(BUILD_TESTING)
add_executable(twx_libretro_audio_parity_pal
  ../../tests/libretro/audio_parity_pal.c
  ../../tests/libretro/harness_common.c
  ../../tests/libretro/sdl3_shim/sdl3_shim.c
  ../../tests/fixtures/diagnostic_recipe.c
  ../../hosts/sdl3/host.c
  ../../hosts/sdl3/rom.c
  ../../hosts/sdl3/state_file.c
  ../../hosts/sdl3/presentation.c
  libretro.c
  core_options.c
  mapper.c
  video.c
  audio.c)
set_target_properties(twx_libretro_audio_parity_pal PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_audio_parity_pal PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/libretro/sdl3_shim"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/src"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_audio_parity_pal PRIVATE
  ${CMAKE_DL_LIBS} twx_test_core)
target_compile_definitions(twx_libretro_audio_parity_pal PRIVATE
  TWX_FIXTURE_NO_MAIN=1
  TWX_TEST_TRACE=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_audio_parity_pal PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_audio_parity_pal PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()
endif()

# The audio lifecycle harness dlopens the real module and links the static core
# plus the SDL-free presentation source as an independent reference. It proves
# reset, unload and reload clear presentation and PCM state against freshly
# created references, that a stop submits exactly one 801-frame zero batch and
# nothing after it, and that a NULL batch callback is skipped without failing.
add_executable(twx_libretro_audio_lifecycle
  ../../tests/libretro/audio_lifecycle.c
  ../../tests/libretro/harness_common.c
  ../../tests/fixtures/diagnostic_recipe.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_audio_lifecycle PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_audio_lifecycle PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_audio_lifecycle PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
target_compile_definitions(twx_libretro_audio_lifecycle PRIVATE
  TWX_FIXTURE_NO_MAIN=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_audio_lifecycle PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_audio_lifecycle PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()

# The input contract harness dlopens the real module and links the static core
# plus the SDL-free presentation source as an independent reference. It drives
# the authored input-probe guest with a scripted RetroPad state, asserts the
# descriptor and port-0 device contract, and compares the published frame
# against a live lockstep reference.
add_executable(twx_libretro_input_contract
  ../../tests/libretro/input_contract.c
  ../../tests/libretro/harness_common.c
  ../../tests/fixtures/diagnostic_recipe.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_input_contract PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_input_contract PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_input_contract PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
target_compile_definitions(twx_libretro_input_contract PRIVATE
  TWX_FIXTURE_NO_MAIN=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_input_contract PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_input_contract PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()

# The latency harness dlopens the real module and links the static core plus the
# SDL-free presentation source as an independent reference. It drives the
# authored latency-probe guest, whose sample block executes on the raster line
# after the VSYNC fall, and proves the first guest sample change and the first
# changed output frame occur on the same retro_run call as the press.
add_executable(twx_libretro_latency
  ../../tests/libretro/latency.c
  ../../tests/libretro/harness_common.c
  ../../tests/fixtures/diagnostic_recipe.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_latency PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_latency PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_latency PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
target_compile_definitions(twx_libretro_latency PRIVATE
  TWX_FIXTURE_NO_MAIN=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_latency PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_latency PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()

# The reset contract harness dlopens the real module and links the static core
# plus the SDL-free presentation source as an independent reference. It proves
# START is a guest console switch while retro_reset performs the native hard
# reset (all 128 reference RIOT RAM bytes zero, the reset vector re-runs and the
# frame counter restarts) against a live reference reset only when the module is.
add_executable(twx_libretro_input_reset
  ../../tests/libretro/input_reset.c
  ../../tests/libretro/harness_common.c
  ../../tests/fixtures/diagnostic_recipe.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_input_reset PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_input_reset PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_input_reset PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
target_compile_definitions(twx_libretro_input_reset PRIVATE
  TWX_FIXTURE_NO_MAIN=1)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_input_reset PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_input_reset PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()

# The Beacon Relay route harness dlopens the real module and links the static
# core plus the SDL-free presentation source as an independent reference. It
# answers the twx_mapper core option, loads the admitted image, and compares the
# module's published route frames and PCM against a live lockstep reference and
# the independent route_model.h oracle. It never links the adapter.
add_executable(twx_libretro_beacon_route
  ../../tests/libretro/beacon_route.c
  ../../tests/libretro/harness_common.c
  ../../hosts/sdl3/presentation.c)
set_target_properties(twx_libretro_beacon_route PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_include_directories(twx_libretro_beacon_route PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tests/libretro"
  "${PROJECT_SOURCE_DIR}/tests/fixtures/beacon_relay"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/include")
target_link_libraries(twx_libretro_beacon_route PRIVATE
  ${CMAKE_DL_LIBS} twentysixhundo)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twx_libretro_beacon_route PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
  target_link_options(twx_libretro_beacon_route PRIVATE
    ${TWX_SANITIZER_LINK_OPTIONS})
endif()

if(BUILD_TESTING)
  # The Beacon route lanes read the in-lane-built admitted images. A configure
  # that omits either image variable is refused by name so a lane that forgets
  # the prepare step fails closed instead of silently skipping the route.
  if(NOT DEFINED TWX_BEACON_F6_IMAGE OR "${TWX_BEACON_F6_IMAGE}" STREQUAL "" OR
     NOT DEFINED TWX_BEACON_F4_IMAGE OR "${TWX_BEACON_F4_IMAGE}" STREQUAL "")
    message(FATAL_ERROR
      "BEACON_IMAGE_REQUIRED: the libretro Beacon route lanes require "
      "TWX_BEACON_F6_IMAGE and TWX_BEACON_F4_IMAGE, built by "
      "scripts/check-libretro-lane.sh prepare")
  endif()

  add_test(NAME libretro_beacon_f6_route
    COMMAND twx_libretro_beacon_route --board f6-16k
            --f6 "${TWX_BEACON_F6_IMAGE}" --f4 "${TWX_BEACON_F4_IMAGE}"
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_beacon_f6_route PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_BEACON_F6_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_beacon_f4_route
    COMMAND twx_libretro_beacon_route --board f4-32k
            --f6 "${TWX_BEACON_F6_IMAGE}" --f4 "${TWX_BEACON_F4_IMAGE}"
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_beacon_f4_route PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_BEACON_F4_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # The wrong-mapper control loads each image under the opposite board value,
  # requires the exact path-free refusal and no publication while unloaded,
  # then completes the same image's route under its own mapper.
  add_test(NAME libretro_beacon_wrong_mapper_f6
    COMMAND twx_libretro_beacon_route --board f6-16k --control wrong-mapper
            --f6 "${TWX_BEACON_F6_IMAGE}" --f4 "${TWX_BEACON_F4_IMAGE}"
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_beacon_wrong_mapper_f6 PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_BEACON_WRONG_MAPPER_F6_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_beacon_wrong_mapper_f4
    COMMAND twx_libretro_beacon_route --board f4-32k --control wrong-mapper
            --f6 "${TWX_BEACON_F6_IMAGE}" --f4 "${TWX_BEACON_F4_IMAGE}"
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_beacon_wrong_mapper_f4 PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_BEACON_WRONG_MAPPER_F4_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # The missing-image control refuses a NULL game pointer and three absent or
  # empty buffer shapes with the exact bounded message, then loads the correct
  # image and publishes the title in the same invocation.
  add_test(NAME libretro_beacon_missing_image
    COMMAND twx_libretro_beacon_route --board f6-16k --control missing-image
            --f6 "${TWX_BEACON_F6_IMAGE}" --f4 "${TWX_BEACON_F4_IMAGE}"
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_beacon_missing_image PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_BEACON_MISSING_IMAGE_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # The bad-input control swaps the second leg's direction, proves in the model
  # alone that the swap never completes, then stalls the module at the same leg
  # and completes the correct schedule from a fresh unload-and-reload.
  add_test(NAME libretro_beacon_bad_input_mapping_f6
    COMMAND twx_libretro_beacon_route --board f6-16k --control bad-input
            --f6 "${TWX_BEACON_F6_IMAGE}" --f4 "${TWX_BEACON_F4_IMAGE}"
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_beacon_bad_input_mapping_f6 PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_BEACON_BAD_INPUT_F6_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_beacon_bad_input_mapping_f4
    COMMAND twx_libretro_beacon_route --board f4-32k --control bad-input
            --f6 "${TWX_BEACON_F6_IMAGE}" --f4 "${TWX_BEACON_F4_IMAGE}"
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_beacon_bad_input_mapping_f4 PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_BEACON_BAD_INPUT_F4_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_mapper_options    COMMAND twx_libretro_mapper_options $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_mapper_options PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_MAPPER_OPTIONS_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_MAPPER_MISMATCH|HARNESS_FAILURE")

  add_test(NAME libretro_mapper_options_auto_present
    COMMAND twx_libretro_mapper_options --control auto-present
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_mapper_options_auto_present PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_MAPPER_CONTROL_AUTO_PRESENT_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_MAPPER_MISMATCH|HARNESS_FAILURE")

  add_test(NAME libretro_mapper_options_accepted_wrong_size
    COMMAND twx_libretro_mapper_options --control accepted-wrong-size
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_mapper_options_accepted_wrong_size PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION
      "LIBRETRO_MAPPER_CONTROL_ACCEPTED_WRONG_SIZE_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_MAPPER_MISMATCH|HARNESS_FAILURE")

  add_test(NAME libretro_mapper_options_applied_live_change
    COMMAND twx_libretro_mapper_options --control applied-live-change
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_mapper_options_applied_live_change PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION
      "LIBRETRO_MAPPER_CONTROL_APPLIED_LIVE_CHANGE_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_MAPPER_MISMATCH|HARNESS_FAILURE")

  # The palette option is presentation-only: the registration shapes, the
  # unset/unknown fallback, the one-shot restart message and the no-machine-
  # change comparison run in one lane; two named controls prove the one-value
  # validator and the snapshot comparison are non-vacuous.
  add_test(NAME libretro_palette_option
    COMMAND twx_libretro_palette_option $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_palette_option PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_PALETTE_OPTION_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_PALETTE_MISMATCH|HARNESS_FAILURE")

  add_test(NAME libretro_palette_option_pal_value
    COMMAND twx_libretro_palette_option --control pal-value
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_palette_option_pal_value PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_PALETTE_CONTROL_PAL_VALUE_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_PALETTE_MISMATCH|HARNESS_FAILURE")

  add_test(NAME libretro_palette_option_machine_changed
    COMMAND twx_libretro_palette_option --control machine-changed
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_palette_option_machine_changed PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION
      "LIBRETRO_PALETTE_CONTROL_MACHINE_CHANGED_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_PALETTE_MISMATCH|HARNESS_FAILURE")

  # The region option is captured once at load: the three shapes, pre-load and
  # post-load retro_get_region, the 160x228 PAL submission and the one bounded
  # unset fallback run in one lane.
  add_test(NAME libretro_region_option
    COMMAND twx_libretro_region_option $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_region_option PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_REGION_OPTION_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_HARNESS_MISMATCH|HARNESS_FAILURE")

  # The wrong-fps control proves the exact-rational comparison rejects a
  # rounded 50.0 or 49.86 substitute for 3546894/71136.
  add_test(NAME libretro_region_option_wrong_fps
    COMMAND twx_libretro_region_option --control wrong-fps
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_region_option_wrong_fps PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_REGION_CONTROL_WRONG_FPS_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_REGION_MISMATCH|LIBRETRO_HARNESS_MISMATCH|HARNESS_FAILURE")

  # The post-load-change control proves one GET_VARIABLE_UPDATE read observes
  # all three options in the same call, so a simultaneous region and mapper
  # change reports both restart messages, with no live apply and no duplicate
  # on a repeated value.
  add_test(NAME libretro_region_option_post_load_change
    COMMAND twx_libretro_region_option --control post-load-change
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_region_option_post_load_change PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION
      "LIBRETRO_REGION_CONTROL_POST_LOAD_CHANGE_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_REGION_MISMATCH|LIBRETRO_HARNESS_MISMATCH|HARNESS_FAILURE")

  # The auto control proves twx_region offers no auto value and that a load
  # requesting one falls back to ntsc with one bounded message.
  add_test(NAME libretro_region_option_auto
    COMMAND twx_libretro_region_option --control auto
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_region_option_auto PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_REGION_CONTROL_AUTO_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_REGION_MISMATCH|LIBRETRO_HARNESS_MISMATCH|HARNESS_FAILURE")

  add_test(NAME libretro_video_frame
    COMMAND twx_libretro_video_frame $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_video_frame PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_VIDEO_FRAME_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_video_frame_partial
    COMMAND twx_libretro_video_frame --control partial
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_video_frame_partial PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_VIDEO_FRAME_PARTIAL_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_HARNESS_MISMATCH|HARNESS_FAILURE")

  add_test(NAME libretro_video_frame_two_frames
    COMMAND twx_libretro_video_frame --control two-frames
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_video_frame_two_frames PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_VIDEO_FRAME_TWO_FRAMES_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_HARNESS_MISMATCH|HARNESS_FAILURE")

  add_test(NAME libretro_video_frame_wrong_hash
    COMMAND twx_libretro_video_frame --control wrong-hash
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_video_frame_wrong_hash PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_VIDEO_FRAME_WRONG_HASH_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_HARNESS_MISMATCH|HARNESS_FAILURE")

  add_test(NAME libretro_video_rgb565
    COMMAND twx_libretro_video_frame --control rgb565
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_video_rgb565 PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_VIDEO_RGB565_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_HARNESS_MISMATCH|HARNESS_FAILURE")

  add_test(NAME libretro_video_rgb565_wrong_truncation
    COMMAND twx_libretro_video_frame --control rgb565-wrong-truncation
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_video_rgb565_wrong_truncation PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_VIDEO_RGB565_WRONG_TRUNCATION_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_HARNESS_MISMATCH|HARNESS_FAILURE")

  add_test(NAME libretro_video_fallback
    COMMAND twx_libretro_video_fallback $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_video_fallback PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_VIDEO_FALLBACK_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_video_fallback_unbounded
    COMMAND twx_libretro_video_fallback --control unbounded
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_video_fallback_unbounded PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_VIDEO_FALLBACK_UNBOUNDED_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_title_control_12
    COMMAND twx_libretro_title_control_12 $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_title_control_12 PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_TITLE_CONTROL_12_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_audio_frame
    COMMAND twx_libretro_audio_frame $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_audio_frame PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_AUDIO_FRAME_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_audio_frame_duplicated_swap
    COMMAND twx_libretro_audio_frame --control duplicated-swap
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_audio_frame_duplicated_swap PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_AUDIO_FRAME_DUPLICATED_SWAP_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_audio_frame_wrong_scale
    COMMAND twx_libretro_audio_frame --control wrong-scale
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_audio_frame_wrong_scale PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_AUDIO_FRAME_WRONG_SCALE_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_audio_frame_dropped_sample
    COMMAND twx_libretro_audio_frame --control dropped-sample
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_audio_frame_dropped_sample PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_AUDIO_FRAME_DROPPED_SAMPLE_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_audio_frame_duplicated_sample
    COMMAND twx_libretro_audio_frame --control duplicated-sample
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_audio_frame_duplicated_sample PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_AUDIO_FRAME_DUPLICATED_SAMPLE_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_audio_frame_state_reset
    COMMAND twx_libretro_audio_frame --control state-reset
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_audio_frame_state_reset PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_AUDIO_FRAME_STATE_RESET_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # One combined lane drives the real SDL3 host adapter and the real dlopened
  # module from the same frames and compares the int16 PCM sample-exact. A
  # mismatch names the first differing sample index and both values; the
  # wrong-sample control perturbs one expected sample and must be rejected.
  add_test(NAME libretro_audio_parity
    COMMAND twx_libretro_audio_parity $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_audio_parity PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_AUDIO_PARITY_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|LIBRETRO_AUDIO_PARITY_MISMATCH|LIBRETRO_AUDIO_PARITY_FAIL|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_audio_parity_wrong_sample
    COMMAND twx_libretro_audio_parity --control wrong-sample
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_audio_parity_wrong_sample PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION
      "LIBRETRO_AUDIO_PARITY_WRONG_SAMPLE_PASS: first differing sample index=[0-9]+ sdl3=-?[0-9]+ libretro=-?[0-9]+"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|LIBRETRO_AUDIO_PARITY_MISMATCH|LIBRETRO_AUDIO_PARITY_FAIL|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # Phase 59 PAL-AUD-03: the direct-adapter PAL int16 parity lane. It drives the
  # real adapter audio functions in-process against a PAL core and compares to a
  # real twx_host PAL capture sample-exact. The wrong-sample control perturbs one
  # expected sample and must be rejected.
  add_test(NAME libretro_audio_parity_pal
    COMMAND twx_libretro_audio_parity_pal)
  set_tests_properties(libretro_audio_parity_pal PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_AUDIO_PARITY_PAL_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|LIBRETRO_AUDIO_PARITY_PAL_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_audio_parity_pal_wrong_sample
    COMMAND twx_libretro_audio_parity_pal --control wrong-sample)
  set_tests_properties(libretro_audio_parity_pal_wrong_sample PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION
      "LIBRETRO_AUDIO_PARITY_PAL_WRONG_SAMPLE_PASS: first differing sample index=[0-9]+ sdl3=-?[0-9]+ libretro=-?[0-9]+"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|LIBRETRO_AUDIO_PARITY_PAL_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # Phase 43 EFF-02: zero allocations across a fixed retro_run replay, with an
  # injection control that proves the predicate is non-vacuous.
  add_test(NAME libretro_zero_allocation
    COMMAND twx_libretro_zero_allocation)
  set_tests_properties(libretro_zero_allocation PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_ZERO_ALLOCATION_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE|not ok")

  add_test(NAME libretro_zero_allocation_injection
    COMMAND twx_libretro_zero_allocation --control injection)
  set_tests_properties(libretro_zero_allocation_injection PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_ZERO_ALLOCATION_INJECTION_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE|not ok")

  add_test(NAME libretro_zero_allocation_no_progress
    COMMAND twx_libretro_zero_allocation --control no-progress)
  set_tests_properties(libretro_zero_allocation_no_progress PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_ZERO_ALLOCATION_NO_PROGRESS_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE|not ok")

  add_test(NAME libretro_audio_lifecycle
    COMMAND twx_libretro_audio_lifecycle $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_audio_lifecycle PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_AUDIO_LIFECYCLE_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_audio_lifecycle_null_callback
    COMMAND twx_libretro_audio_lifecycle --control null-callback
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_audio_lifecycle_null_callback PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_AUDIO_LIFECYCLE_NULL_CALLBACK_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_audio_lifecycle_missing_stop_silence
    COMMAND twx_libretro_audio_lifecycle --control missing-stop-silence
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_audio_lifecycle_missing_stop_silence PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION
      "LIBRETRO_AUDIO_LIFECYCLE_MISSING_STOP_SILENCE_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_audio_lifecycle_audio_after_stop
    COMMAND twx_libretro_audio_lifecycle --control audio-after-stop
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_audio_lifecycle_audio_after_stop PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION
      "LIBRETRO_AUDIO_LIFECYCLE_AUDIO_AFTER_STOP_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # The profile-selected stop silence: a PAL load's bounded stop submits exactly
  # one 808-frame all-zero batch and no audio after it.
  add_test(NAME libretro_audio_lifecycle_pal_stop_silence
    COMMAND twx_libretro_audio_lifecycle --control pal-stop-silence
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_audio_lifecycle_pal_stop_silence PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION
      "LIBRETRO_AUDIO_LIFECYCLE_PAL_STOP_SILENCE_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_restore_continuity
    COMMAND twx_libretro_restore_continuity $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_restore_continuity PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_RESTORE_CONTINUITY_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_board_state
    COMMAND twx_libretro_board_state $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_board_state PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_BOARD_STATE_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_board_state_skipped_restore
    COMMAND twx_libretro_board_state $<TARGET_FILE:twx_libretro>
      --control skip-restore)
  set_tests_properties(libretro_board_state_skipped_restore PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_BOARD_STATE_SKIPPED_RESTORE_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_savestate
    COMMAND twx_libretro_savestate $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_savestate PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_SAVESTATE_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_savestate_refusal
    COMMAND twx_libretro_savestate --control refusal
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_savestate_refusal PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_SAVESTATE_REFUSAL_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # The legacy-extent lanes prove the adapter delegates the extent decision to
  # the core decoder: compatible historical extents restore and re-save in the
  # current format, while truncated or extended records are refused unchanged.
  add_test(NAME libretro_savestate_legacy_extents
    COMMAND twx_libretro_savestate --control legacy-extents
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_savestate_legacy_extents PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_SAVESTATE_LEGACY_EXTENTS_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_savestate_legacy_refusal
    COMMAND twx_libretro_savestate --control legacy-refusal
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_savestate_legacy_refusal PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_SAVESTATE_LEGACY_REFUSAL_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_savestate_context
    COMMAND twx_libretro_savestate --control context
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_savestate_context PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_SAVESTATE_CONTEXT_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_savestate_preservation
    COMMAND twx_libretro_savestate --control preservation
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_savestate_preservation PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_SAVESTATE_PRESERVATION_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # The PCM vacuity control shares the preservation lane's capture and
  # predicate, proves the unperturbed pair is accepted, and proves a one-sample
  # perturbation of the expected batch is rejected.
  add_test(NAME libretro_savestate_pcm_control
    COMMAND twx_libretro_savestate --control pcm-vacuous
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_savestate_pcm_control PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_SAVESTATE_PCM_CONTROL_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # The run-ahead lanes prove the RetroArch single-instance model at depths 1-3:
  # a real call after N speculative calls and a restore publishes the same
  # frame, audio and state as an uninterrupted reference call, and a second
  # rollback reproduces the first result.
  add_test(NAME libretro_runahead_depth1
    COMMAND twx_libretro_runahead --depth 1 $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_runahead_depth1 PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_RUNAHEAD_DEPTH1_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_runahead_depth2
    COMMAND twx_libretro_runahead --depth 2 $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_runahead_depth2 PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_RUNAHEAD_DEPTH2_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_runahead_depth3
    COMMAND twx_libretro_runahead --depth 3 $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_runahead_depth3 PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_RUNAHEAD_DEPTH3_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # The omitted-load control skips the restore after the speculative frame, so
  # the real call runs from the post-speculative state. The wrong frame and
  # 692-byte state must differ from the reference, and the correct depth-1
  # model at the same call must still match.
  add_test(NAME libretro_runahead_omitted_load
    COMMAND twx_libretro_runahead --control omitted-load
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_runahead_omitted_load PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_RUNAHEAD_OMITTED_LOAD_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # The stale-load control restores the previous call's snapshot for the
  # current real call; the wrong frame and state must differ, and the correct
  # current-snapshot model must match.
  add_test(NAME libretro_runahead_stale_load
    COMMAND twx_libretro_runahead --control stale-load
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_runahead_stale_load PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_RUNAHEAD_STALE_LOAD_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # The late-input control applies the previous call's released snapshot to the
  # press call; the wrong frame and state must differ, and the on-time model
  # must match.
  add_test(NAME libretro_runahead_late_input
    COMMAND twx_libretro_runahead --control late-input
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_runahead_late_input PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_RUNAHEAD_LATE_INPUT_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # The leaked-audio control carries the anchor call's PCM into the next
  # publishing batch; the batch count must differ, and the discarded model must
  # match.
  add_test(NAME libretro_runahead_leaked_audio
    COMMAND twx_libretro_runahead --control leaked-audio
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_runahead_leaked_audio PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_RUNAHEAD_LEAKED_AUDIO_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_input_contract
    COMMAND twx_libretro_input_contract $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_input_contract PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_INPUT_CONTRACT_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # The latency lane proves the authored latency-probe guest samples the
  # switches on the raster line after the VSYNC fall, inside the call that
  # publishes the frame the sample paints, and measures the first-guest-read and
  # first-changed-frame clocks.
  add_test(NAME libretro_latency
    COMMAND twx_libretro_latency $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_latency PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_LATENCY_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # The neutral control proves the same-call change is caused by the press: with
  # no scripted control the sampled byte and the published code never change.
  add_test(NAME libretro_latency_neutral
    COMMAND twx_libretro_latency --control neutral
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_latency_neutral PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_LATENCY_NEUTRAL_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # The one-frame-late control delays the press by one call: the first changed
  # frame must move to C+1, so the lane is sensitive to a one-call delay.
  add_test(NAME libretro_latency_one_frame_late
    COMMAND twx_libretro_latency --control one-frame-late
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_latency_one_frame_late PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_LATENCY_ONE_FRAME_LATE_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # Named negative controls for the input contract. Each drives the same module
  # through a plausible wrong model and fails closed only when the wrong model
  # matches; the shared FAIL_REGULAR_EXPRESSION is never weakened.
  add_test(NAME libretro_input_contract_swapped_reset_select
    COMMAND twx_libretro_input_contract --control swapped-reset-select
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_input_contract_swapped_reset_select PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION
      "LIBRETRO_INPUT_CONTRACT_SWAPPED_RESET_SELECT_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_input_contract_extra_descriptor
    COMMAND twx_libretro_input_contract --control extra-descriptor
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_input_contract_extra_descriptor PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_INPUT_CONTRACT_EXTRA_DESCRIPTOR_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_input_contract_missing_descriptor
    COMMAND twx_libretro_input_contract --control missing-descriptor
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_input_contract_missing_descriptor PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_INPUT_CONTRACT_MISSING_DESCRIPTOR_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_input_contract_polled_twice
    COMMAND twx_libretro_input_contract --control polled-twice
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_input_contract_polled_twice PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_INPUT_CONTRACT_POLLED_TWICE_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_input_contract_mid_frame_change
    COMMAND twx_libretro_input_contract --control mid-frame-change
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_input_contract_mid_frame_change PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_INPUT_CONTRACT_MID_FRAME_CHANGE_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_input_contract_missing_callbacks
    COMMAND twx_libretro_input_contract --control missing-callbacks
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_input_contract_missing_callbacks PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_INPUT_CONTRACT_MISSING_CALLBACKS_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_input_contract_none_device
    COMMAND twx_libretro_input_contract --control none-device
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_input_contract_none_device PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_INPUT_CONTRACT_NONE_DEVICE_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  # START is a guest console switch and retro_reset is the native hard reset.
  # The control rejects the plausible wrong adapter that resets on START.
  add_test(NAME libretro_input_reset
    COMMAND twx_libretro_input_reset $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_input_reset PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_INPUT_RESET_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_input_reset_start_reboots
    COMMAND twx_libretro_input_reset --control start-reboots
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_input_reset_start_reboots PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_INPUT_RESET_START_REBOOTS_PASS"
    FAIL_REGULAR_EXPRESSION
      "LIBRETRO_HARNESS_MISMATCH|CALLBACK_AFTER_UNLOAD|HARNESS_FAILURE")

  add_test(NAME libretro_dlopen_lifecycle
    COMMAND twx_libretro_dlopen_lifecycle $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_dlopen_lifecycle PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_DLOPEN_LIFECYCLE_PASS"
    FAIL_REGULAR_EXPRESSION
      "CALLBACK_AFTER_UNLOAD|LIBRETRO_HARNESS_MISMATCH|LIBRETRO_DLOPEN_LIFECYCLE_MISMATCH")

  add_test(NAME libretro_dlopen_lifecycle_wrong_expectation
    COMMAND twx_libretro_dlopen_lifecycle --wrong-expectation
            $<TARGET_FILE:twx_libretro>)
  set_tests_properties(libretro_dlopen_lifecycle_wrong_expectation PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_DLOPEN_LIFECYCLE_ORACLE_MISMATCH")

  # Release artifact contract and its named negative controls. The single
  # source of truth for the 25 exported names is tests/libretro/expected-exports.txt.
  add_test(NAME libretro_api_contract
    COMMAND sh "${PROJECT_SOURCE_DIR}/tests/libretro/artifact_contract.sh"
            $<TARGET_FILE:twx_libretro>
            "${PROJECT_SOURCE_DIR}/tests/libretro/expected-exports.txt")
  set_tests_properties(libretro_api_contract PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_API_CONTRACT_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_ARTIFACT_FAIL|HARNESS_FAILURE")

  foreach(CONTROL IN ITEMS
      missing_export
      extra_export
      forbidden_needed
      forbidden_dynamic_entry
      wrong_class
      wrong_machine
      glibc_too_new)
    string(TOUPPER "${CONTROL}" CONTROL_UPPER)
    add_test(NAME libretro_api_contract_${CONTROL}
      COMMAND sh "${PROJECT_SOURCE_DIR}/tests/libretro/artifact_contract.sh"
              $<TARGET_FILE:twx_libretro>
              "${PROJECT_SOURCE_DIR}/tests/libretro/expected-exports.txt"
              --control "${CONTROL}")
    set_tests_properties(libretro_api_contract_${CONTROL} PROPERTIES
      TIMEOUT 60
      PASS_REGULAR_EXPRESSION
        "LIBRETRO_ARTIFACT_CONTROL_${CONTROL_UPPER}_PASS"
      FAIL_REGULAR_EXPRESSION "HARNESS_FAILURE")
  endforeach()

  # Core metadata contract. The shipped .info is parsed strictly and its
  # adapter-fixed values are compared against the live module through the
  # lifecycle harness's --abi-values mode, so the file cannot drift from the
  # adapter. The named negative controls follow below.
  add_test(NAME libretro_core_info_contract
    COMMAND sh "${PROJECT_SOURCE_DIR}/tests/libretro/core_info_contract.sh"
            "${PROJECT_SOURCE_DIR}/hosts/libretro/twx_libretro.info"
            --core-name $<TARGET_FILE:twx_libretro>
            --abi $<TARGET_FILE:twx_libretro_dlopen_lifecycle>)
  set_tests_properties(libretro_core_info_contract PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_INFO_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_INFO_FAIL|HARNESS_FAILURE")

  foreach(CONTROL IN ITEMS
      wrong_basename
      missing_field
      wrong_license
      wrong_core_options_version
      wrong_savestate
      missing_savestate_features
      wrong_savestate_features
      duplicate_key
      unquoted_value
      adapter_drift)
    string(TOUPPER "${CONTROL}" CONTROL_UPPER)
    add_test(NAME libretro_core_info_contract_${CONTROL}
      COMMAND sh "${PROJECT_SOURCE_DIR}/tests/libretro/core_info_contract.sh"
              "${PROJECT_SOURCE_DIR}/hosts/libretro/twx_libretro.info"
              --core-name $<TARGET_FILE:twx_libretro>
              --abi $<TARGET_FILE:twx_libretro_dlopen_lifecycle>
              --control "${CONTROL}")
    set_tests_properties(libretro_core_info_contract_${CONTROL} PROPERTIES
      TIMEOUT 60
      PASS_REGULAR_EXPRESSION
        "LIBRETRO_INFO_CONTROL_${CONTROL_UPPER}_PASS"
      FAIL_REGULAR_EXPRESSION "HARNESS_FAILURE")
  endforeach()

  # Deck repro triage record contract. The lane parses the record, asserts the
  # required sections, evidence classes, section-scoped mapper tokens and the
  # per-title extent and refusal claims, and cross-checks the exact board-to-
  # extent rows, the five explicit mapper strings and the adapter's refusal
  # format so the record cannot drift from the adapter and core. It also asserts
  # the section-scoped measured pacing literals against the harness and
  # av_info. The seven named controls mutate a temporary copy and must fail only
  # their own diagnostic.
  add_test(NAME libretro_triage_contract
    COMMAND sh "${PROJECT_SOURCE_DIR}/tests/libretro/triage_contract.sh"
            "${PROJECT_SOURCE_DIR}/docs/deck-repro-triage.md"
            --mapper "${PROJECT_SOURCE_DIR}/hosts/libretro/mapper.c"
            --cartridge "${PROJECT_SOURCE_DIR}/src/cartridge_4k.c"
            --audio-frame "${PROJECT_SOURCE_DIR}/tests/libretro/audio_frame.c"
            --av-info "${PROJECT_SOURCE_DIR}/hosts/libretro/libretro.c"
            --tia "${PROJECT_SOURCE_DIR}/src/tia.c"
            --video-h "${PROJECT_SOURCE_DIR}/hosts/libretro/video.h")
  set_tests_properties(libretro_triage_contract PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_TRIAGE_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_TRIAGE_FAIL|HARNESS_FAILURE")

  foreach(CONTROL IN ITEMS
      missing_field
      private_path
      content_byte
      wrong_mapper
      missing_evidence_class
      missing_citation
      stale_pacing)
    string(TOUPPER "${CONTROL}" CONTROL_UPPER)
    add_test(NAME libretro_triage_contract_${CONTROL}
      COMMAND sh "${PROJECT_SOURCE_DIR}/tests/libretro/triage_contract.sh"
              "${PROJECT_SOURCE_DIR}/docs/deck-repro-triage.md"
              --mapper "${PROJECT_SOURCE_DIR}/hosts/libretro/mapper.c"
              --cartridge "${PROJECT_SOURCE_DIR}/src/cartridge_4k.c"
              --audio-frame "${PROJECT_SOURCE_DIR}/tests/libretro/audio_frame.c"
              --av-info "${PROJECT_SOURCE_DIR}/hosts/libretro/libretro.c"
              --tia "${PROJECT_SOURCE_DIR}/src/tia.c"
              --video-h "${PROJECT_SOURCE_DIR}/hosts/libretro/video.h"
              --control "${CONTROL}")
    set_tests_properties(libretro_triage_contract_${CONTROL} PROPERTIES
      TIMEOUT 60
      PASS_REGULAR_EXPRESSION
        "LIBRETRO_TRIAGE_CONTROL_${CONTROL_UPPER}_PASS"
      FAIL_REGULAR_EXPRESSION "LIBRETRO_TRIAGE_FAIL|HARNESS_FAILURE")
  endforeach()

  # Release packaging contract. Two identical packaging runs must produce
  # byte-identical archives; the member set is exact; both checksum levels
  # verify; and the extracted .so and .info are re-run through the existing
  # artifact and core-info contracts. The lane is release-only: the sanitized
  # module necessarily needs libasan and libubsan, so the sanitized lane
  # excludes this family.
  # Exercise the same preview identifier in the positive and control cases.
  set(TWX_PACKAGING_VERSION v0.13.0-preview.4)
  add_test(NAME libretro_packaging_contract
    COMMAND sh "${PROJECT_SOURCE_DIR}/tests/libretro/packaging_contract.sh"
            --packager "${PROJECT_SOURCE_DIR}/scripts/package-libretro.sh"
            --core $<TARGET_FILE:twx_libretro>
            --info "${PROJECT_SOURCE_DIR}/hosts/libretro/twx_libretro.info"
            --artifact-contract
              "${PROJECT_SOURCE_DIR}/tests/libretro/artifact_contract.sh"
            --info-contract
              "${PROJECT_SOURCE_DIR}/tests/libretro/core_info_contract.sh"
            --exports
              "${PROJECT_SOURCE_DIR}/tests/libretro/expected-exports.txt"
            --abi $<TARGET_FILE:twx_libretro_dlopen_lifecycle>
            --license "${PROJECT_SOURCE_DIR}/LICENSE"
            --notice "${PROJECT_SOURCE_DIR}/NOTICE"
            --version ${TWX_PACKAGING_VERSION})
  set_tests_properties(libretro_packaging_contract PROPERTIES
    TIMEOUT 120
    PASS_REGULAR_EXPRESSION "LIBRETRO_PACKAGING_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_PACKAGING_FAIL|HARNESS_FAILURE")

  # Named packaging controls. Each passes only for its own diagnostic or its
  # own measured assertion; the changed-epoch case proves the epoch is used,
  # and the tampered/extra cases prove the checksum and member-set checks are
  # non-vacuous.
  foreach(CONTROL IN ITEMS
      missing_version
      missing_commit
      bad_epoch
      bad_commit
      bad_version
      changed_epoch
      tampered_member
      extra_member)
    string(TOUPPER "${CONTROL}" CONTROL_UPPER)
    add_test(NAME libretro_packaging_contract_${CONTROL}
      COMMAND sh "${PROJECT_SOURCE_DIR}/tests/libretro/packaging_contract.sh"
              --packager "${PROJECT_SOURCE_DIR}/scripts/package-libretro.sh"
              --core $<TARGET_FILE:twx_libretro>
              --info "${PROJECT_SOURCE_DIR}/hosts/libretro/twx_libretro.info"
              --artifact-contract
                "${PROJECT_SOURCE_DIR}/tests/libretro/artifact_contract.sh"
              --info-contract
                "${PROJECT_SOURCE_DIR}/tests/libretro/core_info_contract.sh"
              --exports
                "${PROJECT_SOURCE_DIR}/tests/libretro/expected-exports.txt"
              --abi $<TARGET_FILE:twx_libretro_dlopen_lifecycle>
              --license "${PROJECT_SOURCE_DIR}/LICENSE"
              --notice "${PROJECT_SOURCE_DIR}/NOTICE"
              --version ${TWX_PACKAGING_VERSION}
              --control "${CONTROL}")
    set_tests_properties(libretro_packaging_contract_${CONTROL} PROPERTIES
      TIMEOUT 120
      PASS_REGULAR_EXPRESSION
        "LIBRETRO_PACKAGING_CONTROL_${CONTROL_UPPER}_PASS"
      FAIL_REGULAR_EXPRESSION "HARNESS_FAILURE")
  endforeach()

  # Release workflow structure. The lane parses the tracked workflow text and
  # asserts five jobs, one publisher, a tag guard and a tag-keyed concurrency
  # group; both build jobs only upload artifacts and the libretro job builds,
  # contracts, packages from the tagged commit and re-verifies the extracted
  # archive. It needs no build artifact, so it runs in both lane modes.
  add_test(NAME libretro_release_workflow
    COMMAND sh "${PROJECT_SOURCE_DIR}/tests/libretro/release_workflow_contract.sh"
            "${PROJECT_SOURCE_DIR}/.github/workflows/release-linux.yml")
  set_tests_properties(libretro_release_workflow PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "LIBRETRO_RELEASE_WORKFLOW_PASS"
    FAIL_REGULAR_EXPRESSION "LIBRETRO_RELEASE_WORKFLOW_FAIL|HARNESS_FAILURE")

  # Named release-workflow controls. Each mutates a copy of the real workflow
  # and passes only when the structural check rejects it with the named
  # diagnostic; the shared FAIL_REGULAR_EXPRESSION is never weakened.
  foreach(CONTROL IN ITEMS
      two_publishers
      missing_needs
      missing_tag_guard
      missing_concurrency
      missing_file_tool
      missing_package_step
      release_only_libretro
      missing_sanitized_canonical
      missing_checksum_verification
      checksum_after_publish)
    string(TOUPPER "${CONTROL}" CONTROL_UPPER)
    add_test(NAME libretro_release_workflow_${CONTROL}
      COMMAND sh "${PROJECT_SOURCE_DIR}/tests/libretro/release_workflow_contract.sh"
              "${PROJECT_SOURCE_DIR}/.github/workflows/release-linux.yml"
              --control "${CONTROL}")
    set_tests_properties(libretro_release_workflow_${CONTROL} PROPERTIES
      TIMEOUT 60
      PASS_REGULAR_EXPRESSION
        "LIBRETRO_RELEASE_WORKFLOW_CONTROL_${CONTROL_UPPER}_PASS"
      FAIL_REGULAR_EXPRESSION "HARNESS_FAILURE")
  endforeach()

  # Fail-closed Linux-only lane inventory. The loader reads the real CTest
  # listing, so every required lane must be registered exactly once and neither
  # disabled, skipped nor inverted. DEPENDS orders it after the lanes it
  # inspects; the loader also subtracts the declared platform-independent
  # exclusion list (the include-guard lanes and this lane itself).
  add_test(NAME libretro_inventory
    COMMAND ${CMAKE_COMMAND}
      -DTWX_INVENTORY_BUILD_DIR=${CMAKE_BINARY_DIR}
      -DTWX_REQUIRED_TESTS_FILE=${PROJECT_SOURCE_DIR}/tests/required-tests.cmake
      -DTWX_CTEST_EXECUTABLE=${CMAKE_CTEST_COMMAND}
      -P ${PROJECT_SOURCE_DIR}/tests/libretro/verify_libretro_inventory.cmake)
  set_tests_properties(libretro_inventory PROPERTIES
    TIMEOUT 30
    DEPENDS "libretro_api_contract;libretro_dlopen_lifecycle;libretro_mapper_options;libretro_palette_option;libretro_palette_option_pal_value;libretro_palette_option_machine_changed;libretro_include_guard;libretro_audio_frame;libretro_audio_parity;libretro_audio_parity_wrong_sample;libretro_audio_parity_pal;libretro_audio_parity_pal_wrong_sample;libretro_audio_lifecycle;libretro_audio_lifecycle_null_callback;libretro_restore_continuity;libretro_board_state;libretro_board_state_skipped_restore;libretro_savestate;libretro_savestate_refusal;libretro_savestate_legacy_extents;libretro_savestate_legacy_refusal;libretro_savestate_context;libretro_savestate_preservation;libretro_savestate_pcm_control;libretro_runahead_depth1;libretro_runahead_depth2;libretro_runahead_depth3;libretro_runahead_omitted_load;libretro_runahead_stale_load;libretro_runahead_late_input;libretro_runahead_leaked_audio;libretro_input_contract;libretro_input_contract_swapped_reset_select;libretro_input_contract_extra_descriptor;libretro_input_contract_missing_descriptor;libretro_input_contract_polled_twice;libretro_input_contract_mid_frame_change;libretro_input_contract_missing_callbacks;libretro_input_contract_none_device;libretro_input_reset;libretro_input_reset_start_reboots;libretro_latency;libretro_latency_neutral;libretro_latency_one_frame_late;libretro_beacon_f6_route;libretro_beacon_f4_route;libretro_beacon_wrong_mapper_f6;libretro_beacon_wrong_mapper_f4;libretro_beacon_missing_image;libretro_beacon_bad_input_mapping_f6;libretro_beacon_bad_input_mapping_f4;libretro_core_info_contract;libretro_core_info_contract_wrong_basename;libretro_core_info_contract_missing_field;libretro_core_info_contract_wrong_license;libretro_core_info_contract_wrong_core_options_version;libretro_core_info_contract_wrong_savestate;libretro_core_info_contract_missing_savestate_features;libretro_core_info_contract_wrong_savestate_features;libretro_core_info_contract_duplicate_key;libretro_core_info_contract_unquoted_value;libretro_core_info_contract_adapter_drift;libretro_packaging_contract;libretro_packaging_contract_missing_version;libretro_packaging_contract_missing_commit;libretro_packaging_contract_bad_epoch;libretro_packaging_contract_bad_commit;libretro_packaging_contract_bad_version;libretro_packaging_contract_changed_epoch;libretro_packaging_contract_tampered_member;libretro_packaging_contract_extra_member;libretro_release_workflow;libretro_release_workflow_two_publishers;libretro_release_workflow_missing_needs;libretro_release_workflow_missing_tag_guard;libretro_release_workflow_missing_concurrency;libretro_release_workflow_missing_file_tool;libretro_release_workflow_missing_package_step;libretro_triage_contract;libretro_triage_contract_missing_field;libretro_triage_contract_private_path;libretro_triage_contract_wrong_mapper;libretro_triage_contract_missing_evidence_class;libretro_triage_contract_missing_citation;libretro_triage_contract_stale_pacing;libretro_title_control_12;libretro_triage_contract_content_byte;libretro_release_workflow_release_only_libretro;libretro_release_workflow_missing_sanitized_canonical;libretro_release_workflow_missing_checksum_verification;libretro_release_workflow_checksum_after_publish;libretro_region_option;libretro_audio_lifecycle_pal_stop_silence"
    PASS_REGULAR_EXPRESSION "LIBRETRO_INVENTORY_PASS"
    FAIL_REGULAR_EXPRESSION "INVENTORY_LIBRETRO_")
endif()
