cmake_minimum_required(VERSION 3.21)

get_filename_component(TWX_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." REALPATH)
foreach(TWX_INPUT IN ITEMS TWX_DASM_ARCHIVE TWX_GAME2048_ADMISSION_REPORT
    TWX_GAME2048_LISTING TWX_DASM_EXECUTABLE TWX_DASM_PROVENANCE)
  if(NOT DEFINED ${TWX_INPUT} OR NOT EXISTS "${${TWX_INPUT}}" OR
     IS_DIRECTORY "${${TWX_INPUT}}" OR IS_SYMLINK "${${TWX_INPUT}}")
    message(FATAL_ERROR "REPLAY_CONTROL_FAILURE: required regular input ${TWX_INPUT} is missing")
  endif()
  get_filename_component(${TWX_INPUT} "${${TWX_INPUT}}" ABSOLUTE)
endforeach()
string(RANDOM LENGTH 24 ALPHABET 0123456789abcdef TWX_TOKEN)
set(TWX_CONTROL_ROOT "${TWX_ROOT}/build/replay-controls-${TWX_TOKEN}")
if(IS_SYMLINK "${TWX_ROOT}/build" OR EXISTS "${TWX_CONTROL_ROOT}" OR
   IS_SYMLINK "${TWX_CONTROL_ROOT}")
  message(FATAL_ERROR "REPLAY_CONTROL_FAILURE: control output root is unsafe")
endif()
file(MAKE_DIRECTORY "${TWX_CONTROL_ROOT}")
file(WRITE "${TWX_CONTROL_ROOT}/.owner" "${TWX_TOKEN}\n")
set(TWX_CANARY "${TWX_CONTROL_ROOT}/marker")
file(WRITE "${TWX_CANARY}" "unchanged\n")
file(READ "${TWX_GAME2048_ADMISSION_REPORT}" TWX_REPORT)
file(READ "${TWX_DASM_PROVENANCE}" TWX_PROVENANCE)

function(twx_replay_control NAME REPORT PROVENANCE LISTING EXECUTABLE EXPECTED)
  set(TWX_CASE_ROOT "${TWX_CONTROL_ROOT}/${NAME}")
  file(MAKE_DIRECTORY "${TWX_CASE_ROOT}")
  file(WRITE "${TWX_CASE_ROOT}/report.cmake" "${REPORT}")
  file(WRITE "${TWX_CASE_ROOT}/provenance.cmake" "${PROVENANCE}")
  execute_process(COMMAND "${CMAKE_COMMAND}"
    "-DTWX_DASM_ARCHIVE=${TWX_DASM_ARCHIVE}"
    "-DTWX_GAME2048_ADMISSION_REPORT=${TWX_CASE_ROOT}/report.cmake"
    "-DTWX_GAME2048_LISTING=${LISTING}"
    "-DTWX_DASM_EXECUTABLE=${EXECUTABLE}"
    "-DTWX_DASM_PROVENANCE=${TWX_CASE_ROOT}/provenance.cmake"
    -P "${TWX_ROOT}/scripts/verify-game2048-replay.cmake"
    TIMEOUT 5 RESULT_VARIABLE TWX_RESULT OUTPUT_VARIABLE TWX_OUTPUT
    ERROR_VARIABLE TWX_ERROR)
  file(READ "${TWX_CANARY}" TWX_MARKER)
  if(NOT TWX_MARKER STREQUAL "unchanged\n")
    message(FATAL_ERROR "REPLAY_CONTROL_FAILURE: ${NAME} executed metadata")
  endif()
  set(TWX_TEXT "${TWX_OUTPUT}${TWX_ERROR}")
  if(EXPECTED STREQUAL "PASS")
    if(NOT "${TWX_RESULT}" STREQUAL "0" OR
       NOT TWX_TEXT MATCHES "REPLAY_STATIC_PASS:" OR
       NOT TWX_TEXT MATCHES "REPLAY_STATIC_INPUT: reusing")
      message(FATAL_ERROR "REPLAY_CONTROL_FAILURE: positive reuse failed\n${TWX_TEXT}")
    endif()
    message(STATUS "${TWX_OUTPUT}")
  elseif(NOT "${TWX_RESULT}" MATCHES "^[1-9][0-9]*$" OR
         NOT TWX_TEXT MATCHES "${EXPECTED}:")
    message(FATAL_ERROR "REPLAY_CONTROL_FAILURE: ${NAME} expected ${EXPECTED}, got ${TWX_RESULT}\n${TWX_TEXT}")
  endif()
  message(STATUS "REPLAY_CONTROL_PASS: ${NAME}; ${EXPECTED}; metadata marker unchanged")
endfunction()

twx_replay_control(positive "${TWX_REPORT}" "${TWX_PROVENANCE}"
  "${TWX_GAME2048_LISTING}" "${TWX_DASM_EXECUTABLE}" PASS)
foreach(TWX_KIND IN ITEMS report provenance)
  if(TWX_KIND STREQUAL "report")
    set(TWX_ORIGINAL "${TWX_REPORT}")
    set(TWX_FIRST "set(CONTENT_ADMITTED TRUE)\n")
  else()
    set(TWX_ORIGINAL "${TWX_PROVENANCE}")
    set(TWX_FIRST "set(TWX_DASM_VERSION \"2.20.18\")\n")
  endif()
  foreach(TWX_CASE IN ITEMS empty missing duplicate truncated unknown oversized executable)
    if(TWX_CASE STREQUAL "empty")
      set(TWX_MUTATED "")
    elseif(TWX_CASE STREQUAL "missing")
      string(REPLACE "${TWX_FIRST}" "" TWX_MUTATED "${TWX_ORIGINAL}")
    elseif(TWX_CASE STREQUAL "duplicate")
      # Preserve the field count: replace the second field with the first.
      string(REGEX REPLACE "^([^\n]*\n)[^\n]*\n" "\\1${TWX_FIRST}"
        TWX_MUTATED "${TWX_ORIGINAL}")
    elseif(TWX_CASE STREQUAL "truncated")
      string(LENGTH "${TWX_ORIGINAL}" TWX_LENGTH)
      math(EXPR TWX_LENGTH "${TWX_LENGTH} - 2")
      string(SUBSTRING "${TWX_ORIGINAL}" 0 ${TWX_LENGTH} TWX_MUTATED)
    elseif(TWX_CASE STREQUAL "unknown")
      string(REPLACE "${TWX_FIRST}" "set(UNKNOWN TRUE)\n" TWX_MUTATED "${TWX_ORIGINAL}")
    elseif(TWX_CASE STREQUAL "oversized")
      string(REPEAT "x" 8193 TWX_MUTATED)
    else()
      # Harmless canary write, confined to this owned root. It must stay data.
      string(REPLACE "${TWX_FIRST}"
        "file(WRITE [==[${TWX_CANARY}]==] [==[executed]==])\n"
        TWX_MUTATED "${TWX_ORIGINAL}")
    endif()
    if(TWX_KIND STREQUAL "report")
      set(TWX_CASE_REPORT "${TWX_MUTATED}")
      set(TWX_CASE_PROVENANCE "${TWX_PROVENANCE}")
    else()
      set(TWX_CASE_REPORT "${TWX_REPORT}")
      set(TWX_CASE_PROVENANCE "${TWX_MUTATED}")
    endif()
    twx_replay_control("${TWX_KIND}-${TWX_CASE}" "${TWX_CASE_REPORT}"
      "${TWX_CASE_PROVENANCE}" "${TWX_GAME2048_LISTING}"
      "${TWX_DASM_EXECUTABLE}" REPLAY_METADATA_SCHEMA)
  endforeach()
endforeach()

string(REPEAT "0" 64 TWX_ZERO_HASH)
string(REPLACE "a4613d14507a3aab54adacc432bd2f3c426186a42b83044cf033012282e2a8f6"
  "${TWX_ZERO_HASH}" TWX_FORGED "${TWX_REPORT}")
twx_replay_control(forged-report-hash "${TWX_FORGED}" "${TWX_PROVENANCE}"
  "${TWX_GAME2048_LISTING}" "${TWX_DASM_EXECUTABLE}" REPLAY_LISTING_IDENTITY)
set(TWX_FORGED "${TWX_FORGED}set(TWX_EXPECTED_LISTING_SHA256 [==[${TWX_ZERO_HASH}]==])\n")
twx_replay_control(overwrite-pinned-expectation "${TWX_FORGED}" "${TWX_PROVENANCE}"
  "${TWX_GAME2048_LISTING}" "${TWX_DASM_EXECUTABLE}" REPLAY_METADATA_SCHEMA)
foreach(TWX_IDENTITY IN ITEMS TWX_DASM_VERSION TWX_DASM_SOURCE_REVISION
    TWX_DASM_ARCHIVE_SHA256 TWX_DASM_EXECUTABLE_SHA256 TWX_DASM_BUILD_COMMAND)
  string(REGEX REPLACE "set\\(${TWX_IDENTITY} \"[^\"]+\"\\)"
    "set(${TWX_IDENTITY} \"forged\")" TWX_FORGED "${TWX_PROVENANCE}")
  twx_replay_control("forged-${TWX_IDENTITY}" "${TWX_REPORT}" "${TWX_FORGED}"
    "${TWX_GAME2048_LISTING}" "${TWX_DASM_EXECUTABLE}" REPLAY_LISTING_IDENTITY)
endforeach()
file(COPY_FILE "${TWX_GAME2048_LISTING}" "${TWX_CONTROL_ROOT}/other.lst")
twx_replay_control(listing-path-disagreement "${TWX_REPORT}" "${TWX_PROVENANCE}"
  "${TWX_CONTROL_ROOT}/other.lst" "${TWX_DASM_EXECUTABLE}" REPLAY_LISTING_IDENTITY)
file(WRITE "${TWX_CONTROL_ROOT}/changed-tool.bin" "changed\n")
twx_replay_control(changed-tool "${TWX_REPORT}" "${TWX_PROVENANCE}"
  "${TWX_GAME2048_LISTING}" "${TWX_CONTROL_ROOT}/changed-tool.bin" REPLAY_LISTING_IDENTITY)
foreach(TWX_ARTIFACT IN ITEMS IMAGE SYMBOLS)
  string(REGEX MATCH "set\\(TWX_GAME2048_${TWX_ARTIFACT} \\[==\\[([^\n]+)\\]==\\]\\)"
    TWX_PATH_FIELD "${TWX_REPORT}")
  set(TWX_ORIGINAL_PATH "${CMAKE_MATCH_1}")
  foreach(TWX_CASE IN ITEMS missing changed)
    set(TWX_PATH "${TWX_CONTROL_ROOT}/${TWX_CASE}-${TWX_ARTIFACT}.bin")
    if(TWX_CASE STREQUAL "changed")
      file(WRITE "${TWX_PATH}" "changed\n")
    endif()
    string(REPLACE "${TWX_ORIGINAL_PATH}" "${TWX_PATH}" TWX_FORGED "${TWX_REPORT}")
    twx_replay_control("${TWX_CASE}-${TWX_ARTIFACT}" "${TWX_FORGED}" "${TWX_PROVENANCE}"
      "${TWX_GAME2048_LISTING}" "${TWX_DASM_EXECUTABLE}" REPLAY_LISTING_IDENTITY)
  endforeach()
endforeach()
file(READ "${TWX_CONTROL_ROOT}/.owner" TWX_OWNER)
if(NOT TWX_OWNER STREQUAL "${TWX_TOKEN}\n" OR IS_SYMLINK "${TWX_CONTROL_ROOT}")
  message(FATAL_ERROR "REPLAY_CONTROL_FAILURE: unsafe cleanup root")
endif()
file(REMOVE_RECURSE "${TWX_CONTROL_ROOT}")
message(STATUS "REPLAY_CONTROLS_PASSED: finite metadata rejection, pinned identities and positive reuse")
