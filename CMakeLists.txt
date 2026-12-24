cmake_minimum_required(VERSION 3.21)
project(twentysixhundo VERSION 0.3.0 LANGUAGES C)

include(CTest)
include(CMakePackageConfigHelpers)

option(TWX_ENABLE_SANITIZERS
  "Build the core and test executables with AddressSanitizer and UBSan"
  OFF
)
option(TWX_ENABLE_PC_TRACE
  "Build the core PC ring bus trace into the production library"
  OFF
)
option(TWX_ENABLE_IO_COUNTERS
  "Build the opt-in unmodelled-I/O counter into the test cores"
  OFF
)
option(TWX_BUILD_TITLE_REPLAY_HARNESS
  "Build the out-of-band private title replay harness"
  OFF
)
set(TWX_SANITIZER_COMPILE_OPTIONS "")
set(TWX_SANITIZER_LINK_OPTIONS "")
if(TWX_ENABLE_SANITIZERS)
  if(NOT CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    message(FATAL_ERROR
      "TWX_ENABLE_SANITIZERS=ON is unsupported with C compiler "
      "${CMAKE_C_COMPILER_ID}; use a GNU or Clang-family compiler")
  endif()
  include(CheckCCompilerFlag)
  set(CMAKE_REQUIRED_LINK_OPTIONS -fsanitize=address,undefined)
  check_c_compiler_flag("-fsanitize=address,undefined"
    TWX_HAS_ADDRESS_AND_UNDEFINED_SANITIZERS)
  unset(CMAKE_REQUIRED_LINK_OPTIONS)
  if(NOT TWX_HAS_ADDRESS_AND_UNDEFINED_SANITIZERS)
    message(FATAL_ERROR
      "TWX_ENABLE_SANITIZERS=ON is unsupported because ${CMAKE_C_COMPILER_ID} "
      "cannot compile and link with -fsanitize=address,undefined")
  endif()
  set(TWX_SANITIZER_COMPILE_OPTIONS
    -fsanitize=address,undefined
    -fno-omit-frame-pointer
  )
  set(TWX_SANITIZER_LINK_OPTIONS -fsanitize=address,undefined)
endif()

set(TWX_CORE_SOURCES
  src/twx_api.c
  src/sha256.c
  src/cartridge_4k.c
  src/machine.c
  src/cpu6507.c
  src/bus.c
  src/tia.c
  src/riot.c
  src/audio_output.c
  src/snapshot.c
  src/diagnostics.c
  src/profile.c
)

add_library(twentysixhundo STATIC ${TWX_CORE_SOURCES})
add_library(twentysixhundo::core ALIAS twentysixhundo)
set_target_properties(twentysixhundo PROPERTIES
  EXPORT_NAME core
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
  POSITION_INDEPENDENT_CODE YES
)
target_include_directories(twentysixhundo PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)
if(TWX_ENABLE_SANITIZERS)
  target_compile_options(twentysixhundo PRIVATE
    ${TWX_SANITIZER_COMPILE_OPTIONS})
endif()
if(TWX_ENABLE_PC_TRACE)
  target_compile_definitions(twentysixhundo PRIVATE TWX_ENABLE_PC_TRACE=1)
endif()

if(BUILD_TESTING)
  add_library(twx_test_core STATIC ${TWX_CORE_SOURCES})
  target_include_directories(twx_test_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
  )
  target_compile_definitions(twx_test_core PRIVATE TWX_TEST_TRACE=1)
  if(TWX_ENABLE_IO_COUNTERS)
    target_compile_definitions(twx_test_core PRIVATE
      TWX_ENABLE_IO_COUNTERS=1)
  endif()
  if(TWX_ENABLE_SANITIZERS)
    target_compile_options(twx_test_core PRIVATE
      ${TWX_SANITIZER_COMPILE_OPTIONS})
  endif()
  set_target_properties(twx_test_core PROPERTIES
    C_STANDARD 17
    C_STANDARD_REQUIRED YES
    C_EXTENSIONS NO
  )

  # Phase 41 opt-in PC ring trace. A separate library so the shared
  # twx_test_core keeps its TWX_TEST_TRACE definitions byte-for-byte and the
  # ring never enters the linear test trace.
  add_library(twx_title_core STATIC ${TWX_CORE_SOURCES})
  target_include_directories(twx_title_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
  )
  target_compile_definitions(twx_title_core PRIVATE TWX_ENABLE_PC_TRACE=1)
  if(TWX_ENABLE_IO_COUNTERS)
    target_compile_definitions(twx_title_core PRIVATE
      TWX_ENABLE_IO_COUNTERS=1)
  endif()
  if(TWX_ENABLE_SANITIZERS)
    target_compile_options(twx_title_core PRIVATE
      ${TWX_SANITIZER_COMPILE_OPTIONS})
  endif()
  set_target_properties(twx_title_core PROPERTIES
    C_STANDARD 17
    C_STANDARD_REQUIRED YES
    C_EXTENSIONS NO
  )

  # Phase 43 EFF-01: the object-level determinism lint inspects built core
  # objects. This archive is deliberately uninstrumented: no TWX_TEST_TRACE, no
  # TWX_ENABLE_PC_TRACE and no sanitizer compile options. In regular mode it is
  # symbol-equivalent to the shipped archive (same TWX_CORE_SOURCES, same
  # Release flags); in the ASan+UBSan qualification run it stays clean, so the
  # same lane is meaningful in both modes. It is the only archive the lint
  # inspects; hosts legitimately call host services and are out of scope.
  if(UNIX)
    add_library(twx_determinism_core STATIC ${TWX_CORE_SOURCES})
    target_include_directories(twx_determinism_core PUBLIC
      ${CMAKE_CURRENT_SOURCE_DIR}/include
      ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
    set_target_properties(twx_determinism_core PROPERTIES
      C_STANDARD 17
      C_STANDARD_REQUIRED YES
      C_EXTENSIONS NO
    )
  endif()

  # Phase 54 INST-01: the counter-positive core always defines
  # TWX_ENABLE_IO_COUNTERS, independent of the product option. The positive
  # lane links this archive so its counting assertions hold under both
  # -DTWX_ENABLE_IO_COUNTERS=ON and OFF; the option still selects the counters
  # in the shared test cores, but the required lane no longer depends on it.
  add_library(twx_counter_on_core STATIC ${TWX_CORE_SOURCES})
  target_include_directories(twx_counter_on_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
  )
  target_compile_definitions(twx_counter_on_core PRIVATE
    TWX_TEST_TRACE=1
    TWX_ENABLE_IO_COUNTERS=1
  )
  if(TWX_ENABLE_SANITIZERS)
    target_compile_options(twx_counter_on_core PRIVATE
      ${TWX_SANITIZER_COMPILE_OPTIONS})
  endif()
  set_target_properties(twx_counter_on_core PROPERTIES
    C_STANDARD 17
    C_STANDARD_REQUIRED YES
    C_EXTENSIONS NO
  )

  # Phase 54 INST-01: the option-off counter core. It mirrors the test core's
  # TWX_TEST_TRACE so the counter query resolves, but never defines
  # TWX_ENABLE_IO_COUNTERS, so the option-off lane proves the counters report
  # zero. It follows the twx_determinism_core second-archive pattern and stays
  # platform independent because the lane runs on both hosts.
  add_library(twx_counter_off_core STATIC ${TWX_CORE_SOURCES})
  target_include_directories(twx_counter_off_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
  )
  target_compile_definitions(twx_counter_off_core PRIVATE TWX_TEST_TRACE=1)
  if(TWX_ENABLE_SANITIZERS)
    target_compile_options(twx_counter_off_core PRIVATE
      ${TWX_SANITIZER_COMPILE_OPTIONS})
  endif()
  set_target_properties(twx_counter_off_core PROPERTIES
    C_STANDARD 17
    C_STANDARD_REQUIRED YES
    C_EXTENSIONS NO
  )

  add_executable(diagnostic_recipe tests/fixtures/diagnostic_recipe.c)
  set_target_properties(diagnostic_recipe PROPERTIES
    C_STANDARD 17
    C_STANDARD_REQUIRED YES
    C_EXTENSIONS NO
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${CMAKE_BINARY_DIR}/bin"
    RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${CMAKE_BINARY_DIR}/bin"
  )
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    add_subdirectory(tests)
  endif()
endif()

option(TWX_BUILD_LIBRETRO
  "Build the libretro core twx_libretro.so"
  OFF
)
if(TWX_BUILD_LIBRETRO)
  if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR
      "TWX_BUILD_LIBRETRO requires a Linux target; the libretro lane is "
      "Linux x86_64 only")
  endif()
  if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "TWX_BUILD_LIBRETRO requires a 64-bit target")
  endif()
  if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
    message(FATAL_ERROR
      "TWX_BUILD_LIBRETRO requires x86_64; got ${CMAKE_SYSTEM_PROCESSOR}")
  endif()
  add_subdirectory(hosts/libretro)
endif()

install(TARGETS twentysixhundo
  EXPORT twentysixhundoTargets
  ARCHIVE DESTINATION lib
  INCLUDES DESTINATION include
)
install(DIRECTORY include/ DESTINATION include)
install(EXPORT twentysixhundoTargets
  FILE twentysixhundoTargets.cmake
  NAMESPACE twentysixhundo::
  DESTINATION lib/cmake/twentysixhundo
)

configure_package_config_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/twentysixhundoConfig.cmake.in"
  "${CMAKE_CURRENT_BINARY_DIR}/twentysixhundoConfig.cmake"
  INSTALL_DESTINATION lib/cmake/twentysixhundo
)
write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/twentysixhundoConfigVersion.cmake"
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY ExactVersion
)
install(FILES
  "${CMAKE_CURRENT_BINARY_DIR}/twentysixhundoConfig.cmake"
  "${CMAKE_CURRENT_BINARY_DIR}/twentysixhundoConfigVersion.cmake"
  DESTINATION lib/cmake/twentysixhundo
)
