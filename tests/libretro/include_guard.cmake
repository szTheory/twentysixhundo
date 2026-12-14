cmake_minimum_required(VERSION 3.21)

# CORE-03 static guard for the libretro adapter boundary.
#
# Positive mode (the registered `libretro_include_guard` core lane):
#   - the hosts/libretro/ source set exactly matches a pinned manifest, so a
#     removed, renamed or added adapter file fails closed instead of silently
#     shrinking the scan;
#   - every hosts/libretro/*.c and *.h except the vendored libretro.h includes
#     only libretro.h, instance.h, the public twentysixhundo/twentysixhundo.h
#     (quoted or angle form) or an allowlisted C standard header;
#   - every file under src/, include/ and hosts/sdl3/ matches the recorded
#     SHA-256 baseline, with no added or removed file;
#   - every hosts/libretro/*.c and hosts/sdl3/presentation.c is free of a sleep,
#     host-clock read or self-pacing call, with a comment-aware scan and an
#     injected-call control. The single terminal marker
#     LIBRETRO_INCLUDE_GUARD_ALL_PASS is printed only after every check passes.
#
# Self-test mode (-DTWX_SELFTEST=ON) runs the positive check plus three named
# include/baseline controls, each of which must be rejected. Control mode
# (-DTWX_CONTROL=<case>) runs one control and prints its own PASS marker. Every
# input is required: a missing project root or baseline is a hard failure, never
# a skip.

if(NOT DEFINED TWX_PROJECT_ROOT OR "${TWX_PROJECT_ROOT}" STREQUAL "")
  message(FATAL_ERROR "LIBRETRO_INCLUDE_GUARD_FAIL: TWX_PROJECT_ROOT is required")
endif()
get_filename_component(TWX_PROJECT_ROOT "${TWX_PROJECT_ROOT}" ABSOLUTE)
if(NOT IS_DIRECTORY "${TWX_PROJECT_ROOT}")
  message(FATAL_ERROR "LIBRETRO_INCLUDE_GUARD_FAIL: TWX_PROJECT_ROOT is not a directory")
endif()

if(NOT DEFINED TWX_BASELINE_FILE OR "${TWX_BASELINE_FILE}" STREQUAL "")
  set(TWX_BASELINE_FILE "${TWX_PROJECT_ROOT}/tests/libretro/baseline.sha256")
else()
  get_filename_component(TWX_BASELINE_FILE "${TWX_BASELINE_FILE}" ABSOLUTE
    BASE_DIR "${TWX_PROJECT_ROOT}")
endif()

# The only angle-bracket C standard headers the adapter may use.
set(TWX_STD_ALLOWLIST
  stdbool.h stddef.h stdint.h stdio.h stdlib.h string.h
  limits.h inttypes.h stdarg.h)

# The exact hosts/libretro/ source set, including the vendored libretro.h. The
# include scan and the no-pacing scan both derive their expected counts from
# this list, so a removed, renamed or added adapter file fails closed rather
# than silently changing what the platform-independent lane covers. The TU
# count below is the scan set (every file except the vendored libretro.h).
set(TWX_ADAPTER_FILES
  audio.c audio.h core_options.c instance.h libretro.c libretro.h
  mapper.c video.c video.h)

# Scan every adapter translation unit and reject any include outside the fixed
# allowlist. Returns an empty OUT_FAILURE on success, otherwise a named failure.
function(twx_scan_adapter_includes ADAPTER_DIR REL_BASE OUT_FAILURE OUT_COUNT)
  file(GLOB ADAPTER_SOURCES "${ADAPTER_DIR}/*.c" "${ADAPTER_DIR}/*.h")
  set(FILTERED_SOURCES "")
  foreach(SOURCE IN LISTS ADAPTER_SOURCES)
    get_filename_component(SOURCE_NAME "${SOURCE}" NAME)
    if(NOT SOURCE_NAME STREQUAL "libretro.h")
      list(APPEND FILTERED_SOURCES "${SOURCE}")
    endif()
  endforeach()

  list(LENGTH FILTERED_SOURCES ADAPTER_COUNT)
  if(ADAPTER_COUNT EQUAL 0)
    set(${OUT_FAILURE} "LIBRETRO_INCLUDE_GUARD_FAIL: no adapter sources found"
      PARENT_SCOPE)
    set(${OUT_COUNT} 0 PARENT_SCOPE)
    return()
  endif()

  foreach(SOURCE IN LISTS FILTERED_SOURCES)
    file(RELATIVE_PATH SOURCE_REL "${REL_BASE}" "${SOURCE}")
    file(STRINGS "${SOURCE}" SOURCE_LINES)
    foreach(LINE IN LISTS SOURCE_LINES)
      if(NOT LINE MATCHES "^[ \t]*#[ \t]*include")
        continue()
      endif()
      if(NOT LINE MATCHES
          "^[ \t]*#[ \t]*include[ \t]*([<\"])([^>\"]+)([>\"])")
        set(${OUT_FAILURE}
          "LIBRETRO_INCLUDE_GUARD_FAIL: ${SOURCE_REL}: malformed include"
          PARENT_SCOPE)
        set(${OUT_COUNT} "${ADAPTER_COUNT}" PARENT_SCOPE)
        return()
      endif()
      set(OPEN "${CMAKE_MATCH_1}")
      set(INCLUDE_NAME "${CMAKE_MATCH_2}")
      set(CLOSE "${CMAKE_MATCH_3}")
      set(TOKEN "${OPEN}${INCLUDE_NAME}${CLOSE}")

      # Any src/ internal path is forbidden regardless of its delimiters.
      if(INCLUDE_NAME MATCHES "^src/")
        set(${OUT_FAILURE}
          "LIBRETRO_INCLUDE_GUARD_FAIL: ${SOURCE_REL}: ${TOKEN}"
          PARENT_SCOPE)
        set(${OUT_COUNT} "${ADAPTER_COUNT}" PARENT_SCOPE)
        return()
      endif()

      set(ALLOWED FALSE)
      if(OPEN STREQUAL "\"" AND CLOSE STREQUAL "\"")
        # video.h and audio.h are the adapter's own module interfaces.
        # presentation.h is the SDL-free presentation module interface compiled
        # into the module; it is not an SDL3 header, and the protected
        # hosts/sdl3/ baseline still proves the file is unchanged.
        if(INCLUDE_NAME STREQUAL "libretro.h" OR INCLUDE_NAME STREQUAL "instance.h" OR
           INCLUDE_NAME STREQUAL "video.h" OR
           INCLUDE_NAME STREQUAL "audio.h" OR
           INCLUDE_NAME STREQUAL "presentation.h" OR
           INCLUDE_NAME STREQUAL "twentysixhundo/twentysixhundo.h")
          set(ALLOWED TRUE)
        endif()
      elseif(OPEN STREQUAL "<" AND CLOSE STREQUAL ">")
        if(INCLUDE_NAME STREQUAL "twentysixhundo/twentysixhundo.h" OR
           INCLUDE_NAME IN_LIST TWX_STD_ALLOWLIST)
          set(ALLOWED TRUE)
        endif()
      endif()

      if(NOT ALLOWED)
        set(${OUT_FAILURE}
          "LIBRETRO_INCLUDE_GUARD_FAIL: ${SOURCE_REL}: ${TOKEN}"
          PARENT_SCOPE)
        set(${OUT_COUNT} "${ADAPTER_COUNT}" PARENT_SCOPE)
        return()
      endif()
    endforeach()
  endforeach()

  set(${OUT_FAILURE} "" PARENT_SCOPE)
  set(${OUT_COUNT} "${ADAPTER_COUNT}" PARENT_SCOPE)
endfunction()

# Verify that the adapter directory contains exactly the pinned source set.
# Returns an empty OUT_FAILURE on success, otherwise a named
# LIBRETRO_ADAPTER_MANIFEST_FAIL naming the missing or unexpected file. Also
# returns the C-source count and the translation-unit count (every file except
# the vendored libretro.h) so the callers can pin the scan counts.
function(twx_verify_adapter_manifest ADAPTER_DIR OUT_FAILURE OUT_C_COUNT
    OUT_TU_COUNT)
  file(GLOB ADAPTER_FILES "${ADAPTER_DIR}/*.c" "${ADAPTER_DIR}/*.h")
  set(ACTUAL_FILES "")
  set(ACTUAL_C_COUNT 0)
  set(ACTUAL_TU_COUNT 0)
  foreach(FILE IN LISTS ADAPTER_FILES)
    get_filename_component(FILE_NAME "${FILE}" NAME)
    list(APPEND ACTUAL_FILES "${FILE_NAME}")
    if(FILE_NAME MATCHES "\\.c$")
      math(EXPR ACTUAL_C_COUNT "${ACTUAL_C_COUNT} + 1")
    endif()
    if(NOT FILE_NAME STREQUAL "libretro.h")
      math(EXPR ACTUAL_TU_COUNT "${ACTUAL_TU_COUNT} + 1")
    endif()
  endforeach()

  foreach(NAME IN LISTS TWX_ADAPTER_FILES)
    if(NOT NAME IN_LIST ACTUAL_FILES)
      set(${OUT_FAILURE}
        "LIBRETRO_ADAPTER_MANIFEST_FAIL: missing adapter file ${NAME}"
        PARENT_SCOPE)
      set(${OUT_C_COUNT} "${ACTUAL_C_COUNT}" PARENT_SCOPE)
      set(${OUT_TU_COUNT} "${ACTUAL_TU_COUNT}" PARENT_SCOPE)
      return()
    endif()
  endforeach()
  foreach(NAME IN LISTS ACTUAL_FILES)
    if(NOT NAME IN_LIST TWX_ADAPTER_FILES)
      set(${OUT_FAILURE}
        "LIBRETRO_ADAPTER_MANIFEST_FAIL: unexpected adapter file ${NAME}"
        PARENT_SCOPE)
      set(${OUT_C_COUNT} "${ACTUAL_C_COUNT}" PARENT_SCOPE)
      set(${OUT_TU_COUNT} "${ACTUAL_TU_COUNT}" PARENT_SCOPE)
      return()
    endif()
  endforeach()

  set(${OUT_FAILURE} "" PARENT_SCOPE)
  set(${OUT_C_COUNT} "${ACTUAL_C_COUNT}" PARENT_SCOPE)
  set(${OUT_TU_COUNT} "${ACTUAL_TU_COUNT}" PARENT_SCOPE)
endfunction()

# Recompute the SHA-256 of every manifest path and reject any content change,
# removed protected file or added protected file. Returns an empty OUT_FAILURE
# on success, otherwise a named LIBRETRO_BASELINE_DRIFT failure with the path.
function(twx_verify_baseline BASELINE_FILE PROJECT_ROOT OUT_FAILURE OUT_COUNT)
  if(NOT EXISTS "${BASELINE_FILE}" OR IS_DIRECTORY "${BASELINE_FILE}")
    set(${OUT_FAILURE} "LIBRETRO_BASELINE_DRIFT: baseline manifest is absent"
      PARENT_SCOPE)
    set(${OUT_COUNT} 0 PARENT_SCOPE)
    return()
  endif()

  file(STRINGS "${BASELINE_FILE}" BASELINE_LINES)
  set(SEEN_BASELINE FALSE)
  set(ENTRY_COUNT 0)
  set(MANIFEST_PATHS "")
  set(MANIFEST_HASHES "")
  foreach(LINE IN LISTS BASELINE_LINES)
    if(NOT SEEN_BASELINE)
      if(NOT LINE MATCHES "^# baseline=")
        set(${OUT_FAILURE}
          "LIBRETRO_BASELINE_DRIFT: baseline manifest lacks its '# baseline=' line"
          PARENT_SCOPE)
        set(${OUT_COUNT} 0 PARENT_SCOPE)
        return()
      endif()
      set(SEEN_BASELINE TRUE)
      continue()
    endif()
    if(LINE MATCHES "^#")
      continue()
    endif()
    if(NOT LINE MATCHES "^([0-9a-fA-F]+)[ \t]+(.+)$")
      set(${OUT_FAILURE} "LIBRETRO_BASELINE_DRIFT: malformed baseline entry"
        PARENT_SCOPE)
      set(${OUT_COUNT} 0 PARENT_SCOPE)
      return()
    endif()
    string(LENGTH "${CMAKE_MATCH_1}" MANIFEST_HASH_LENGTH)
    if(NOT MANIFEST_HASH_LENGTH EQUAL 64)
      set(${OUT_FAILURE} "LIBRETRO_BASELINE_DRIFT: malformed baseline entry"
        PARENT_SCOPE)
      set(${OUT_COUNT} 0 PARENT_SCOPE)
      return()
    endif()
    list(APPEND MANIFEST_HASHES "${CMAKE_MATCH_1}")
    list(APPEND MANIFEST_PATHS "${CMAKE_MATCH_2}")
    math(EXPR ENTRY_COUNT "${ENTRY_COUNT} + 1")
  endforeach()

  if(NOT SEEN_BASELINE)
    set(${OUT_FAILURE} "LIBRETRO_BASELINE_DRIFT: baseline manifest is empty"
      PARENT_SCOPE)
    set(${OUT_COUNT} 0 PARENT_SCOPE)
    return()
  endif()
  if(ENTRY_COUNT EQUAL 0)
    set(${OUT_FAILURE}
      "LIBRETRO_BASELINE_DRIFT: baseline manifest has no entries"
      PARENT_SCOPE)
    set(${OUT_COUNT} 0 PARENT_SCOPE)
    return()
  endif()

  math(EXPR LAST_ENTRY "${ENTRY_COUNT} - 1")
  foreach(INDEX RANGE 0 ${LAST_ENTRY})
    list(GET MANIFEST_PATHS ${INDEX} MANIFEST_PATH)
    list(GET MANIFEST_HASHES ${INDEX} MANIFEST_HASH)
    set(FULL_PATH "${PROJECT_ROOT}/${MANIFEST_PATH}")
    if(NOT EXISTS "${FULL_PATH}" OR IS_DIRECTORY "${FULL_PATH}")
      set(${OUT_FAILURE} "LIBRETRO_BASELINE_DRIFT: ${MANIFEST_PATH}"
        PARENT_SCOPE)
      set(${OUT_COUNT} 0 PARENT_SCOPE)
      return()
    endif()
    file(SHA256 "${FULL_PATH}" ACTUAL_HASH)
    if(NOT ACTUAL_HASH STREQUAL MANIFEST_HASH)
      set(${OUT_FAILURE} "LIBRETRO_BASELINE_DRIFT: ${MANIFEST_PATH}"
        PARENT_SCOPE)
      set(${OUT_COUNT} 0 PARENT_SCOPE)
      return()
    endif()
  endforeach()

  # Reject any protected file present in the working tree but absent from the
  # manifest, so a local edit cannot hide inside the phase's own commit. Hidden
  # filesystem entries (for example macOS .DS_Store) are not protected sources
  # and are ignored; the manifest is generated from tracked files only.
  file(GLOB_RECURSE ACTUAL_FILES RELATIVE "${PROJECT_ROOT}"
    "${PROJECT_ROOT}/src/*" "${PROJECT_ROOT}/include/*"
    "${PROJECT_ROOT}/hosts/sdl3/*")
  list(SORT ACTUAL_FILES)
  foreach(ACTUAL_FILE IN LISTS ACTUAL_FILES)
    if(ACTUAL_FILE MATCHES "(^|/)\\.")
      continue()
    endif()
    if(NOT ACTUAL_FILE IN_LIST MANIFEST_PATHS)
      set(${OUT_FAILURE} "LIBRETRO_BASELINE_DRIFT: ${ACTUAL_FILE}"
        PARENT_SCOPE)
      set(${OUT_COUNT} 0 PARENT_SCOPE)
      return()
    endif()
  endforeach()

  set(${OUT_FAILURE} "" PARENT_SCOPE)
  set(${OUT_COUNT} "${ENTRY_COUNT}" PARENT_SCOPE)
endfunction()

# Forbidden timing tokens: the sleep family, the wall-clock read family and the
# SDL pacing family. The core must never self-pace; the frontend owns timing.
set(TWX_NO_PACING_TOKENS
  sleep usleep nanosleep clock_gettime gettimeofday SDL_Delay SDL_GetTicks)

# Match one forbidden token in TEXT at an identifier boundary, so `time_t`,
# `timer` and `clocks_since_sync` are not false positives. Returns an empty
# OUT_FAILURE when no token matches, otherwise a named failure naming the token.
function(twx_no_pacing_match TEXT FILE_REL OUT_FAILURE OUT_HIT)
  foreach(TOKEN IN LISTS TWX_NO_PACING_TOKENS)
    if("${TEXT}" MATCHES "(^|[^A-Za-z0-9_])${TOKEN}([^A-Za-z0-9_]|$)")
      set(${OUT_FAILURE}
        "LIBRETRO_NO_PACING_FAIL: ${FILE_REL}: ${TOKEN}" PARENT_SCOPE)
      set(${OUT_HIT} TRUE PARENT_SCOPE)
      return()
    endif()
  endforeach()
  set(${OUT_FAILURE} "" PARENT_SCOPE)
  set(${OUT_HIT} FALSE PARENT_SCOPE)
endfunction()

# Strip C/C++ comment text from one source line, carrying block-comment state
# across lines. IN_BLOCK says the line starts inside a block comment. OUT_CODE
# is the remaining code text: a trailing `//` comment is removed, and only the
# text outside `/* ... */` spans is kept. String (`"`) and character (`'`)
# literals are tracked with backslash escapes, so a `//` or `/*` inside a
# literal is not treated as a comment opener. Code after a same-line `*/` is
# preserved, so a call placed after a block-comment terminator is still
# scanned. A literal cannot legally span an uncontinued newline, so literal
# state is tracked per line. OUT_BLOCK says the line ends inside a block
# comment.
function(twx_strip_comments_line IN_LINE IN_BLOCK OUT_CODE OUT_BLOCK)
  set(CODE "")
  set(BLOCK ${IN_BLOCK})
  set(REST "${IN_LINE}")
  while(TRUE)
    string(LENGTH "${REST}" REST_LEN)
    if(REST_LEN EQUAL 0)
      break()
    endif()
    if(BLOCK)
      string(FIND "${REST}" "*/" CLOSE)
      if(CLOSE EQUAL -1)
        set(REST "")
      else()
        math(EXPR SKIP "${CLOSE} + 2")
        if(SKIP GREATER_EQUAL REST_LEN)
          set(REST "")
        else()
          string(SUBSTRING "${REST}" ${SKIP} -1 REST)
        endif()
        set(BLOCK FALSE)
      endif()
    else()
      # Find the first comment opener outside a string or character literal.
      # Quote and escape state is local to this line.
      set(INDEX 0)
      set(LITERAL "")
      set(ESCAPE FALSE)
      set(OPEN_AT -1)
      set(OPEN_KIND "")
      while(INDEX LESS REST_LEN)
        string(SUBSTRING "${REST}" ${INDEX} 1 CH)
        if(NOT LITERAL STREQUAL "")
          if(ESCAPE)
            set(ESCAPE FALSE)
          elseif(CH STREQUAL "\\")
            set(ESCAPE TRUE)
          elseif(CH STREQUAL "${LITERAL}")
            set(LITERAL "")
          endif()
          math(EXPR INDEX "${INDEX} + 1")
        elseif(CH STREQUAL "\"" OR CH STREQUAL "'")
          set(LITERAL "${CH}")
          math(EXPR INDEX "${INDEX} + 1")
        elseif(CH STREQUAL "/")
          math(EXPR NEXT_INDEX "${INDEX} + 1")
          if(NEXT_INDEX LESS REST_LEN)
            string(SUBSTRING "${REST}" ${NEXT_INDEX} 1 NEXT_CH)
            if(NEXT_CH STREQUAL "/")
              set(OPEN_AT ${INDEX})
              set(OPEN_KIND "//")
              break()
            elseif(NEXT_CH STREQUAL "*")
              set(OPEN_AT ${INDEX})
              set(OPEN_KIND "/*")
              break()
            endif()
          endif()
          math(EXPR INDEX "${INDEX} + 1")
        else()
          math(EXPR INDEX "${INDEX} + 1")
        endif()
      endwhile()

      if(OPEN_AT EQUAL -1)
        string(APPEND CODE "${REST}")
        set(REST "")
      elseif(OPEN_KIND STREQUAL "//")
        string(SUBSTRING "${REST}" 0 ${OPEN_AT} SEGMENT)
        string(APPEND CODE "${SEGMENT}")
        set(REST "")
      else()
        string(SUBSTRING "${REST}" 0 ${OPEN_AT} SEGMENT)
        string(APPEND CODE "${SEGMENT}")
        math(EXPR AFTER_OPEN "${OPEN_AT} + 2")
        if(AFTER_OPEN GREATER_EQUAL REST_LEN)
          set(TAIL "")
        else()
          string(SUBSTRING "${REST}" ${AFTER_OPEN} -1 TAIL)
        endif()
        string(FIND "${TAIL}" "*/" CLOSE)
        if(CLOSE EQUAL -1)
          set(BLOCK TRUE)
          set(REST "")
        else()
          math(EXPR SKIP "${CLOSE} + 2")
          string(LENGTH "${TAIL}" TAIL_LEN)
          if(SKIP GREATER_EQUAL TAIL_LEN)
            set(REST "")
          else()
            string(SUBSTRING "${TAIL}" ${SKIP} -1 REST)
          endif()
        endif()
      endif()
    endif()
  endwhile()
  set(${OUT_CODE} "${CODE}" PARENT_SCOPE)
  set(${OUT_BLOCK} ${BLOCK} PARENT_SCOPE)
endfunction()

# Scan every given C source for a forbidden timing token after stripping
# comment text. The state machine above removes trailing `//` comments, keeps
# only the code outside `/* ... */` spans, and resumes scanning after a `*/`
# that closes mid-line, so comment text is never matched and a call after a
# block-comment terminator is not hidden. Returns an empty OUT_FAILURE on
# success, otherwise "LIBRETRO_NO_PACING_FAIL: <path>: <token>".
function(twx_scan_no_pacing FILES REL_BASE OUT_FAILURE OUT_COUNT)
  set(COUNT 0)
  foreach(FILE IN LISTS FILES)
    file(RELATIVE_PATH FILE_REL "${REL_BASE}" "${FILE}")
    file(STRINGS "${FILE}" SOURCE_LINES)
    set(IN_BLOCK FALSE)
    foreach(LINE IN LISTS SOURCE_LINES)
      twx_strip_comments_line("${LINE}" ${IN_BLOCK} CODE_LINE NEXT_BLOCK)
      set(IN_BLOCK ${NEXT_BLOCK})
      if(NOT CODE_LINE STREQUAL "")
        twx_no_pacing_match("${CODE_LINE}" "${FILE_REL}"
          MATCH_FAILURE MATCH_HIT)
        if(MATCH_HIT)
          set(${OUT_FAILURE} "${MATCH_FAILURE}" PARENT_SCOPE)
          set(${OUT_COUNT} "${COUNT}" PARENT_SCOPE)
          return()
        endif()
      endif()
    endforeach()
    math(EXPR COUNT "${COUNT} + 1")
  endforeach()
  set(${OUT_FAILURE} "" PARENT_SCOPE)
  set(${OUT_COUNT} "${COUNT}" PARENT_SCOPE)
endfunction()

# The positive scan covers every adapter C source and the SDL-free presentation
# source compiled into the module. Both the adapter source count and the scanned
# file count are pinned from the manifest, so a removed or added adapter source
# fails closed instead of silently shrinking the scan.
function(twx_no_pacing_positive OUT_FAILURE OUT_FILES)
  twx_verify_adapter_manifest("${TWX_PROJECT_ROOT}/hosts/libretro"
    MANIFEST_FAILURE MANIFEST_C_COUNT MANIFEST_TU_COUNT)
  if(NOT MANIFEST_FAILURE STREQUAL "")
    set(${OUT_FAILURE} "${MANIFEST_FAILURE}" PARENT_SCOPE)
    return()
  endif()
  file(GLOB ADAPTER_C_SOURCES "${TWX_PROJECT_ROOT}/hosts/libretro/*.c")
  list(LENGTH ADAPTER_C_SOURCES ADAPTER_C_COUNT)
  if(NOT ADAPTER_C_COUNT EQUAL MANIFEST_C_COUNT)
    set(${OUT_FAILURE}
      "LIBRETRO_NO_PACING_FAIL: expected ${MANIFEST_C_COUNT} adapter C sources, found ${ADAPTER_C_COUNT}"
      PARENT_SCOPE)
    return()
  endif()
  set(PACING_SOURCES ${ADAPTER_C_SOURCES})
  list(APPEND PACING_SOURCES "${TWX_PROJECT_ROOT}/hosts/sdl3/presentation.c")
  math(EXPR EXPECTED_FILES "${MANIFEST_C_COUNT} + 1")
  twx_scan_no_pacing("${PACING_SOURCES}" "${TWX_PROJECT_ROOT}"
    PACING_FAILURE PACING_COUNT)
  if(NOT PACING_FAILURE STREQUAL "")
    set(${OUT_FAILURE} "${PACING_FAILURE}" PARENT_SCOPE)
    return()
  endif()
  if(NOT PACING_COUNT EQUAL EXPECTED_FILES)
    set(${OUT_FAILURE}
      "LIBRETRO_NO_PACING_FAIL: expected ${EXPECTED_FILES} scanned files, found ${PACING_COUNT}"
      PARENT_SCOPE)
    return()
  endif()
  set(${OUT_FAILURE} "" PARENT_SCOPE)
  set(${OUT_FILES} "${PACING_COUNT}" PARENT_SCOPE)
endfunction()

# The no-pacing self-check: injected calls must be rejected and comment-only
# occurrences must pass. The cases cover the comment shapes the scan handles:
# a multi-line block comment, a comment-only source, a trailing `//` comment
# naming a token, code after a same-line `*/`, code after a block comment that
# closes mid-line, and forbidden calls that follow a `//` or `/*` sequence
# inside a string literal (which must not be mistaken for a comment opener).
# The case directory lives under the control root, never under
# hosts/libretro, and is removed before returning.
function(twx_control_no_pacing CONTROL_ROOT OUT_OK)
  string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef TOKEN)
  set(CASE_DIR "${CONTROL_ROOT}/no-pacing-${TOKEN}")
  file(MAKE_DIRECTORY "${CASE_DIR}")
  file(WRITE "${CASE_DIR}/synthetic.c"
"/* A benign block comment.
 * sleep is forbidden text but this line is only a comment.
 */
int twx_control(void) { return usleep(0); }
")
  file(WRITE "${CASE_DIR}/comment_only.c"
"/* A benign block comment.
 * sleep and clock_gettime are named here only as comment text.
 */
int twx_control_comment(void) { return 0; }
")
  file(WRITE "${CASE_DIR}/trailing_comment.c"
"int twx_control_trailing(void) { return 0; } // sleep and SDL_Delay are comment text
")
  file(WRITE "${CASE_DIR}/block_then_code.c"
"/* note */ SDL_Delay(16);
")
  file(WRITE "${CASE_DIR}/block_close_then_code.c"
"/*
 * sleep and clock_gettime are comment text
 */ usleep(1);
")
  file(WRITE "${CASE_DIR}/url_in_string.c"
"const char *u = \"http://example\"; SDL_Delay(16);
")
  file(WRITE "${CASE_DIR}/block_open_in_string.c"
"const char *u = \"/*\"; SDL_Delay(16);
")
  twx_scan_no_pacing("${CASE_DIR}/synthetic.c" "${CASE_DIR}"
    INJECTED_FAILURE INJECTED_COUNT)
  twx_scan_no_pacing("${CASE_DIR}/comment_only.c" "${CASE_DIR}"
    COMMENT_FAILURE COMMENT_COUNT)
  twx_scan_no_pacing("${CASE_DIR}/trailing_comment.c" "${CASE_DIR}"
    TRAILING_FAILURE TRAILING_COUNT)
  twx_scan_no_pacing("${CASE_DIR}/block_then_code.c" "${CASE_DIR}"
    BLOCK_THEN_FAILURE BLOCK_THEN_COUNT)
  twx_scan_no_pacing("${CASE_DIR}/block_close_then_code.c" "${CASE_DIR}"
    BLOCK_CLOSE_FAILURE BLOCK_CLOSE_COUNT)
  twx_scan_no_pacing("${CASE_DIR}/url_in_string.c" "${CASE_DIR}"
    URL_FAILURE URL_COUNT)
  twx_scan_no_pacing("${CASE_DIR}/block_open_in_string.c" "${CASE_DIR}"
    BLOCK_OPEN_FAILURE BLOCK_OPEN_COUNT)
  file(REMOVE_RECURSE "${CASE_DIR}")

  if(NOT INJECTED_FAILURE MATCHES
      "^LIBRETRO_NO_PACING_FAIL: synthetic\\.c: usleep$")
    set(${OUT_OK} FALSE PARENT_SCOPE)
    return()
  endif()
  if(NOT COMMENT_FAILURE STREQUAL "")
    set(${OUT_OK} FALSE PARENT_SCOPE)
    return()
  endif()
  if(NOT TRAILING_FAILURE STREQUAL "")
    set(${OUT_OK} FALSE PARENT_SCOPE)
    return()
  endif()
  if(NOT BLOCK_THEN_FAILURE MATCHES
      "^LIBRETRO_NO_PACING_FAIL: block_then_code\\.c: SDL_Delay$")
    set(${OUT_OK} FALSE PARENT_SCOPE)
    return()
  endif()
  if(NOT BLOCK_CLOSE_FAILURE MATCHES
      "^LIBRETRO_NO_PACING_FAIL: block_close_then_code\\.c: usleep$")
    set(${OUT_OK} FALSE PARENT_SCOPE)
    return()
  endif()
  if(NOT URL_FAILURE MATCHES
      "^LIBRETRO_NO_PACING_FAIL: url_in_string\\.c: SDL_Delay$")
    set(${OUT_OK} FALSE PARENT_SCOPE)
    return()
  endif()
  if(NOT BLOCK_OPEN_FAILURE MATCHES
      "^LIBRETRO_NO_PACING_FAIL: block_open_in_string\\.c: SDL_Delay$")
    set(${OUT_OK} FALSE PARENT_SCOPE)
    return()
  endif()
  set(${OUT_OK} TRUE PARENT_SCOPE)
endfunction()

# The adapter manifest control: a synthetic adapter directory with one expected
# source removed must be rejected by name, and a directory with one unlisted
# extra source must be rejected by name. This proves the pinned manifest fails
# closed when an adapter file is missing or added.
function(twx_control_adapter_manifest CONTROL_ROOT OUT_OK)
  string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef TOKEN)

  set(MISSING_DIR "${CONTROL_ROOT}/adapter-missing-${TOKEN}")
  file(MAKE_DIRECTORY "${MISSING_DIR}")
  set(OMITTED "")
  foreach(NAME IN LISTS TWX_ADAPTER_FILES)
    if(OMITTED STREQUAL "" AND NAME MATCHES "\\.c$")
      set(OMITTED "${NAME}")
    else()
      file(WRITE "${MISSING_DIR}/${NAME}" "")
    endif()
  endforeach()
  twx_verify_adapter_manifest("${MISSING_DIR}" MISSING_FAILURE MISSING_C
    MISSING_TUS)
  file(REMOVE_RECURSE "${MISSING_DIR}")

  set(EXTRA_DIR "${CONTROL_ROOT}/adapter-extra-${TOKEN}")
  file(MAKE_DIRECTORY "${EXTRA_DIR}")
  foreach(NAME IN LISTS TWX_ADAPTER_FILES)
    file(WRITE "${EXTRA_DIR}/${NAME}" "")
  endforeach()
  file(WRITE "${EXTRA_DIR}/extra_source.c" "")
  twx_verify_adapter_manifest("${EXTRA_DIR}" EXTRA_FAILURE EXTRA_C EXTRA_TUS)
  file(REMOVE_RECURSE "${EXTRA_DIR}")

  if(NOT MISSING_FAILURE MATCHES
      "^LIBRETRO_ADAPTER_MANIFEST_FAIL: missing adapter file ${OMITTED}$")
    set(${OUT_OK} FALSE PARENT_SCOPE)
    return()
  endif()
  if(NOT EXTRA_FAILURE MATCHES
      "^LIBRETRO_ADAPTER_MANIFEST_FAIL: unexpected adapter file extra_source\\.c$")
    set(${OUT_OK} FALSE PARENT_SCOPE)
    return()
  endif()
  set(${OUT_OK} TRUE PARENT_SCOPE)
endfunction()

# Run the positive scan and baseline check in one step.
function(twx_positive_check OUT_FAILURE OUT_TUS OUT_FILES)
  twx_verify_adapter_manifest("${TWX_PROJECT_ROOT}/hosts/libretro"
    MANIFEST_FAILURE MANIFEST_C_COUNT MANIFEST_TU_COUNT)
  if(NOT MANIFEST_FAILURE STREQUAL "")
    set(${OUT_FAILURE} "${MANIFEST_FAILURE}" PARENT_SCOPE)
    return()
  endif()
  twx_scan_adapter_includes("${TWX_PROJECT_ROOT}/hosts/libretro"
    "${TWX_PROJECT_ROOT}" SCAN_FAILURE SCAN_COUNT)
  if(NOT SCAN_FAILURE STREQUAL "")
    set(${OUT_FAILURE} "${SCAN_FAILURE}" PARENT_SCOPE)
    return()
  endif()
  if(NOT SCAN_COUNT EQUAL MANIFEST_TU_COUNT)
    set(${OUT_FAILURE}
      "LIBRETRO_ADAPTER_MANIFEST_FAIL: scanned ${SCAN_COUNT} translation units, expected ${MANIFEST_TU_COUNT}"
      PARENT_SCOPE)
    return()
  endif()
  twx_verify_baseline("${TWX_BASELINE_FILE}" "${TWX_PROJECT_ROOT}"
    BASELINE_FAILURE BASELINE_COUNT)
  if(NOT BASELINE_FAILURE STREQUAL "")
    set(${OUT_FAILURE} "${BASELINE_FAILURE}" PARENT_SCOPE)
    return()
  endif()
  set(${OUT_FAILURE} "" PARENT_SCOPE)
  set(${OUT_TUS} "${MANIFEST_TU_COUNT}" PARENT_SCOPE)
  set(${OUT_FILES} "${BASELINE_COUNT}" PARENT_SCOPE)
endfunction()

# Control 1: a synthetic adapter with a forbidden include must be rejected.
function(twx_control_forbidden_include CONTROL_ROOT OUT_OK)
  string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef TOKEN)
  set(CASE_DIR "${CONTROL_ROOT}/forbidden-include-${TOKEN}")
  file(MAKE_DIRECTORY "${CASE_DIR}")
  file(WRITE "${CASE_DIR}/synthetic.c" "#include <SDL3/SDL.h>\n")
  twx_scan_adapter_includes("${CASE_DIR}" "${CASE_DIR}"
    SCAN_FAILURE SCAN_COUNT)
  file(REMOVE_RECURSE "${CASE_DIR}")
  if(SCAN_FAILURE MATCHES "^LIBRETRO_INCLUDE_GUARD_FAIL: ")
    set(${OUT_OK} TRUE PARENT_SCOPE)
  else()
    set(${OUT_OK} FALSE PARENT_SCOPE)
  endif()
endfunction()

# Control 2: a manifest with one flipped hash must be rejected as drift.
function(twx_control_baseline_drift CONTROL_ROOT BASELINE_FILE PROJECT_ROOT
    OUT_OK)
  if(NOT EXISTS "${BASELINE_FILE}")
    set(${OUT_OK} FALSE PARENT_SCOPE)
    return()
  endif()
  file(STRINGS "${BASELINE_FILE}" BASELINE_LINES)
  set(SYNTHETIC_TEXT "")
  set(FLIPPED FALSE)
  foreach(LINE IN LISTS BASELINE_LINES)
    if(NOT FLIPPED AND LINE MATCHES "^([0-9a-fA-F]+)([ \t]+.+)$")
      set(HASH "${CMAKE_MATCH_1}")
      set(REST "${CMAKE_MATCH_2}")
      string(SUBSTRING "${HASH}" 0 1 FIRST_CHAR)
      if(FIRST_CHAR STREQUAL "0")
        set(NEW_CHAR "1")
      else()
        set(NEW_CHAR "0")
      endif()
      string(SUBSTRING "${HASH}" 1 -1 HASH_TAIL)
      string(APPEND SYNTHETIC_TEXT "${NEW_CHAR}${HASH_TAIL}${REST}\n")
      set(FLIPPED TRUE)
    else()
      string(APPEND SYNTHETIC_TEXT "${LINE}\n")
    endif()
  endforeach()
  if(NOT FLIPPED)
    set(${OUT_OK} FALSE PARENT_SCOPE)
    return()
  endif()

  string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef TOKEN)
  set(CASE_DIR "${CONTROL_ROOT}/baseline-drift-${TOKEN}")
  file(MAKE_DIRECTORY "${CASE_DIR}")
  set(SYNTHETIC_MANIFEST "${CASE_DIR}/baseline.sha256")
  file(WRITE "${SYNTHETIC_MANIFEST}" "${SYNTHETIC_TEXT}")
  twx_verify_baseline("${SYNTHETIC_MANIFEST}" "${PROJECT_ROOT}"
    VERIFY_FAILURE VERIFY_COUNT)
  file(REMOVE_RECURSE "${CASE_DIR}")
  if(VERIFY_FAILURE MATCHES "^LIBRETRO_BASELINE_DRIFT: ")
    set(${OUT_OK} TRUE PARENT_SCOPE)
  else()
    set(${OUT_OK} FALSE PARENT_SCOPE)
  endif()
endfunction()

# Control 3: a manifest missing one protected path must be rejected as drift
# naming that path.
function(twx_control_baseline_missing_file CONTROL_ROOT BASELINE_FILE
    PROJECT_ROOT OUT_OK)
  if(NOT EXISTS "${BASELINE_FILE}")
    set(${OUT_OK} FALSE PARENT_SCOPE)
    return()
  endif()
  file(STRINGS "${BASELINE_FILE}" BASELINE_LINES)
  set(SYNTHETIC_TEXT "")
  set(REMOVED FALSE)
  foreach(LINE IN LISTS BASELINE_LINES)
    if(NOT REMOVED AND LINE MATCHES "^[0-9a-fA-F]+[ \t]+(.+)$")
      set(REMOVED TRUE)
      # Drop this one protected path from the synthetic manifest.
    else()
      string(APPEND SYNTHETIC_TEXT "${LINE}\n")
    endif()
  endforeach()
  if(NOT REMOVED)
    set(${OUT_OK} FALSE PARENT_SCOPE)
    return()
  endif()

  string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef TOKEN)
  set(CASE_DIR "${CONTROL_ROOT}/baseline-missing-file-${TOKEN}")
  file(MAKE_DIRECTORY "${CASE_DIR}")
  set(SYNTHETIC_MANIFEST "${CASE_DIR}/baseline.sha256")
  file(WRITE "${SYNTHETIC_MANIFEST}" "${SYNTHETIC_TEXT}")
  twx_verify_baseline("${SYNTHETIC_MANIFEST}" "${PROJECT_ROOT}"
    VERIFY_FAILURE VERIFY_COUNT)
  file(REMOVE_RECURSE "${CASE_DIR}")
  if(VERIFY_FAILURE MATCHES "^LIBRETRO_BASELINE_DRIFT: [^ ].*")
    set(${OUT_OK} TRUE PARENT_SCOPE)
  else()
    set(${OUT_OK} FALSE PARENT_SCOPE)
  endif()
endfunction()

# Control, selftest and positive modes all write a synthetic no-pacing case
# directory under a writable control root. The registered lanes always pass an
# explicit writable TWX_CONTROL_ROOT (the build directory), so the read-only
# source mount is never written. Resolve the default only when the caller did
# not supply one (a macro, so the assignment lands in this scope).
macro(twx_prepare_control_root)
  if(NOT DEFINED TWX_CONTROL_ROOT OR "${TWX_CONTROL_ROOT}" STREQUAL "")
    set(TWX_CONTROL_ROOT
      "${TWX_PROJECT_ROOT}/build/twx-libretro-include-guard")
  endif()
  file(MAKE_DIRECTORY "${TWX_CONTROL_ROOT}")
endmacro()

if(DEFINED TWX_CONTROL AND NOT "${TWX_CONTROL}" STREQUAL "")
  twx_prepare_control_root()
  set(CONTROL_CASE "${TWX_CONTROL}")
  if(NOT CONTROL_CASE MATCHES
      "^(forbidden-include|baseline-drift|baseline-missing-file)$")
    message(FATAL_ERROR
      "LIBRETRO_INCLUDE_GUARD_FAIL: unknown control ${CONTROL_CASE}")
  endif()
  if(CONTROL_CASE STREQUAL "forbidden-include")
    twx_control_forbidden_include("${TWX_CONTROL_ROOT}" CONTROL_OK)
  elseif(CONTROL_CASE STREQUAL "baseline-drift")
    twx_control_baseline_drift("${TWX_CONTROL_ROOT}" "${TWX_BASELINE_FILE}"
      "${TWX_PROJECT_ROOT}" CONTROL_OK)
  else()
    twx_control_baseline_missing_file("${TWX_CONTROL_ROOT}"
      "${TWX_BASELINE_FILE}" "${TWX_PROJECT_ROOT}" CONTROL_OK)
  endif()
  if(NOT CONTROL_OK)
    message(FATAL_ERROR
      "LIBRETRO_INCLUDE_GUARD_FAIL: control ${CONTROL_CASE} was not rejected as expected")
  endif()
  string(TOUPPER "${CONTROL_CASE}" CONTROL_UPPER)
  string(REPLACE "-" "_" CONTROL_UPPER "${CONTROL_UPPER}")
  message(STATUS
    "LIBRETRO_INCLUDE_GUARD_CONTROL_${CONTROL_UPPER}_PASS")
elseif(DEFINED TWX_SELFTEST AND TWX_SELFTEST)
  twx_prepare_control_root()
  twx_positive_check(POSITIVE_FAILURE POSITIVE_TUS POSITIVE_FILES)
  if(NOT POSITIVE_FAILURE STREQUAL "")
    message(FATAL_ERROR
      "LIBRETRO_INCLUDE_GUARD_FAIL: positive check failed: ${POSITIVE_FAILURE}")
  endif()
  message(STATUS
    "LIBRETRO_INCLUDE_GUARD_PASS: adapter_tus=${POSITIVE_TUS} protected_files=${POSITIVE_FILES}")

  # The no-pacing scan and its own control run alongside the include guard in
  # selftest mode, but only the plain positive mode prints the terminal marker.
  twx_no_pacing_positive(NO_PACING_FAILURE NO_PACING_FILES)
  if(NOT NO_PACING_FAILURE STREQUAL "")
    message(FATAL_ERROR "${NO_PACING_FAILURE}")
  endif()
  message(STATUS "LIBRETRO_NO_PACING_PASS: files=${NO_PACING_FILES}")
  twx_control_no_pacing("${TWX_CONTROL_ROOT}" NO_PACING_CONTROL_OK)
  if(NOT NO_PACING_CONTROL_OK)
    message(FATAL_ERROR
      "LIBRETRO_NO_PACING_FAIL: control was not rejected as expected")
  endif()
  message(STATUS "LIBRETRO_NO_PACING_CONTROL_PASS")

  # The adapter manifest control: a removed or added adapter file is rejected.
  twx_control_adapter_manifest("${TWX_CONTROL_ROOT}" MANIFEST_CONTROL_OK)
  if(NOT MANIFEST_CONTROL_OK)
    message(FATAL_ERROR
      "LIBRETRO_ADAPTER_MANIFEST_FAIL: control was not rejected as expected")
  endif()
  message(STATUS "LIBRETRO_ADAPTER_MANIFEST_CONTROL_PASS")

  set(SELFTEST_OK TRUE)
  foreach(CONTROL_CASE IN ITEMS
      forbidden-include baseline-drift baseline-missing-file)
    if(CONTROL_CASE STREQUAL "forbidden-include")
      twx_control_forbidden_include("${TWX_CONTROL_ROOT}" CONTROL_OK)
    elseif(CONTROL_CASE STREQUAL "baseline-drift")
      twx_control_baseline_drift("${TWX_CONTROL_ROOT}" "${TWX_BASELINE_FILE}"
        "${TWX_PROJECT_ROOT}" CONTROL_OK)
    else()
      twx_control_baseline_missing_file("${TWX_CONTROL_ROOT}"
        "${TWX_BASELINE_FILE}" "${TWX_PROJECT_ROOT}" CONTROL_OK)
    endif()
    string(TOUPPER "${CONTROL_CASE}" CONTROL_UPPER)
    string(REPLACE "-" "_" CONTROL_UPPER "${CONTROL_UPPER}")
    if(CONTROL_OK)
      message(STATUS
        "LIBRETRO_INCLUDE_GUARD_CONTROL_${CONTROL_UPPER}_PASS")
    else()
      set(SELFTEST_OK FALSE)
      message(STATUS
        "LIBRETRO_INCLUDE_GUARD_CONTROL_${CONTROL_UPPER}_FAIL")
    endif()
  endforeach()
  if(NOT SELFTEST_OK)
    message(FATAL_ERROR
      "LIBRETRO_INCLUDE_GUARD_FAIL: selftest control was accepted instead of rejected")
  endif()
  message(STATUS "LIBRETRO_INCLUDE_GUARD_SELFTEST_PASS")
else()
  twx_prepare_control_root()
  twx_positive_check(POSITIVE_FAILURE POSITIVE_TUS POSITIVE_FILES)
  if(NOT POSITIVE_FAILURE STREQUAL "")
    message(FATAL_ERROR "${POSITIVE_FAILURE}")
  endif()
  message(STATUS
    "LIBRETRO_INCLUDE_GUARD_PASS: adapter_tus=${POSITIVE_TUS} protected_files=${POSITIVE_FILES}")

  # The no-pacing scan covers the adapter C sources and the presentation path.
  twx_no_pacing_positive(NO_PACING_FAILURE NO_PACING_FILES)
  if(NOT NO_PACING_FAILURE STREQUAL "")
    message(FATAL_ERROR "${NO_PACING_FAILURE}")
  endif()
  message(STATUS "LIBRETRO_NO_PACING_PASS: files=${NO_PACING_FILES}")

  # The scan's own control: an injected call is rejected, a comment-only
  # occurrence is not. A failure here is a scan defect, never a source defect.
  twx_control_no_pacing("${TWX_CONTROL_ROOT}" NO_PACING_CONTROL_OK)
  if(NOT NO_PACING_CONTROL_OK)
    message(FATAL_ERROR
      "LIBRETRO_NO_PACING_FAIL: control was not rejected as expected")
  endif()
  message(STATUS "LIBRETRO_NO_PACING_CONTROL_PASS")

  # The adapter manifest control: a removed or added adapter file is rejected.
  twx_control_adapter_manifest("${TWX_CONTROL_ROOT}" MANIFEST_CONTROL_OK)
  if(NOT MANIFEST_CONTROL_OK)
    message(FATAL_ERROR
      "LIBRETRO_ADAPTER_MANIFEST_FAIL: control was not rejected as expected")
  endif()
  message(STATUS "LIBRETRO_ADAPTER_MANIFEST_CONTROL_PASS")

  # CTest treats a PASS_REGULAR_EXPRESSION list as OR, so one terminal marker is
  # printed only after every check above has succeeded.
  message(STATUS "LIBRETRO_INCLUDE_GUARD_ALL_PASS")
endif()
