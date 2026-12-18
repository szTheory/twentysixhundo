cmake_minimum_required(VERSION 3.21)

# Bounded identity checks and named negative controls for Beacon Relay fixture
# admission. Admission reports and tool provenance are parsed as data; neither
# external file is included or executed.

function(beacon_content_fail DIAGNOSTIC DETAIL)
  message(FATAL_ERROR "${DIAGNOSTIC}: ${DETAIL}")
endfunction()

function(beacon_check_path PATH LABEL)
  string(REPLACE "\\" "/" TWX_PATH_NORMALIZED "${PATH}")
  set(TWX_UNSAFE_PATH FALSE)
  foreach(TWX_FORBIDDEN IN ITEMS ";" "$" "\r" "\n" "\"" "]==]")
    string(FIND "${TWX_PATH_NORMALIZED}" "${TWX_FORBIDDEN}" TWX_FORBIDDEN_POSITION)
    if(NOT TWX_FORBIDDEN_POSITION EQUAL -1)
      set(TWX_UNSAFE_PATH TRUE)
    endif()
  endforeach()
  if(TWX_PATH_NORMALIZED MATCHES "(^|/)[.][.](/|$)")
    set(TWX_UNSAFE_PATH TRUE)
  endif()
  if(TWX_UNSAFE_PATH)
    beacon_content_fail(BEACON_CONTENT_PATH "${LABEL} has an unsafe path delimiter")
  endif()
  set(TWX_CURSOR "${PATH}")
  while(NOT "${TWX_CURSOR}" STREQUAL "")
    if(IS_SYMLINK "${TWX_CURSOR}")
      beacon_content_fail(BEACON_CONTENT_SYMLINK "${LABEL} traverses ${TWX_CURSOR}")
    endif()
    get_filename_component(TWX_PARENT "${TWX_CURSOR}" DIRECTORY)
    if(TWX_PARENT STREQUAL TWX_CURSOR)
      break()
    endif()
    set(TWX_CURSOR "${TWX_PARENT}")
  endwhile()
endfunction()

function(beacon_require_file PATH LABEL MAX_BYTES)
  beacon_check_path("${PATH}" "${LABEL}")
  if(NOT EXISTS "${PATH}" OR IS_DIRECTORY "${PATH}" OR IS_SYMLINK "${PATH}")
    beacon_content_fail(BEACON_CONTENT_FILE "${LABEL} is not a regular file")
  endif()
  file(SIZE "${PATH}" TWX_FILE_SIZE)
  if(TWX_FILE_SIZE EQUAL 0 OR TWX_FILE_SIZE GREATER MAX_BYTES)
    beacon_content_fail(BEACON_CONTENT_FILE "${LABEL} is empty or exceeds ${MAX_BYTES} bytes")
  endif()
endfunction()

set(TWX_BEACON_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
get_filename_component(TWX_BEACON_ROOT "${TWX_BEACON_ROOT}" ABSOLUTE)
set(TWX_BEACON_SOURCE_DIR "${TWX_BEACON_ROOT}/tests/fixtures/beacon_relay")
set(TWX_BEACON_MANIFEST "${TWX_BEACON_SOURCE_DIR}/admission.cmake")
set(TWX_BEACON_PROVENANCE_DOC "${TWX_BEACON_ROOT}/tests/fixtures/PROVENANCE.md")
set(TWX_BEACON_BUILDER "${TWX_BEACON_ROOT}/scripts/build-beacon-relay.cmake")

foreach(TWX_REQUIRED IN ITEMS TWX_BEACON_F6_REPORT TWX_BEACON_F4_REPORT
    TWX_BEACON_CONTROL_ROOT TWX_DASM_EXECUTABLE TWX_DASM_PROVENANCE)
  if(NOT DEFINED ${TWX_REQUIRED} OR "${${TWX_REQUIRED}}" STREQUAL "")
    beacon_content_fail(HARNESS_FAILURE "${TWX_REQUIRED} is required")
  endif()
endforeach()
foreach(TWX_REPORT IN ITEMS TWX_BEACON_F6_REPORT TWX_BEACON_F4_REPORT)
  beacon_require_file("${${TWX_REPORT}}" "${TWX_REPORT}" 16384)
endforeach()
beacon_require_file("${TWX_DASM_EXECUTABLE}" "staged DASM executable" 67108864)
beacon_require_file("${TWX_DASM_PROVENANCE}" "staged DASM provenance" 8192)
beacon_require_file("${TWX_BEACON_MANIFEST}" "admission manifest" 32768)
beacon_require_file("${TWX_BEACON_PROVENANCE_DOC}" "fixture provenance document" 2097152)

if(EXISTS "${TWX_BEACON_CONTROL_ROOT}" OR IS_SYMLINK "${TWX_BEACON_CONTROL_ROOT}")
  beacon_content_fail(BEACON_CONTENT_CONTROL_ROOT "control root must be new and uniquely owned")
endif()
beacon_check_path("${TWX_BEACON_CONTROL_ROOT}" "control root")
get_filename_component(TWX_BEACON_CONTROL_PARENT "${TWX_BEACON_CONTROL_ROOT}" DIRECTORY)
if(NOT IS_DIRECTORY "${TWX_BEACON_CONTROL_PARENT}")
  beacon_content_fail(BEACON_CONTENT_CONTROL_ROOT "control root parent must already exist")
endif()
file(REAL_PATH "${TWX_BEACON_CONTROL_PARENT}" TWX_BEACON_CONTROL_PARENT_REAL)
get_filename_component(TWX_BEACON_CONTROL_NAME "${TWX_BEACON_CONTROL_ROOT}" NAME)
set(TWX_BEACON_CONTROL_ROOT "${TWX_BEACON_CONTROL_PARENT_REAL}/${TWX_BEACON_CONTROL_NAME}")
file(MAKE_DIRECTORY "${TWX_BEACON_CONTROL_ROOT}")

set(TWX_BEACON_MANIFEST_FIELDS
  DASM_VERSION DASM_SOURCE_REVISION DASM_ARCHIVE_SHA256
  F6_IMAGE_SIZE F4_IMAGE_SIZE
  INPUT_ASM_SHA256 INPUT_REGS_SHA256 INPUT_CONTRACT_SHA256
  INPUT_MODEL_SHA256 INPUT_ANCHORS_SHA256 INPUT_NOTICE_SHA256
  INPUT_PROVISIONER_SHA256 INPUT_LAYOUT_SHA256
  F6_IMAGE_SHA256 F6_LISTING_SHA256 F6_SYMBOL_SHA256
  F4_IMAGE_SHA256 F4_LISTING_SHA256 F4_SYMBOL_SHA256)
file(STRINGS "${TWX_BEACON_MANIFEST}" TWX_BEACON_MANIFEST_LINES)
set(TWX_BEACON_MANIFEST_SEEN "")
foreach(TWX_LINE IN LISTS TWX_BEACON_MANIFEST_LINES)
  if(TWX_LINE STREQUAL "")
    continue()
  endif()
  if(NOT TWX_LINE MATCHES
      "^set\\(TWX_BEACON_ADMISSION_([A-Z0-9_]+) \"([A-Za-z0-9._-]+)\"\\)$")
    beacon_content_fail(BEACON_CONTENT_MANIFEST "manifest has a malformed or executable line")
  endif()
  set(TWX_FIELD "${CMAKE_MATCH_1}")
  set(TWX_VALUE "${CMAKE_MATCH_2}")
  list(FIND TWX_BEACON_MANIFEST_FIELDS "${TWX_FIELD}" TWX_FIELD_INDEX)
  list(FIND TWX_BEACON_MANIFEST_SEEN "${TWX_FIELD}" TWX_DUPLICATE_INDEX)
  if(TWX_FIELD_INDEX EQUAL -1 OR NOT TWX_DUPLICATE_INDEX EQUAL -1)
    beacon_content_fail(BEACON_CONTENT_MANIFEST "unknown or duplicate field ${TWX_FIELD}")
  endif()
  list(APPEND TWX_BEACON_MANIFEST_SEEN "${TWX_FIELD}")
  set(TWX_BEACON_ADMISSION_${TWX_FIELD} "${TWX_VALUE}")
endforeach()
list(LENGTH TWX_BEACON_MANIFEST_FIELDS TWX_MANIFEST_EXPECTED_COUNT)
list(LENGTH TWX_BEACON_MANIFEST_SEEN TWX_MANIFEST_SEEN_COUNT)
if(NOT TWX_MANIFEST_EXPECTED_COUNT EQUAL TWX_MANIFEST_SEEN_COUNT)
  beacon_content_fail(BEACON_CONTENT_MANIFEST "manifest has missing fields")
endif()

set(TWX_BEACON_REPORT_FIELDS
  BOARD FAMILY IMAGE_SIZE IMAGE LISTING SYMBOLS IMAGE_SHA256 LISTING_SHA256
  SYMBOL_SHA256 REPRODUCIBLE LAYOUT_OK MANIFEST MANIFEST_SHA256 SOURCE
  SOURCE_SHA256 REGISTERS REGISTERS_SHA256 NOTICE NOTICE_SHA256
  PROVISIONER PROVISIONER_SHA256 LAYOUT_SCRIPT LAYOUT_SCRIPT_SHA256 CONTRACT CONTRACT_SHA256 MODEL
  MODEL_SHA256 ANCHORS ANCHORS_SHA256 DASM_VERSION DASM_SOURCE_REVISION
  DASM_ARCHIVE_SHA256 DASM_EXECUTABLE_SHA256 DASM_PLATFORM DASM_BUILD_COMMAND
  BUILD_SYSTEM_NAME BUILD_SYSTEM_PROCESSOR CMAKE_VERSION BUILD_RECIPE ADMITTED)

function(beacon_parse_report REPORT PREFIX)
  file(STRINGS "${REPORT}" TWX_REPORT_LINES)
  set(TWX_REPORT_SEEN "")
  foreach(TWX_LINE IN LISTS TWX_REPORT_LINES)
    if(NOT TWX_LINE MATCHES
        "^set\\(TWX_BEACON_REPORT_([A-Z0-9_]+) \"([A-Za-z0-9._:/, =-]*)\"\\)$")
      beacon_content_fail(BEACON_CONTENT_REPORT_INVALID "report has a malformed or unsafe field")
    endif()
    set(TWX_FIELD "${CMAKE_MATCH_1}")
    set(TWX_VALUE "${CMAKE_MATCH_2}")
    list(FIND TWX_BEACON_REPORT_FIELDS "${TWX_FIELD}" TWX_FIELD_INDEX)
    list(FIND TWX_REPORT_SEEN "${TWX_FIELD}" TWX_DUPLICATE_INDEX)
    if(TWX_FIELD_INDEX EQUAL -1 OR NOT TWX_DUPLICATE_INDEX EQUAL -1)
      beacon_content_fail(BEACON_CONTENT_REPORT_INVALID "unknown or duplicate report field ${TWX_FIELD}")
    endif()
    list(APPEND TWX_REPORT_SEEN "${TWX_FIELD}")
    set(${PREFIX}_${TWX_FIELD} "${TWX_VALUE}" PARENT_SCOPE)
  endforeach()
  list(LENGTH TWX_BEACON_REPORT_FIELDS TWX_REPORT_EXPECTED_COUNT)
  list(LENGTH TWX_REPORT_SEEN TWX_REPORT_SEEN_COUNT)
  if(NOT TWX_REPORT_EXPECTED_COUNT EQUAL TWX_REPORT_SEEN_COUNT)
    beacon_content_fail(BEACON_CONTENT_REPORT_INVALID "report has missing fields")
  endif()
endfunction()

function(beacon_check_digest PATH EXPECTED LABEL)
  beacon_require_file("${PATH}" "${LABEL}" 67108864)
  # DASM writes CRLF listings and symbol files on Windows while the pinned
  # digests are LF. The report records CR-stripped text digests, so re-hash the
  # same CR-stripped text here rather than the raw file bytes.
  if("${PATH}" MATCHES "\\.(lst|sym)$")
    file(READ "${PATH}" TWX_TEXT)
    string(REPLACE "\r" "" TWX_TEXT "${TWX_TEXT}")
    string(SHA256 TWX_ACTUAL_SHA256 "${TWX_TEXT}")
  else()
    file(SHA256 "${PATH}" TWX_ACTUAL_SHA256)
  endif()
  if(NOT TWX_ACTUAL_SHA256 STREQUAL "${EXPECTED}")
    beacon_content_fail(BEACON_CONTENT_IDENTITY "${LABEL} digest differs from its reported identity")
  endif()
endfunction()

function(beacon_validate_report REPORT EXPECTED_BOARD EXPECTED_FAMILY EXPECTED_SIZE PREFIX)
  beacon_parse_report("${REPORT}" "${PREFIX}")
  get_filename_component(TWX_REPORT_DIR "${REPORT}" DIRECTORY)
  file(REAL_PATH "${TWX_REPORT_DIR}" TWX_REPORT_DIR_REAL)
  if(NOT "${${PREFIX}_BOARD}" STREQUAL "${EXPECTED_BOARD}" OR
     NOT "${${PREFIX}_FAMILY}" STREQUAL "${EXPECTED_FAMILY}" OR
     NOT "${${PREFIX}_IMAGE_SIZE}" STREQUAL "${EXPECTED_SIZE}" OR
     NOT "${${PREFIX}_ADMITTED}" STREQUAL "TRUE" OR
     NOT "${${PREFIX}_REPRODUCIBLE}" STREQUAL "TRUE" OR
     NOT "${${PREFIX}_LAYOUT_OK}" STREQUAL "TRUE")
    beacon_content_fail(BEACON_CONTENT_REPORT_INVALID "${EXPECTED_BOARD} report lacks exact board, extent, reproducibility, or layout acceptance")
  endif()
  foreach(TWX_PAIR IN ITEMS "IMAGE|beacon_relay.bin" "LISTING|beacon_relay.lst" "SYMBOLS|beacon_relay.sym")
    string(REPLACE "|" ";" TWX_PARTS "${TWX_PAIR}")
    list(GET TWX_PARTS 0 TWX_FIELD)
    list(GET TWX_PARTS 1 TWX_NAME)
    set(TWX_EXPECTED_PATH "${TWX_REPORT_DIR_REAL}/${TWX_NAME}")
    if(NOT "${${PREFIX}_${TWX_FIELD}}" STREQUAL "${TWX_EXPECTED_PATH}")
      beacon_content_fail(BEACON_CONTENT_REPORT_INVALID "${EXPECTED_BOARD} report output path is outside its report directory")
    endif()
    set(TWX_OUTPUT_PATH "${${PREFIX}_${TWX_FIELD}}")
    if(TWX_FIELD STREQUAL "IMAGE")
      set(TWX_DIGEST_FIELD IMAGE_SHA256)
      set(TWX_PIN_FIELD IMAGE)
      set(TWX_PIN_PREFIX F6)
      if(EXPECTED_BOARD STREQUAL "f4-32k")
        set(TWX_PIN_PREFIX F4)
      endif()
    elseif(TWX_FIELD STREQUAL "LISTING")
      set(TWX_DIGEST_FIELD LISTING_SHA256)
      set(TWX_PIN_FIELD LISTING)
      set(TWX_PIN_PREFIX F6)
      if(EXPECTED_BOARD STREQUAL "f4-32k")
        set(TWX_PIN_PREFIX F4)
      endif()
    else()
      set(TWX_DIGEST_FIELD SYMBOL_SHA256)
      set(TWX_PIN_FIELD SYMBOL)
      set(TWX_PIN_PREFIX F6)
      if(EXPECTED_BOARD STREQUAL "f4-32k")
        set(TWX_PIN_PREFIX F4)
      endif()
    endif()
    set(TWX_EXPECTED_DIGEST "${${PREFIX}_${TWX_DIGEST_FIELD}}")
    string(LENGTH "${TWX_EXPECTED_DIGEST}" TWX_EXPECTED_DIGEST_LENGTH)
    if(NOT TWX_EXPECTED_DIGEST_LENGTH EQUAL 64 OR
       NOT TWX_EXPECTED_DIGEST MATCHES "^[0-9a-f]+$")
      beacon_content_fail(BEACON_CONTENT_REPORT_INVALID "${EXPECTED_BOARD} report has a malformed output digest")
    endif()
    beacon_check_digest("${TWX_OUTPUT_PATH}" "${TWX_EXPECTED_DIGEST}" "${EXPECTED_BOARD} ${TWX_FIELD}")
    if(NOT TWX_EXPECTED_DIGEST STREQUAL
        "${TWX_BEACON_ADMISSION_${TWX_PIN_PREFIX}_${TWX_PIN_FIELD}_SHA256}")
      beacon_content_fail(BEACON_CONTENT_IDENTITY "${EXPECTED_BOARD} ${TWX_FIELD} differs from the pinned manifest")
    endif()
  endforeach()
  set(TWX_EXPECTED_IMAGE_SIZE "${EXPECTED_SIZE}")
  file(SIZE "${${PREFIX}_IMAGE}" TWX_ACTUAL_IMAGE_SIZE)
  if(NOT TWX_ACTUAL_IMAGE_SIZE EQUAL TWX_EXPECTED_IMAGE_SIZE)
    beacon_content_fail(BEACON_CONTENT_IDENTITY "${EXPECTED_BOARD} image has an incorrect byte extent")
  endif()

  file(SHA256 "${TWX_BEACON_MANIFEST}" TWX_MANIFEST_SHA256)
  if(NOT "${${PREFIX}_MANIFEST}" STREQUAL "${TWX_BEACON_MANIFEST}" OR
     NOT "${${PREFIX}_MANIFEST_SHA256}" STREQUAL "${TWX_MANIFEST_SHA256}")
    beacon_content_fail(BEACON_CONTENT_IDENTITY "${EXPECTED_BOARD} report does not identify the live manifest")
  endif()

  set(TWX_LIVE_FILES
    "SOURCE|${TWX_BEACON_SOURCE_DIR}/beacon_relay.asm|${TWX_BEACON_ADMISSION_INPUT_ASM_SHA256}|SOURCE_SHA256"
    "REGISTERS|${TWX_BEACON_SOURCE_DIR}/regs.h|${TWX_BEACON_ADMISSION_INPUT_REGS_SHA256}|REGISTERS_SHA256"
    "NOTICE|${TWX_BEACON_SOURCE_DIR}/NOTICE.md|${TWX_BEACON_ADMISSION_INPUT_NOTICE_SHA256}|NOTICE_SHA256"
    "CONTRACT|${TWX_BEACON_SOURCE_DIR}/route_contract.h|${TWX_BEACON_ADMISSION_INPUT_CONTRACT_SHA256}|CONTRACT_SHA256"
    "MODEL|${TWX_BEACON_SOURCE_DIR}/route_model.h|${TWX_BEACON_ADMISSION_INPUT_MODEL_SHA256}|MODEL_SHA256"
    "ANCHORS|${TWX_BEACON_ROOT}/tests/unit/test_beacon_relay_model.c|${TWX_BEACON_ADMISSION_INPUT_ANCHORS_SHA256}|ANCHORS_SHA256"
    "PROVISIONER|${TWX_BEACON_ROOT}/scripts/provision-dasm.cmake|${TWX_BEACON_ADMISSION_INPUT_PROVISIONER_SHA256}|PROVISIONER_SHA256"
    "LAYOUT_SCRIPT|${TWX_BEACON_ROOT}/scripts/verify-beacon-relay-layout.cmake|${TWX_BEACON_ADMISSION_INPUT_LAYOUT_SHA256}|LAYOUT_SCRIPT_SHA256")
  foreach(TWX_ITEM IN LISTS TWX_LIVE_FILES)
    string(REPLACE "|" ";" TWX_PARTS "${TWX_ITEM}")
    list(GET TWX_PARTS 0 TWX_FILE_FIELD)
    list(GET TWX_PARTS 1 TWX_PATH)
    list(GET TWX_PARTS 2 TWX_PIN)
    list(GET TWX_PARTS 3 TWX_HASH_FIELD)
    if(NOT "${${PREFIX}_${TWX_FILE_FIELD}}" STREQUAL "${TWX_PATH}" OR
       NOT "${${PREFIX}_${TWX_HASH_FIELD}}" STREQUAL "${TWX_PIN}")
      beacon_content_fail(BEACON_CONTENT_IDENTITY "${EXPECTED_BOARD} report omits the pinned ${TWX_FILE_FIELD} identity")
    endif()
    beacon_check_digest("${TWX_PATH}" "${TWX_PIN}" "${EXPECTED_BOARD} ${TWX_FILE_FIELD}")
  endforeach()

  # The stable tool identity is the declared version, the source revision and
  # the source archive digest. The built executable digest depends on the
  # compiler and platform, so it is a per-build observation in the report and
  # the staged provenance, not a cross-platform admission pin. Requiring it
  # here made the gate pass only on the platform that produced the documented
  # binary.
  set(TWX_BEACON_PROVENANCE "")
  file(READ "${TWX_BEACON_PROVENANCE_DOC}" TWX_BEACON_PROVENANCE)
  foreach(TWX_FIELD IN ITEMS IMAGE_SHA256 LISTING_SHA256 SYMBOL_SHA256
      SOURCE_SHA256 REGISTERS_SHA256 NOTICE_SHA256 CONTRACT_SHA256 MODEL_SHA256
      ANCHORS_SHA256 DASM_VERSION DASM_SOURCE_REVISION DASM_ARCHIVE_SHA256
      MANIFEST_SHA256 PROVISIONER_SHA256 LAYOUT_SCRIPT_SHA256)
    string(FIND "${TWX_BEACON_PROVENANCE}" "${${PREFIX}_${TWX_FIELD}}" TWX_DOC_HASH_POSITION)
    if(TWX_DOC_HASH_POSITION EQUAL -1)
      beacon_content_fail(BEACON_CONTENT_PROVENANCE "${EXPECTED_BOARD} ${TWX_FIELD} is absent from documented provenance")
    endif()
  endforeach()
  string(FIND "${TWX_BEACON_PROVENANCE}" "${EXPECTED_BOARD}" TWX_DOC_BOARD_POSITION)
  if(TWX_DOC_BOARD_POSITION EQUAL -1)
    beacon_content_fail(BEACON_CONTENT_PROVENANCE "${EXPECTED_BOARD} is absent from fixture provenance")
  endif()
  foreach(TWX_FIELD IN LISTS TWX_BEACON_REPORT_FIELDS)
    set(${PREFIX}_${TWX_FIELD} "${${PREFIX}_${TWX_FIELD}}" PARENT_SCOPE)
  endforeach()
  message(STATUS "BEACON_CONTENT_REPORT_OK: ${EXPECTED_BOARD} report and live output digests match")
endfunction()

function(beacon_validate_tool_report PREFIX)
  file(STRINGS "${TWX_DASM_PROVENANCE}" TWX_TOOL_LINES)
  list(LENGTH TWX_TOOL_LINES TWX_TOOL_COUNT)
  if(NOT TWX_TOOL_COUNT EQUAL 6)
    beacon_content_fail(BEACON_CONTENT_TOOL "staged provenance must contain exactly six data fields")
  endif()
  set(TWX_TOOL_VERSION FALSE)
  set(TWX_TOOL_REVISION FALSE)
  set(TWX_TOOL_ARCHIVE FALSE)
  set(TWX_TOOL_BUILD FALSE)
  set(TWX_TOOL_EXECUTABLE_SHA256 "")
  set(TWX_TOOL_PLATFORM "")
  foreach(TWX_LINE IN LISTS TWX_TOOL_LINES)
    if(TWX_LINE STREQUAL "set(TWX_DASM_VERSION \"2.20.18\")")
      set(TWX_TOOL_VERSION TRUE)
      set(TWX_TOOL_DASM_VERSION "2.20.18")
    elseif(TWX_LINE STREQUAL "set(TWX_DASM_SOURCE_REVISION \"e629d260b92dd8d2b5c2ff11cbbc6265ebb46946\")")
      set(TWX_TOOL_REVISION TRUE)
      set(TWX_TOOL_DASM_SOURCE_REVISION "e629d260b92dd8d2b5c2ff11cbbc6265ebb46946")
    elseif(TWX_LINE STREQUAL "set(TWX_DASM_ARCHIVE_SHA256 \"${TWX_BEACON_ADMISSION_DASM_ARCHIVE_SHA256}\")")
      set(TWX_TOOL_ARCHIVE TRUE)
      set(TWX_TOOL_DASM_ARCHIVE_SHA256 "${TWX_BEACON_ADMISSION_DASM_ARCHIVE_SHA256}")
    elseif(TWX_LINE MATCHES "^set\\(TWX_DASM_EXECUTABLE_SHA256 \"([0-9a-f]+)\"\\)$")
      set(TWX_TOOL_EXECUTABLE_SHA256 "${CMAKE_MATCH_1}")
      set(TWX_TOOL_DASM_EXECUTABLE_SHA256 "${CMAKE_MATCH_1}")
    elseif(TWX_LINE MATCHES "^set\\(TWX_DASM_PLATFORM \"([A-Za-z0-9._-]+)\"\\)$")
      set(TWX_TOOL_PLATFORM "${CMAKE_MATCH_1}")
      set(TWX_TOOL_DASM_PLATFORM "${CMAKE_MATCH_1}")
    elseif(TWX_LINE STREQUAL "set(TWX_DASM_BUILD_COMMAND \"make -j1\")")
      set(TWX_TOOL_BUILD TRUE)
      set(TWX_TOOL_DASM_BUILD_COMMAND "make -j1")
    else()
      beacon_content_fail(BEACON_CONTENT_TOOL "staged provenance has an unexpected or malformed field")
    endif()
  endforeach()
  file(SHA256 "${TWX_DASM_EXECUTABLE}" TWX_TOOL_ACTUAL_SHA256)
  string(LENGTH "${TWX_TOOL_EXECUTABLE_SHA256}" TWX_TOOL_HASH_LENGTH)
  if(NOT TWX_TOOL_VERSION OR NOT TWX_TOOL_REVISION OR NOT TWX_TOOL_ARCHIVE OR
     NOT TWX_TOOL_BUILD OR NOT TWX_TOOL_HASH_LENGTH EQUAL 64 OR
     NOT TWX_TOOL_EXECUTABLE_SHA256 MATCHES "^[0-9a-f]+$" OR
     NOT TWX_TOOL_EXECUTABLE_SHA256 STREQUAL TWX_TOOL_ACTUAL_SHA256)
    beacon_content_fail(BEACON_CONTENT_TOOL "staged tool metadata and executable identity disagree")
  endif()
  foreach(TWX_FIELD IN ITEMS DASM_VERSION DASM_SOURCE_REVISION DASM_ARCHIVE_SHA256
      DASM_EXECUTABLE_SHA256 DASM_PLATFORM DASM_BUILD_COMMAND)
    if(NOT "${${PREFIX}_${TWX_FIELD}}" STREQUAL "${TWX_TOOL_${TWX_FIELD}}")
      beacon_content_fail(BEACON_CONTENT_TOOL "${PREFIX} report disagrees with staged tool ${TWX_FIELD}")
    endif()
  endforeach()
endfunction()

beacon_validate_report("${TWX_BEACON_F6_REPORT}" "f6-16k" "6" "16384" TWX_BEACON_F6)
beacon_validate_report("${TWX_BEACON_F4_REPORT}" "f4-32k" "4" "32768" TWX_BEACON_F4)
beacon_validate_tool_report(TWX_BEACON_F6)
beacon_validate_tool_report(TWX_BEACON_F4)

function(beacon_prepare_project_case CASE_NAME)
  set(TWX_CASE_ROOT "${TWX_BEACON_CONTROL_ROOT}/${CASE_NAME}/project")
  foreach(TWX_DIR IN ITEMS scripts tests/fixtures/beacon_relay tests/unit)
    file(MAKE_DIRECTORY "${TWX_CASE_ROOT}/${TWX_DIR}")
  endforeach()
  foreach(TWX_RELATIVE IN ITEMS
      scripts/build-beacon-relay.cmake scripts/provision-dasm.cmake
      scripts/verify-beacon-relay-layout.cmake
      tests/fixtures/beacon_relay/admission.cmake
      tests/fixtures/beacon_relay/beacon_relay.asm
      tests/fixtures/beacon_relay/regs.h
      tests/fixtures/beacon_relay/route_contract.h
      tests/fixtures/beacon_relay/route_model.h
      tests/fixtures/beacon_relay/NOTICE.md
      tests/unit/test_beacon_relay_model.c)
    file(COPY_FILE "${TWX_BEACON_ROOT}/${TWX_RELATIVE}"
      "${TWX_CASE_ROOT}/${TWX_RELATIVE}")
  endforeach()
  set(TWX_CASE_ROOT "${TWX_CASE_ROOT}" PARENT_SCOPE)
endfunction()

function(beacon_expect_rejection LABEL BOARD WORK_ROOT PROJECT_ROOT PROJECT_SOURCE PROVENANCE EXPECTED_DIAGNOSTIC)
  set(TWX_WORK_DIR "${WORK_ROOT}/build-output")
  file(MAKE_DIRECTORY "${WORK_ROOT}")
  execute_process(
    COMMAND "${CMAKE_COMMAND}"
      "-DTWX_BEACON_ROOT=${PROJECT_ROOT}"
      "-DTWX_BEACON_SOURCE_DIR=${PROJECT_SOURCE}"
      "-DTWX_BEACON_BOARD=${BOARD}"
      "-DTWX_BEACON_WORK_DIR=${TWX_WORK_DIR}"
      "-DTWX_DASM_EXECUTABLE=${TWX_DASM_EXECUTABLE}"
      "-DTWX_DASM_PROVENANCE=${PROVENANCE}"
      -P "${PROJECT_ROOT}/scripts/build-beacon-relay.cmake"
    TIMEOUT 30
    RESULT_VARIABLE TWX_RESULT
    OUTPUT_VARIABLE TWX_OUTPUT
    ERROR_VARIABLE TWX_ERROR)
  set(TWX_LOG "${TWX_OUTPUT}${TWX_ERROR}")
  string(FIND "${TWX_LOG}" "${EXPECTED_DIAGNOSTIC}:" TWX_DIAGNOSTIC_POSITION)
  if("${TWX_RESULT}" STREQUAL "0" OR
     "${TWX_RESULT}" MATCHES "[A-Za-z]|timeout|Timeout" OR
     TWX_DIAGNOSTIC_POSITION EQUAL -1 OR
     EXISTS "${TWX_WORK_DIR}/admission-report.cmake")
    beacon_content_fail(HARNESS_FAILURE "${LABEL} expected ${EXPECTED_DIAGNOSTIC}, got ${TWX_RESULT}: ${TWX_LOG}")
  endif()
  message(STATUS "BEACON_CONTENT_CONTROL_REJECTED: ${LABEL} (${EXPECTED_DIAGNOSTIC})")
endfunction()

set(TWX_BEACON_SHARED_ROOT "${TWX_BEACON_ROOT}")
set(TWX_BEACON_SHARED_SOURCE "${TWX_BEACON_SOURCE_DIR}")
beacon_expect_rejection("invalid board" "unknown-board" "${TWX_BEACON_CONTROL_ROOT}/invalid-board"
  "${TWX_BEACON_SHARED_ROOT}" "${TWX_BEACON_SHARED_SOURCE}" "${TWX_DASM_PROVENANCE}"
  "BEACON_BOARD_INVALID")

set(TWX_EXISTING_PARENT "${TWX_BEACON_CONTROL_ROOT}/existing-work")
set(TWX_EXISTING_WORK "${TWX_EXISTING_PARENT}/build-output")
file(MAKE_DIRECTORY "${TWX_EXISTING_WORK}")
file(WRITE "${TWX_EXISTING_WORK}/keep.txt" "owner data\n")
beacon_expect_rejection("pre-existing work directory" "f6-16k" "${TWX_EXISTING_PARENT}"
  "${TWX_BEACON_SHARED_ROOT}" "${TWX_BEACON_SHARED_SOURCE}" "${TWX_DASM_PROVENANCE}"
  "BEACON_WORK_DIR_EXISTS")
if(NOT EXISTS "${TWX_EXISTING_WORK}/keep.txt")
  beacon_content_fail(HARNESS_FAILURE "pre-existing work directory was changed")
endif()
file(READ "${TWX_EXISTING_WORK}/keep.txt" TWX_EXISTING_WORK_CONTENT)
if(NOT TWX_EXISTING_WORK_CONTENT STREQUAL "owner data\n")
  beacon_content_fail(HARNESS_FAILURE "pre-existing work marker content changed")
endif()

if(NOT WIN32)
  set(TWX_SYMLINK_TARGET "${TWX_BEACON_CONTROL_ROOT}/symlink-target")
  set(TWX_SYMLINK_PARENT "${TWX_BEACON_CONTROL_ROOT}/symlink-parent")
  file(MAKE_DIRECTORY "${TWX_SYMLINK_TARGET}")
  file(CREATE_LINK "${TWX_SYMLINK_TARGET}" "${TWX_SYMLINK_PARENT}"
    SYMBOLIC RESULT TWX_SYMLINK_RESULT)
  if(NOT TWX_SYMLINK_RESULT STREQUAL "0")
    beacon_content_fail(HARNESS_FAILURE "could not create the owned symlink path control: ${TWX_SYMLINK_RESULT}")
  endif()
  beacon_expect_rejection("symlinked work path component" "f6-16k"
    "${TWX_SYMLINK_PARENT}/work-parent" "${TWX_BEACON_SHARED_ROOT}"
    "${TWX_BEACON_SHARED_SOURCE}" "${TWX_DASM_PROVENANCE}"
    "BEACON_PATH_SYMLINK")
endif()

set(TWX_BAD_PROVENANCE "${TWX_BEACON_CONTROL_ROOT}/malformed-tool/dasm-provenance.cmake")
get_filename_component(TWX_BAD_PROVENANCE_PARENT "${TWX_BAD_PROVENANCE}" DIRECTORY)
file(MAKE_DIRECTORY "${TWX_BAD_PROVENANCE_PARENT}")
file(READ "${TWX_DASM_PROVENANCE}" TWX_BAD_PROVENANCE_TEXT)
string(REPLACE "2.20.18" "2.20.17" TWX_BAD_PROVENANCE_TEXT "${TWX_BAD_PROVENANCE_TEXT}")
file(WRITE "${TWX_BAD_PROVENANCE}" "${TWX_BAD_PROVENANCE_TEXT}")
beacon_expect_rejection("malformed tool provenance" "f6-16k" "${TWX_BEACON_CONTROL_ROOT}/bad-provenance"
  "${TWX_BEACON_SHARED_ROOT}" "${TWX_BEACON_SHARED_SOURCE}" "${TWX_BAD_PROVENANCE}"
  "BEACON_DASM_PROVENANCE_INVALID")

beacon_prepare_project_case("changed-source")
set(TWX_CHANGED_SOURCE "${TWX_BEACON_CONTROL_ROOT}/changed-source/project")
file(APPEND "${TWX_CHANGED_SOURCE}/tests/fixtures/beacon_relay/beacon_relay.asm"
  "\n; controlled source digest mutation\n")
beacon_expect_rejection("changed pinned source" "f6-16k" "${TWX_BEACON_CONTROL_ROOT}/changed-source-case"
  "${TWX_CHANGED_SOURCE}" "${TWX_CHANGED_SOURCE}/tests/fixtures/beacon_relay"
  "${TWX_DASM_PROVENANCE}" "BEACON_INPUT_HASH")

beacon_prepare_project_case("changed-expectation")
set(TWX_CHANGED_EXPECTATION "${TWX_BEACON_CONTROL_ROOT}/changed-expectation/project")
file(APPEND "${TWX_CHANGED_EXPECTATION}/tests/fixtures/beacon_relay/route_contract.h"
  "\n/* controlled independent expectation mutation */\n")
beacon_expect_rejection("changed pinned expectation" "f6-16k" "${TWX_BEACON_CONTROL_ROOT}/changed-expectation-case"
  "${TWX_CHANGED_EXPECTATION}" "${TWX_CHANGED_EXPECTATION}/tests/fixtures/beacon_relay"
  "${TWX_DASM_PROVENANCE}" "BEACON_INPUT_HASH")

if(WIN32)
  message(STATUS "BEACON_CONTENT_CONTROLS_PASS: 7 report and refusal cases; symlink creation is unsupported on this Windows host")
else()
  message(STATUS "BEACON_CONTENT_CONTROLS_PASS: 8 report and refusal cases")
endif()
