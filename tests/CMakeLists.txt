add_executable(fixture_rebuild machine/test_fixture_rebuild.c)
set_target_properties(fixture_rebuild PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_link_libraries(fixture_rebuild PRIVATE twentysixhundo::core)

function(twx_enable_test_sanitizers target_name)
  if(TWX_ENABLE_SANITIZERS)
    target_compile_options(${target_name} PRIVATE
      ${TWX_SANITIZER_COMPILE_OPTIONS})
    target_link_options(${target_name} PRIVATE
      ${TWX_SANITIZER_LINK_OPTIONS})
  endif()
endfunction()
twx_enable_test_sanitizers(fixture_rebuild)

add_executable(fixture_layout_validation
  unit/test_fixture_layout_validation.c
  fixtures/diagnostic_recipe.c
)
set_target_properties(fixture_layout_validation PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(fixture_layout_validation PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
)
target_compile_definitions(fixture_layout_validation PRIVATE
  TWX_FIXTURE_NO_MAIN=1
)
twx_enable_test_sanitizers(fixture_layout_validation)
add_test(NAME fixture_layout_validation COMMAND fixture_layout_validation)
set_tests_properties(fixture_layout_validation PROPERTIES TIMEOUT 10)

add_executable(fseries_fixture_layout
  unit/test_fseries_fixture_layout.c
  fixtures/diagnostic_recipe.c
)
set_target_properties(fseries_fixture_layout PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(fseries_fixture_layout PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
)
target_compile_definitions(fseries_fixture_layout PRIVATE
  TWX_FIXTURE_NO_MAIN=1
)
twx_enable_test_sanitizers(fseries_fixture_layout)
add_test(NAME fseries_fixture_layout COMMAND fseries_fixture_layout)
set_tests_properties(fseries_fixture_layout PROPERTIES TIMEOUT 10)
add_test(NAME fseries_fixture_layout_wrong_expectation
  COMMAND fseries_fixture_layout --wrong-expectation)
set_tests_properties(fseries_fixture_layout_wrong_expectation PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH: fseries layout")

set(TWX_FIXTURE_REBUILD_ROOT
  "${CMAKE_CURRENT_BINARY_DIR}/fixture rebuild $(touch shell-injection-marker)")
file(MAKE_DIRECTORY "${TWX_FIXTURE_REBUILD_ROOT}")
add_test(NAME fixture_rebuild
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_FIXTURE_REBUILD_ROOT=${TWX_FIXTURE_REBUILD_ROOT}"
    "-DTWX_FIXTURE_BUILDER=$<TARGET_FILE:diagnostic_recipe>"
    "-DTWX_FIXTURE_CHECKER=$<TARGET_FILE:fixture_rebuild>"
    "-DTWX_FIXTURE_LAYOUT_TEST=$<TARGET_FILE:fixture_layout_validation>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/fixture_rebuild.cmake"
)
set_tests_properties(fixture_rebuild PROPERTIES
  WORKING_DIRECTORY "${TWX_FIXTURE_REBUILD_ROOT}"
  TIMEOUT 10
)

add_test(NAME game2048_content
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_GAME2048_CONTROL=verify"
    "-DTWX_GAME2048_REPORT=${TWX_GAME2048_REPORT}"
    -P "${PROJECT_SOURCE_DIR}/tests/game2048_content_controls.cmake"
)
set_tests_properties(game2048_content PROPERTIES TIMEOUT 30)

add_test(NAME game2048_replay_static
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
    "-DTWX_GAME2048_ADMISSION_REPORT=${TWX_GAME2048_REPORT}"
    "-DTWX_GAME2048_LISTING=${TWX_GAME2048_LISTING}"
    "-DTWX_DASM_EXECUTABLE=${TWX_GAME2048_TOOL}"
    "-DTWX_DASM_PROVENANCE=${TWX_GAME2048_PROVENANCE}"
    -P "${PROJECT_SOURCE_DIR}/tests/game2048_replay_controls.cmake")
set_tests_properties(game2048_replay_static PROPERTIES TIMEOUT 30)
add_test(NAME game2048_oracle
  COMMAND "${CMAKE_COMMAND}"
    -P "${PROJECT_SOURCE_DIR}/tests/game2048_oracle_check.cmake")
set_tests_properties(game2048_oracle PROPERTIES TIMEOUT 60)

add_test(NAME game2048_scenarios
  COMMAND "${CMAKE_COMMAND}" "-DTWX_SCENARIO_CONTROL_CASE=verify"
    "-DTWX_GAME2048_ROOT=${PROJECT_SOURCE_DIR}"
    "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
    "-DTWX_SCENARIO_REPORT=${TWX_SCENARIO_REPORT}"
    -P "${PROJECT_SOURCE_DIR}/tests/game2048_scenario_controls.cmake")
add_test(NAME game2048_scenario_controls
  COMMAND "${CMAKE_COMMAND}" "-DTWX_GAME2048_ROOT=${PROJECT_SOURCE_DIR}"
    "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
    "-DTWX_SCENARIO_REPORT=${TWX_SCENARIO_REPORT}"
    -P "${PROJECT_SOURCE_DIR}/tests/game2048_scenario_controls.cmake")
set_tests_properties(game2048_scenarios game2048_scenario_controls PROPERTIES TIMEOUT 30)

add_test(NAME game2048_content_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_GAME2048_CONTROL=all"
    "-DTWX_GAME2048_ROOT=${PROJECT_SOURCE_DIR}"
    "-DTWX_GAME2048_TOOL=${TWX_GAME2048_TOOL}"
    "-DTWX_GAME2048_PROVENANCE=${TWX_GAME2048_PROVENANCE}"
    "-DTWX_GAME2048_REFERENCE_IMAGE=${TWX_GAME2048_IMAGE}"
    "-DTWX_GAME2048_REFERENCE_LISTING=${TWX_GAME2048_LISTING}"
    "-DTWX_GAME2048_REFERENCE_SYMBOLS=${TWX_GAME2048_SYMBOLS}"
    "-DTWX_GAME2048_CONTROLS_ROOT=${TWX_GAME2048_CONTROLS_ROOT}"
    -P "${PROJECT_SOURCE_DIR}/tests/game2048_content_controls.cmake"
)
set_tests_properties(game2048_content_controls PROPERTIES TIMEOUT 30)

add_test(NAME f8game_content
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_F8GAME_CONTROL=verify"
    "-DTWX_F8GAME_REPORT=${TWX_F8GAME_REPORT}"
    "-DTWX_F8GAME_ROOT=${PROJECT_SOURCE_DIR}"
    -P "${PROJECT_SOURCE_DIR}/tests/f8game_content_controls.cmake"
)
set_tests_properties(f8game_content PROPERTIES TIMEOUT 30)

add_test(NAME f8game_content_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_F8GAME_CONTROL=all"
    "-DTWX_F8GAME_ROOT=${PROJECT_SOURCE_DIR}"
    "-DTWX_F8GAME_TOOL=${TWX_GAME2048_TOOL}"
    "-DTWX_F8GAME_PROVENANCE=${TWX_GAME2048_PROVENANCE}"
    "-DTWX_F8GAME_REFERENCE_IMAGE=${TWX_F8GAME_IMAGE}"
    "-DTWX_F8GAME_REFERENCE_SYMBOLS=${TWX_F8GAME_SYMBOLS}"
    "-DTWX_F8GAME_CONTROLS_ROOT=${TWX_F8GAME_CONTROLS_ROOT}"
    -P "${PROJECT_SOURCE_DIR}/tests/f8game_content_controls.cmake"
)
set_tests_properties(f8game_content_controls PROPERTIES TIMEOUT 60)

add_test(NAME provision_dasm_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PROVISION_CONTROL=verify"
    "-DTWX_PROVISION_REPORT=${TWX_DASM_PROVISION_REPORT}"
    -P "${PROJECT_SOURCE_DIR}/tests/provision_dasm_controls.cmake"
)
set_tests_properties(provision_dasm_controls PROPERTIES TIMEOUT 10)

add_executable(cpu_bus_oracle unit/test_cpu_bus_oracle.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_cpu_bus_oracle.c"
)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_cpu_bus_oracle.c"
  TWX_CPU_ORACLE_SOURCE_SHA256
)
set_target_properties(cpu_bus_oracle PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_compile_definitions(cpu_bus_oracle PRIVATE
  TWX_TEST_TRACE=1
  TWX_ORACLE_SOURCE_SHA256="${TWX_CPU_ORACLE_SOURCE_SHA256}"
)
target_link_libraries(cpu_bus_oracle PRIVATE twx_test_core)
twx_enable_test_sanitizers(cpu_bus_oracle)
add_test(NAME cpu_bus_oracle COMMAND cpu_bus_oracle)
set_tests_properties(cpu_bus_oracle PROPERTIES TIMEOUT 10)
add_test(NAME cpu_bus_oracle_wrong_cycle
  COMMAND cpu_bus_oracle --wrong-cycle
)
set_tests_properties(cpu_bus_oracle_wrong_cycle PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH"
)

# Phase 52 OPEN-01..05: the shared bus latch and the corrected TIA/RIOT read
# decodes. The positive lane carries every model case; each control plants one
# wrong model and must print ORACLE_MISMATCH and exit non-zero.
add_executable(open_bus unit/test_open_bus.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_open_bus.c"
)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_open_bus.c"
  TWX_OPEN_BUS_SOURCE_SHA256
)
set_target_properties(open_bus PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_compile_definitions(open_bus PRIVATE
  TWX_TEST_TRACE=1
  TWX_OPEN_BUS_SOURCE_SHA256="${TWX_OPEN_BUS_SOURCE_SHA256}"
)
target_link_libraries(open_bus PRIVATE twx_test_core)
twx_enable_test_sanitizers(open_bus)
add_test(NAME open_bus COMMAND open_bus)
set_tests_properties(open_bus PROPERTIES TIMEOUT 10)
add_test(NAME open_bus_wrong_expectation COMMAND open_bus --wrong-expectation)
add_test(NAME open_bus_constant_fallback COMMAND open_bus --constant-fallback)
add_test(NAME open_bus_wrong_seed COMMAND open_bus --wrong-seed)
add_test(NAME open_bus_wrong_legacy_seed
  COMMAND open_bus --wrong-legacy-seed
)
# Phase 54 LADDER-04: the last-operand mutation control plants the low operand
# ($FE) as the dummy-read model, so the page-cross dummy lane must fail closed.
add_test(NAME open_bus_last_operand COMMAND open_bus --last-operand)
set_tests_properties(
  open_bus_wrong_expectation
  open_bus_constant_fallback
  open_bus_wrong_seed
  open_bus_wrong_legacy_seed
  open_bus_last_operand
  PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH"
)

# Phase 54 INST-01: the opt-in unmodelled-I/O counter. The positive executable
# links the always-counter-enabled test archive and compiles with the counter
# definition so its assertions select the counting branch under both product
# option states; the option-off executable added in Task 2 links the
# counter-off archive and asserts zeros.
add_executable(io_counter unit/test_io_counter.c)
set_target_properties(io_counter PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_compile_definitions(io_counter PRIVATE
  TWX_TEST_TRACE=1
  TWX_ENABLE_IO_COUNTERS=1
)
target_link_libraries(io_counter PRIVATE twx_counter_on_core)
twx_enable_test_sanitizers(io_counter)
add_test(NAME io_counter_positive COMMAND io_counter --case=positive)
add_test(NAME io_counter_zero COMMAND io_counter --case=zero)
add_test(NAME io_counter_invariance COMMAND io_counter --case=invariance)
set_tests_properties(io_counter_positive io_counter_zero io_counter_invariance
  PROPERTIES
  TIMEOUT 10
  FAIL_REGULAR_EXPRESSION "not ok|ORACLE_MISMATCH"
)

# The option-off executable compiles the same source without the counter
# definition and links the counter-off archive, so it asserts zeros while its
# positive sibling asserts counts.
add_executable(io_counter_off unit/test_io_counter.c)
set_target_properties(io_counter_off PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_compile_definitions(io_counter_off PRIVATE TWX_TEST_TRACE=1)
target_link_libraries(io_counter_off PRIVATE twx_counter_off_core)
twx_enable_test_sanitizers(io_counter_off)
add_test(NAME io_counter_option_off COMMAND io_counter_off --case=option_off)
set_tests_properties(io_counter_option_off PROPERTIES
  TIMEOUT 10
  FAIL_REGULAR_EXPRESSION "not ok|ORACLE_MISMATCH"
)

add_executable(cpu_edge_vectors unit/test_cpu_edge_vectors.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_cpu_edge_vectors.c"
)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_cpu_edge_vectors.c"
  TWX_CPU_EDGE_SOURCE_SHA256
)
set_target_properties(cpu_edge_vectors PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_compile_definitions(cpu_edge_vectors PRIVATE
  TWX_TEST_TRACE=1
  TWX_EDGE_SOURCE_SHA256="${TWX_CPU_EDGE_SOURCE_SHA256}"
)
target_link_libraries(cpu_edge_vectors PRIVATE twx_test_core)
twx_enable_test_sanitizers(cpu_edge_vectors)
add_test(NAME cpu_edge_vectors COMMAND cpu_edge_vectors)
set_tests_properties(cpu_edge_vectors PROPERTIES
  TIMEOUT 10
  FAIL_REGULAR_EXPRESSION "not ok"
)
# Each control perturbs the field its vector exists to discriminate; the
# regex pins that field so a control cannot pass for an unrelated reason.
foreach(TWX_EDGE_PAIR IN ITEMS
    "brk_vector_fold|trace\\[9\\]\\.address"
    "jmp_indirect_wrap_fold|trace\\[4\\]\\.address"
    "izx_wrap_and_fold|trace\\[3\\]\\.address"
    "stack_fold_pha|trace\\[2\\]\\.address"
    "rmw_abs_hotspot_order|trace\\[4\\]\\.value"
    "rmw_absx_page_cross|trace\\[3\\]\\.address"
    "rmw_ram_mirror|trace\\[4\\]\\.value"
)
  string(REPLACE "|" ";" TWX_EDGE_PAIR_LIST "${TWX_EDGE_PAIR}")
  list(GET TWX_EDGE_PAIR_LIST 0 TWX_EDGE_VECTOR)
  list(GET TWX_EDGE_PAIR_LIST 1 TWX_EDGE_FIELD)
  add_test(NAME cpu_edge_vectors_wrong_${TWX_EDGE_VECTOR}
    COMMAND cpu_edge_vectors --control=${TWX_EDGE_VECTOR}
  )
  set_tests_properties(cpu_edge_vectors_wrong_${TWX_EDGE_VECTOR} PROPERTIES
    TIMEOUT 10
    PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH: ${TWX_EDGE_VECTOR} field=${TWX_EDGE_FIELD}"
  )
endforeach()

add_executable(cpu_2048 unit/test_cpu_2048.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_cpu_2048.c"
)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_cpu_2048.c"
  TWX_CPU_2048_SOURCE_SHA256
)
set_target_properties(cpu_2048 PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_compile_definitions(cpu_2048 PRIVATE
  TWX_TEST_TRACE=1
  TWX_CPU_2048_SOURCE_SHA256="${TWX_CPU_2048_SOURCE_SHA256}"
)
target_link_libraries(cpu_2048 PRIVATE twx_test_core)
twx_enable_test_sanitizers(cpu_2048)
add_test(NAME cpu_2048_direct COMMAND cpu_2048)
set_tests_properties(cpu_2048_direct PROPERTIES TIMEOUT 10)
add_test(NAME cpu_2048_indexed COMMAND cpu_2048 --case=indexed)
set_tests_properties(cpu_2048_indexed PROPERTIES TIMEOUT 10)
add_test(NAME cpu_2048_floor
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_CPU_2048_EXECUTABLE=$<TARGET_FILE:cpu_2048>"
    "-DTWX_CPU_MANIFEST=${PROJECT_SOURCE_DIR}/tests/fixtures/game2048/cpu-manifest.json"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cpu_2048_floor.cmake"
)
set_tests_properties(cpu_2048_floor PROPERTIES TIMEOUT 10)
add_test(NAME cpu_2048_direct_wrong_result
  COMMAND cpu_2048 --control=wrong-result
)
set_tests_properties(cpu_2048_direct_wrong_result PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH: ADC immediate binary overflow"
)
add_test(NAME cpu_2048_direct_wrong_cycle
  COMMAND cpu_2048 --control=wrong-cycle
)
set_tests_properties(cpu_2048_direct_wrong_cycle PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH: ADC immediate binary overflow"
)
add_test(NAME cpu_2048_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_CPU_2048_EXECUTABLE=$<TARGET_FILE:cpu_2048>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cpu_2048_controls.cmake"
)
set_tests_properties(cpu_2048_controls PROPERTIES TIMEOUT 10)

add_executable(cartridge_2k unit/test_cartridge_2k.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_cartridge_2k.c"
)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_cartridge_2k.c"
  TWX_CARTRIDGE_2K_SOURCE_SHA256
)
set_target_properties(cartridge_2k PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_compile_definitions(cartridge_2k PRIVATE
  TWX_TEST_TRACE=1
  TWX_CARTRIDGE_2K_SOURCE_SHA256="${TWX_CARTRIDGE_2K_SOURCE_SHA256}"
)
target_link_libraries(cartridge_2k PRIVATE twx_test_core)
twx_enable_test_sanitizers(cartridge_2k)
add_test(NAME cartridge_2k COMMAND cartridge_2k)
set_tests_properties(cartridge_2k PROPERTIES TIMEOUT 10)
add_test(NAME cartridge_2k_wrong_marker COMMAND cartridge_2k --wrong-marker)
set_tests_properties(cartridge_2k_wrong_marker PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH: guest startup marker"
)

add_executable(f8game_oracle unit/test_f8game_oracle.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_f8game_oracle.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/f8game_oracle.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/f8game_expectations.h"
)
set_target_properties(f8game_oracle PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(f8game_oracle PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)
twx_enable_test_sanitizers(f8game_oracle)
add_test(NAME f8game_oracle COMMAND f8game_oracle)
set_tests_properties(f8game_oracle PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "F8GAME_ORACLE_PASS"
)
add_test(NAME f8game_oracle_wrong_expectation
  COMMAND f8game_oracle --wrong-expectation)
set_tests_properties(f8game_oracle_wrong_expectation PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH: f8game anchor"
)
add_test(NAME f8game_oracle_wrong_picture
  COMMAND f8game_oracle --wrong-picture)
set_tests_properties(f8game_oracle_wrong_picture PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH: f8game picture"
)

add_executable(beacon_relay_model unit/test_beacon_relay_model.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_beacon_relay_model.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/beacon_relay/route_contract.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/beacon_relay/route_model.h"
)
set_target_properties(beacon_relay_model PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(beacon_relay_model PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/beacon_relay"
)
twx_enable_test_sanitizers(beacon_relay_model)
add_test(NAME beacon_relay_model COMMAND beacon_relay_model)
set_tests_properties(beacon_relay_model PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "BEACON_MODEL_PASS: f6-16k and f4-32k routes, raster and PCM anchors"
  FAIL_REGULAR_EXPRESSION "BEACON_MODEL_FAIL|ORACLE_MISMATCH"
)
foreach(TWX_BEACON_CONTROL IN ITEMS
    "state|beacon state field=cursor"
    "raster|beacon raster field=first_collection_pixel"
    "pcm|beacon pcm field=row140_sample")
  string(REPLACE "|" ";" TWX_BEACON_CONTROL_LIST "${TWX_BEACON_CONTROL}")
  list(GET TWX_BEACON_CONTROL_LIST 0 TWX_BEACON_CONTROL_NAME)
  list(GET TWX_BEACON_CONTROL_LIST 1 TWX_BEACON_CONTROL_DIAGNOSTIC)
  add_test(NAME beacon_relay_model_wrong_${TWX_BEACON_CONTROL_NAME}
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_BEACON_MODEL_EXECUTABLE=$<TARGET_FILE:beacon_relay_model>"
      "-DTWX_BEACON_MODEL_CONTROL=${TWX_BEACON_CONTROL_NAME}"
      "-DTWX_BEACON_MODEL_EXPECTED_DIAGNOSTIC=${TWX_BEACON_CONTROL_DIAGNOSTIC}"
      -P "${PROJECT_SOURCE_DIR}/tests/beacon_relay_model_control.cmake")
  set_tests_properties(beacon_relay_model_wrong_${TWX_BEACON_CONTROL_NAME}
    PROPERTIES
      TIMEOUT 10)
endforeach()

add_test(NAME beacon_live_rows_independence
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_BEACON_LIVE_BASELINE=706798828fcf3eb50a311d738e1a1dcd201ab0bd"
    "-DTWX_BEACON_LIVE_COMMIT=06d4b4167710d4b07e2eaf72aaf6aaf7f7c5d6a9"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/beacon_live_rows_independence.cmake")
set_tests_properties(beacon_live_rows_independence PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "BEACON_LIVE_ROWS_INDEPENDENCE_PASS"
  FAIL_REGULAR_EXPRESSION "BEACON_LIVE_ROWS_INDEPENDENCE_FAIL"
)

add_executable(tia_object_model machine/test_tia_object_model.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/machine/test_tia_object_model.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_object_model.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_object_anchors.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_object_scenarios.h"
)
set_target_properties(tia_object_model PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(tia_object_model PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_object_model.h"
  TWX_TIA_OBJECT_MODEL_SHA256)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_object_anchors.h"
  TWX_TIA_OBJECT_ANCHORS_SHA256)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_object_scenarios.h"
  TWX_TIA_OBJECT_SCENARIOS_SHA256)
target_compile_definitions(tia_object_model PRIVATE
  TWX_TIA_OBJECT_MODEL_SHA256="${TWX_TIA_OBJECT_MODEL_SHA256}"
  TWX_TIA_OBJECT_ANCHORS_SHA256="${TWX_TIA_OBJECT_ANCHORS_SHA256}"
  TWX_TIA_OBJECT_SCENARIOS_SHA256="${TWX_TIA_OBJECT_SCENARIOS_SHA256}"
)
twx_enable_test_sanitizers(tia_object_model)
add_test(NAME tia_object_model_freeze
  COMMAND "${CMAKE_COMMAND}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tia_object_model_freeze.cmake")
set_tests_properties(tia_object_model_freeze PROPERTIES TIMEOUT 5)
add_test(NAME tia_object_model COMMAND tia_object_model)
set_tests_properties(tia_object_model PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "TIA_OBJECT_MODEL_PASS"
  FAIL_REGULAR_EXPRESSION "TIA_OBJECT_MODEL_FAIL|ORACLE_MISMATCH"
  DEPENDS tia_object_model_freeze
)
add_test(NAME tia_object_model_controls COMMAND tia_object_model --controls)
set_tests_properties(tia_object_model_controls PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "TIA_OBJECT_MODEL_CONTROLS_PASS"
  FAIL_REGULAR_EXPRESSION "CONTROL_ACCEPTED"
  DEPENDS tia_object_model_freeze
)
add_test(NAME tia_object_model_independence
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_TIA_OBJECT_BASELINE=c3857fffb540ba680ccdbce8f94f888d528c91f8"
    "-DTWX_TIA_OBJECT_MODEL_COMMIT=56eda425d5648658681874afc1c507cd678d9614"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tia_object_model_independence.cmake")
set_tests_properties(tia_object_model_independence PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "TIA_OBJECT_MODEL_INDEPENDENCE_PASS"
  FAIL_REGULAR_EXPRESSION "TIA_OBJECT_MODEL_INDEPENDENCE_FAIL"
)

add_executable(tia_audio_model machine/test_tia_audio_model.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/machine/test_tia_audio_model.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_audio_model.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_audio_anchors.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_audio_scenarios.h"
)
set_target_properties(tia_audio_model PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(tia_audio_model PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_audio_model.h"
  TWX_TIA_AUDIO_MODEL_SHA256)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_audio_anchors.h"
  TWX_TIA_AUDIO_ANCHORS_SHA256)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_audio_scenarios.h"
  TWX_TIA_AUDIO_SCENARIOS_SHA256)
target_compile_definitions(tia_audio_model PRIVATE
  TWX_TIA_AUDIO_MODEL_SHA256="${TWX_TIA_AUDIO_MODEL_SHA256}"
  TWX_TIA_AUDIO_ANCHORS_SHA256="${TWX_TIA_AUDIO_ANCHORS_SHA256}"
  TWX_TIA_AUDIO_SCENARIOS_SHA256="${TWX_TIA_AUDIO_SCENARIOS_SHA256}"
)
twx_enable_test_sanitizers(tia_audio_model)
if(UNIX)
  target_link_libraries(tia_audio_model PRIVATE m)
endif()
add_test(NAME tia_audio_model_freeze
  COMMAND "${CMAKE_COMMAND}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tia_audio_model_freeze.cmake")
set_tests_properties(tia_audio_model_freeze PROPERTIES TIMEOUT 5)
add_test(NAME tia_audio_model COMMAND tia_audio_model)
set_tests_properties(tia_audio_model PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "TIA_AUDIO_MODEL_PASS"
  FAIL_REGULAR_EXPRESSION "TIA_AUDIO_MODEL_FAIL|ORACLE_MISMATCH"
  DEPENDS tia_audio_model_freeze
)
add_test(NAME tia_audio_model_controls COMMAND tia_audio_model --controls)
set_tests_properties(tia_audio_model_controls PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "TIA_AUDIO_MODEL_CONTROLS_PASS"
  FAIL_REGULAR_EXPRESSION "CONTROL_ACCEPTED"
  DEPENDS tia_audio_model_freeze
)
add_test(NAME tia_audio_model_independence
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_TIA_AUDIO_BASELINE=4c3806021b8d38d26bb0f2729df4324aaf8be6ae"
    "-DTWX_TIA_AUDIO_MODEL_COMMIT=d5b8c5720a8cda1fa974bc0c50587dca01e5fd74"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tia_audio_model_independence.cmake")
set_tests_properties(tia_audio_model_independence PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "TIA_AUDIO_MODEL_INDEPENDENCE_PASS"
  FAIL_REGULAR_EXPRESSION "TIA_AUDIO_MODEL_INDEPENDENCE_FAIL"
)

add_executable(tia_object_compositor machine/test_tia_object_compositor.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/machine/test_tia_object_compositor.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_object_model.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_object_anchors.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_object_scenarios.h"
)
set_target_properties(tia_object_compositor PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(tia_object_compositor PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_object_model.h"
  TWX_OBJECT_COMPOSITOR_MODEL_SHA256)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_object_anchors.h"
  TWX_OBJECT_COMPOSITOR_ANCHORS_SHA256)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/tia_object_scenarios.h"
  TWX_OBJECT_COMPOSITOR_SCENARIOS_SHA256)
target_compile_definitions(tia_object_compositor PRIVATE
  TWX_TEST_TRACE=1
  TWX_TIA_OBJECT_MODEL_SHA256="${TWX_OBJECT_COMPOSITOR_MODEL_SHA256}"
  TWX_TIA_OBJECT_ANCHORS_SHA256="${TWX_OBJECT_COMPOSITOR_ANCHORS_SHA256}"
  TWX_TIA_OBJECT_SCENARIOS_SHA256="${TWX_OBJECT_COMPOSITOR_SCENARIOS_SHA256}"
)
target_link_libraries(tia_object_compositor PRIVATE twx_test_core)
twx_enable_test_sanitizers(tia_object_compositor)
add_test(NAME tia_object_compositor COMMAND tia_object_compositor)
set_tests_properties(tia_object_compositor PROPERTIES
  TIMEOUT 20
  PASS_REGULAR_EXPRESSION "TIA_OBJECT_COMPOSITOR_PASS"
  FAIL_REGULAR_EXPRESSION "TIA_OBJECT_COMPOSITOR_FAIL|ORACLE_MISMATCH"
)
add_test(NAME tia_object_compositor_controls
  COMMAND tia_object_compositor --controls)
set_tests_properties(tia_object_compositor_controls PROPERTIES
  TIMEOUT 20
  PASS_REGULAR_EXPRESSION "TIA_OBJECT_COMPOSITOR_CONTROLS_PASS"
  FAIL_REGULAR_EXPRESSION "CONTROL_ACCEPTED"
)

add_executable(beacon_relay_fixture_run machine/test_beacon_relay.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/machine/test_beacon_relay.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/beacon_relay/route_contract.h"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/beacon_relay/route_model.h"
)
set_target_properties(beacon_relay_fixture_run PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(beacon_relay_fixture_run PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/beacon_relay"
)
target_compile_definitions(beacon_relay_fixture_run PRIVATE TWX_TEST_TRACE=1)
target_link_libraries(beacon_relay_fixture_run PRIVATE twx_test_core)
twx_enable_test_sanitizers(beacon_relay_fixture_run)
add_test(NAME beacon_relay_f6_route
  COMMAND beacon_relay_fixture_run f6-16k "${TWX_BEACON_F6_IMAGE}")
add_test(NAME beacon_relay_f4_route
  COMMAND beacon_relay_fixture_run f4-32k "${TWX_BEACON_F4_IMAGE}")
set_tests_properties(beacon_relay_f6_route beacon_relay_f4_route PROPERTIES
  TIMEOUT 120
  PASS_REGULAR_EXPRESSION "BEACON_ROUTE_PASS"
  FAIL_REGULAR_EXPRESSION "BEACON_ROUTE_FAIL|ORACLE_MISMATCH|MISSING_OUTPUT|RASTER_MISMATCH|PCM_MISMATCH|AUDIO_MISMATCH|AUDIO_REGISTER_MISMATCH"
)

add_test(NAME beacon_relay_layout_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_BEACON_CONTROL_ROOT=${TWX_BEACON_LAYOUT_CONTROLS_ROOT}"
    "-DTWX_BEACON_F6_IMAGE=${TWX_BEACON_F6_IMAGE}"
    "-DTWX_BEACON_F6_SYMBOLS=${TWX_BEACON_F6_SYMBOLS}"
    "-DTWX_BEACON_F4_IMAGE=${TWX_BEACON_F4_IMAGE}"
    "-DTWX_BEACON_F4_SYMBOLS=${TWX_BEACON_F4_SYMBOLS}"
    -P "${PROJECT_SOURCE_DIR}/tests/beacon_relay_layout_controls.cmake")
set_tests_properties(beacon_relay_layout_controls PROPERTIES
  TIMEOUT 120
  PASS_REGULAR_EXPRESSION "BEACON_LAYOUT_CONTROLS_PASS"
)

add_test(NAME beacon_relay_content_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_BEACON_CONTROL_ROOT=${TWX_BEACON_CONTENT_CONTROLS_ROOT}"
    "-DTWX_BEACON_F6_REPORT=${TWX_BEACON_F6_REPORT}"
    "-DTWX_BEACON_F4_REPORT=${TWX_BEACON_F4_REPORT}"
    "-DTWX_DASM_EXECUTABLE=${TWX_GAME2048_TOOL}"
    "-DTWX_DASM_PROVENANCE=${TWX_GAME2048_PROVENANCE}"
    -P "${PROJECT_SOURCE_DIR}/tests/beacon_relay_content_controls.cmake")
set_tests_properties(beacon_relay_content_controls PROPERTIES TIMEOUT 120
  PASS_REGULAR_EXPRESSION "BEACON_CONTENT_CONTROLS_PASS"
)

include("${CMAKE_CURRENT_SOURCE_DIR}/fixtures/e0_admission.cmake")
foreach(TWX_E0_SOURCE IN ITEMS MODEL RECIPE RUNNER)
  if(TWX_E0_SOURCE STREQUAL "MODEL")
    set(TWX_E0_PATH "fixtures/e0_guest_expectations.h")
  elseif(TWX_E0_SOURCE STREQUAL "RECIPE")
    set(TWX_E0_PATH "fixtures/e0_guest.h")
  else()
    set(TWX_E0_PATH "unit/test_e0.c")
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${TWX_E0_PATH}")
  file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/${TWX_E0_PATH}" TWX_E0_ACTUAL_SHA256)
  if(NOT TWX_E0_ACTUAL_SHA256 STREQUAL TWX_E0_${TWX_E0_SOURCE}_SHA256)
    message(FATAL_ERROR "E0 ${TWX_E0_SOURCE} source digest mismatch")
  endif()
endforeach()
if(NOT TWX_E0_BOARD STREQUAL "e0-8k" OR NOT TWX_E0_EXTENT EQUAL 8192)
  message(FATAL_ERROR "E0 image identity mismatch")
endif()
add_executable(e0_guest unit/test_e0.c)
set_target_properties(e0_guest PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_compile_definitions(e0_guest PRIVATE TWX_TEST_TRACE=1
  TWX_E0_IMAGE_SHA256="${TWX_E0_IMAGE_SHA256}" TWX_E0_BOARD="${TWX_E0_BOARD}"
  TWX_E0_EXTENT=${TWX_E0_EXTENT})
target_link_libraries(e0_guest PRIVATE twx_test_core)
twx_enable_test_sanitizers(e0_guest)
add_test(NAME e0_guest COMMAND e0_guest)
set_tests_properties(e0_guest PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "E0_GUEST_PASS board=e0-8k clocks=300 fetches=27 hotspot_data=3"
  FAIL_REGULAR_EXPRESSION "E0_GUEST_FAIL|E0_CONTROL_FAIL")
foreach(TWX_E0_CONTROL IN ITEMS startup neighbor fixed)
  if(TWX_E0_CONTROL STREQUAL "startup")
    set(TWX_E0_FIELD 80)
  elseif(TWX_E0_CONTROL STREQUAL "neighbor")
    set(TWX_E0_FIELD 8A)
  else()
    set(TWX_E0_FIELD 8B)
  endif()
  add_test(NAME e0_control_${TWX_E0_CONTROL} COMMAND e0_guest ${TWX_E0_CONTROL})
  set_tests_properties(e0_control_${TWX_E0_CONTROL} PROPERTIES TIMEOUT 10
    PASS_REGULAR_EXPRESSION "E0_CONTROL_REJECTED model=${TWX_E0_CONTROL} field=${TWX_E0_FIELD}"
    FAIL_REGULAR_EXPRESSION "E0_GUEST_FAIL|E0_CONTROL_FAIL")
endforeach()

include("${CMAKE_CURRENT_SOURCE_DIR}/fixtures/sc_admission.cmake")
foreach(TWX_SC_SOURCE IN ITEMS MODEL RECIPE RUNNER)
  if(TWX_SC_SOURCE STREQUAL "MODEL")
    set(TWX_SC_PATH "fixtures/sc_guest_expectations.h")
  elseif(TWX_SC_SOURCE STREQUAL "RECIPE")
    set(TWX_SC_PATH "fixtures/sc_guest.h")
  else()
    set(TWX_SC_PATH "unit/test_superchip.c")
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${TWX_SC_PATH}")
  file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/${TWX_SC_PATH}" TWX_SC_ACTUAL_SHA256)
  if(NOT TWX_SC_ACTUAL_SHA256 STREQUAL TWX_SC_${TWX_SC_SOURCE}_SHA256)
    message(FATAL_ERROR "SuperChip ${TWX_SC_SOURCE} source digest mismatch")
  endif()
endforeach()
if(NOT TWX_SC_F8SC_BOARD STREQUAL "f8sc" OR NOT TWX_SC_F8SC_EXTENT EQUAL 8192 OR
   NOT TWX_SC_F6SC_BOARD STREQUAL "f6sc" OR NOT TWX_SC_F6SC_EXTENT EQUAL 16384 OR
   NOT TWX_SC_F4SC_BOARD STREQUAL "f4sc" OR NOT TWX_SC_F4SC_EXTENT EQUAL 32768)
  message(FATAL_ERROR "SuperChip image identity mismatch")
endif()
add_executable(superchip_guest unit/test_superchip.c)
set_target_properties(superchip_guest PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_compile_definitions(superchip_guest PRIVATE TWX_TEST_TRACE=1
  TWX_SC_F8SC_SHA256="${TWX_SC_F8SC_SHA256}"
  TWX_SC_F6SC_SHA256="${TWX_SC_F6SC_SHA256}"
  TWX_SC_F4SC_SHA256="${TWX_SC_F4SC_SHA256}")
target_link_libraries(superchip_guest PRIVATE twx_test_core)
twx_enable_test_sanitizers(superchip_guest)
add_test(NAME superchip_f8sc COMMAND superchip_guest)
set_tests_properties(superchip_f8sc PROPERTIES TIMEOUT 10 PASS_REGULAR_EXPRESSION "SC_GUEST_PASS board=f8sc")
add_test(NAME superchip_f6sc COMMAND superchip_guest f6sc)
add_test(NAME superchip_f4sc COMMAND superchip_guest f4sc)
set_tests_properties(superchip_f6sc PROPERTIES TIMEOUT 10 PASS_REGULAR_EXPRESSION "SC_GUEST_PASS board=f6sc")
set_tests_properties(superchip_f4sc PROPERTIES TIMEOUT 10 PASS_REGULAR_EXPRESSION "SC_GUEST_PASS board=f4sc")
foreach(TWX_SC_CONTROL IN ITEMS window_not_modelled write_port_reads_rom single_port_mirror)
  if(TWX_SC_CONTROL STREQUAL "window_not_modelled")
    set(TWX_SC_FIELD 80)
  elseif(TWX_SC_CONTROL STREQUAL "write_port_reads_rom")
    set(TWX_SC_FIELD 82)
  else()
    set(TWX_SC_FIELD 81)
  endif()
  add_test(NAME superchip_control_${TWX_SC_CONTROL} COMMAND superchip_guest ${TWX_SC_CONTROL})
  set_tests_properties(superchip_control_${TWX_SC_CONTROL} PROPERTIES TIMEOUT 10
    PASS_REGULAR_EXPRESSION "SC_CONTROL_PASS model=${TWX_SC_CONTROL} field=${TWX_SC_FIELD}"
    FAIL_REGULAR_EXPRESSION "SC_GUEST_FAIL|SC_CONTROL_FAIL")
endforeach()

add_executable(cartridge_banked unit/test_cartridge_banked.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_cartridge_banked.c"
)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/unit/test_cartridge_banked.c"
  TWX_CARTRIDGE_BANKED_SOURCE_SHA256
)
set_target_properties(cartridge_banked PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_compile_definitions(cartridge_banked PRIVATE
  TWX_TEST_TRACE=1
  TWX_BANKED_SOURCE_SHA256="${TWX_CARTRIDGE_BANKED_SOURCE_SHA256}"
)
target_link_libraries(cartridge_banked PRIVATE twx_test_core)
twx_enable_test_sanitizers(cartridge_banked)
foreach(TWX_BANKED_CASE IN ITEMS tracer e0_tracer e0_matrix e0_snapshot info extents hotspots policy cpu_access inspection
    cycle_value refusal_bank sc_ports sc_snapshot sc_lifecycle)
  add_test(NAME cartridge_banked_${TWX_BANKED_CASE}
    COMMAND cartridge_banked --case=${TWX_BANKED_CASE}
  )
  set_tests_properties(cartridge_banked_${TWX_BANKED_CASE} PROPERTIES
    TIMEOUT 10
    FAIL_REGULAR_EXPRESSION "not ok"
  )
endforeach()
set_tests_properties(cartridge_banked_e0_tracer PROPERTIES
  PASS_REGULAR_EXPRESSION "E0_TRACER_PASS startup=456 fixed=7 reset=456"
)
set_tests_properties(cartridge_banked_e0_matrix PROPERTIES
  PASS_REGULAR_EXPRESSION "E0_MATRIX_PASS aliases=8 banks=8 selectors=3 directions=2"
)
set_tests_properties(cartridge_banked_e0_snapshot PROPERTIES
  PASS_REGULAR_EXPRESSION "E0_SNAPSHOT_PASS profiles=3 legacy=1-7 continuation=96"
)
foreach(TWX_SC_CASE IN ITEMS sc_ports sc_snapshot sc_lifecycle)
  set_tests_properties(cartridge_banked_${TWX_SC_CASE} PROPERTIES
    PASS_REGULAR_EXPRESSION "ok 1 - ${TWX_SC_CASE}"
  )
endforeach()
# Each control perturbs exactly the thing its check exists to catch; the
# regex pins case and field so a control cannot pass for another reason.
foreach(TWX_BANKED_TRIPLE IN ITEMS
    "size_inference|extents|status"
    "no_tail_zero|extents|tail"
    "commit_before_validate|extents|image"
    "hotspot_bound_high|hotspots|neighbor_above"
    "hotspot_bound_low|hotspots|neighbor_below"
    "initial_bank|policy|bank"
    "cpu_expectation|cpu_access|ram"
    "inspection_switch|inspection|bank"
    "cycle_value|cycle_value|value"
    "refusal_bank_reset|refusal_bank|bank"
)
  string(REPLACE "|" ";" TWX_BANKED_LIST "${TWX_BANKED_TRIPLE}")
  list(GET TWX_BANKED_LIST 0 TWX_BANKED_NAME)
  list(GET TWX_BANKED_LIST 1 TWX_BANKED_CASE)
  list(GET TWX_BANKED_LIST 2 TWX_BANKED_FIELD)
  add_test(NAME cartridge_banked_wrong_${TWX_BANKED_NAME}
    COMMAND cartridge_banked --case=${TWX_BANKED_CASE}
            --control=${TWX_BANKED_NAME}
  )
  set_tests_properties(cartridge_banked_wrong_${TWX_BANKED_NAME} PROPERTIES
    TIMEOUT 10
    PASS_REGULAR_EXPRESSION
      "ORACLE_MISMATCH: ${TWX_BANKED_CASE} field=${TWX_BANKED_FIELD}"
  )
endforeach()

add_executable(timed_boot_raster machine/test_timed_boot_raster.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/machine/test_timed_boot_raster.c"
)
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/machine/test_timed_boot_raster.c"
  TWX_TIMED_ORACLE_SOURCE_SHA256
)
set_target_properties(timed_boot_raster PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_compile_definitions(timed_boot_raster PRIVATE
  TWX_TIMED_ORACLE_SOURCE_SHA256="${TWX_TIMED_ORACLE_SOURCE_SHA256}"
)
target_link_libraries(timed_boot_raster PRIVATE twentysixhundo::core)
twx_enable_test_sanitizers(timed_boot_raster)
add_test(NAME timed_boot_raster COMMAND timed_boot_raster)
set_tests_properties(timed_boot_raster PROPERTIES TIMEOUT 10)
add_test(NAME timed_boot_raster_wrong_edge
  COMMAND timed_boot_raster --shifted-edge
)
set_tests_properties(timed_boot_raster_wrong_edge PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH"
)

add_executable(sync_bounds machine/test_sync.c)
add_executable(tia_compositor machine/test_tia_compositor.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/machine/test_tia_compositor.c"
  "${PROJECT_SOURCE_DIR}/tests/fixtures/beacon_relay/route_model.h")
file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/machine/test_tia_compositor.c"
  TWX_COMPOSITOR_SOURCE_SHA256)
target_compile_definitions(tia_compositor PRIVATE
  TWX_COMPOSITOR_SOURCE_SHA256="${TWX_COMPOSITOR_SOURCE_SHA256}")
target_include_directories(tia_compositor PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/src")
set_target_properties(tia_compositor PROPERTIES
  C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_link_libraries(tia_compositor PRIVATE twentysixhundo::core)
twx_enable_test_sanitizers(tia_compositor)
add_test(NAME tia_compositor COMMAND tia_compositor)
add_test(NAME tia_compositor_controls COMMAND tia_compositor --controls)
add_test(NAME tia_compositor_focus22 COMMAND tia_compositor --focus22)
set_tests_properties(tia_compositor tia_compositor_controls PROPERTIES TIMEOUT 10)
set_tests_properties(tia_compositor_focus22 PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "PHASE22_FOCUS_PASS"
)
set_target_properties(sync_bounds PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_link_libraries(sync_bounds PRIVATE twentysixhundo::core)
twx_enable_test_sanitizers(sync_bounds)
add_test(NAME sync_bounds COMMAND sync_bounds)
set_tests_properties(sync_bounds PROPERTIES TIMEOUT 10)

# Phase 41 opt-in PC ring bus trace lane. It links twx_title_core, which is
# compiled with TWX_ENABLE_PC_TRACE=1, and never the shared twx_test_core.
add_executable(title_pc_trace machine/test_title_pc_trace.c)
set_target_properties(title_pc_trace PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(title_pc_trace PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)
target_compile_definitions(title_pc_trace PRIVATE TWX_ENABLE_PC_TRACE=1)
target_link_libraries(title_pc_trace PRIVATE twx_title_core)
twx_enable_test_sanitizers(title_pc_trace)
add_test(NAME title_pc_trace COMMAND title_pc_trace)
set_tests_properties(title_pc_trace PROPERTIES TIMEOUT 10)

# Phase 41 silent-loop classifier lane. It links twx_title_core for the PC ring
# and compiles the capture/classifier reduction beside the authored guests.
add_executable(title_silent_loop_classifier
  machine/test_title_classifier.c
  titles/replay_capture.c
)
set_target_properties(title_silent_loop_classifier PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(title_silent_loop_classifier PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
  "${CMAKE_CURRENT_SOURCE_DIR}/titles"
  "${PROJECT_SOURCE_DIR}/src"
  "${PROJECT_SOURCE_DIR}/include"
)
target_compile_definitions(title_silent_loop_classifier PRIVATE
  TWX_ENABLE_PC_TRACE=1
)
target_link_libraries(title_silent_loop_classifier PRIVATE twx_title_core)
twx_enable_test_sanitizers(title_silent_loop_classifier)
add_test(NAME title_silent_loop_classifier
  COMMAND title_silent_loop_classifier)
set_tests_properties(title_silent_loop_classifier PROPERTIES TIMEOUT 10)

# Phase 45 SWEEP-02 ladder classifier lane. It links twx_title_core for the PC
# ring and compiles the pure ladder classifier beside the capture reduction.
add_executable(title_sweep_classifier
  machine/test_sweep_classifier.c
  titles/sweep_classify.c
  titles/sweep_capture.c
  titles/replay_capture.c
)
set_target_properties(title_sweep_classifier PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(title_sweep_classifier PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
  "${CMAKE_CURRENT_SOURCE_DIR}/titles"
  "${PROJECT_SOURCE_DIR}/src"
  "${PROJECT_SOURCE_DIR}/include"
)
target_compile_definitions(title_sweep_classifier PRIVATE
  TWX_ENABLE_PC_TRACE=1
)
target_link_libraries(title_sweep_classifier PRIVATE twx_title_core)
twx_enable_test_sanitizers(title_sweep_classifier)
add_test(NAME title_sweep_classifier
  COMMAND title_sweep_classifier)
set_tests_properties(title_sweep_classifier PROPERTIES TIMEOUT 10)

# Phase 41 bounded replay-manifest lane. The reader is portable C and links the
# production core only for twx_sha256; the private replay driver is a separate
# opt-in target that is never a CTest lane.
add_executable(title_replay_manifest
  unit/test_title_replay_manifest.c
  titles/replay_manifest.c
)
set_target_properties(title_replay_manifest PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(title_replay_manifest PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/titles"
  "${PROJECT_SOURCE_DIR}/src"
  "${PROJECT_SOURCE_DIR}/include"
)
target_link_libraries(title_replay_manifest PRIVATE twentysixhundo::core)
twx_enable_test_sanitizers(title_replay_manifest)
add_test(NAME title_replay_manifest COMMAND title_replay_manifest)
set_tests_properties(title_replay_manifest PROPERTIES TIMEOUT 10)

add_executable(tia_observer unit/test_tia_observer.c)
set_target_properties(tia_observer PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_link_libraries(tia_observer PRIVATE twx_test_core)
target_compile_definitions(tia_observer PRIVATE TWX_TEST_TRACE=1)
twx_enable_test_sanitizers(tia_observer)
add_test(NAME tia_observer COMMAND tia_observer)
set_tests_properties(tia_observer PROPERTIES TIMEOUT 10)

add_executable(api_lifecycle_refusal machine/test_api_lifecycle_refusal.c)
set_target_properties(api_lifecycle_refusal PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_link_libraries(api_lifecycle_refusal PRIVATE twx_test_core)
target_compile_definitions(api_lifecycle_refusal PRIVATE TWX_TEST_TRACE=1)
twx_enable_test_sanitizers(api_lifecycle_refusal)
add_test(NAME api_lifecycle_refusal COMMAND api_lifecycle_refusal)
set_tests_properties(api_lifecycle_refusal PROPERTIES TIMEOUT 10)
add_test(NAME api_lifecycle_refusal_wrong_expectation
  COMMAND api_lifecycle_refusal --wrong-expectation
)
set_tests_properties(api_lifecycle_refusal_wrong_expectation PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH"
)

add_executable(malformed_inputs machine/test_malformed_inputs.c)
set_target_properties(malformed_inputs PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_link_libraries(malformed_inputs PRIVATE twx_test_core)
target_compile_definitions(malformed_inputs PRIVATE TWX_TEST_TRACE=1)
twx_enable_test_sanitizers(malformed_inputs)
add_test(NAME malformed_inputs COMMAND malformed_inputs)
set_tests_properties(malformed_inputs PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "MALFORMED_INPUTS_PASS"
)
add_test(NAME malformed_inputs_wrong_expectation
  COMMAND malformed_inputs --wrong-expectation
)
set_tests_properties(malformed_inputs_wrong_expectation PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH"
)

add_executable(exact_budget_capture machine/test_exact_budget_capture.c)
set_target_properties(exact_budget_capture PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_link_libraries(exact_budget_capture PRIVATE twx_test_core)
target_compile_definitions(exact_budget_capture PRIVATE TWX_TEST_TRACE=1)
twx_enable_test_sanitizers(exact_budget_capture)
add_test(NAME exact_budget_capture COMMAND exact_budget_capture)
set_tests_properties(exact_budget_capture PROPERTIES TIMEOUT 10)
add_test(NAME exact_budget_capture_wrong_result
  COMMAND exact_budget_capture --wrong-result
)
set_tests_properties(exact_budget_capture_wrong_result PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH"
)

add_executable(output_refusal unit/test_output_refusal.c)
set_target_properties(output_refusal PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_compile_definitions(output_refusal PRIVATE TWX_TEST_TRACE=1)
target_link_libraries(output_refusal PRIVATE twx_test_core)
twx_enable_test_sanitizers(output_refusal)
add_test(NAME output_refusal COMMAND output_refusal)
set_tests_properties(output_refusal PROPERTIES TIMEOUT 10)

add_executable(snapshot_identity unit/test_snapshot_identity.c)
set_target_properties(snapshot_identity PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(snapshot_identity PRIVATE
  "${PROJECT_SOURCE_DIR}/src"
)
target_compile_definitions(snapshot_identity PRIVATE TWX_TEST_TRACE=1)
target_link_libraries(snapshot_identity PRIVATE twx_test_core)
twx_enable_test_sanitizers(snapshot_identity)
add_test(NAME snapshot_identity
  COMMAND snapshot_identity --case=identity)
set_tests_properties(snapshot_identity PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "SNAPSHOT_IDENTITY_PASS")
add_test(NAME sha256_known_answer
  COMMAND snapshot_identity --case=sha256)
set_tests_properties(sha256_known_answer PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "SHA256_KNOWN_ANSWER_PASS")

add_executable(snapshot_api unit/test_snapshot_api.c)
set_target_properties(snapshot_api PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(snapshot_api PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_definitions(snapshot_api PRIVATE TWX_TEST_TRACE=1)
target_link_libraries(snapshot_api PRIVATE twx_test_core)
twx_enable_test_sanitizers(snapshot_api)
add_test(NAME snapshot_contract COMMAND snapshot_api --case=contract)
set_tests_properties(snapshot_contract PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "SNAPSHOT_API_CONTRACT_PASS"
)
add_test(NAME snapshot_save_refusal COMMAND snapshot_api --case=save-refusal)
set_tests_properties(snapshot_save_refusal PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "SNAPSHOT_SAVE_REFUSAL_PASS"
)
add_test(NAME snapshot_restore_refusal COMMAND snapshot_api --case=restore-refusal)
set_tests_properties(snapshot_restore_refusal PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "SNAPSHOT_RESTORE_REFUSAL_PASS"
)
add_test(NAME snapshot_restore_preservation_control
  COMMAND snapshot_api --case=preservation-control)
set_tests_properties(snapshot_restore_preservation_control PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION
    "SNAPSHOT_PRESERVATION_CONTROL detected expected state difference"
)
add_test(NAME snapshot_allocation COMMAND snapshot_api --case=allocation)
set_tests_properties(snapshot_allocation PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "SNAPSHOT_ALLOCATION_PASS"
)

add_executable(diagnostics unit/test_diagnostics.c)
set_target_properties(diagnostics PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(diagnostics PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_definitions(diagnostics PRIVATE TWX_TEST_TRACE=1)
target_link_libraries(diagnostics PRIVATE twx_test_core)
twx_enable_test_sanitizers(diagnostics)
add_test(NAME diagnostics_api_layout COMMAND diagnostics --case=api-layout)
set_tests_properties(diagnostics_api_layout PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "DIAGNOSTICS_API_LAYOUT_PASS"
)
add_test(NAME diagnostics_first_fault COMMAND diagnostics --case=first-fault)
set_tests_properties(diagnostics_first_fault PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "DIAGNOSTICS_FIRST_FAULT_PASS"
)
add_test(NAME diagnostics_wrong_stop_site
  COMMAND diagnostics --case=wrong-stop-site)
set_tests_properties(diagnostics_wrong_stop_site PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "DIAGNOSTICS_WRONG_STOP_SITE_PASS"
)
add_test(NAME diagnostics_missing_capture
  COMMAND diagnostics --case=missing-capture)
set_tests_properties(diagnostics_missing_capture PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "DIAGNOSTICS_MISSING_CAPTURE_PASS"
)
add_test(NAME diagnostics_ring_wrap
  COMMAND diagnostics --case=ring-wrap)
set_tests_properties(diagnostics_ring_wrap PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "DIAGNOSTICS_RING_WRAP_PASS"
)
add_test(NAME diagnostics_overflow_sequence
  COMMAND diagnostics --case=overflow-sequence)
set_tests_properties(diagnostics_overflow_sequence PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "DIAGNOSTICS_OVERFLOW_SEQUENCE_PASS"
)
add_test(NAME diagnostics_canary_bounds
  COMMAND diagnostics --case=canary-bounds)
set_tests_properties(diagnostics_canary_bounds PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "DIAGNOSTICS_CANARY_BOUNDS_PASS"
)
add_test(NAME diagnostics_bit_identity
  COMMAND diagnostics --case=bit-identity)
set_tests_properties(diagnostics_bit_identity PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "DIAGNOSTICS_BIT_IDENTITY_PASS"
)
add_test(NAME diagnostics_snapshot_isolation
  COMMAND diagnostics --case=snapshot-isolation)
set_tests_properties(diagnostics_snapshot_isolation PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "DIAGNOSTICS_SNAPSHOT_ISOLATION_PASS"
)
add_test(NAME diagnostics_no_allocation
  COMMAND diagnostics --case=no-allocation)
set_tests_properties(diagnostics_no_allocation PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "DIAGNOSTICS_NO_ALLOCATION_PASS"
)

add_executable(snapshot_codec unit/test_snapshot_codec.c)
set_target_properties(snapshot_codec PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(snapshot_codec PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_compile_definitions(snapshot_codec PRIVATE TWX_TEST_TRACE=1)
target_link_libraries(snapshot_codec PRIVATE twx_test_core)
twx_enable_test_sanitizers(snapshot_codec)
add_test(NAME snapshot_wire COMMAND snapshot_codec --case=wire)
add_test(NAME snapshot_domains COMMAND snapshot_codec --case=domains)
set_tests_properties(snapshot_wire snapshot_domains PROPERTIES
  TIMEOUT 30
)
set_tests_properties(snapshot_wire PROPERTIES
  PASS_REGULAR_EXPRESSION "SNAPSHOT_WIRE_PASS")
set_tests_properties(snapshot_domains PROPERTIES
  PASS_REGULAR_EXPRESSION "SNAPSHOT_DOMAINS_PASS")

add_executable(audio_semantics machine/test_audio.c)
set_target_properties(audio_semantics PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(audio_semantics PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
)
target_link_libraries(audio_semantics PRIVATE twentysixhundo::core)
twx_enable_test_sanitizers(audio_semantics)
add_test(NAME audio_semantics COMMAND audio_semantics)
set_tests_properties(audio_semantics PROPERTIES TIMEOUT 10)

add_executable(audio_output machine/test_audio_output.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/machine/test_audio_output.c"
)
set_target_properties(audio_output PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(audio_output PRIVATE
  "${PROJECT_SOURCE_DIR}/src"
)
target_link_libraries(audio_output PRIVATE twentysixhundo::core)
twx_enable_test_sanitizers(audio_output)
add_test(NAME audio_output_resampler COMMAND audio_output resampler)
set_tests_properties(audio_output_resampler PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "AUDIO_OUTPUT_RESAMPLER_PASS"
)
add_test(NAME audio_output_coefficients COMMAND audio_output coefficients)
set_tests_properties(audio_output_coefficients PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "AUDIO_OUTPUT_COEFFICIENTS_PASS"
)
add_test(NAME audio_output_continuity COMMAND audio_output continuity)
set_tests_properties(audio_output_continuity PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "AUDIO_OUTPUT_CONTINUITY_PASS"
)
add_test(NAME audio_output_blocker COMMAND audio_output blocker)
set_tests_properties(audio_output_blocker PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "AUDIO_OUTPUT_BLOCKER_PASS"
)
add_test(NAME audio_output_clip_control COMMAND audio_output clip-control)
set_tests_properties(audio_output_clip_control PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "AUDIO_OUTPUT_CLIP_CONTROL_PASS"
)
# T-39-03: the core stage is integer-only and host-free.
# Build the control copies as targets in this build, so compiler frontend,
# target, sysroot, flags, and generator configuration match the real adapter.
set(TWX_AUDIO_CONTROL_ROOT "${CMAKE_CURRENT_BINARY_DIR}/audio-timing-controls")
file(READ "${PROJECT_SOURCE_DIR}/hosts/sdl3/presentation.h" TWX_AUDIO_CONTROL_HEADER)
foreach(region baseline NTSC PAL)
  set(dir "${TWX_AUDIO_CONTROL_ROOT}/${region}")
  file(MAKE_DIRECTORY "${dir}/libretro" "${dir}/sdl3")
  foreach(name audio.c audio.h video.h instance.h libretro.h)
    configure_file("${PROJECT_SOURCE_DIR}/hosts/libretro/${name}"
      "${dir}/libretro/${name}" COPYONLY)
  endforeach()
  set(header "${TWX_AUDIO_CONTROL_HEADER}")
  if(NOT region STREQUAL "baseline")
    if(region STREQUAL "NTSC")
      set(original "#define TWX_NTSC_NO_SYNC_BOUND_CLOCKS 72960u")
    else()
      set(original "#define TWX_PAL_NO_SYNC_BOUND_CLOCKS 80256u")
    endif()
    string(FIND "${header}" "${original}" position)
    if(position EQUAL -1)
      message(FATAL_ERROR "AUDIO_TIMING_GUARD_FAIL: ${region} bound changed; update the control")
    endif()
    string(REPLACE "${original}" "#define TWX_${region}_NO_SYNC_BOUND_CLOCKS 100000u" header "${header}")
  endif()
  file(WRITE "${dir}/sdl3/presentation.h" "${header}")
  add_library(audio_timing_control_${region} OBJECT EXCLUDE_FROM_ALL "${dir}/libretro/audio.c")
  set_target_properties(audio_timing_control_${region} PROPERTIES
    C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
  target_include_directories(audio_timing_control_${region} PRIVATE
    "${PROJECT_SOURCE_DIR}/include" "${dir}/sdl3" "${dir}/libretro")
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/hosts/sdl3/presentation.h")
add_test(NAME audio_output_source_guard
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_AUDIO_OUTPUT_SOURCE=${PROJECT_SOURCE_DIR}/src/audio_output.c"
    "-DTWX_BUILD_DIR=${CMAKE_BINARY_DIR}"
    "-DTWX_BUILD_CONFIG=$<CONFIG>"
    "-DTWX_AUDIO_CONTROL_ROOT=${TWX_AUDIO_CONTROL_ROOT}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/audio_output_source_guard.cmake"
)
set_tests_properties(audio_output_source_guard PROPERTIES
  TIMEOUT 60
  RUN_SERIAL TRUE
  PASS_REGULAR_EXPRESSION "AUDIO_OUTPUT_SOURCE_GUARD_PASS"
)

# Phase 39 spectral acceptance: a 65,536-sample Blackman-Harris judge on an
# authored 1 kHz square-wave schedule, with a nearest-sample bypass and an
# injected-spur control that must both fail the same judge.
add_executable(audio_output_spectral machine/test_audio_output_spectral.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/machine/test_audio_output_spectral.c"
)
set_target_properties(audio_output_spectral PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(audio_output_spectral PRIVATE
  "${PROJECT_SOURCE_DIR}/src"
)
target_link_libraries(audio_output_spectral PRIVATE twentysixhundo::core)
twx_enable_test_sanitizers(audio_output_spectral)
if(UNIX)
  target_link_libraries(audio_output_spectral PRIVATE m)
endif()
add_test(NAME audio_output_spectral COMMAND audio_output_spectral)
set_tests_properties(audio_output_spectral PROPERTIES
  TIMEOUT 120
  PASS_REGULAR_EXPRESSION "AUDIO_OUTPUT_SPECTRAL_PASS"
  FAIL_REGULAR_EXPRESSION
    "AUDIO_OUTPUT_SPECTRAL_FAIL|AUDIO_OUTPUT_SPECTRAL_LIMIT|AUDIO_OUTPUT_SPECTRAL_SPUR_ACCEPTED|AUDIO_OUTPUT_SPECTRAL_BYPASS_ACCEPTED"
)
add_test(NAME audio_output_spectral_bypass
  COMMAND audio_output_spectral --bypass)
set_tests_properties(audio_output_spectral_bypass PROPERTIES
  TIMEOUT 120
  PASS_REGULAR_EXPRESSION "AUDIO_OUTPUT_SPECTRAL_BYPASS_PASS"
  FAIL_REGULAR_EXPRESSION
    "AUDIO_OUTPUT_SPECTRAL_FAIL|AUDIO_OUTPUT_SPECTRAL_BYPASS_ACCEPTED"
)

# Phase 59 PAL spectral re-measurement: the same Blackman-Harris/Goertzel judge
# and bypass/spur controls on the PAL color clock (3,546,894 Hz), plus the
# measured PAL/NTSC fundamental ratio asserted within 1e-3 of 0.990878. The
# PAL worst case is re-measured; the NTSC -95.049 dB figure is never carried.
add_executable(pal_audio_spectral machine/test_audio_output_spectral_pal.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/machine/test_audio_output_spectral_pal.c"
)
set_target_properties(pal_audio_spectral PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(pal_audio_spectral PRIVATE
  "${PROJECT_SOURCE_DIR}/src"
)
target_link_libraries(pal_audio_spectral PRIVATE twentysixhundo::core)
twx_enable_test_sanitizers(pal_audio_spectral)
if(UNIX)
  target_link_libraries(pal_audio_spectral PRIVATE m)
endif()
add_test(NAME pal_audio_spectral COMMAND pal_audio_spectral)
set_tests_properties(pal_audio_spectral PROPERTIES
  TIMEOUT 120
  PASS_REGULAR_EXPRESSION "AUDIO_OUTPUT_SPECTRAL_PAL_PASS"
  FAIL_REGULAR_EXPRESSION
    "AUDIO_OUTPUT_SPECTRAL_PAL_FAIL|AUDIO_OUTPUT_SPECTRAL_PAL_LIMIT|AUDIO_OUTPUT_SPECTRAL_PAL_SPUR_ACCEPTED|AUDIO_OUTPUT_SPECTRAL_PAL_BYPASS_ACCEPTED|AUDIO_OUTPUT_SPECTRAL_PAL_RATIO_FAIL"
)
add_test(NAME pal_audio_spectral_bypass
  COMMAND pal_audio_spectral --bypass)
set_tests_properties(pal_audio_spectral_bypass PROPERTIES
  TIMEOUT 120
  PASS_REGULAR_EXPRESSION "AUDIO_OUTPUT_SPECTRAL_PAL_BYPASS_PASS"
  FAIL_REGULAR_EXPRESSION
    "AUDIO_OUTPUT_SPECTRAL_PAL_FAIL|AUDIO_OUTPUT_SPECTRAL_PAL_BYPASS_ACCEPTED"
)

add_executable(ram_copy machine/test_ram_copy.c)
set_target_properties(ram_copy PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_link_libraries(ram_copy PRIVATE twentysixhundo::core)
twx_enable_test_sanitizers(ram_copy)
add_test(NAME ram_copy COMMAND ram_copy)
set_tests_properties(ram_copy PROPERTIES TIMEOUT 10)

add_executable(negative_controls machine/test_negative_controls.c)
set_target_properties(negative_controls PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(negative_controls PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
)
target_link_libraries(negative_controls PRIVATE twentysixhundo::core)
twx_enable_test_sanitizers(negative_controls)

set(TWX_NEGATIVE_FIXTURE_DIR "${CMAKE_CURRENT_BINARY_DIR}/negative-controls")
file(MAKE_DIRECTORY "${TWX_NEGATIVE_FIXTURE_DIR}")
add_test(NAME negative_control_fixture
  COMMAND diagnostic_recipe
    "${TWX_NEGATIVE_FIXTURE_DIR}/diagnostic.bin" boot
)
set_tests_properties(negative_control_fixture PROPERTIES
  FIXTURES_SETUP twx_negative_control_image
  TIMEOUT 10
)
set(TWX_NEGATIVE_CONTROL_ROOT
  "${CMAKE_CURRENT_BINARY_DIR}/check-controls $(touch shell-injection-marker)")
file(MAKE_DIRECTORY "${TWX_NEGATIVE_CONTROL_ROOT}")
add_test(NAME negative_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_NEGATIVE_CONTROL_EXE=$<TARGET_FILE:negative_controls>"
    "-DTWX_NEGATIVE_CONTROL_IMAGE=${TWX_NEGATIVE_FIXTURE_DIR}/diagnostic.bin"
    "-DTWX_CHECK_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/check.cmake"
    "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
    "-DTWX_NEGATIVE_CONTROL_ROOT=${TWX_NEGATIVE_CONTROL_ROOT}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/negative_controls.cmake"
)
set_tests_properties(negative_controls PROPERTIES
  FIXTURES_REQUIRED twx_negative_control_image
  WORKING_DIRECTORY "${TWX_NEGATIVE_CONTROL_ROOT}"
  TIMEOUT 10
)

# Release safety controls: the publisher control groups and the qualification
# controls, run together. UNIX only, and not in sanitized builds: the lane runs
# no compiled project code and would add to the mode nearest its bound.
if(UNIX AND NOT TWX_ENABLE_SANITIZERS)
  add_test(NAME release_controls
    COMMAND sh "${PROJECT_SOURCE_DIR}/tests/release_controls.sh"
      "${CMAKE_COMMAND}" "${TWX_DASM_ARCHIVE}")
  set_tests_properties(release_controls PROPERTIES
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    TIMEOUT 180
    PASS_REGULAR_EXPRESSION "RELEASE_CONTROLS_PASS")
endif()

set(TWX_REQUIRED_INVENTORY_ROOT
  "${CMAKE_CURRENT_BINARY_DIR}/required-inventory controls $(touch shell-injection-marker)")
file(MAKE_DIRECTORY "${TWX_REQUIRED_INVENTORY_ROOT}")
add_test(NAME required_inventory
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_INVENTORY_BUILD_DIR=${PROJECT_BINARY_DIR}"
    "-DTWX_REQUIRED_TESTS_FILE=${PROJECT_SOURCE_DIR}/tests/required-tests.cmake"
    "-DTWX_INVENTORY_CONTROL_ROOT=${TWX_REQUIRED_INVENTORY_ROOT}"
    "-DTWX_CTEST_EXECUTABLE=${CMAKE_CTEST_COMMAND}"
    "-DTWX_INVENTORY_CRASH_EXE=$<TARGET_FILE:negative_controls>"
    "-DTWX_ENABLE_SANITIZERS=${TWX_ENABLE_SANITIZERS}"
    -DTWX_INVENTORY_CONTROL_ONLY=ON
    -P "${PROJECT_SOURCE_DIR}/scripts/verify-required-tests.cmake"
)
set_tests_properties(required_inventory PROPERTIES TIMEOUT 60)

# CORE-03 static guard: the libretro adapter includes only its allowlisted
# headers and the protected native trees match the recorded SHA-256 baseline.
# The positive lane and its three named controls are platform independent, so
# they run in the canonical inventory on both Darwin and Linux.
add_test(NAME libretro_include_guard
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PROJECT_ROOT=${PROJECT_SOURCE_DIR}"
    "-DTWX_BASELINE_FILE=${PROJECT_SOURCE_DIR}/tests/libretro/baseline.sha256"
    "-DTWX_CONTROL_ROOT=${CMAKE_CURRENT_BINARY_DIR}/libretro-include-guard-controls"
    -P "${PROJECT_SOURCE_DIR}/tests/libretro/include_guard.cmake"
)
set_tests_properties(libretro_include_guard PROPERTIES
  TIMEOUT 60
  PASS_REGULAR_EXPRESSION "LIBRETRO_INCLUDE_GUARD_ALL_PASS"
  FAIL_REGULAR_EXPRESSION
    "LIBRETRO_INCLUDE_GUARD_FAIL|LIBRETRO_BASELINE_DRIFT|LIBRETRO_NO_PACING_FAIL|LIBRETRO_ADAPTER_MANIFEST_FAIL")

set(TWX_LIBRETRO_INCLUDE_GUARD_CONTROL_ROOT
  "${CMAKE_CURRENT_BINARY_DIR}/libretro-include-guard-controls")
file(MAKE_DIRECTORY "${TWX_LIBRETRO_INCLUDE_GUARD_CONTROL_ROOT}")
foreach(TWX_LIBRETRO_INCLUDE_CONTROL IN ITEMS
    "forbidden-include|FORBIDDEN_INCLUDE"
    "baseline-drift|BASELINE_DRIFT"
    "baseline-missing-file|BASELINE_MISSING_FILE")
  string(REPLACE "|" ";" TWX_LIBRETRO_INCLUDE_FIELDS
    "${TWX_LIBRETRO_INCLUDE_CONTROL}")
  list(GET TWX_LIBRETRO_INCLUDE_FIELDS 0 TWX_LIBRETRO_INCLUDE_CASE)
  list(GET TWX_LIBRETRO_INCLUDE_FIELDS 1 TWX_LIBRETRO_INCLUDE_MARKER)
  string(REPLACE "-" "_" TWX_LIBRETRO_INCLUDE_LANE
    "${TWX_LIBRETRO_INCLUDE_CASE}")
  add_test(NAME libretro_include_guard_${TWX_LIBRETRO_INCLUDE_LANE}
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_PROJECT_ROOT=${PROJECT_SOURCE_DIR}"
      "-DTWX_BASELINE_FILE=${PROJECT_SOURCE_DIR}/tests/libretro/baseline.sha256"
      "-DTWX_CONTROL_ROOT=${TWX_LIBRETRO_INCLUDE_GUARD_CONTROL_ROOT}"
      -DTWX_SELFTEST=ON
      "-DTWX_CONTROL=${TWX_LIBRETRO_INCLUDE_CASE}"
      -P "${PROJECT_SOURCE_DIR}/tests/libretro/include_guard.cmake"
  )
  set_tests_properties(libretro_include_guard_${TWX_LIBRETRO_INCLUDE_LANE}
    PROPERTIES
      TIMEOUT 60
      PASS_REGULAR_EXPRESSION
        "LIBRETRO_INCLUDE_GUARD_CONTROL_${TWX_LIBRETRO_INCLUDE_MARKER}_PASS"
      FAIL_REGULAR_EXPRESSION "LIBRETRO_INCLUDE_GUARD_FAIL")
endforeach()

if(EXISTS "${PROJECT_SOURCE_DIR}/docs/native-api.md" AND
   EXISTS "${PROJECT_SOURCE_DIR}/docs/libfuturo-fit.md" AND
   EXISTS "${PROJECT_SOURCE_DIR}/tests/fixtures/PROVENANCE.md")
  add_test(NAME contract_documentation
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
      "-DTWX_BANKED_EXECUTABLE=$<TARGET_FILE:cartridge_banked>"
      -DTWX_CHECK_DOCUMENTATION_ONLY=ON
      -P "${PROJECT_SOURCE_DIR}/scripts/check.cmake"
  )
  set_tests_properties(contract_documentation PROPERTIES TIMEOUT 10)
endif()

add_test(NAME beacon_route_control_classifier
  COMMAND "${CMAKE_COMMAND}"
    -DTWX_BEACON_CONTROL_CLASSIFIER_SELF_TEST=ON
    -P "${PROJECT_SOURCE_DIR}/tests/consumer/beacon_relay_control.cmake")
set_tests_properties(beacon_route_control_classifier PROPERTIES TIMEOUT 10)

set(TWX_OPCODE_DOC_ARGS
  "-DTWX_OPCODE_HEADER=${PROJECT_SOURCE_DIR}/tests/oracle/sst_expected_opcodes.h"
  "-DTWX_OPCODE_HARDWARE_DOC=${PROJECT_SOURCE_DIR}/docs/hardware-timing.md"
  "-DTWX_OPCODE_API_DOC=${PROJECT_SOURCE_DIR}/docs/native-api.md")
add_test(NAME opcode_doc_check
  COMMAND "${CMAKE_COMMAND}" ${TWX_OPCODE_DOC_ARGS}
    -P "${PROJECT_SOURCE_DIR}/scripts/opcode-doc-check.cmake")
set_tests_properties(opcode_doc_check PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "OPCODE_DOC_OK supported=151 refused=105")
add_test(NAME perf_baseline_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PROJECT_ROOT=${PROJECT_SOURCE_DIR}"
    "-DTWX_PERF_BASELINE_SCRIPT=${PROJECT_SOURCE_DIR}/scripts/perf-baseline.cmake"
    "-DTWX_PERF_BASELINE_CONTROL_ROOT=${CMAKE_BINARY_DIR}/perf-baseline-controls"
    -P "${PROJECT_SOURCE_DIR}/tests/perf_baseline_controls.cmake")
set_tests_properties(perf_baseline_controls PROPERTIES TIMEOUT 60
  PASS_REGULAR_EXPRESSION "PERF_BASELINE_CONTROLS_PASS")
foreach(_control supported refused count)
  if(_control STREQUAL "count")
    set(_mode wrong-count)
  else()
    set(_mode drop-${_control})
  endif()
  add_test(NAME opcode_doc_drift_${_control}
    COMMAND "${CMAKE_COMMAND}" ${TWX_OPCODE_DOC_ARGS}
      -DTWX_OPCODE_CONTROL=${_mode}
      -P "${PROJECT_SOURCE_DIR}/scripts/opcode-doc-check.cmake")
  set_tests_properties(opcode_doc_drift_${_control} PROPERTIES TIMEOUT 10
    PASS_REGULAR_EXPRESSION "OPCODE_DOC_DRIFT")
endforeach()

set(TWX_PALETTE_DOC_ARGS
  "-DTWX_PALETTE_HEADER=${PROJECT_SOURCE_DIR}/tests/fixtures/palette_expectations.h"
  "-DTWX_PALETTE_DOC=${PROJECT_SOURCE_DIR}/docs/video-presentation.md")
add_test(NAME palette_doc_check
  COMMAND "${CMAKE_COMMAND}" ${TWX_PALETTE_DOC_ARGS}
    -P "${PROJECT_SOURCE_DIR}/scripts/palette-doc-check.cmake")
set_tests_properties(palette_doc_check PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "PALETTE_DOC_OK entries=128")
foreach(_control entry count rgb)
  if(_control STREQUAL "entry")
    set(_mode drop-entry)
  elseif(_control STREQUAL "count")
    set(_mode wrong-count)
  else()
    set(_mode mutate-rgb)
  endif()
  add_test(NAME palette_doc_drift_${_control}
    COMMAND "${CMAKE_COMMAND}" ${TWX_PALETTE_DOC_ARGS}
      -DTWX_PALETTE_CONTROL=${_mode}
      -P "${PROJECT_SOURCE_DIR}/scripts/palette-doc-check.cmake")
  set_tests_properties(palette_doc_drift_${_control} PROPERTIES TIMEOUT 10
    PASS_REGULAR_EXPRESSION "PALETTE_DOC_DRIFT|PALETTE_DOC_COUNT")
endforeach()

# Phase 58: the PAL palette gate reuses the block-scoped doc gate with the PAL
# header and selector, its three expected-side drift controls, a cross-block
# control (the PAL selector against the NTSC header must fail), and the
# committed generator lane that re-checks the frozen table and header.
set(TWX_PALETTE_PAL_DOC_ARGS
  "-DTWX_PALETTE_HEADER=${PROJECT_SOURCE_DIR}/tests/fixtures/palette_pal_expectations.h"
  "-DTWX_PALETTE_DOC=${PROJECT_SOURCE_DIR}/docs/video-presentation.md"
  "-DTWX_PALETTE_NAME=pal")
add_test(NAME palette_pal_doc_check
  COMMAND "${CMAKE_COMMAND}" ${TWX_PALETTE_PAL_DOC_ARGS}
    -P "${PROJECT_SOURCE_DIR}/scripts/palette-doc-check.cmake")
set_tests_properties(palette_pal_doc_check PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "PALETTE_DOC_OK entries=128")
foreach(_control entry count rgb)
  if(_control STREQUAL "entry")
    set(_mode drop-entry)
  elseif(_control STREQUAL "count")
    set(_mode wrong-count)
  else()
    set(_mode mutate-rgb)
  endif()
  add_test(NAME palette_pal_doc_drift_${_control}
    COMMAND "${CMAKE_COMMAND}" ${TWX_PALETTE_PAL_DOC_ARGS}
      -DTWX_PALETTE_CONTROL=${_mode}
      -P "${PROJECT_SOURCE_DIR}/scripts/palette-doc-check.cmake")
  set_tests_properties(palette_pal_doc_drift_${_control} PROPERTIES TIMEOUT 10
    PASS_REGULAR_EXPRESSION "PALETTE_DOC_DRIFT|PALETTE_DOC_COUNT")
endforeach()
add_test(NAME palette_pal_doc_cross_block
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PALETTE_HEADER=${PROJECT_SOURCE_DIR}/tests/fixtures/palette_expectations.h"
    "-DTWX_PALETTE_DOC=${PROJECT_SOURCE_DIR}/docs/video-presentation.md"
    "-DTWX_PALETTE_NAME=pal"
    -P "${PROJECT_SOURCE_DIR}/scripts/palette-doc-check.cmake")
set_tests_properties(palette_pal_doc_cross_block PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "PALETTE_DOC_DRIFT|PALETTE_DOC_COUNT")

add_executable(twx_palette_gen "${PROJECT_SOURCE_DIR}/tools/palette_gen.c")
set_target_properties(twx_palette_gen PROPERTIES
  C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
twx_enable_test_sanitizers(twx_palette_gen)
add_test(NAME palette_pal_generator
  COMMAND twx_palette_gen --check
    --frozen-table "${PROJECT_SOURCE_DIR}/hosts/sdl3/presentation.c"
    --frozen-header "${PROJECT_SOURCE_DIR}/tests/fixtures/palette_pal_expectations.h")
set_tests_properties(palette_pal_generator PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "PALETTE_PAL_GENERATOR_OK")

# T-61-01: the PAL palette derivation and its frozen table site stay integer-only.
add_test(NAME palette_pal_source_guard
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PALETTE_GENERATOR=${PROJECT_SOURCE_DIR}/tools/palette_gen.c"
    "-DTWX_PALETTE_PRESENTATION=${PROJECT_SOURCE_DIR}/hosts/sdl3/presentation.c"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/palette_source_guard.cmake"
)
set_tests_properties(palette_pal_source_guard PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "PALETTE_SOURCE_GUARD_PASS")

# Phase 56: the PAL gate lanes. The document check and the arithmetic lane are
# cheap and self-contained. The admission and order lanes use the staged tool,
# the admitted report and the controls root the canonical check already
# produced, so they are registered only in a tree the check configured.
add_test(NAME pal_doc_check
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PAL_DOC=${PROJECT_SOURCE_DIR}/docs/pal-profile.md"
    -P "${PROJECT_SOURCE_DIR}/scripts/pal-doc-check.cmake")
set_tests_properties(pal_doc_check PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "PAL_DOC_OK")

add_test(NAME pal_doc_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PAL_DOC=${PROJECT_SOURCE_DIR}/docs/pal-profile.md"
    "-DTWX_PAL_DOC_CONTROL=all"
    -P "${PROJECT_SOURCE_DIR}/scripts/pal-doc-check.cmake")
set_tests_properties(pal_doc_controls PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "PAL_DOC_CONTROLS_OK modes=4")

add_test(NAME pal_arithmetic
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PAL_DOC=${PROJECT_SOURCE_DIR}/docs/pal-profile.md"
    -P "${PROJECT_SOURCE_DIR}/tests/pal_arithmetic.cmake")
set_tests_properties(pal_arithmetic PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "PAL_ARITHMETIC_OK")

add_test(NAME pal_arithmetic_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PAL_DOC=${PROJECT_SOURCE_DIR}/docs/pal-profile.md"
    "-DTWX_PAL_ARITHMETIC_CONTROL=all"
    -P "${PROJECT_SOURCE_DIR}/tests/pal_arithmetic.cmake")
set_tests_properties(pal_arithmetic_controls PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "PAL_ARITHMETIC_CONTROLS_OK modes=3")

# Phase 57: the profile-equality guard proves zero profile-equality comparisons
# and exactly 13 capability-flag tests against a pinned path:count allowlist.
# The control lane plants an equality violation and a missing-site source and
# requires the guard's own scan to reject both.
add_test(NAME profile_equality_guard
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_SRC_DIR=${PROJECT_SOURCE_DIR}/src"
    -P "${PROJECT_SOURCE_DIR}/tests/profile_equality_guard.cmake")
set_tests_properties(profile_equality_guard PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "PROFILE_EQUALITY_GUARD_PASS")

add_test(NAME profile_equality_guard_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_SRC_DIR=${PROJECT_SOURCE_DIR}/src"
    "-DTWX_PROFILE_EQUALITY_CONTROL=all"
    -P "${PROJECT_SOURCE_DIR}/tests/profile_equality_guard.cmake")
set_tests_properties(profile_equality_guard_controls PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "PROFILE_EQUALITY_GUARD_CONTROLS_PASS")

# Compare both hosts and their published lists with the native board table.
add_test(NAME host_board_parity
  COMMAND "${CMAKE_COMMAND}" "-DTWX_PROJECT_ROOT=${PROJECT_SOURCE_DIR}"
    -P "${PROJECT_SOURCE_DIR}/tests/host_board_parity.cmake")
set_tests_properties(host_board_parity PROPERTIES TIMEOUT 20
  PASS_REGULAR_EXPRESSION "HOST_BOARD_PARITY_PASS boards=9 surfaces=19"
  FAIL_REGULAR_EXPRESSION "HOST_BOARD_PARITY_FAIL")
add_test(NAME host_board_parity_controls
  COMMAND "${CMAKE_COMMAND}" "-DTWX_PROJECT_ROOT=${PROJECT_SOURCE_DIR}"
    "-DTWX_CONTROL_ROOT=${CMAKE_CURRENT_BINARY_DIR}/host-board-parity-controls"
    -DTWX_CONTROL_MODE=ON -P "${PROJECT_SOURCE_DIR}/tests/host_board_parity.cmake")
set_tests_properties(host_board_parity_controls PROPERTIES TIMEOUT 120
  PASS_REGULAR_EXPRESSION "HOST_BOARD_PARITY_CONTROLS_PASS surfaces=19"
  FAIL_REGULAR_EXPRESSION "HOST_BOARD_PARITY_FAIL")

# Phase 57: the profile/board orthogonality guard proves that no profile
# identity appears in a cartridge source and no board identity appears in the
# profile module. The control lane plants one token on each axis and requires
# the guard's own scan to reject both.
add_test(NAME profile_board_orthogonality
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_SRC_DIR=${PROJECT_SOURCE_DIR}/src"
    -P "${PROJECT_SOURCE_DIR}/tests/profile_board_orthogonality.cmake")
set_tests_properties(profile_board_orthogonality PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "PROFILE_BOARD_ORTHOGONALITY_PASS")

add_test(NAME profile_board_orthogonality_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_SRC_DIR=${PROJECT_SOURCE_DIR}/src"
    "-DTWX_PROFILE_BOARD_CONTROL=all"
    -P "${PROJECT_SOURCE_DIR}/tests/profile_board_orthogonality.cmake")
set_tests_properties(profile_board_orthogonality_controls PROPERTIES TIMEOUT 10
  PASS_REGULAR_EXPRESSION "PROFILE_BOARD_ORTHOGONALITY_CONTROLS_PASS")

add_test(NAME pal_diagnostic_content
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PAL_DIAG_CONTROL=verify"
    "-DTWX_PAL_DIAG_REPORT=${TWX_PAL_DIAG_REPORT}"
    "-DTWX_PAL_DIAG_ROOT=${PROJECT_SOURCE_DIR}"
    -P "${PROJECT_SOURCE_DIR}/tests/pal_diagnostic_content_controls.cmake")
set_tests_properties(pal_diagnostic_content PROPERTIES TIMEOUT 60
  PASS_REGULAR_EXPRESSION "PAL_DIAGNOSTIC_CONTENT_OK")

add_test(NAME pal_diagnostic_content_controls
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PAL_DIAG_CONTROL=all"
    "-DTWX_PAL_DIAG_ROOT=${PROJECT_SOURCE_DIR}"
    "-DTWX_PAL_DIAG_CONTROLS_ROOT=${TWX_PAL_DIAG_CONTROLS_ROOT}"
    "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
    -P "${PROJECT_SOURCE_DIR}/tests/pal_diagnostic_content_controls.cmake")
set_tests_properties(pal_diagnostic_content_controls PROPERTIES TIMEOUT 300
  PASS_REGULAR_EXPRESSION "PAL_DIAGNOSTIC_CONTENT_CONTROLS_OK cases=12")

add_test(NAME pal_diagnostic_order
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_PAL_DIAG_ROOT=${PROJECT_SOURCE_DIR}"
    -P "${PROJECT_SOURCE_DIR}/scripts/pal-expectations-order.cmake")
set_tests_properties(pal_diagnostic_order PROPERTIES TIMEOUT 60
  PASS_REGULAR_EXPRESSION "PAL_DIAGNOSTIC_ORDER_OK|PAL_DIAGNOSTIC_ORDER_DIGEST_PROOF_OK")

# Phase 60 PAL-HOST-01: the warm-machine rendered-alignment lane. The admitted
# PAL diagnostic is warmed past its short-VSYNC section and its published window
# is compared against a lockstep reference built from the recorded raw stream.
# The executable is registered unconditionally so the inventory does not depend
# on the variable; a missing image path is the lane's own HARNESS_FAILURE.
add_executable(pal_region_alignment
  host/pal_region_alignment.c
  fixtures/diagnostic_recipe.c
  "${PROJECT_SOURCE_DIR}/hosts/sdl3/presentation.c"
)
set_target_properties(pal_region_alignment PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(pal_region_alignment PRIVATE
  "${PROJECT_SOURCE_DIR}/hosts/sdl3"
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
  "${PROJECT_SOURCE_DIR}/include"
  "${PROJECT_SOURCE_DIR}/src"
)
target_compile_definitions(pal_region_alignment PRIVATE TWX_FIXTURE_NO_MAIN=1 TWX_TEST_TRACE=1)
target_link_libraries(pal_region_alignment PRIVATE twx_test_core)
twx_enable_test_sanitizers(pal_region_alignment)
add_test(NAME pal_region_alignment
  COMMAND pal_region_alignment "${TWX_PAL_DIAG_IMAGE}")
set_tests_properties(pal_region_alignment PROPERTIES TIMEOUT 60
  PASS_REGULAR_EXPRESSION "PAL_REGION_ALIGNMENT_PASS"
  FAIL_REGULAR_EXPRESSION "PAL_REGION_ALIGNMENT_MISMATCH|HARNESS_FAILURE")
# The control mutates one expected picture code and one expected blank-tail code
# and requires both comparisons to reject, so neither can pass vacuously.
add_test(NAME pal_region_alignment_controls
  COMMAND pal_region_alignment --control all)
set_tests_properties(pal_region_alignment_controls PROPERTIES TIMEOUT 60
  PASS_REGULAR_EXPRESSION "PAL_REGION_ALIGNMENT_CONTROLS_PASS"
  FAIL_REGULAR_EXPRESSION "PAL_REGION_ALIGNMENT_MISMATCH|HARNESS_FAILURE")
add_test(NAME pal_diagnostic_timing COMMAND pal_region_alignment --timing "${TWX_PAL_DIAG_IMAGE}")
add_test(NAME pal_diagnostic_timing_controls COMMAND pal_region_alignment --timing-controls "${TWX_PAL_DIAG_IMAGE}")
set_tests_properties(pal_diagnostic_timing PROPERTIES TIMEOUT 60
  PASS_REGULAR_EXPRESSION "PAL_DIAGNOSTIC_TIMING_PASS pairs=16"
  FAIL_REGULAR_EXPRESSION "PAL_DIAGNOSTIC_TIMING_MISMATCH|HARNESS_FAILURE")
set_tests_properties(pal_diagnostic_timing_controls PROPERTIES TIMEOUT 60
  PASS_REGULAR_EXPRESSION "PAL_DIAGNOSTIC_TIMING_CONTROLS_PASS"
  FAIL_REGULAR_EXPRESSION "PAL_DIAGNOSTIC_TIMING_MISMATCH|HARNESS_FAILURE")

add_executable(diagnostic_perf perf/diagnostic_perf.c)
add_executable(twx_allocation_probe perf/allocation_probe.c)
target_compile_definitions(twx_allocation_probe PRIVATE TWX_TEST_TRACE=1)
target_include_directories(twx_allocation_probe PRIVATE "${PROJECT_SOURCE_DIR}/tests/fixtures")
target_link_libraries(twx_allocation_probe PRIVATE twx_test_core)
set_target_properties(twx_allocation_probe PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
twx_enable_test_sanitizers(twx_allocation_probe)

# Phase 43 EFF-02: the fail-closed zero-allocation advance lane. The probe links
# the instrumented test core so twx_test_allocation_* resolves, and builds the
# authored frame-probe guest itself, so the lane needs no private image.
add_executable(twx_zero_allocation
  perf/zero_allocation.c
  fixtures/diagnostic_recipe.c
)
set_target_properties(twx_zero_allocation PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_compile_definitions(twx_zero_allocation PRIVATE
  TWX_TEST_TRACE=1
  TWX_FIXTURE_NO_MAIN=1
)
target_include_directories(twx_zero_allocation PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
)
target_link_libraries(twx_zero_allocation PRIVATE twx_test_core)
twx_enable_test_sanitizers(twx_zero_allocation)
add_test(NAME zero_allocation_advance COMMAND twx_zero_allocation)
set_tests_properties(zero_allocation_advance PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "ZERO_ALLOCATION_ADVANCE_PASS"
  FAIL_REGULAR_EXPRESSION "not ok"
)
add_test(NAME zero_allocation_injection
  COMMAND twx_zero_allocation --control injection)
set_tests_properties(zero_allocation_injection PROPERTIES
  TIMEOUT 30
  PASS_REGULAR_EXPRESSION "ZERO_ALLOCATION_INJECTION_PASS"
  FAIL_REGULAR_EXPRESSION "not ok"
)

# Phase 43 EFF-02: deterministic work counters under a dated per-workload
# ratchet. The probe links the instrumented test core, builds the authored
# frame-probe guest itself and compares the measured counters with the tracked
# baseline. The observe lane bootstraps the measured bus count before the
# ratchet file pins it.
add_executable(twx_work_ratchet
  perf/work_ratchet.c
  fixtures/diagnostic_recipe.c
)
set_target_properties(twx_work_ratchet PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_compile_definitions(twx_work_ratchet PRIVATE
  TWX_TEST_TRACE=1
  TWX_FIXTURE_NO_MAIN=1
)
target_include_directories(twx_work_ratchet PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
)
target_link_libraries(twx_work_ratchet PRIVATE twx_test_core)
twx_enable_test_sanitizers(twx_work_ratchet)
add_test(NAME work_ratchet
  COMMAND twx_work_ratchet
    "${PROJECT_SOURCE_DIR}/tests/perf/work-ratchet.txt")
set_tests_properties(work_ratchet PROPERTIES
  TIMEOUT 60
  PASS_REGULAR_EXPRESSION "WORK_RATCHET_PASS"
)
add_test(NAME work_ratchet_observe COMMAND twx_work_ratchet --observe)
set_tests_properties(work_ratchet_observe PROPERTIES
  TIMEOUT 60
  PASS_REGULAR_EXPRESSION "WORK_RATCHET_OBSERVE"
)
add_test(NAME work_ratchet_raise
  COMMAND twx_work_ratchet --control raise
    "${PROJECT_SOURCE_DIR}/tests/perf/work-ratchet.txt")
set_tests_properties(work_ratchet_raise PROPERTIES
  TIMEOUT 60
  PASS_REGULAR_EXPRESSION "WORK_RATCHET_RAISE_PASS"
)
add_test(NAME work_ratchet_refuse COMMAND twx_work_ratchet --control refuse)
set_tests_properties(work_ratchet_refuse PROPERTIES
  TIMEOUT 60
  PASS_REGULAR_EXPRESSION "WORK_RATCHET_REFUSE_PASS"
)

# Phase 57: profile identity and capability refactor byte-identity lane. The
# positive mode pins the five pre-refactor NTSC values and the PAL path proof;
# --observe bootstraps the measured values on the pre-refactor tree.
add_executable(twx_profile_identity
  machine/test_profile_identity.c
  fixtures/diagnostic_recipe.c
)
set_target_properties(twx_profile_identity PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_compile_definitions(twx_profile_identity PRIVATE
  TWX_TEST_TRACE=1
  TWX_FIXTURE_NO_MAIN=1
)
target_include_directories(twx_profile_identity PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
)
target_link_libraries(twx_profile_identity PRIVATE twx_test_core)
twx_enable_test_sanitizers(twx_profile_identity)
add_test(NAME profile_identity COMMAND twx_profile_identity)
set_tests_properties(profile_identity PROPERTIES
  TIMEOUT 180
  PASS_REGULAR_EXPRESSION "PROFILE_IDENTITY_PASS"
)
set_target_properties(diagnostic_perf PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
  RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/perf-bin"
  RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PROJECT_BINARY_DIR}/perf-bin"
)
target_include_directories(diagnostic_perf PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/fixtures"
)
target_link_libraries(diagnostic_perf PRIVATE twentysixhundo::core)
twx_enable_test_sanitizers(diagnostic_perf)
if(WIN32)
  target_link_libraries(diagnostic_perf PRIVATE Psapi)
endif()

# --- missingno pinned external self-test cross-check (EVID-06) -------------
add_executable(missingno_selftest machine/test_missingno_selftest.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/machine/test_missingno_selftest.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/missingno/manifest.cmake")
set_target_properties(missingno_selftest PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO)
target_link_libraries(missingno_selftest PRIVATE twentysixhundo::core)
twx_enable_test_sanitizers(missingno_selftest)

set(TWX_MISSINGNO_ADMISSION_DIR
  "${CMAKE_CURRENT_BINARY_DIR}/missingno-admission")
set(TWX_MISSINGNO_RUNTIME_MANIFEST
  "${TWX_MISSINGNO_ADMISSION_DIR}/runtime-manifest.txt")
add_test(NAME missingno_admission
  COMMAND "${CMAKE_COMMAND}"
    "-DTWX_MISSINGNO_FIXTURE_DIR=${PROJECT_SOURCE_DIR}/tests/fixtures/missingno"
    "-DTWX_MISSINGNO_WORK_DIR=${TWX_MISSINGNO_ADMISSION_DIR}"
    "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
    "-DTWX_DASM_EXECUTABLE=${TWX_GAME2048_TOOL}"
    -P "${PROJECT_SOURCE_DIR}/scripts/missingno-admission.cmake")
set_tests_properties(missingno_admission PROPERTIES
  TIMEOUT 180
  FIXTURES_SETUP twx_missingno_admitted
  PASS_REGULAR_EXPRESSION "MISSINGNO_ADMISSION_OK tests=19 selected=19([^0-9]|$)")

add_test(NAME missingno_selftest COMMAND missingno_selftest)
set_tests_properties(missingno_selftest PROPERTIES
  TIMEOUT 180
  FIXTURES_REQUIRED twx_missingno_admitted
  ENVIRONMENT "TWX_MISSINGNO_MANIFEST=${TWX_MISSINGNO_RUNTIME_MANIFEST}"
  PASS_REGULAR_EXPRESSION "MISSINGNO_SELFTEST_PASS tests=19 selected=19([^0-9]|$)")

add_test(NAME missingno_manifest_verify
  COMMAND "${CMAKE_COMMAND}"
    -DTWX_MISSINGNO_MODE=subset
    "-DTWX_MISSINGNO_MANIFEST=${PROJECT_SOURCE_DIR}/tests/fixtures/missingno/manifest.cmake"
    "-DTWX_MISSINGNO_FIXTURE_DIR=${PROJECT_SOURCE_DIR}/tests/fixtures/missingno"
    -P "${PROJECT_SOURCE_DIR}/scripts/missingno-verify.cmake")
set_tests_properties(missingno_manifest_verify PROPERTIES
  TIMEOUT 60
  FIXTURES_SETUP twx_missingno_manifest_verified
  PASS_REGULAR_EXPRESSION "MISSINGNO_VERIFY_SUBSET_OK files=24([^0-9]|$)")

set(TWX_MISSINGNO_CONTROL_ROOT
  "${CMAKE_CURRENT_BINARY_DIR}/missingno-controls")
function(twx_add_missingno_manifest_control TEST_NAME CASE)
  add_test(NAME ${TEST_NAME}
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_MISSINGNO_CONTROL=${CASE}"
      "-DTWX_MISSINGNO_CONTROL_ROOT=${TWX_MISSINGNO_CONTROL_ROOT}"
      "-DTWX_MISSINGNO_SCRIPTS=${PROJECT_SOURCE_DIR}/scripts"
      "-DTWX_MISSINGNO_FIXTURE_SRC=${PROJECT_SOURCE_DIR}/tests/fixtures/missingno"
      -P "${PROJECT_SOURCE_DIR}/tests/missingno_controls.cmake")
  set_tests_properties(${TEST_NAME} PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "MISSINGNO_CONTROL_OK ${CASE}"
    FAIL_REGULAR_EXPRESSION "MISSINGNO_CONTROL_(UNEXPECTED_SUCCESS|WRONG_CODE)")
endfunction()
twx_add_missingno_manifest_control(missingno_manifest_wrong_digest manifest-wrong-digest)
twx_add_missingno_manifest_control(missingno_manifest_missing_file manifest-missing-file)
twx_add_missingno_manifest_control(missingno_manifest_extra_file manifest-extra-file)
twx_add_missingno_manifest_control(missingno_license_altered license-altered)
twx_add_missingno_manifest_control(missingno_notice_missing notice-missing)
twx_add_missingno_manifest_control(missingno_notice_private notice-private)
twx_add_missingno_manifest_control(missingno_screenshot_rejected screenshot-rejected)

function(twx_add_missingno_selftest_control TEST_NAME CASE DIAGNOSTIC)
  add_test(NAME ${TEST_NAME} COMMAND missingno_selftest --control ${CASE})
  set_tests_properties(${TEST_NAME} PROPERTIES
    TIMEOUT 180
    FIXTURES_REQUIRED twx_missingno_admitted
    ENVIRONMENT "TWX_MISSINGNO_MANIFEST=${TWX_MISSINGNO_RUNTIME_MANIFEST}"
    PASS_REGULAR_EXPRESSION "${DIAGNOSTIC}")
endfunction()
twx_add_missingno_selftest_control(missingno_selftest_wrong_verdict
  wrong-verdict "ORACLE_MISMATCH: missingno verdict")
twx_add_missingno_selftest_control(missingno_selftest_missing_image
  missing-image "CONTENT_INPUT_FAILURE: missingno image missing")
twx_add_missingno_selftest_control(missingno_selftest_bad_digest
  bad-digest "CONTENT_INPUT_FAILURE: missingno image digest")
twx_add_missingno_selftest_control(missingno_selftest_no_progress
  no-progress "ORACLE_MISMATCH: no progress")
twx_add_missingno_selftest_control(missingno_selftest_unsupported_stop
  unsupported-stop "ORACLE_MISMATCH: unsupported stop")

add_subdirectory(oracle)

# The private title replay driver is opt-in and deliberately not a CTest lane:
# CI has no fixture directory, so it must never appear in the required
# inventory. The manifest reader lane above is the canonical lane.
if(TWX_BUILD_TITLE_REPLAY_HARNESS)
  add_subdirectory(titles)
endif()

# Phase 43 EFF-01: object-level determinism lint over the dedicated
# uninstrumented core archive (twx_determinism_core). nm and objdump are hard
# requirements, so the lane and its controls are registered only on UNIX hosts.
# Each lane owns a distinct work root so parallel CTest runs cannot collide.
if(UNIX)
  function(twx_add_determinism_lint_lane TEST_NAME WORK_SUFFIX MARKER CONTROL)
    set(_lint_args
      "-DTWX_LINT_ARCHIVE=$<TARGET_FILE:twx_determinism_core>"
      "-DTWX_LINT_CC=${CMAKE_C_COMPILER}"
      "-DTWX_LINT_PLATFORM=${CMAKE_SYSTEM_NAME}"
      "-DTWX_LINT_WORK=${CMAKE_CURRENT_BINARY_DIR}/determinism-lint${WORK_SUFFIX}"
      "-DTWX_LINT_BUILD=${CMAKE_BINARY_DIR}")
    if(NOT CONTROL STREQUAL "")
      list(APPEND _lint_args "-DTWX_LINT_CONTROL=${CONTROL}")
    endif()
    add_test(NAME ${TEST_NAME}
      COMMAND "${CMAKE_COMMAND}" ${_lint_args}
        -P "${PROJECT_SOURCE_DIR}/tests/determinism_lint.cmake")
    set_tests_properties(${TEST_NAME} PROPERTIES
      TIMEOUT 60
      PASS_REGULAR_EXPRESSION "${MARKER}")
  endfunction()

  twx_add_determinism_lint_lane(determinism_lint "" "DETERMINISM_LINT_PASS" "")
  twx_add_determinism_lint_lane(determinism_lint_host_symbol "-host"
    "DETERMINISM_LINT_CONTROL_HOST_PASS" "host")
  twx_add_determinism_lint_lane(determinism_lint_writable_global "-global"
    "DETERMINISM_LINT_CONTROL_GLOBAL_PASS" "global")
  twx_add_determinism_lint_lane(determinism_lint_floating_point "-float"
    "DETERMINISM_LINT_CONTROL_FLOAT_PASS" "float")
  twx_add_determinism_lint_lane(determinism_lint_symbols "-symbols"
    "DETERMINISM_LINT_CONTROL_SYMBOLS_PASS" "symbols")
  twx_add_determinism_lint_lane(determinism_lint_refusals "-refusals"
    "DETERMINISM_LINT_CONTROL_REFUSALS_PASS" "refusals")
endif()
