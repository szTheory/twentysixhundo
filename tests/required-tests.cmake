set(TWX_REQUIRED_TESTS
  "e0_guest|core"
  "e0_control_startup|core"
  "e0_control_neighbor|core"
  "e0_control_fixed|core"
  "superchip_f8sc|core"
  "superchip_f6sc|core"
  "superchip_f4sc|core"
  "superchip_control_window_not_modelled|core"
  "superchip_control_write_port_reads_rom|core"
  "superchip_control_single_port_mirror|core"
  "fixture_layout_validation|core"
  "perf_baseline_controls|core"
  "fixture_rebuild|core"
  "game2048_content|core"
  "game2048_replay_static|core"
  "game2048_oracle|core"
  "f8game_oracle|core"
  "f8game_oracle_wrong_expectation|core"
  "f8game_oracle_wrong_picture|core"
  "beacon_relay_model|core"
  "beacon_relay_model_wrong_state|core"
  "beacon_relay_model_wrong_raster|core"
  "beacon_relay_model_wrong_pcm|core"
  "beacon_relay_f6_route|core"
  "beacon_relay_f4_route|core"
  "beacon_relay_layout_controls|core"
  "beacon_relay_content_controls|core"
  "beacon_live_rows_independence|core"
  "f8game_content|core"
  "f8game_content_controls|core"
  "pal_doc_check|core"
  "pal_doc_controls|core"
  "pal_arithmetic|core"
  "pal_arithmetic_controls|core"
  "pal_diagnostic_content|core"
  "pal_diagnostic_content_controls|core"
  "pal_diagnostic_order|core"
  "pal_region_alignment|core"
  "pal_region_alignment_controls|core"
  "pal_diagnostic_timing|core"
  "pal_diagnostic_timing_controls|core"
  "game2048_scenarios|core"
  "game2048_scenario_controls|core"
  "game2048_content_controls|core"
  "provision_dasm_controls|core"
  "sst_json_reader|core"
  "sst_json_reader_wrong_status|core"
  "sst_subset_selector|core"
  "sst_archive_wrong_digest|core"
  "sst_archive_missing|core"
  "sst_provision_controls|core"
  "sst_tree_mismatch|core"
  "sst_manifest_verify|core"
  "sst_manifest_wrong_digest|core"
  "sst_manifest_missing_file|core"
  "sst_manifest_extra_file|core"
  "sst_license_altered|core"
  "sst_notice_missing|core"
  "sst_notice_private|core"
  "sst_oracle_existing|core"
  "sst_oracle_control_flow|core"
  "sst_oracle_indirect|core"
  "sst_oracle_implied|core"
  "sst_oracle_alu|core"
  "sst_oracle_shift|core"
  "sst_oracle_rmw|core"
  "sst_oracle_store|core"
  "sst_oracle_subset|core"
  "sst_oracle_refusal|core"
  "sst_wsync_phase|core"
  "sst_oracle_wrong_expectation|core"
  "sst_oracle_wrong_cycle|core"
  "sst_oracle_wrong_ram|core"
  "sst_oracle_wrong_pc|core"
  "sst_oracle_wrong_s|core"
  "sst_oracle_wrong_x|core"
  "sst_oracle_wrong_y|core"
  "sst_oracle_wrong_p|core"
  "sst_oracle_implied_wrong_p|core"
  "sst_oracle_alu_wrong_expectation|core"
  "sst_oracle_alu_wrong_x|core"
  "sst_oracle_shift_wrong_expectation|core"
  "sst_oracle_shift_wrong_p|core"
  "sst_oracle_rmw_wrong_dummy_write|core"
  "sst_oracle_rmw_wrong_ram|core"
  "sst_oracle_rmw_wrong_cycle|core"
  "sst_oracle_store_wrong_ram|core"
  "sst_oracle_refusal_jam_listed|core"
  "sst_oracle_wrong_cycle_value|core"
  "sst_oracle_wrong_cycle_kind|core"
  "sst_oracle_wrong_tick_count|core"
  "sst_oracle_control_flow_wrong_expectation|core"
  "sst_oracle_indirect_wrong_expectation|core"
  "sst_wsync_phase_wrong_kind|core"
  "sst_oracle_unexpected_refusal|core"
  "sst_oracle_unexpected_execution|core"
  "sst_oracle_wrong_count|core"
  "sst_oracle_missing_vector|core"
  "sst_oracle_missing_expect|core"
  "sst_oracle_bad_expect|core"
  "sst_oracle_overflow_expect|core"
  "cpu_bus_oracle|core"
  "cpu_bus_oracle_wrong_cycle|core"
  "open_bus|core"
  "open_bus_wrong_expectation|core"
  "open_bus_constant_fallback|core"
  "open_bus_wrong_seed|core"
  "open_bus_wrong_legacy_seed|core"
  "open_bus_last_operand|core"
  "io_counter_positive|core"
  "io_counter_zero|core"
  "io_counter_option_off|core"
  "io_counter_invariance|core"
  "cpu_edge_vectors|core"
  "cpu_edge_vectors_wrong_brk_vector_fold|core"
  "cpu_edge_vectors_wrong_jmp_indirect_wrap_fold|core"
  "cpu_edge_vectors_wrong_izx_wrap_and_fold|core"
  "cpu_edge_vectors_wrong_stack_fold_pha|core"
  "cpu_edge_vectors_wrong_rmw_abs_hotspot_order|core"
  "cpu_edge_vectors_wrong_rmw_absx_page_cross|core"
  "cpu_edge_vectors_wrong_rmw_ram_mirror|core"
  "cpu_2048_direct|core"
  "cpu_2048_indexed|core"
  "cpu_2048_floor|core"
  "cpu_2048_controls|core"
  "cpu_2048_direct_wrong_result|core"
  "cpu_2048_direct_wrong_cycle|core"
  "cartridge_2k|core"
  "cartridge_2k_wrong_marker|core"
  "cartridge_banked_tracer|core"
  "cartridge_banked_e0_tracer|core"
  "cartridge_banked_e0_matrix|core"
  "cartridge_banked_e0_snapshot|core"
  "cartridge_banked_sc_ports|core"
  "cartridge_banked_sc_snapshot|core"
  "cartridge_banked_sc_lifecycle|core"
  "cartridge_banked_info|core"
  "cartridge_banked_extents|core"
  "cartridge_banked_hotspots|core"
  "cartridge_banked_policy|core"
  "cartridge_banked_wrong_hotspot_bound_high|core"
  "cartridge_banked_wrong_hotspot_bound_low|core"
  "cartridge_banked_wrong_initial_bank|core"
  "cartridge_banked_cpu_access|core"
  "cartridge_banked_inspection|core"
  "cartridge_banked_cycle_value|core"
  "cartridge_banked_refusal_bank|core"
  "cartridge_banked_wrong_cpu_expectation|core"
  "cartridge_banked_wrong_inspection_switch|core"
  "cartridge_banked_wrong_cycle_value|core"
  "cartridge_banked_wrong_refusal_bank_reset|core"
  "cartridge_banked_wrong_size_inference|core"
  "cartridge_banked_wrong_no_tail_zero|core"
  "cartridge_banked_wrong_commit_before_validate|core"
  "fseries_fixture_layout|core"
  "fseries_fixture_layout_wrong_expectation|core"
  "timed_boot_raster|core"
  "timed_boot_raster_wrong_edge|core"
  "sync_bounds|core"
  "tia_observer|core"
  "tia_compositor|core"
  "tia_compositor_controls|core"
  "tia_compositor_focus22|core"
  "tia_object_model|core"
  "tia_object_model_freeze|core"
  "tia_object_model_controls|core"
  "tia_object_model_independence|core"
  "tia_audio_model|core"
  "tia_audio_model_freeze|core"
  "tia_audio_model_controls|core"
  "tia_audio_model_independence|core"
  "tia_object_compositor|core"
  "tia_object_compositor_controls|core"
  "api_lifecycle_refusal|core"
  "api_lifecycle_refusal_wrong_expectation|core"
  "malformed_inputs|core"
  "malformed_inputs_wrong_expectation|core"
  "exact_budget_capture|core"
  "exact_budget_capture_wrong_result|core"
  "output_refusal|core"
  "snapshot_identity|core"
  "snapshot_contract|core"
  "snapshot_save_refusal|core"
  "snapshot_restore_refusal|core"
  "snapshot_restore_preservation_control|core"
  "snapshot_allocation|core"
  "snapshot_wire|core"
  "snapshot_domains|core"
  "sha256_known_answer|core"
  "audio_semantics|core"
  "audio_output_resampler|core"
  "audio_output_coefficients|core"
  "audio_output_continuity|core"
  "audio_output_blocker|core"
  "audio_output_clip_control|core"
  "audio_output_source_guard|core"
  "audio_output_spectral|core"
  "audio_output_spectral_bypass|core"
  "pal_audio_spectral|core"
  "pal_audio_spectral_bypass|core"
  "ram_copy|core"
  "negative_control_fixture|core"
  "negative_controls|core"
  "contract_documentation|core"
  "opcode_doc_check|core"
  "opcode_doc_drift_supported|core"
  "opcode_doc_drift_refused|core"
  "opcode_doc_drift_count|core"
  "palette_doc_check|core"
  "palette_doc_drift_entry|core"
  "palette_doc_drift_count|core"
  "palette_doc_drift_rgb|core"
  "palette_pal_doc_check|core"
  "palette_pal_doc_drift_entry|core"
  "palette_pal_doc_drift_count|core"
  "palette_pal_doc_drift_rgb|core"
  "palette_pal_doc_cross_block|core"
  "palette_pal_generator|core"
  # Phase 61: the textual integer-only guard for the PAL palette derivation and
  # its frozen table site, with an in-memory planted control. It raises the core
  # inventory from 252 to 253 on UNIX and from 246 to 247 otherwise.
  "palette_pal_source_guard|core"
  "required_inventory|core"
  "missingno_admission|core"
  "missingno_selftest|core"
  "missingno_manifest_verify|core"
  "missingno_manifest_wrong_digest|core"
  "missingno_manifest_missing_file|core"
  "missingno_manifest_extra_file|core"
  "missingno_license_altered|core"
  "missingno_notice_missing|core"
  "missingno_notice_private|core"
  "missingno_screenshot_rejected|core"
  "missingno_selftest_wrong_verdict|core"
  "missingno_selftest_missing_image|core"
  "missingno_selftest_bad_digest|core"
  "missingno_selftest_no_progress|core"
  "missingno_selftest_unsupported_stop|core"
  "guest_boot_progress|consumer"
  "installed_relocated_consumer|consumer"
  "installed_package_version|consumer"
  "installed_package_version_wrong_request|consumer"
  "installed_game2048_prefix|consumer"
  "installed_snapshot_continue_diag_2k|consumer"
  "installed_snapshot_continue_diag_4k|consumer"
  "installed_snapshot_continue_diag_f8|consumer"
  "installed_snapshot_continue_diag_f6|consumer"
  "installed_snapshot_continue_diag_f4|consumer"
  "installed_snapshot_continue_color_2k|consumer"
  "installed_snapshot_continue_color_4k|consumer"
  "installed_snapshot_continue_color_f8|consumer"
  "installed_snapshot_continue_color_f6|consumer"
  "installed_snapshot_continue_color_f4|consumer"
  "installed_snapshot_continue_skip_restore|consumer"
  "installed_open_bus_read|consumer"
  "installed_game2048_controls|consumer"
  "installed_game2048_natural|consumer"
  "installed_game2048_attained|consumer"
  "installed_game2048_no_moves|consumer"
  "installed_game2048_lifecycle|consumer"
  "installed_game2048_play_controls|consumer"
  "installed_audio_acceptance|consumer"
  "P2_input_directions|consumer"
  "P2_input_fire|consumer"
  "P2_input_controls|consumer"
  "input_riot_raster|consumer"
  "console_lifecycle|consumer"
  "P2_console_controls|consumer"
  "P2_riot_ram_ports|consumer"
  "P2_riot_ram_ports_wrong_ddr|consumer"
  "timed_tia_edges|consumer"
  "P2_timing_controls|consumer"
  "installed_cpu_stack_guest|consumer"
  "installed_cpu_stack_guest_wrong_expectation|consumer"
  "installed_cpu_stack_guest_no_progress|consumer"
  "installed_cpu_stack_guest_unsupported_stop|consumer"
  "installed_cpu_edge_guest|consumer"
  "installed_cpu_edge_guest_wrong_expectation|consumer"
  "installed_cpu_edge_guest_no_progress|consumer"
  "installed_cpu_edge_guest_unsupported_stop|consumer"
  "installed_object_probe|consumer"
  "installed_object_probe_wrong_expectation|consumer"
  "installed_object_probe_no_progress|consumer"
  "installed_object_probe_unsupported_stop|consumer"
  "installed_object_probe_wrong_sample|consumer"
  "installed_fseries_f8_reset_any|consumer"
  "installed_fseries_f8_reset_any_wrong_expectation|consumer"
  "installed_fseries_f8_main|consumer"
  "installed_fseries_f8_main_wrong_expectation|consumer"
  "installed_fseries_f8_main_no_progress|consumer"
  "installed_fseries_f8_main_unsupported_stop|consumer"
  "installed_fseries_f8_main_wrong_board|consumer"
  "installed_fseries_f8_main_bank0_vector|consumer"
  "installed_fseries_f6_reset_any|consumer"
  "installed_fseries_f6_reset_any_wrong_expectation|consumer"
  "installed_fseries_f6_main|consumer"
  "installed_fseries_f6_main_wrong_expectation|consumer"
  "installed_fseries_f6_main_no_progress|consumer"
  "installed_fseries_f6_main_unsupported_stop|consumer"
  "installed_fseries_f6_main_wrong_board|consumer"
  "installed_fseries_f6_main_bank0_vector|consumer"
  "installed_fseries_f4_reset_any|consumer"
  "installed_fseries_f4_reset_any_wrong_expectation|consumer"
  "installed_fseries_f4_main|consumer"
  "installed_fseries_f4_main_wrong_expectation|consumer"
  "installed_fseries_f4_main_no_progress|consumer"
  "installed_fseries_f4_main_unsupported_stop|consumer"
  "installed_fseries_f4_main_wrong_board|consumer"
  "installed_fseries_f4_main_bank0_vector|consumer"
  "installed_fseries_replace|consumer"
  "installed_fseries_replace_wrong_expectation|consumer"
  "installed_f8game_boot|consumer"
  "installed_f8game_boot_no_switch|consumer"
  "installed_f8game_frames|consumer"
  "installed_f8game_frames_wrong_expectation|consumer"
  "installed_f8game_replay|consumer"
  "installed_f8game_replay_wrong_expectation|consumer"
  "installed_f8game_replay_no_progress|consumer"
  "installed_f8game_replay_unsupported_stop|consumer"
  "installed_f8game_replay_no_switch|consumer"
  "installed_f8game_replay_missing_output|consumer"
  "installed_f8game_replay_wrong_pixel|consumer"
  "installed_f8game_replay_wrong_audio|consumer"
  "installed_beacon_native_f6_route|consumer"
  "installed_beacon_native_f4_route|consumer"
  "installed_beacon_native_f6_target_bank0|consumer"
  "installed_beacon_native_f6_target_bank1|consumer"
  "installed_beacon_native_f6_target_bank2|consumer"
  "installed_beacon_native_f6_target_bank3|consumer"
  "installed_beacon_native_f4_target_bank0|consumer"
  "installed_beacon_native_f4_target_bank1|consumer"
  "installed_beacon_native_f4_target_bank2|consumer"
  "installed_beacon_native_f4_target_bank3|consumer"
  "installed_beacon_native_f4_target_bank4|consumer"
  "installed_beacon_native_f4_target_bank5|consumer"
  "installed_beacon_native_f4_target_bank6|consumer"
  "installed_beacon_native_f4_target_bank7|consumer"
  "installed_beacon_native_f6_transition_redirect|consumer"
  "installed_beacon_native_f6_transition_missing|consumer"
  "installed_beacon_native_f4_transition_redirect|consumer"
  "installed_beacon_native_f4_transition_missing|consumer"
  "beacon_route_control_classifier|core"
  "diagnostics_api_layout|core"
  "diagnostics_first_fault|core"
  "diagnostics_wrong_stop_site|core"
  "diagnostics_missing_capture|core"
  "diagnostics_ring_wrap|core"
  "diagnostics_overflow_sequence|core"
  "diagnostics_canary_bounds|core"
  "diagnostics_bit_identity|core"
  "diagnostics_snapshot_isolation|core"
  "diagnostics_no_allocation|core"
  "libretro_include_guard|core"
  "libretro_include_guard_forbidden_include|core"
  "libretro_include_guard_baseline_drift|core"
  "libretro_include_guard_baseline_missing_file|core"
  "title_pc_trace|core"
  "title_silent_loop_classifier|core"
  "title_sweep_classifier|core"
  "title_replay_manifest|core"
  "profile_identity|core"
)

# Phase 57: the two textual source guards and their planted-violation control
# lanes. Each guard's positive lane proves the refactor property on the real
# tree; each control lane plants a violating input and requires the guard's own
# scan to reject it. They raise the core inventory from 238 to 242 on UNIX and
# from 232 to 236 otherwise.
list(APPEND TWX_REQUIRED_TESTS
  "profile_equality_guard|core"
  "profile_equality_guard_controls|core"
  "profile_board_orthogonality|core"
  "profile_board_orthogonality_controls|core")

list(APPEND TWX_REQUIRED_TESTS
  "host_board_parity|core"
  "host_board_parity_controls|core")

# Phase 43 EFF-02: the zero-allocation advance lane and its injection control.
# Both are portable C executables that link the instrumented test core.
list(APPEND TWX_REQUIRED_TESTS
  "zero_allocation_advance|core"
  "zero_allocation_injection|core")

# Phase 43 EFF-02: the deterministic work ratchet's positive and observation
# lanes plus its raise and strict-refusal controls.
list(APPEND TWX_REQUIRED_TESTS
  "work_ratchet|core"
  "work_ratchet_observe|core"
  "work_ratchet_raise|core"
  "work_ratchet_refuse|core")

# Phase 43 EFF-01: the determinism lint inspects a dedicated uninstrumented core
# archive with nm and objdump, so its lanes are registered only on UNIX hosts
# and the Windows inventory stays exact.
if(UNIX)
  list(APPEND TWX_REQUIRED_TESTS
    "determinism_lint|core"
    "determinism_lint_host_symbol|core"
    "determinism_lint_writable_global|core"
    "determinism_lint_floating_point|core"
    "determinism_lint_symbols|core"
    "determinism_lint_refusals|core")
endif()

# The release safety controls run no compiled project code, so sanitized builds
# leave them to the regular mode, which publication also requires.
if(UNIX AND NOT TWX_ENABLE_SANITIZERS)
  list(APPEND TWX_REQUIRED_TESTS
    "release_controls|core")
endif()

# Host registrations are separate from the invariant headless inventory.
set(TWX_REQUIRED_HOST_TESTS installed_sdl3_tracer installed_sdl3_build_controls installed_sdl3_presentation installed_sdl3_source_pixels installed_sdl3_video installed_sdl3_files installed_sdl3_controls installed_sdl3_events installed_sdl3_pcm installed_sdl3_pacing installed_sdl3_audio_queue installed_sdl3_perf_controls installed_sdl3_inventory_controls installed_sdl3_f8game installed_sdl3_object_picture)
list(APPEND TWX_REQUIRED_HOST_TESTS installed_sdl3_beacon_f6_route)
list(APPEND TWX_REQUIRED_HOST_TESTS installed_sdl3_beacon_f4_route)
list(APPEND TWX_REQUIRED_HOST_TESTS
  installed_sdl3_beacon_stalled_progress
  installed_sdl3_beacon_wrong_state
  installed_sdl3_beacon_wrong_picture
  installed_sdl3_beacon_wrong_audio
  installed_sdl3_beacon_missing_picture
  installed_sdl3_beacon_missing_audio)
list(APPEND TWX_REQUIRED_HOST_TESTS
  installed_sdl3_object_picture_wrong_pixel
  installed_sdl3_object_picture_missing_readback
  installed_sdl3_object_picture_stale_frame)
list(APPEND TWX_REQUIRED_HOST_TESTS
  installed_sdl3_palette
  installed_sdl3_palette_drift
  installed_sdl3_palette_native_index
  installed_sdl3_palette_machine_unchanged)
list(APPEND TWX_REQUIRED_HOST_TESTS
  installed_sdl3_palette_pal
  installed_sdl3_palette_pal_drift
  installed_sdl3_palette_pal_native_index)
list(APPEND TWX_REQUIRED_HOST_TESTS
  installed_sdl3_pal_presentation
  installed_sdl3_pal_presentation_controls)

# Marker identity is checked against the matching CTest numeric id, never adjacency.
set(TWX_REQUIRED_HOST_MARKERS
  "installed_sdl3_tracer|SDL3_TRACER_PASS"
  "installed_sdl3_build_controls|SDL3_BUILD_CONTROLS_PASS"
  "installed_sdl3_presentation|SDL3_PRESENTATION_PASS"
  "installed_sdl3_source_pixels|SDL3_SOURCE_PIXELS_PASS"
  "installed_sdl3_video|SDL3_VIDEO_PASS"
  "installed_sdl3_files|SDL3_FILES_PASS"
  "installed_sdl3_controls|SDL3_CONTROLS_PASS"
  "installed_sdl3_events|SDL3_EVENTS_PASS"
  "installed_sdl3_pcm|SDL3_PCM_PASS"
  "installed_sdl3_pacing|SDL3_PACING_PASS"
  "installed_sdl3_audio_queue|SDL3_AUDIO_QUEUE_PASS"
  "installed_sdl3_perf_controls|PERF_CONTROLS_PASS"
  "installed_sdl3_inventory_controls|SDL3_INVENTORY_CONTROLS_PASS"
  "installed_sdl3_f8game|SDL3_F8GAME_PASS"
  "installed_sdl3_object_picture|SDL3_OBJECT_PICTURE_PASS")
list(APPEND TWX_REQUIRED_HOST_MARKERS
  "installed_sdl3_beacon_f6_route|SDL3_BEACON_F6_PASS"
  "installed_sdl3_beacon_f4_route|SDL3_BEACON_F4_PASS"
  "installed_sdl3_beacon_stalled_progress|INSTALLED_SDL3_BEACON_STALLED_PROGRESS_PASS"
  "installed_sdl3_beacon_wrong_state|INSTALLED_SDL3_BEACON_WRONG_STATE_PASS"
  "installed_sdl3_beacon_wrong_picture|INSTALLED_SDL3_BEACON_WRONG_PICTURE_PASS"
  "installed_sdl3_beacon_wrong_audio|INSTALLED_SDL3_BEACON_WRONG_AUDIO_PASS"
  "installed_sdl3_beacon_missing_picture|INSTALLED_SDL3_BEACON_MISSING_PICTURE_PASS"
  "installed_sdl3_beacon_missing_audio|INSTALLED_SDL3_BEACON_MISSING_AUDIO_PASS")
list(APPEND TWX_REQUIRED_HOST_MARKERS
  "installed_sdl3_object_picture_wrong_pixel|SDL3_OBJECT_PICTURE_WRONG_PIXEL_PASS"
  "installed_sdl3_object_picture_missing_readback|SDL3_OBJECT_PICTURE_MISSING_READBACK_PASS"
  "installed_sdl3_object_picture_stale_frame|SDL3_OBJECT_PICTURE_STALE_FRAME_PASS")
list(APPEND TWX_REQUIRED_HOST_MARKERS
  "installed_sdl3_palette|SDL3_PALETTE_PASS"
  "installed_sdl3_palette_drift|SDL3_PALETTE_DRIFT_PASS"
  "installed_sdl3_palette_native_index|SDL3_PALETTE_NATIVE_INDEX_PASS"
  "installed_sdl3_palette_machine_unchanged|SDL3_PALETTE_MACHINE_UNCHANGED_PASS")
list(APPEND TWX_REQUIRED_HOST_MARKERS
  "installed_sdl3_palette_pal|SDL3_PALETTE_PAL_PASS"
  "installed_sdl3_palette_pal_drift|SDL3_PALETTE_PAL_DRIFT_PASS"
  "installed_sdl3_palette_pal_native_index|SDL3_PALETTE_PAL_NATIVE_INDEX_PASS")
list(APPEND TWX_REQUIRED_HOST_MARKERS
  "installed_sdl3_pal_presentation|SDL3_PAL_PRESENTATION_PASS"
  "installed_sdl3_pal_presentation_controls|SDL3_PAL_PRESENTATION_CONTROLS_PASS")

# Phase 43 EFF-03: a pinned fake clock that never advances must increment the
# underflow counter and fail the pacing gate predicate.
list(APPEND TWX_REQUIRED_HOST_TESTS installed_sdl3_pacing_starved_clock)
list(APPEND TWX_REQUIRED_HOST_MARKERS
  "installed_sdl3_pacing_starved_clock|SDL3_PACING_STARVED_CLOCK_PASS")

# These integration tests exercise POSIX file semantics (O_NOFOLLOW, regular-file
# admission, temporary staging, and atomic replacement) and POSIX `sh` launcher
# semantics. The host refuses state file operations on other platforms, and the
# launcher is POSIX sh, so CMake registers neither test off UNIX.
if(UNIX)
  list(APPEND TWX_REQUIRED_HOST_TESTS installed_sdl3_state_files)
  list(APPEND TWX_REQUIRED_HOST_MARKERS
    "installed_sdl3_state_files|SDL3_STATE_FILE_REPLACEMENT_PASS")
  list(APPEND TWX_REQUIRED_HOST_TESTS installed_sdl3_owner_launch_controls)
  list(APPEND TWX_REQUIRED_HOST_MARKERS
    "installed_sdl3_owner_launch_controls|SDL3_OWNER_LAUNCH_CONTROLS_PASS")
  list(APPEND TWX_REQUIRED_HOST_TESTS installed_sdl3_first_fault)
  list(APPEND TWX_REQUIRED_HOST_MARKERS
    "installed_sdl3_first_fault|SDL3_FIRST_FAULT_PASS")
  list(APPEND TWX_REQUIRED_HOST_TESTS
    installed_sdl3_board_state
    installed_sdl3_board_state_skipped_restore)
  list(APPEND TWX_REQUIRED_HOST_MARKERS
    "installed_sdl3_board_state|SDL3_BOARD_STATE_PASS"
    "installed_sdl3_board_state_skipped_restore|SDL3_BOARD_STATE_SKIPPED_RESTORE_PASS")
endif()

# Linux-only libretro lanes. These are registered only when the opt-in
# TWX_BUILD_LIBRETRO target is configured on Linux x86_64, so they are kept in a
# separate fail-closed inventory (tests/libretro/verify_libretro_inventory.cmake)
# rather than the platform-independent TWX_REQUIRED_TESTS list. Each name is
# listed exactly once.
set(TWX_REQUIRED_LIBRETRO_TESTS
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
  libretro_palette_option
  libretro_palette_option_pal_value
  libretro_palette_option_machine_changed
  libretro_region_option
  libretro_region_option_wrong_fps
  libretro_region_option_post_load_change
  libretro_region_option_auto
  libretro_video_frame
  libretro_video_frame_partial
  libretro_video_frame_two_frames
  libretro_video_frame_wrong_hash
  libretro_video_rgb565
  libretro_video_rgb565_wrong_truncation
  libretro_video_fallback
  libretro_video_fallback_unbounded
  libretro_audio_frame
  libretro_audio_frame_duplicated_swap
  libretro_audio_frame_wrong_scale
  libretro_audio_frame_dropped_sample
  libretro_audio_frame_duplicated_sample
  libretro_audio_frame_state_reset
  libretro_audio_parity
  libretro_audio_parity_wrong_sample
  libretro_audio_parity_pal
  libretro_audio_parity_pal_wrong_sample
  libretro_audio_lifecycle
  libretro_audio_lifecycle_null_callback
  libretro_audio_lifecycle_missing_stop_silence
  libretro_audio_lifecycle_audio_after_stop
  libretro_audio_lifecycle_pal_stop_silence
  libretro_restore_continuity
  libretro_board_state
  libretro_board_state_skipped_restore
  libretro_savestate
  libretro_savestate_refusal
  libretro_savestate_legacy_extents
  libretro_savestate_legacy_refusal
  libretro_savestate_context
  libretro_savestate_preservation
  libretro_savestate_pcm_control
  libretro_runahead_depth1
  libretro_runahead_depth2
  libretro_runahead_depth3
  libretro_runahead_omitted_load
  libretro_runahead_stale_load
  libretro_runahead_late_input
  libretro_runahead_leaked_audio
  libretro_input_contract
  libretro_input_contract_swapped_reset_select
  libretro_input_contract_extra_descriptor
  libretro_input_contract_missing_descriptor
  libretro_input_contract_polled_twice
  libretro_input_contract_mid_frame_change
  libretro_input_contract_missing_callbacks
  libretro_input_contract_none_device
  libretro_input_reset
  libretro_input_reset_start_reboots
  libretro_latency
  libretro_latency_neutral
  libretro_latency_one_frame_late
  libretro_beacon_f6_route
  libretro_beacon_f4_route
  libretro_beacon_wrong_mapper_f6
  libretro_beacon_wrong_mapper_f4
  libretro_beacon_missing_image
  libretro_beacon_bad_input_mapping_f6
  libretro_beacon_bad_input_mapping_f4
  libretro_core_info_contract
  libretro_core_info_contract_wrong_basename
  libretro_core_info_contract_missing_field
  libretro_core_info_contract_wrong_license
  libretro_core_info_contract_wrong_core_options_version
  libretro_core_info_contract_wrong_savestate
  libretro_core_info_contract_missing_savestate_features
  libretro_core_info_contract_wrong_savestate_features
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
  libretro_release_workflow_missing_package_step
  libretro_release_workflow_release_only_libretro
  libretro_release_workflow_missing_sanitized_canonical
  libretro_release_workflow_missing_checksum_verification
  libretro_release_workflow_checksum_after_publish
  libretro_triage_contract
  libretro_triage_contract_missing_field
  libretro_triage_contract_private_path
  libretro_triage_contract_wrong_mapper
  libretro_triage_contract_missing_evidence_class
  libretro_triage_contract_missing_citation
  libretro_triage_contract_stale_pacing
  libretro_title_control_12
  libretro_triage_contract_content_byte
  # Phase 43 EFF-02: the in-process retro_run zero-allocation lane and its
  # injection and no-op-replay controls, raising the required libretro
  # inventory from 105 to 108.
  libretro_zero_allocation
  libretro_zero_allocation_injection
  libretro_zero_allocation_no_progress
)

# The declared, explicit definition of what the Linux-only observed set must
# NOT contain: the platform-independent include-guard lanes (owned by
# TWX_REQUIRED_TESTS and registered on both platforms) and the libretro_inventory
# lane itself, which Plan 05 registers. Every excluded name must itself be
# registered exactly once.
set(TWX_LIBRETRO_INVENTORY_EXCLUDED_TESTS
  libretro_include_guard
  libretro_include_guard_forbidden_include
  libretro_include_guard_baseline_drift
  libretro_include_guard_baseline_missing_file
  libretro_inventory
)
