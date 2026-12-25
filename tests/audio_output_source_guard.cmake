cmake_minimum_required(VERSION 3.21)

# T-39-03: the core output stage must stay integer-only and host-free. This
# guard is intentionally textual: it refuses a math or host header, a float or
# double token, and any include other than the internal seam and <string.h>.
if(NOT DEFINED TWX_AUDIO_OUTPUT_SOURCE OR
   NOT EXISTS "${TWX_AUDIO_OUTPUT_SOURCE}")
  message(FATAL_ERROR
    "AUDIO_OUTPUT_SOURCE_GUARD_FAIL: source path is absent")
endif()

file(READ "${TWX_AUDIO_OUTPUT_SOURCE}" source)

if(source MATCHES "#[ \t]*include[ \t]*<math\\.h>")
  message(FATAL_ERROR
    "AUDIO_OUTPUT_SOURCE_GUARD_FAIL: <math.h> is forbidden in the core stage")
endif()
if(source MATCHES
   "#[ \t]*include[ \t]*<(stdio|stdlib|time|unistd|signal|pthread|sys/|SDL)")
  message(FATAL_ERROR
    "AUDIO_OUTPUT_SOURCE_GUARD_FAIL: a host header is forbidden in the core stage")
endif()
if(source MATCHES "(^|[^A-Za-z0-9_])(float|double)([^A-Za-z0-9_]|$)")
  message(FATAL_ERROR
    "AUDIO_OUTPUT_SOURCE_GUARD_FAIL: floating point is forbidden in the core stage")
endif()

string(REGEX MATCHALL "#[ \t]*include[ \t]*[<\"][^>\"]+[>\"]" includes
  "${source}")
foreach(include IN LISTS includes)
  string(REGEX REPLACE "#[ \t]*include[ \t]*[<\"]" "" include "${include}")
  string(REGEX REPLACE "[>\"]$" "" include "${include}")
  if(NOT include STREQUAL "internal/twx_internal.h" AND
     NOT include STREQUAL "string.h")
    message(FATAL_ERROR
      "AUDIO_OUTPUT_SOURCE_GUARD_FAIL: unexpected include ${include}")
  endif()
endforeach()

# Rebuild each configured control target using the parent generator and toolchain.
# The baseline must succeed, while each mutant must fail at its own assertion.
foreach(region baseline NTSC PAL)
  file(TOUCH "${TWX_AUDIO_CONTROL_ROOT}/${region}/libretro/audio.c")
  set(command "${CMAKE_COMMAND}" --build "${TWX_BUILD_DIR}"
    --target "audio_timing_control_${region}")
  if(NOT "${TWX_BUILD_CONFIG}" STREQUAL "")
    list(APPEND command --config "${TWX_BUILD_CONFIG}")
  endif()
  execute_process(COMMAND ${command} RESULT_VARIABLE result
    OUTPUT_VARIABLE stdout ERROR_VARIABLE stderr)
  set(log "${stdout}\n${stderr}")
  if(region STREQUAL "baseline")
    if(NOT result EQUAL 0)
      message(FATAL_ERROR "AUDIO_TIMING_GUARD_FAIL: baseline compile failed: ${log}")
    endif()
  elseif(result EQUAL 0 OR NOT log MATCHES "${region} no-sync bound")
    message(FATAL_ERROR "AUDIO_TIMING_GUARD_FAIL: ${region} mutation was not rejected by its assertion: ${log}")
  endif()
endforeach()
message(STATUS "AUDIO_TIMING_BOUND_CONTROLS_PASS")
message(STATUS "AUDIO_OUTPUT_SOURCE_GUARD_PASS")
