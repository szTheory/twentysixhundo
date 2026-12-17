# Snapshot-safe independence evidence for the frozen model gates.
#
# The published repository is a fresh-history snapshot: a clone contains one
# commit per publish, not the local development history. These recorded revision
# ranges and change sets are the evidence the independence gates check when
# history is unavailable. The model digests themselves live in the existing
# lock files and admission manifest, and are also recorded in
# tests/fixtures/PROVENANCE.md.
#
# Keep this file and PROVENANCE.md in sync. Each gate requires its recorded
# baseline, model commit and model digests to appear in PROVENANCE.md, and, when
# the commits are present in the clone, compares the live `git diff` with the
# change set below.

# Frozen TIA object model (Phase 19/20).
set(TWX_INDEPENDENCE_TIA_OBJECT_BASELINE
  "c3857fffb540ba680ccdbce8f94f888d528c91f8")
set(TWX_INDEPENDENCE_TIA_OBJECT_MODEL_COMMIT
  "56eda425d5648658681874afc1c507cd678d9614")
set(TWX_INDEPENDENCE_TIA_OBJECT_CHANGED_PATHS
  "tests/CMakeLists.txt"
  "tests/fixtures/tia_object_anchors.h"
  "tests/fixtures/tia_object_model.h"
  "tests/fixtures/tia_object_model.lock.cmake"
  "tests/fixtures/tia_object_scenarios.h"
  "tests/machine/test_tia_object_model.c"
  "tests/required-tests.cmake"
  "tests/tia_object_model_freeze.cmake"
  "tests/tia_object_model_independence.cmake")

# Documented TIA audio generator (Phase 38).
set(TWX_INDEPENDENCE_TIA_AUDIO_BASELINE
  "4c3806021b8d38d26bb0f2729df4324aaf8be6ae")
set(TWX_INDEPENDENCE_TIA_AUDIO_MODEL_COMMIT
  "d5b8c5720a8cda1fa974bc0c50587dca01e5fd74")
set(TWX_INDEPENDENCE_TIA_AUDIO_CHANGED_PATHS
  "tests/fixtures/tia_audio_anchors.h"
  "tests/fixtures/tia_audio_model.h"
  "tests/fixtures/tia_audio_scenarios.h")

# Beacon Relay live title/start/complete rows (Phase 20).
set(TWX_INDEPENDENCE_BEACON_LIVE_BASELINE
  "706798828fcf3eb50a311d738e1a1dcd201ab0bd")
set(TWX_INDEPENDENCE_BEACON_LIVE_MODEL_COMMIT
  "06d4b4167710d4b07e2eaf72aaf6aaf7f7c5d6a9")
set(TWX_INDEPENDENCE_BEACON_LIVE_CHANGED_PATHS
  "tests/fixtures/PROVENANCE.md"
  "tests/fixtures/beacon_relay/admission.cmake"
  "tests/fixtures/beacon_relay/route_model.h")
