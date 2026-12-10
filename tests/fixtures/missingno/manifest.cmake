# Pinned missingno Atari 2600 self-test fixture manifest.
#
# Every digest below is computed from the committed bytes in this directory,
# not from upstream notes. Per-file variables are keyed by the selected path
# with '/', '-' and '.' replaced by '_'; the verifier derives the same key.
# The canonical verifier never downloads and creates no files here.
#
# The image digests are measured build outputs from two independent assemblies
# with the pinned DASM archive. No image is committed.

set(TWX_MISSINGNO_UPSTREAM "https://github.com/ajoneil/missingno-vcs-tests")
set(TWX_MISSINGNO_COMMIT "891c079976a2f68033ca4af2fe2fd85aaf1906c9")
set(TWX_MISSINGNO_COMMIT_DATE "2026-08-09")

set(TWX_MISSINGNO_LICENSE "MIT")
set(TWX_MISSINGNO_COPYRIGHT "Copyright (c) 2026 Andrew O'Neil")
set(TWX_MISSINGNO_LICENSE_SHA256 "01fa4a27b1c83c343b3fedaafc79d922bf7f1282a81641aef80b12ccdc74e214")

set(TWX_MISSINGNO_CLASSIFICATION_RULE "a target-directory .asm is a screenshot test iff a same-stem _<region>.png exists in the pinned tree; otherwise it is a RAM self-test")

set(TWX_MISSINGNO_IMAGE_EXTENT 4096)
set(TWX_MISSINGNO_RESULT_ADDRESS 0x80)
set(TWX_MISSINGNO_CODE_ADDRESS 0x81)
set(TWX_MISSINGNO_OBSERVED_ADDRESS 0x82)
set(TWX_MISSINGNO_EXPECTED_ADDRESS 0x83)
set(TWX_MISSINGNO_PASS_MAGIC 0xA5)
set(TWX_MISSINGNO_FAIL_MAGIC 0x5A)

set(TWX_MISSINGNO_DASM_VERSION "2.20.18")
set(TWX_MISSINGNO_DASM_ARCHIVE_SHA256 "7d10b78096ba7de0ca6f7a4efe42f5696cae015a1fee0980bb64dc8b29e819a1")
set(TWX_MISSINGNO_DASM_VCS_HEADER "machines/atari2600/vcs.h")
set(TWX_MISSINGNO_DASM_VCS_HEADER_SIZE 10753)
set(TWX_MISSINGNO_DASM_VCS_HEADER_SHA256 "ee9492d027ffcd710d641a915f0df5317ff5ad2f202db3f50443aeae777a5b9e")
set(TWX_MISSINGNO_DASM_MACRO_HEADER "machines/atari2600/macro.h")
set(TWX_MISSINGNO_DASM_MACRO_HEADER_SIZE 9028)
set(TWX_MISSINGNO_DASM_MACRO_HEADER_SHA256 "5b7a37c225a97e57075d4b4e8e88c2299680fb7c6e7f7fe55f38c03f6278a4e6")
set(TWX_MISSINGNO_BUILD_FLAGS "-f3 -DNO_ILLEGAL_OPCODES -DTIA_BASE_READ_ADDRESS=$30")
set(TWX_MISSINGNO_BUILD_NOTE "NTSC only; extract machines/atari2600 headers from the pinned DASM archive; assemble with the documented TIA read-register base $30; assemble twice and require byte-identical 4096-byte output")

# Exact selected file set: 5 shared includes and 14 RAM-verdict self-tests.
set(TWX_MISSINGNO_SELECTED
  "include/frame.asm"
  "include/hexfont.asm"
  "include/region.h"
  "include/result.h"
  "include/result_screen.asm"
  "roms/collision/all-pairs.asm"
  "roms/collision/hmove-edge.asm"
  "roms/collision/latches.asm"
  "roms/collision/onset-sweep.asm"
  "roms/collision/per-pixel.asm"
  "roms/tia-render/player-reflect.asm"
  "roms/tia-render/playfield-reflect.asm"
  "roms/tia-render/players.asm"
  "roms/tia-render/positioning.asm"
  "roms/tia-timing/hmove-apply.asm"
  "roms/tia-timing/hmove-line-aligned.asm"
  "roms/tia-timing/hmove-walk.asm"
  "roms/tia-timing/wsync-line-end.asm"
  "roms/tia-timing/wsync.asm")

# Per-file size and SHA-256, generated from the committed bytes.
set(TWX_MISSINGNO_SIZE_include_frame_asm 1896)
set(TWX_MISSINGNO_SHA256_include_frame_asm "98edb964e91680dbbd37ddd12c2de93c310afb7871194e1bf65d87a22afacba0")
set(TWX_MISSINGNO_SIZE_include_hexfont_asm 1897)
set(TWX_MISSINGNO_SHA256_include_hexfont_asm "f8e0383ca68b93ddee01c9d1c7e8a968a7033917fdaac6af603cbc6139b77d00")
set(TWX_MISSINGNO_SIZE_include_region_h 4506)
set(TWX_MISSINGNO_SHA256_include_region_h "c1258f7b85abe1036f16198fa4d5db3baa5b88efe048c102a2e73482a6040674")
set(TWX_MISSINGNO_SIZE_include_result_h 2886)
set(TWX_MISSINGNO_SHA256_include_result_h "6ae388ff832e58abfb0465d2702f28da3685f251d21cbb1190bd2803bed5befd")
set(TWX_MISSINGNO_SIZE_include_result_screen_asm 8287)
set(TWX_MISSINGNO_SHA256_include_result_screen_asm "c4e4a7e67091a2a6f0183bd569596d302bb7b41a6a65aa97f8610651dc62f00e")

set(TWX_MISSINGNO_SIZE_roms_collision_all_pairs_asm 6904)
set(TWX_MISSINGNO_SHA256_roms_collision_all_pairs_asm "12f904581331dc143039a554773b53d5bee0f13abd56971b1c9c8619671194ce")
set(TWX_MISSINGNO_SIZE_roms_collision_hmove_edge_asm 5212)
set(TWX_MISSINGNO_SHA256_roms_collision_hmove_edge_asm "7fee74321992e990a26fd728912359a8c70ab6b9544a94f0fa952c0e3360a5e9")
set(TWX_MISSINGNO_SIZE_roms_collision_latches_asm 5146)
set(TWX_MISSINGNO_SHA256_roms_collision_latches_asm "f3ed4b34285d8dec4f30b7d5c0b3f408c84dcef3d2e261dbcc8c1e39e1078454")
set(TWX_MISSINGNO_SIZE_roms_collision_onset_sweep_asm 5394)
set(TWX_MISSINGNO_SHA256_roms_collision_onset_sweep_asm "63323b335fb5a844e102973278b836ea3df2c7e89de22825b4de4469bb699b15")
set(TWX_MISSINGNO_SIZE_roms_collision_per_pixel_asm 5480)
set(TWX_MISSINGNO_SHA256_roms_collision_per_pixel_asm "8857f8ab7ee486467bb5541b8b0000f2a9fc1efd70e27aedba618c9097662074")

set(TWX_MISSINGNO_SIZE_roms_tia_render_player_reflect_asm 5665)
set(TWX_MISSINGNO_SHA256_roms_tia_render_player_reflect_asm "76a0202b3830f5695a1e7df219ea671b14064854a47090b243be228c9823fd48")
set(TWX_MISSINGNO_SIZE_roms_tia_render_playfield_reflect_asm 3974)
set(TWX_MISSINGNO_SHA256_roms_tia_render_playfield_reflect_asm "b2a18fd11d86b254bd93c238448340998ef59146cddd79de61b23422f10e13eb")
set(TWX_MISSINGNO_SIZE_roms_tia_render_players_asm 4911)
set(TWX_MISSINGNO_SHA256_roms_tia_render_players_asm "6c84c0af96347f3925e17c743f736d42b50d9524aa7967ec26d3c0a878784773")
set(TWX_MISSINGNO_SIZE_roms_tia_render_positioning_asm 5188)
set(TWX_MISSINGNO_SHA256_roms_tia_render_positioning_asm "228d95d03000f69a219c6ad668e64e7f2a62b57b2223ba8a866764d3caf425b9")

set(TWX_MISSINGNO_SIZE_roms_tia_timing_hmove_apply_asm 5106)
set(TWX_MISSINGNO_SHA256_roms_tia_timing_hmove_apply_asm "3c3b8508fe030d62a4a269669a14f0ffaf786a88bb54c4e3a00eba1f1dd8b5e7")
set(TWX_MISSINGNO_SIZE_roms_tia_timing_hmove_line_aligned_asm 3483)
set(TWX_MISSINGNO_SHA256_roms_tia_timing_hmove_line_aligned_asm "1709fda63d9cd435b072067918807c36eb7d5279141b49cc1042de2b668fc76d")
set(TWX_MISSINGNO_SIZE_roms_tia_timing_hmove_walk_asm 4616)
set(TWX_MISSINGNO_SHA256_roms_tia_timing_hmove_walk_asm "a1eaba257dc7e41d7069ef3e82a57eecbf1046b2dd31f761e4595bed497a2377")
set(TWX_MISSINGNO_SIZE_roms_tia_timing_wsync_line_end_asm 4785)
set(TWX_MISSINGNO_SHA256_roms_tia_timing_wsync_line_end_asm "80c1ca9c1cbb4b013c8f41e0486be0b6cf017bb5a5d9b73cfbda0c78ad3dc9b6")
set(TWX_MISSINGNO_SIZE_roms_tia_timing_wsync_asm 2694)
set(TWX_MISSINGNO_SHA256_roms_tia_timing_wsync_asm "3452c09f843de43aab7f59ec72b123e3e8d50f8c8e3737e874d03a70f50c8bb2")

# Expected image SHA-256 per selected self-test, measured from two independent
# assemblies with the pinned DASM archive, -DNO_ILLEGAL_OPCODES and the
# documented TIA read-register base. These are build outputs; no image is
# committed.
set(TWX_MISSINGNO_IMAGE_SHA256_roms_collision_all_pairs_asm "da2ba8d0ae7e09bf3b94e14e168eee073539e7fdab61876bc040f669b570d537")
set(TWX_MISSINGNO_IMAGE_SHA256_roms_collision_hmove_edge_asm "5c60041769b61653726968205df99072e00a23c4587f8f13da4e512ea3507438")
set(TWX_MISSINGNO_IMAGE_SHA256_roms_collision_latches_asm "87e56df75af2341a410e47ede3bf22b02d7612f110033532de49369c5a1b2bc4")
set(TWX_MISSINGNO_IMAGE_SHA256_roms_collision_onset_sweep_asm "3ab9afb32b7c8c7cd1d098bc11d62020a1f8fe9a2470504c18fb67dcc7a983fd")
set(TWX_MISSINGNO_IMAGE_SHA256_roms_collision_per_pixel_asm "c1abf726c11eee8abe87079ac16cafe7ac1073b29f0ec3a86f9fa8672267edab")
set(TWX_MISSINGNO_IMAGE_SHA256_roms_tia_render_player_reflect_asm "8aef0cda53f717a5efa329a435db151ca4fba6d4b91241849db17aa3a5e0c6c9")
set(TWX_MISSINGNO_IMAGE_SHA256_roms_tia_render_playfield_reflect_asm "bc4a6dca717dcd8fd42c436738c89d3bb211244106f1a8fd555e3358d808c069")
set(TWX_MISSINGNO_IMAGE_SHA256_roms_tia_render_players_asm "204a4046975450b1e2496f714fb224d5bb395941e297f936dfec13a8b3988d01")
set(TWX_MISSINGNO_IMAGE_SHA256_roms_tia_render_positioning_asm "a2c6189b6b8131f2c76743893f566f06910bcbbed8a1eabd2bb83011a6af593b")
set(TWX_MISSINGNO_IMAGE_SHA256_roms_tia_timing_hmove_apply_asm "a1a4aab14e5923a4d02ce4e7f7ea1d765701cf9ec340108f701a619ccb5750c4")
set(TWX_MISSINGNO_IMAGE_SHA256_roms_tia_timing_hmove_line_aligned_asm "fec81975fdb5a6e6e3f09dc28688e0f3eb231bdd61726612ddb891f50e8e4604")
set(TWX_MISSINGNO_IMAGE_SHA256_roms_tia_timing_hmove_walk_asm "8b24780a38dd55b049c6672115f65cd431e46ee9d3785d3a71066174e7c2f771")
set(TWX_MISSINGNO_IMAGE_SHA256_roms_tia_timing_wsync_line_end_asm "ebe996713ddef9d1327429130a0c67c9e12ccd4a93d06837adc619537b6740db")
set(TWX_MISSINGNO_IMAGE_SHA256_roms_tia_timing_wsync_asm "281cf81f8b573a39faa48125f4be1ae4e3fb5cb4fdc328eea269d121a5761ea2")
