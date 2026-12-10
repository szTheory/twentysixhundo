cmake_minimum_required(VERSION 3.21)

# Named isolation control for the owner launcher. It proves the launcher refuses
# forced dummy drivers, a dummy/offscreen/empty actual driver, a comma-list that
# contains dummy, bad manifest paths and hash mismatches, while the accept path
# still reaches a stub host with the explicit board and the --check preflight
# reports readiness without execing it.
#
# Every case runs against a copied launcher inside a uniquely owned fake project
# root with a stub probe and a stub host. No production bypass exists, no real
# window is opened, and no human-result marker is emitted.

foreach(REQUIRED TWX_LAUNCHER TWX_DRIVER_PROBE)
  if(NOT DEFINED ${REQUIRED} OR "${${REQUIRED}}" STREQUAL "" OR
     NOT EXISTS "${${REQUIRED}}")
    message(FATAL_ERROR "OWNER_LAUNCH_CONTROL_INPUT: ${REQUIRED}")
  endif()
endforeach()
if(NOT DEFINED TWX_OWNER_LAUNCH_CONTROL_ROOT OR
   "${TWX_OWNER_LAUNCH_CONTROL_ROOT}" STREQUAL "")
  set(TWX_OWNER_LAUNCH_CONTROL_ROOT "${CMAKE_CURRENT_BINARY_DIR}")
endif()
if(NOT IS_DIRECTORY "${TWX_OWNER_LAUNCH_CONTROL_ROOT}")
  message(FATAL_ERROR "OWNER_LAUNCH_CONTROL_INPUT: TWX_OWNER_LAUNCH_CONTROL_ROOT")
endif()

string(RANDOM LENGTH 24 ALPHABET 0123456789abcdef TOKEN)
set(ROOT "${TWX_OWNER_LAUNCH_CONTROL_ROOT}/owner-launch-controls-${TOKEN}")
if(EXISTS "${ROOT}" OR IS_SYMLINK "${ROOT}")
  message(FATAL_ERROR "OWNER_LAUNCH_CONTROL_OWNERSHIP: root exists")
endif()
file(MAKE_DIRECTORY "${ROOT}")
file(WRITE "${ROOT}/.twx-owner-launch-control" "${TOKEN}")

# Remove the owned tree only after re-reading the marker and confirming
# containment. Returns "ok" after removal; otherwise a reason, removing nothing.
function(control_cleanup OUT_STATUS)
  if(NOT EXISTS "${ROOT}/.twx-owner-launch-control")
    set(${OUT_STATUS} "missing-marker" PARENT_SCOPE)
    return()
  endif()
  file(READ "${ROOT}/.twx-owner-launch-control" OWNER)
  file(REAL_PATH "${ROOT}" REAL_ROOT)
  file(REAL_PATH "${TWX_OWNER_LAUNCH_CONTROL_ROOT}" PARENT)
  cmake_path(IS_PREFIX PARENT "${REAL_ROOT}" NORMALIZE WITHIN)
  if(NOT OWNER STREQUAL TOKEN OR NOT WITHIN OR REAL_ROOT STREQUAL PARENT OR
     IS_SYMLINK "${ROOT}")
    set(${OUT_STATUS} "ownership" PARENT_SCOPE)
    return()
  endif()
  file(REMOVE_RECURSE "${ROOT}")
  set(${OUT_STATUS} "ok" PARENT_SCOPE)
endfunction()

# A failing case must not leak the owned temp tree.
function(control_fatal MESSAGE_TEXT)
  control_cleanup(CLEANUP_STATUS)
  message(FATAL_ERROR "${MESSAGE_TEXT} (cleanup=${CLEANUP_STATUS})")
endfunction()

set(PROJECT "${ROOT}/project")
set(PROOF "${PROJECT}/build/owner-proof")
set(COMMIT "0123456789abcdef0123456789abcdef01234567")
set(COMMIT_ROOT "${PROOF}/${COMMIT}")
file(MAKE_DIRECTORY "${PROJECT}/scripts")
file(MAKE_DIRECTORY "${COMMIT_ROOT}/host")
file(MAKE_DIRECTORY "${COMMIT_ROOT}/f6")
file(MAKE_DIRECTORY "${COMMIT_ROOT}/f4")
file(COPY_FILE "${TWX_LAUNCHER}" "${PROJECT}/scripts/launch-beacon-relay.sh")

# Stub probe: prints the requested driver pair, or a raw malformed line.
file(WRITE "${COMMIT_ROOT}/host/twx_sdl3_driver_probe" [=[#!/bin/sh
if [ "${STUB_PROBE_RAW+x}" = "x" ]; then
    printf '%s\n' "$STUB_PROBE_RAW"
    exit 0
fi
printf 'TWX_DRIVER_PROBE: video=%s audio=%s\n' "${STUB_VIDEO-}" "${STUB_AUDIO-}"
]=])
# Stub host: records the arguments the launcher execs it with.
file(WRITE "${COMMIT_ROOT}/host/twx_sdl3_host" [=[#!/bin/sh
printf 'STUB_HOST: %s\n' "$*"
exit 0
]=])
file(CHMOD "${COMMIT_ROOT}/host/twx_sdl3_driver_probe"
  PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
file(CHMOD "${COMMIT_ROOT}/host/twx_sdl3_host"
  PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
file(WRITE "${COMMIT_ROOT}/f6/beacon_relay.bin" "f6 stub image")
file(WRITE "${COMMIT_ROOT}/f4/beacon_relay.bin" "f4 stub image")

function(write_manifest)
  file(SHA256 "${COMMIT_ROOT}/host/twx_sdl3_host" HOST_SHA)
  file(SHA256 "${COMMIT_ROOT}/host/twx_sdl3_driver_probe" PROBE_SHA)
  file(SHA256 "${COMMIT_ROOT}/f6/beacon_relay.bin" F6_SHA)
  file(SHA256 "${COMMIT_ROOT}/f4/beacon_relay.bin" F4_SHA)
  file(WRITE "${COMMIT_ROOT}/identities.txt"
    "commit=${COMMIT}\n"
    "host=host/twx_sdl3_host\n"
    "host_sha256=${HOST_SHA}\n"
    "probe=host/twx_sdl3_driver_probe\n"
    "probe_sha256=${PROBE_SHA}\n"
    "f6=f6/beacon_relay.bin\n"
    "f6_sha256=${F6_SHA}\n"
    "f4=f4/beacon_relay.bin\n"
    "f4_sha256=${F4_SHA}\n")
endfunction()
write_manifest()
file(WRITE "${PROOF}/current" "${COMMIT}\n")

function(refuse_case NAME EXPECTED)
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env ${ARGN}
      sh "${PROJECT}/scripts/launch-beacon-relay.sh" f6
    RESULT_VARIABLE RESULT
    OUTPUT_VARIABLE OUTPUT
    ERROR_VARIABLE ERROR
    TIMEOUT 20)
  set(COMBINED "${OUTPUT}${ERROR}")
  if(RESULT STREQUAL "0" OR NOT COMBINED MATCHES "OWNER_LAUNCH_REFUSED:" OR
     NOT COMBINED MATCHES "${EXPECTED}")
    control_fatal("OWNER_LAUNCH_CONTROL_WRONG_FAILURE: ${NAME}: ${COMBINED}")
  endif()
  message(STATUS "OWNER_LAUNCH_CONTROL_REFUSED: ${NAME}")
endfunction()

function(accept_case NAME)
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env
      --unset=SDL_VIDEO_DRIVER --unset=SDL_AUDIO_DRIVER
      "STUB_VIDEO=cocoa" "STUB_AUDIO=coreaudio"
      sh "${PROJECT}/scripts/launch-beacon-relay.sh" f6
    RESULT_VARIABLE RESULT
    OUTPUT_VARIABLE OUTPUT
    ERROR_VARIABLE ERROR
    TIMEOUT 20)
  set(COMBINED "${OUTPUT}${ERROR}")
  if(NOT RESULT STREQUAL "0" OR NOT OUTPUT MATCHES "STUB_HOST: --rom " OR
     NOT OUTPUT MATCHES "--board f6-16k")
    control_fatal("OWNER_LAUNCH_CONTROL_WRONG_ACCEPT: ${NAME}: ${COMBINED}")
  endif()
  message(STATUS "OWNER_LAUNCH_CONTROL_ACCEPTED: ${NAME}")
endfunction()

function(refuse_check_case NAME EXPECTED)
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env ${ARGN}
      sh "${PROJECT}/scripts/launch-beacon-relay.sh" f6 --check
    RESULT_VARIABLE RESULT
    OUTPUT_VARIABLE OUTPUT
    ERROR_VARIABLE ERROR
    TIMEOUT 20)
  set(COMBINED "${OUTPUT}${ERROR}")
  if(RESULT STREQUAL "0" OR NOT COMBINED MATCHES "OWNER_LAUNCH_REFUSED:" OR
     NOT COMBINED MATCHES "${EXPECTED}")
    control_fatal("OWNER_LAUNCH_CONTROL_WRONG_FAILURE: ${NAME}: ${COMBINED}")
  endif()
  message(STATUS "OWNER_LAUNCH_CONTROL_REFUSED: ${NAME}")
endfunction()

function(check_case NAME)
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env
      --unset=SDL_VIDEO_DRIVER --unset=SDL_AUDIO_DRIVER
      "STUB_VIDEO=cocoa" "STUB_AUDIO=coreaudio"
      sh "${PROJECT}/scripts/launch-beacon-relay.sh" f6 --check
    RESULT_VARIABLE RESULT
    OUTPUT_VARIABLE OUTPUT
    ERROR_VARIABLE ERROR
    TIMEOUT 20)
  set(COMBINED "${OUTPUT}${ERROR}")
  if(NOT RESULT STREQUAL "0" OR
     NOT OUTPUT MATCHES
       "OWNER_LAUNCH_READY: commit=${COMMIT} board=f6-16k video=cocoa audio=coreaudio" OR
     OUTPUT MATCHES "STUB_HOST:")
    control_fatal("OWNER_LAUNCH_CONTROL_WRONG_CHECK: ${NAME}: ${COMBINED}")
  endif()
  message(STATUS "OWNER_LAUNCH_CONTROL_CHECK_READY: ${NAME}")
endfunction()

# 1. The real probe under forced dummy reports the actual dummy drivers.
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E env
    "SDL_VIDEO_DRIVER=dummy" "SDL_AUDIO_DRIVER=dummy" "${TWX_DRIVER_PROBE}"
  RESULT_VARIABLE PROBE_RESULT
  OUTPUT_VARIABLE PROBE_OUTPUT
  ERROR_VARIABLE PROBE_ERROR
  TIMEOUT 20)
if(NOT PROBE_RESULT STREQUAL "0" OR
   NOT PROBE_OUTPUT MATCHES "TWX_DRIVER_PROBE: video=dummy audio=dummy")
  control_fatal("OWNER_LAUNCH_CONTROL_PROBE: ${PROBE_OUTPUT}${PROBE_ERROR}")
endif()
message(STATUS
  "OWNER_LAUNCH_CONTROL_PROBE_DUMMY: real probe reports video=dummy audio=dummy")

# 2. The real launcher refuses forced dummy in the environment.
refuse_case(forced-dummy-env "SDL_VIDEO_DRIVER"
  "SDL_VIDEO_DRIVER=dummy" "SDL_AUDIO_DRIVER=dummy")

# 3. Stub probe reports a dummy video driver with a real audio driver.
refuse_case(stub-video-dummy "video driver"
  --unset=SDL_VIDEO_DRIVER --unset=SDL_AUDIO_DRIVER
  "STUB_VIDEO=dummy" "STUB_AUDIO=coreaudio")

# 4. Stub probe reports a real video driver with a dummy audio driver.
refuse_case(stub-audio-dummy "audio driver"
  --unset=SDL_VIDEO_DRIVER --unset=SDL_AUDIO_DRIVER
  "STUB_VIDEO=cocoa" "STUB_AUDIO=dummy")

# 5. A comma-separated video list that contains dummy is refused.
refuse_case(comma-list-dummy "SDL_VIDEO_DRIVER"
  "SDL_VIDEO_DRIVER=cocoa,dummy" "SDL_AUDIO_DRIVER=coreaudio"
  "STUB_VIDEO=cocoa" "STUB_AUDIO=coreaudio")

# 6. An empty/malformed probe line is refused.
refuse_case(malformed-probe "video driver"
  --unset=SDL_VIDEO_DRIVER --unset=SDL_AUDIO_DRIVER
  "STUB_PROBE_RAW=garbage line")

# 7. An offscreen video driver is not a real window driver.
refuse_case(offscreen-video "video driver"
  --unset=SDL_VIDEO_DRIVER --unset=SDL_AUDIO_DRIVER
  "STUB_VIDEO=offscreen" "STUB_AUDIO=coreaudio")

# 8. The accept path reaches the stub host with the explicit F6 board.
accept_case(real-drivers-accept)

# 8b. The --check preflight reports readiness without execing the host.
check_case(real-drivers-check)

# 8c. The probe's null-driver sentinel is not a real driver.
refuse_case(stub-video-missing "video driver"
  --unset=SDL_VIDEO_DRIVER --unset=SDL_AUDIO_DRIVER
  "STUB_VIDEO=-" "STUB_AUDIO=coreaudio")

# 8d. The --check preflight applies the same driver refusal.
refuse_check_case(check-forced-dummy "SDL_VIDEO_DRIVER"
  "SDL_VIDEO_DRIVER=dummy" "SDL_AUDIO_DRIVER=dummy")
refuse_check_case(check-stub-dummy "video driver"
  --unset=SDL_VIDEO_DRIVER --unset=SDL_AUDIO_DRIVER
  "STUB_VIDEO=dummy" "STUB_AUDIO=coreaudio")

# 9. A missing identities manifest is refused.
file(REMOVE "${COMMIT_ROOT}/identities.txt")
refuse_case(missing-identities "missing identities.txt"
  --unset=SDL_VIDEO_DRIVER --unset=SDL_AUDIO_DRIVER
  "STUB_VIDEO=cocoa" "STUB_AUDIO=coreaudio")
write_manifest()

# 10. An invalid current pointer is refused.
file(WRITE "${PROOF}/current" "not-a-commit\n")
refuse_case(invalid-current "invalid current commit pointer"
  --unset=SDL_VIDEO_DRIVER --unset=SDL_AUDIO_DRIVER
  "STUB_VIDEO=cocoa" "STUB_AUDIO=coreaudio")
file(WRITE "${PROOF}/current" "${COMMIT}\n")

# 11. A host hash mismatch is refused.
file(SHA256 "${COMMIT_ROOT}/host/twx_sdl3_host" REAL_HOST_SHA)
file(READ "${COMMIT_ROOT}/identities.txt" MANIFEST_TEXT)
string(REPLACE "host_sha256=${REAL_HOST_SHA}"
  "host_sha256=0000000000000000000000000000000000000000000000000000000000000000"
  MANIFEST_TEXT "${MANIFEST_TEXT}")
file(WRITE "${COMMIT_ROOT}/identities.txt" "${MANIFEST_TEXT}")
refuse_case(host-hash-mismatch "host hash mismatch"
  --unset=SDL_VIDEO_DRIVER --unset=SDL_AUDIO_DRIVER
  "STUB_VIDEO=cocoa" "STUB_AUDIO=coreaudio")
write_manifest()

# 12. A traversal host path is refused before any artifact is read.
file(READ "${COMMIT_ROOT}/identities.txt" MANIFEST_TEXT)
string(REPLACE "host=host/twx_sdl3_host" "host=../escape" MANIFEST_TEXT "${MANIFEST_TEXT}")
file(WRITE "${COMMIT_ROOT}/identities.txt" "${MANIFEST_TEXT}")
refuse_case(unsafe-host-path "unsafe host path"
  --unset=SDL_VIDEO_DRIVER --unset=SDL_AUDIO_DRIVER
  "STUB_VIDEO=cocoa" "STUB_AUDIO=coreaudio")
write_manifest()

# 13. An absolute host path is refused.
file(READ "${COMMIT_ROOT}/identities.txt" MANIFEST_TEXT)
string(REPLACE "host=host/twx_sdl3_host" "host=/absolute/host" MANIFEST_TEXT "${MANIFEST_TEXT}")
file(WRITE "${COMMIT_ROOT}/identities.txt" "${MANIFEST_TEXT}")
refuse_case(absolute-host-path "unsafe host path"
  --unset=SDL_VIDEO_DRIVER --unset=SDL_AUDIO_DRIVER
  "STUB_VIDEO=cocoa" "STUB_AUDIO=coreaudio")
write_manifest()

# Clean up only after re-reading the marker and confirming containment.
control_cleanup(CLEANUP_STATUS)
if(NOT CLEANUP_STATUS STREQUAL "ok")
  message(FATAL_ERROR
    "OWNER_LAUNCH_CONTROL_OWNERSHIP: cleanup refused (${CLEANUP_STATUS})")
endif()
message(STATUS
  "SDL3_OWNER_LAUNCH_CONTROLS_PASS: 16 launcher refusal, parser matrix, check preflight and accept path")
