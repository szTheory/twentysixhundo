add_executable(sst_subset sst_subset.c sst_json.c)
set_target_properties(sst_subset PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(sst_subset PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
twx_enable_test_sanitizers(sst_subset)

set(TWX_SST_SELFTEST_DIR "${CMAKE_CURRENT_BINARY_DIR}/sst_selftest")
file(MAKE_DIRECTORY "${TWX_SST_SELFTEST_DIR}")
add_test(NAME sst_subset_selector
  COMMAND sst_subset selftest "${TWX_SST_SELFTEST_DIR}")
set_tests_properties(sst_subset_selector PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "SST_SUBSET_SELFTEST_PASS"
)

add_executable(test_sst_json test_sst_json.c sst_json.c)
set_target_properties(test_sst_json PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(test_sst_json PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
twx_enable_test_sanitizers(test_sst_json)
add_test(NAME sst_json_reader COMMAND test_sst_json)
set_tests_properties(sst_json_reader PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "SST_JSON_PASS cases="
)
add_test(NAME sst_json_reader_wrong_status COMMAND test_sst_json --wrong-status)
set_tests_properties(sst_json_reader_wrong_status PROPERTIES
  TIMEOUT 10
  PASS_REGULAR_EXPRESSION "ORACLE_MISMATCH"
)

# SingleStepTests data-layer controls (offline; synthetic inputs only).
set(TWX_SST_CONTROL_ROOT "${CMAKE_CURRENT_BINARY_DIR}/sst_controls")
function(twx_add_sst_control TEST_NAME CASE EXPECTED)
  add_test(NAME ${TEST_NAME}
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_SST_CONTROL=${CASE}"
      "-DTWX_SST_CONTROL_ROOT=${TWX_SST_CONTROL_ROOT}"
      "-DTWX_SST_SCRIPTS=${PROJECT_SOURCE_DIR}/scripts"
      "-DTWX_SST_SUBSET_TOOL=$<TARGET_FILE:sst_subset>"
      "-DTWX_SST_FIXTURE_SRC=${PROJECT_SOURCE_DIR}/tests/fixtures/sst6502"
      -P "${PROJECT_SOURCE_DIR}/tests/sst_controls.cmake")
  set_tests_properties(${TEST_NAME} PROPERTIES
    TIMEOUT 30
    PASS_REGULAR_EXPRESSION "SST_CONTROL_PASS ${CASE}"
    FAIL_REGULAR_EXPRESSION "SST_CONTROL_(UNEXPECTED_SUCCESS|WRONG_CODE|SIDE_EFFECT)")
endfunction()

twx_add_sst_control(sst_archive_wrong_digest archive-wrong-digest SST_ARCHIVE_HASH)
twx_add_sst_control(sst_archive_missing archive-missing SST_ARCHIVE_MISSING)
twx_add_sst_control(sst_provision_controls provision-all SST_DEST_UNSAFE)
twx_add_sst_control(sst_tree_mismatch provision-tree-mismatch SST_TREE_MISMATCH)

# Canonical offline verification of the committed SingleStepTests subset.
add_test(NAME sst_manifest_verify
  COMMAND "${CMAKE_COMMAND}"
    -DTWX_SST_MODE=subset
    "-DTWX_SST_MANIFEST=${PROJECT_SOURCE_DIR}/tests/fixtures/sst6502/manifest.cmake"
    "-DTWX_SST_VECTOR_DIR=${PROJECT_SOURCE_DIR}/tests/fixtures/sst6502/vectors"
    "-DTWX_SST_FIXTURE_DIR=${PROJECT_SOURCE_DIR}/tests/fixtures/sst6502"
    "-DTWX_SST_AUDIT_TOOL=$<TARGET_FILE:sst_subset>"
    -P "${PROJECT_SOURCE_DIR}/scripts/sst-verify.cmake")
set_tests_properties(sst_manifest_verify PROPERTIES
  TIMEOUT 60
  FIXTURES_SETUP sst_vectors_verified
  PASS_REGULAR_EXPRESSION "SST_VERIFY_SUBSET_OK files=151"
)

twx_add_sst_control(sst_manifest_wrong_digest manifest-wrong-digest SST_MANIFEST_DIGEST)
twx_add_sst_control(sst_manifest_missing_file manifest-missing-file SST_MANIFEST_MISSING)
twx_add_sst_control(sst_manifest_extra_file manifest-extra-file SST_MANIFEST_EXTRA)
twx_add_sst_control(sst_license_altered license-altered SST_LICENSE_ALTERED)
twx_add_sst_control(sst_notice_missing notice-missing SST_NOTICE_MISSING)
twx_add_sst_control(sst_notice_private notice-private SST_NOTICE_PRIVATE)

# Flat-bus CPU oracle runner (test-only; compiles the production CPU against a
# runner-owned test bus and links no core target).
add_executable(sst_runner sst_runner.c sst_bus.c sst_json.c
  "${PROJECT_SOURCE_DIR}/src/cpu6507.c"
  "${PROJECT_SOURCE_DIR}/src/diagnostics.c")
set_target_properties(sst_runner PROPERTIES
  C_STANDARD 17
  C_STANDARD_REQUIRED YES
  C_EXTENSIONS NO
)
target_include_directories(sst_runner PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/src"
  "${PROJECT_SOURCE_DIR}/include")
twx_enable_test_sanitizers(sst_runner)

# Oracle runner tests. The positive runs need the verified committed subset.
set(TWX_SST_VECTORS "${PROJECT_SOURCE_DIR}/tests/fixtures/sst6502/vectors")
set(TWX_SST_EMPTY_VECTORS "${CMAKE_CURRENT_BINARY_DIR}/sst_empty_vectors")
file(MAKE_DIRECTORY "${TWX_SST_EMPTY_VECTORS}")

function(twx_add_sst_runner_test TEST_NAME PASS_REGEX NEEDS_FIXTURE POSITIVE)
  add_test(NAME ${TEST_NAME} COMMAND sst_runner ${ARGN})
  set_tests_properties(${TEST_NAME} PROPERTIES
    TIMEOUT 60
    PASS_REGULAR_EXPRESSION "${PASS_REGEX}")
  if(POSITIVE)
    set_property(TEST ${TEST_NAME} APPEND PROPERTY
      FAIL_REGULAR_EXPRESSION "ORACLE_(MISMATCH|VECTOR|COUNT)")
  endif()
  if(NEEDS_FIXTURE)
    set_property(TEST ${TEST_NAME} APPEND PROPERTY
      FIXTURES_REQUIRED sst_vectors_verified)
  endif()
endfunction()

twx_add_sst_runner_test(sst_oracle_existing
  "SST_ORACLE_PASS group=existing opcodes=62 tests=1984" TRUE TRUE
  --vectors "${TWX_SST_VECTORS}" --group existing --expect-per-opcode 32)
twx_add_sst_runner_test(sst_oracle_control_flow
  "SST_ORACLE_PASS group=control_flow opcodes=9 tests=288" TRUE TRUE
  --vectors "${TWX_SST_VECTORS}" --group control_flow --expect-per-opcode 32)
twx_add_sst_runner_test(sst_oracle_indirect
  "SST_ORACLE_PASS group=indirect opcodes=16 tests=512" TRUE TRUE
  --vectors "${TWX_SST_VECTORS}" --group indirect --expect-per-opcode 32)
twx_add_sst_runner_test(sst_oracle_implied
  "SST_ORACLE_PASS group=implied opcodes=3 tests=96" TRUE TRUE
  --vectors "${TWX_SST_VECTORS}" --group implied --expect-per-opcode 32)
twx_add_sst_runner_test(sst_oracle_alu
  "SST_ORACLE_PASS group=alu opcodes=35 tests=1120" TRUE TRUE
  --vectors "${TWX_SST_VECTORS}" --group alu --expect-per-opcode 32)
twx_add_sst_runner_test(sst_oracle_shift
  "SST_ORACLE_PASS group=shift opcodes=4 tests=128" TRUE TRUE
  --vectors "${TWX_SST_VECTORS}" --group shift --expect-per-opcode 32)
twx_add_sst_runner_test(sst_oracle_rmw
  "SST_ORACLE_PASS group=rmw opcodes=18 tests=576" TRUE TRUE
  --vectors "${TWX_SST_VECTORS}" --group rmw --expect-per-opcode 32)
twx_add_sst_runner_test(sst_oracle_store
  "SST_ORACLE_PASS group=store opcodes=5 tests=160" TRUE TRUE
  --vectors "${TWX_SST_VECTORS}" --group store --expect-per-opcode 32)
twx_add_sst_runner_test(sst_oracle_subset
  "SST_ORACLE_PASS group=all opcodes=151 tests=4832" TRUE TRUE
  --vectors "${TWX_SST_VECTORS}" --group all --expect-per-opcode 32)
twx_add_sst_runner_test(sst_oracle_refusal
  "SST_REFUSAL_PASS supported=151 refused=105 jam=refused" TRUE TRUE --refusal)
twx_add_sst_runner_test(sst_wsync_phase
  "SST_WSYNC_PASS opcodes=151" TRUE TRUE
  --vectors "${TWX_SST_VECTORS}" --wsync-phase)
twx_add_sst_runner_test(sst_oracle_wrong_expectation
  "ORACLE_MISMATCH[^\n]*final a" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group existing --expect-per-opcode 32 --control=wrong-expectation)
twx_add_sst_runner_test(sst_oracle_wrong_cycle
  "ORACLE_MISMATCH[^\n]*cycle 0 address" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group existing --expect-per-opcode 32 --control=wrong-cycle)
twx_add_sst_runner_test(sst_oracle_wrong_ram
  "ORACLE_MISMATCH[^\n]*final ram" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group existing --expect-per-opcode 32 --control=wrong-ram)
twx_add_sst_runner_test(sst_oracle_wrong_pc
  "ORACLE_MISMATCH[^\n]*field=final pc" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group control_flow --expect-per-opcode 32 --control=wrong-pc)
twx_add_sst_runner_test(sst_oracle_wrong_s
  "ORACLE_MISMATCH[^\n]*field=final s " TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group control_flow --expect-per-opcode 32 --control=wrong-s)
twx_add_sst_runner_test(sst_oracle_wrong_x
  "ORACLE_MISMATCH[^\n]*field=final x" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group existing --expect-per-opcode 32 --control=wrong-x)
twx_add_sst_runner_test(sst_oracle_wrong_y
  "ORACLE_MISMATCH[^\n]*field=final y" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group indirect --expect-per-opcode 32 --control=wrong-y)
twx_add_sst_runner_test(sst_oracle_wrong_p
  "ORACLE_MISMATCH[^\n]*field=final p" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group control_flow --expect-per-opcode 32 --control=wrong-p)
twx_add_sst_runner_test(sst_oracle_implied_wrong_p
  "ORACLE_MISMATCH[^\n]*field=final p" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group implied --expect-per-opcode 32 --control=wrong-p)
twx_add_sst_runner_test(sst_oracle_alu_wrong_expectation
  "ORACLE_MISMATCH[^\n]*field=final a" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group alu --expect-per-opcode 32 --control=wrong-expectation)
twx_add_sst_runner_test(sst_oracle_alu_wrong_x
  "ORACLE_MISMATCH[^\n]*field=final x" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group alu --expect-per-opcode 32 --control=wrong-x)
twx_add_sst_runner_test(sst_oracle_shift_wrong_expectation
  "ORACLE_MISMATCH[^\n]*field=final a" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group shift --expect-per-opcode 32 --control=wrong-expectation)
twx_add_sst_runner_test(sst_oracle_shift_wrong_p
  "ORACLE_MISMATCH[^\n]*field=final p" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group shift --expect-per-opcode 32 --control=wrong-p)
twx_add_sst_runner_test(sst_oracle_rmw_wrong_dummy_write
  "ORACLE_MISMATCH[^\n]*field=cycle [0-9]+ value" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group rmw --expect-per-opcode 32 --control=wrong-dummy-write)
twx_add_sst_runner_test(sst_oracle_rmw_wrong_ram
  "ORACLE_MISMATCH[^\n]*field=final ram" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group rmw --expect-per-opcode 32 --control=wrong-ram)
twx_add_sst_runner_test(sst_oracle_rmw_wrong_cycle
  "ORACLE_MISMATCH[^\n]*cycle 0 address" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group rmw --expect-per-opcode 32 --control=wrong-cycle)
twx_add_sst_runner_test(sst_oracle_store_wrong_ram
  "ORACLE_MISMATCH[^\n]*field=final ram" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group store --expect-per-opcode 32 --control=wrong-ram)
twx_add_sst_runner_test(sst_oracle_refusal_jam_listed
  "ORACLE_MISMATCH: unexpected refusal opcode=02" FALSE FALSE
  --refusal --control=jam-listed)
twx_add_sst_runner_test(sst_oracle_wrong_cycle_value
  "ORACLE_MISMATCH[^\n]*field=cycle 0 value" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group indirect --expect-per-opcode 32 --control=wrong-cycle-value)
twx_add_sst_runner_test(sst_oracle_wrong_cycle_kind
  "ORACLE_MISMATCH[^\n]*field=cycle 0 kind" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group control_flow --expect-per-opcode 32 --control=wrong-kind)
twx_add_sst_runner_test(sst_oracle_wrong_tick_count
  "ORACLE_MISMATCH[^\n]*field=tick count" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group indirect --expect-per-opcode 32 --control=wrong-tick-count)
twx_add_sst_runner_test(sst_oracle_control_flow_wrong_expectation
  "ORACLE_MISMATCH[^\n]*field=final a" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group control_flow --expect-per-opcode 32 --control=wrong-expectation)
twx_add_sst_runner_test(sst_oracle_indirect_wrong_expectation
  "ORACLE_MISMATCH[^\n]*field=final a" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group indirect --expect-per-opcode 32 --control=wrong-expectation)
twx_add_sst_runner_test(sst_wsync_phase_wrong_kind
  "ORACLE_MISMATCH[^\n]*field=wsync write proceeds" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --wsync-phase --control=wrong-kind)
twx_add_sst_runner_test(sst_oracle_unexpected_refusal
  "ORACLE_MISMATCH: unexpected refusal" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group existing --expect-per-opcode 32 --control=unexpected-refusal)
twx_add_sst_runner_test(sst_oracle_unexpected_execution
  "ORACLE_MISMATCH: unexpected execution" FALSE FALSE
  --refusal --control=unexpected-execution)
twx_add_sst_runner_test(sst_oracle_wrong_count
  "ORACLE_COUNT: opcode=[0-9a-f][0-9a-f] expected=33 actual=32" TRUE FALSE
  --vectors "${TWX_SST_VECTORS}" --group existing --expect-per-opcode 33)
twx_add_sst_runner_test(sst_oracle_missing_vector
  "ORACLE_VECTOR_MISSING" FALSE FALSE
  --vectors "${TWX_SST_EMPTY_VECTORS}" --group existing --expect-per-opcode 32)
# A vector run must state the pinned per-opcode count; without it a truncated
# directory would pass, so the runner refuses the invocation outright.
twx_add_sst_runner_test(sst_oracle_missing_expect
  "ORACLE_USAGE: --expect-per-opcode is required" FALSE FALSE
  --vectors "${TWX_SST_VECTORS}" --group existing)
twx_add_sst_runner_test(sst_oracle_bad_expect
  "ORACLE_USAGE: --expect-per-opcode needs a decimal number" FALSE FALSE
  --vectors "${TWX_SST_VECTORS}" --group existing --expect-per-opcode 32x)
twx_add_sst_runner_test(sst_oracle_overflow_expect
  "ORACLE_USAGE: --expect-per-opcode needs a decimal number" FALSE FALSE
  --vectors "${TWX_SST_VECTORS}" --group existing
  --expect-per-opcode 99999999999999999999999)
