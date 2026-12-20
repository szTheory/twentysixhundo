# Phase 41 out-of-band private title replay driver.
#
# This target is never registered with add_test: CI has no private fixture
# directory, so it must stay out of the fail-closed CTest inventory. It is
# produced only when TWX_BUILD_TITLE_REPLAY_HARNESS is ON.

add_executable(twx_title_replay
  replay_run.c
  replay_manifest.c
  replay_capture.c
  sweep_capture.c
  sweep_classify.c
  ../../hosts/sdl3/presentation.c
)
set_target_properties(twx_title_replay PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
# hosts/libretro supplies video.h (and the libretro.h it includes) for the
# adapter's chunk constants; hosts/sdl3 supplies the real presentation source.
target_include_directories(twx_title_replay PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/hosts/libretro"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/src"
  "${PROJECT_SOURCE_DIR}/include"
)
# The harness reads the PC ring record and accessors, so it needs the same
# opt-in definition the core library is built with. twx_title_core's own
# definition is PRIVATE and does not propagate.
target_compile_definitions(twx_title_replay PRIVATE
  TWX_ENABLE_PC_TRACE=1
)
target_link_libraries(twx_title_replay PRIVATE twx_title_core)
twx_enable_test_sanitizers(twx_title_replay)

# Phase 45 edge coverage: the same driver with a deliberately small receipt
# bound so the overflow/cleanup branch is reachable. This target is never a
# CTest lane and never changes the production 65536-byte bound; the verify
# driver builds it only for the overflow proof.
add_executable(twx_title_replay_overflow
  replay_run.c
  replay_manifest.c
  replay_capture.c
  sweep_capture.c
  sweep_classify.c
  ../../hosts/sdl3/presentation.c
)
set_target_properties(twx_title_replay_overflow PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(twx_title_replay_overflow PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/hosts/libretro"
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/src"
  "${PROJECT_SOURCE_DIR}/include"
)
target_compile_definitions(twx_title_replay_overflow PRIVATE
  TWX_ENABLE_PC_TRACE=1
  TWX_TITLE_RECEIPT_CAPACITY=512
)
target_link_libraries(twx_title_replay_overflow PRIVATE twx_title_core)
twx_enable_test_sanitizers(twx_title_replay_overflow)
