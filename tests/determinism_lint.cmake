cmake_minimum_required(VERSION 3.21)

# EFF-01 object-level determinism lint over a built core static archive.
#
# Positive mode inspects the dedicated uninstrumented twx_determinism_core
# archive and proves three properties from the built objects, never from source
# text: no undefined symbol outside a pinned libc/compiler allowlist (so no host
# service, clock, file, socket or process symbol), no writable global, and no
# floating-point instruction. The archive must contain all eleven core
# translation units, define the four pinned entry points, and disassemble to at
# least 500 instruction lines, so an empty, stripped, LTO or short archive
# cannot pass vacuously.
#
# Control mode (-DTWX_LINT_CONTROL=host|global|float|symbols) writes one seeded
# C violation into an owned per-case directory, compiles it, and requires the
# matching category checker to reject it with its named diagnostic. The global
# control also seeds a const pointer table and requires the section-aware ELF
# scan to accept it (read-only .data.rel.ro data is not a mutable global), and
# seeds a -fcommon tentative definition that must be rejected as a common
# symbol (`*COM*` on ELF, `(__DATA,__common)` on Mach-O). The
# symbols control builds a seed at -O0, where libc memory calls are not inlined,
# and requires the pinned allowlist to accept them.
# -DTWX_LINT_CONTROL=refusals exercises every fail-closed path (missing nm,
# missing objdump, empty archive, absent entry point, short disassembly) and
# requires each to refuse.
#
# Every input is required. The archive, symbol and disassembly text is parsed as
# untrusted input: no eval, no shell interpolation of file content, and every
# path is a separate execute_process argument.

set(TWX_LINT_SCRIPT "${CMAKE_CURRENT_LIST_FILE}")

foreach(_arg TWX_LINT_ARCHIVE TWX_LINT_CC TWX_LINT_PLATFORM TWX_LINT_WORK
    TWX_LINT_BUILD)
  if(NOT DEFINED ${_arg} OR "${${_arg}}" STREQUAL "")
    message(FATAL_ERROR "DETERMINISM_LINT_FAIL: ${_arg} is required")
  endif()
endforeach()

if(NOT TWX_LINT_PLATFORM STREQUAL "Darwin" AND
   NOT TWX_LINT_PLATFORM STREQUAL "Linux")
  message(FATAL_ERROR
    "DETERMINISM_LINT_FAIL: unsupported platform ${TWX_LINT_PLATFORM}")
endif()
if(TWX_LINT_PLATFORM STREQUAL "Darwin")
  set(TWX_LINT_SYMBOL_PREFIX "_")
else()
  set(TWX_LINT_SYMBOL_PREFIX "")
endif()

# Work-root containment (T-43-01): the build tree is the parent and the work
# root is its child. Resolve symlinks before writing anything, reject a
# symlinked work root, and refuse a root outside the resolved build tree.
get_filename_component(TWX_LINT_WORK_ABS "${TWX_LINT_WORK}" ABSOLUTE)
if(IS_SYMLINK "${TWX_LINT_WORK_ABS}")
  message(FATAL_ERROR "DETERMINISM_LINT_FAIL: work root is a symlink")
endif()
if(EXISTS "${TWX_LINT_WORK_ABS}" AND NOT IS_DIRECTORY "${TWX_LINT_WORK_ABS}")
  message(FATAL_ERROR "DETERMINISM_LINT_FAIL: work root is not a directory")
endif()
file(MAKE_DIRECTORY "${TWX_LINT_WORK_ABS}")
if(IS_SYMLINK "${TWX_LINT_WORK_ABS}")
  message(FATAL_ERROR "DETERMINISM_LINT_FAIL: work root is a symlink")
endif()
file(REAL_PATH "${TWX_LINT_WORK_ABS}" TWX_LINT_WORK_REAL)
file(REAL_PATH "${TWX_LINT_BUILD}" TWX_LINT_BUILD_REAL)
cmake_path(IS_PREFIX TWX_LINT_BUILD_REAL "${TWX_LINT_WORK_REAL}" NORMALIZE
  TWX_LINT_WORK_INSIDE)
if(NOT TWX_LINT_WORK_INSIDE OR
   TWX_LINT_WORK_REAL STREQUAL TWX_LINT_BUILD_REAL)
  message(FATAL_ERROR
    "DETERMINISM_LINT_FAIL: work root is outside the build tree")
endif()

# Tool presence is fail-closed. TWX_LINT_NM / TWX_LINT_OBJDUMP are optional
# overrides: a defined override is used verbatim and must exist, so the
# missing-tool path can be forced without altering the host toolchain.
if(DEFINED TWX_LINT_NM AND NOT "${TWX_LINT_NM}" STREQUAL "")
  set(TWX_LINT_NM_EXE "${TWX_LINT_NM}")
  if(NOT EXISTS "${TWX_LINT_NM_EXE}" OR IS_DIRECTORY "${TWX_LINT_NM_EXE}")
    message(FATAL_ERROR "DETERMINISM_LINT_TOOL_MISSING: nm")
  endif()
else()
  find_program(TWX_LINT_NM_FOUND nm)
  if(NOT TWX_LINT_NM_FOUND)
    message(FATAL_ERROR "DETERMINISM_LINT_TOOL_MISSING: nm")
  endif()
  set(TWX_LINT_NM_EXE "${TWX_LINT_NM_FOUND}")
endif()
if(DEFINED TWX_LINT_OBJDUMP AND NOT "${TWX_LINT_OBJDUMP}" STREQUAL "")
  set(TWX_LINT_OBJDUMP_EXE "${TWX_LINT_OBJDUMP}")
  if(NOT EXISTS "${TWX_LINT_OBJDUMP_EXE}" OR IS_DIRECTORY "${TWX_LINT_OBJDUMP_EXE}")
    message(FATAL_ERROR "DETERMINISM_LINT_TOOL_MISSING: objdump")
  endif()
else()
  find_program(TWX_LINT_OBJDUMP_FOUND objdump)
  if(NOT TWX_LINT_OBJDUMP_FOUND)
    message(FATAL_ERROR "DETERMINISM_LINT_TOOL_MISSING: objdump")
  endif()
  set(TWX_LINT_OBJDUMP_EXE "${TWX_LINT_OBJDUMP_FOUND}")
endif()

if(NOT EXISTS "${TWX_LINT_ARCHIVE}" OR IS_DIRECTORY "${TWX_LINT_ARCHIVE}")
  message(FATAL_ERROR "DETERMINISM_LINT_FAIL: archive is absent")
endif()
file(SIZE "${TWX_LINT_ARCHIVE}" TWX_LINT_ARCHIVE_SIZE)
if(TWX_LINT_ARCHIVE_SIZE EQUAL 0)
  message(FATAL_ERROR "DETERMINISM_LINT_FAIL: archive is empty")
endif()

# Return the last whitespace-separated token of every non-empty tool-output
# line, dropping archive member headers (they end in ':').
function(twx_lint_tokens TEXT OUT_NAMES)
  string(REPLACE "\n" ";" _lines "${TEXT}")
  set(_names "")
  foreach(_line IN LISTS _lines)
    string(STRIP "${_line}" _line)
    if(_line STREQUAL "")
      continue()
    endif()
    if(_line MATCHES ":$")
      continue()
    endif()
    string(REGEX MATCHALL "[^ \t]+" _fields "${_line}")
    list(GET _fields -1 _last)
    list(APPEND _names "${_last}")
  endforeach()
  set(${OUT_NAMES} "${_names}" PARENT_SCOPE)
endfunction()

# Require every core translation unit to be present as an archive member.
function(twx_lint_check_members TEXT OUT_OK OUT_DIAG)
  set(_members
    twx_api.c.o
    sha256.c.o
    cartridge_4k.c.o
    machine.c.o
    cpu6507.c.o
    bus.c.o
    tia.c.o
    riot.c.o
    audio_output.c.o
    snapshot.c.o
    diagnostics.c.o
    profile.c.o)
  list(LENGTH _members _member_count)
  set(TWX_LINT_MEMBER_COUNT "${_member_count}" PARENT_SCOPE)
  foreach(_member IN LISTS _members)
    string(FIND "${TEXT}" "${_member}" _at)
    if(_at EQUAL -1)
      set(${OUT_OK} FALSE PARENT_SCOPE)
      set(${OUT_DIAG}
        "DETERMINISM_LINT_FAIL: archive lacks member ${_member}"
        PARENT_SCOPE)
      return()
    endif()
  endforeach()
  set(${OUT_OK} TRUE PARENT_SCOPE)
  set(${OUT_DIAG} "" PARENT_SCOPE)
endfunction()

# Require no writable global. Darwin/Mach-O resolves sections with `nm -m` and
# rejects the writable data/bss/common sections; `s` type letters are read-only
# data there and must not be rejected. GNU/ELF reads `objdump -t`, which names
# the section each symbol lives in. A `static const` object that contains a
# pointer is writable in the object file and lands in `.data.rel.ro` (RELRO
# makes it read-only at load time), so the `nm` type letter alone would reject
# read-only data. Reject only symbols in .data/.bss/.sdata/.sbss/.tdata/.tbss
# and their subsections, excluding the RELRO read-only sections.
function(twx_lint_check_globals TEXT PLATFORM OUT_OK OUT_DIAG)
  string(REPLACE "\n" ";" _lines "${TEXT}")
  foreach(_line IN LISTS _lines)
    if(PLATFORM STREQUAL "Darwin")
      if(_line MATCHES "\\(__DATA,__(data|bss|common)\\)|\\(common\\)")
        string(REGEX MATCHALL "[^ \t]+" _fields "${_line}")
        list(GET _fields -1 _symbol)
        set(${OUT_OK} FALSE PARENT_SCOPE)
        set(${OUT_DIAG}
          "DETERMINISM_LINT_FAIL: writable global ${_symbol}" PARENT_SCOPE)
        return()
      endif()
    else()
      # objdump -t prints a defined symbol as `value bind type section size
      # name` (six fields, section at index 3) and a common symbol as
      # `value type *COM* size name` (five fields: no binding letter, section
      # at index 2). Reading the section third from the end resolves both
      # layouts, so the `*COM*` rejection below is reachable. A four-field
      # undefined symbol is skipped here; it is checked separately by the
      # undefined-symbol scan.
      string(REGEX MATCHALL "[^ \t]+" _fields "${_line}")
      list(LENGTH _fields _field_count)
      if(_field_count LESS 5)
        continue()
      endif()
      list(GET _fields -3 _section)
      if(_section STREQUAL "*COM*")
        list(GET _fields -1 _symbol)
        set(${OUT_OK} FALSE PARENT_SCOPE)
        set(${OUT_DIAG}
          "DETERMINISM_LINT_FAIL: writable global ${_symbol}" PARENT_SCOPE)
        return()
      endif()
      if(_section MATCHES "^\\.(data|bss|sdata|sbss|tdata|tbss)(\\..*)?$")
        # RELRO sections are read-only after relocation even though the object
        # file stores them as data: a const pointer table lives here.
        if(_section MATCHES "^\\.data\\.rel\\.ro($|\\.)")
          continue()
        endif()
        list(GET _fields -1 _symbol)
        set(${OUT_OK} FALSE PARENT_SCOPE)
        set(${OUT_DIAG}
          "DETERMINISM_LINT_FAIL: writable global ${_symbol}" PARENT_SCOPE)
        return()
      endif()
    endif()
  endforeach()
  set(${OUT_OK} TRUE PARENT_SCOPE)
  set(${OUT_DIAG} "" PARENT_SCOPE)
endfunction()

# Reject floating-point arithmetic/conversion mnemonics. fmov (an integer
# bit-move through a vector register) and the scalar moves are explicitly
# allowed. The floating-point scan runs before the instruction-count check so a
# seeded violation reports its category even though it is a short object.
function(twx_lint_check_disassembly TEXT MIN_INSTRUCTIONS OUT_OK OUT_DIAG
    OUT_INSTRUCTIONS)
  string(CONCAT _fp_mnemonics
    "addss|addsd|subss|subsd|mulss|mulsd|divss|divsd|sqrtss|sqrtsd|"
    "cvtss2sd|cvtsd2ss|cvtsi2ss|cvtsi2sd|cvttss2si|cvttsd2si|"
    "comiss|comisd|ucomiss|ucomisd|"
    "fadd[a-z0-9]*|fsub[a-z0-9]*|fmul[a-z0-9]*|fdiv[a-z0-9]*|"
    "fmadd[a-z0-9]*|fmsub[a-z0-9]*|fnmadd[a-z0-9]*|fnmsub[a-z0-9]*|"
    "fmla[a-z0-9]*|fmls[a-z0-9]*|fcvt[a-z0-9]*|scvtf[a-z0-9]*|"
    "ucvtf[a-z0-9]*|fcmp[a-z0-9]*|fsqrt[a-z0-9]*|fabs[a-z0-9]*|"
    "fneg[a-z0-9]*|frint[a-z0-9]*|fmin[a-z0-9]*|fmax[a-z0-9]*|"
    "fld[a-z0-9]*|fst[a-z0-9]*|fild[a-z0-9]*|fist[a-z0-9]*|"
    "fcom[a-z0-9]*|fucom[a-z0-9]*|fsin[a-z0-9]*|fcos[a-z0-9]*|"
    "fxch[a-z0-9]*|fscale[a-z0-9]*|frndint[a-z0-9]*")
  set(_pattern "([^A-Za-z0-9_]|^)(${_fp_mnemonics})([^A-Za-z0-9_]|$)")
  string(REPLACE "\n" ";" _lines "${TEXT}")
  set(_count 0)
  foreach(_line IN LISTS _lines)
    if(_line MATCHES "^[ \t]*[0-9a-fA-F]+:")
      math(EXPR _count "${_count} + 1")
    endif()
    if(_line MATCHES "${_pattern}")
      set(${OUT_OK} FALSE PARENT_SCOPE)
      set(${OUT_DIAG}
        "DETERMINISM_LINT_FAIL: floating-point instruction ${CMAKE_MATCH_2}"
        PARENT_SCOPE)
      set(${OUT_INSTRUCTIONS} "${_count}" PARENT_SCOPE)
      return()
    endif()
  endforeach()
  if(_count LESS MIN_INSTRUCTIONS)
    set(${OUT_OK} FALSE PARENT_SCOPE)
    set(${OUT_DIAG}
      "DETERMINISM_LINT_FAIL: disassembly has ${_count} instruction lines, expected at least ${MIN_INSTRUCTIONS}"
      PARENT_SCOPE)
    set(${OUT_INSTRUCTIONS} "${_count}" PARENT_SCOPE)
    return()
  endif()
  set(${OUT_OK} TRUE PARENT_SCOPE)
  set(${OUT_DIAG} "" PARENT_SCOPE)
  set(${OUT_INSTRUCTIONS} "${_count}" PARENT_SCOPE)
endfunction()

# Undefined symbols are checked against a pinned libc/compiler allowlist after
# subtracting the archive's own defined set, so internal twx_* cross-TU
# references pass and a new internal symbol cannot drift the allowlist. The
# four entry points prove the archive is real. A host-service name gets a named
# diagnostic before the generic one.
function(twx_lint_check_symbols UNDEFINED_TEXT DEFINED_TEXT PLATFORM
    REQUIRE_ENTRY_POINTS OUT_OK OUT_DIAG)
  if(PLATFORM STREQUAL "Darwin")
    set(_prefix "_")
  else()
    set(_prefix "")
  endif()
  twx_lint_tokens("${DEFINED_TEXT}" _defined)
  if(REQUIRE_ENTRY_POINTS)
    foreach(_entry twx_machine_create twx_machine_advance twx_cpu_tick
        twx_tia_tick)
      if(NOT "${_prefix}${_entry}" IN_LIST _defined)
        set(${OUT_OK} FALSE PARENT_SCOPE)
        set(${OUT_DIAG}
          "DETERMINISM_LINT_FAIL: archive lacks entry point ${_entry}"
          PARENT_SCOPE)
        return()
      endif()
    endforeach()
  endif()

  set(_allowlist
    bzero
    calloc
    free
    memcmp
    memcpy
    memset
    memmove
    __memcmp_chk
    __memcpy_chk
    __memmove_chk
    __memset_chk
    __stack_chk_fail
    __stack_chk_guard)
  if(PLATFORM STREQUAL "Darwin")
    set(_base_allowlist ${_allowlist})
    foreach(_name IN LISTS _base_allowlist)
      list(APPEND _allowlist "_${_name}")
    endforeach()
  endif()

  set(_host_patterns
    SDL_ fopen open read write clock time socket fork exec system)
  twx_lint_tokens("${UNDEFINED_TEXT}" _undefined)
  foreach(_name IN LISTS _undefined)
    if(_name IN_LIST _defined)
      continue()
    endif()
    if(_name IN_LIST _allowlist)
      continue()
    endif()
    set(_host_hit FALSE)
    foreach(_pattern IN LISTS _host_patterns)
      string(FIND "${_name}" "${_pattern}" _at)
      if(NOT _at EQUAL -1)
        set(_host_hit TRUE)
        break()
      endif()
    endforeach()
    set(${OUT_OK} FALSE PARENT_SCOPE)
    if(_host_hit)
      set(${OUT_DIAG}
        "DETERMINISM_LINT_FAIL: host service symbol ${_name}" PARENT_SCOPE)
    else()
      set(${OUT_DIAG} "DETERMINISM_LINT_FAIL: undefined symbol ${_name}"
        PARENT_SCOPE)
    endif()
    return()
  endforeach()
  set(${OUT_OK} TRUE PARENT_SCOPE)
  set(${OUT_DIAG} "" PARENT_SCOPE)
endfunction()

# Compile one seeded C source in an owned per-case directory. The path and the
# source are separate arguments; no shell and no eval participate. Seeds are
# built position-independent so a const pointer table deterministically lands
# in .data.rel.ro (the same placement the shipped archive uses) instead of
# depending on the toolchain's default PIE setting. Extra compiler flags may
# follow OUT_OK (for example -fcommon).
function(twx_lint_compile_seed CASE_DIR CASE_NAME SOURCE_TEXT OUT_OK)
  file(WRITE "${CASE_DIR}/${CASE_NAME}.c" "${SOURCE_TEXT}")
  execute_process(
    COMMAND "${TWX_LINT_CC}" -std=c17 -c -O0 -fPIC ${ARGN}
      -o "${CASE_DIR}/${CASE_NAME}.o" "${CASE_DIR}/${CASE_NAME}.c"
    RESULT_VARIABLE _result
    OUTPUT_VARIABLE _stdout
    ERROR_VARIABLE _stderr
    TIMEOUT 60)
  if(NOT _result STREQUAL "0")
    message(FATAL_ERROR
      "DETERMINISM_LINT_FAIL: seeded compile failed: ${_stderr}")
  endif()
  if(NOT EXISTS "${CASE_DIR}/${CASE_NAME}.o")
    set(${OUT_OK} FALSE PARENT_SCOPE)
    return()
  endif()
  set(${OUT_OK} TRUE PARENT_SCOPE)
endfunction()

if(DEFINED TWX_LINT_CONTROL AND NOT "${TWX_LINT_CONTROL}" STREQUAL "")
  if(NOT TWX_LINT_CONTROL MATCHES "^(host|global|float|symbols|refusals)$")
    message(FATAL_ERROR
      "DETERMINISM_LINT_FAIL: unknown control ${TWX_LINT_CONTROL}")
  endif()

  if(TWX_LINT_CONTROL STREQUAL "host")
    set(_case_dir "${TWX_LINT_WORK_REAL}/control-host")
    file(MAKE_DIRECTORY "${_case_dir}")
    twx_lint_compile_seed("${_case_dir}" "seeded"
      "#include <stdio.h>\nint seeded_host_service(void)\n{\n    FILE *handle = fopen(\"/dev/null\", \"r\");\n    return handle != NULL;\n}\n"
      _compiled)
    if(NOT _compiled)
      message(FATAL_ERROR "DETERMINISM_LINT_FAIL: seeded host object is absent")
    endif()
    execute_process(COMMAND "${TWX_LINT_NM_EXE}" -u "${_case_dir}/seeded.o"
      RESULT_VARIABLE _u_result OUTPUT_VARIABLE _u_out ERROR_VARIABLE _u_err
      TIMEOUT 60)
    execute_process(COMMAND "${TWX_LINT_NM_EXE}" -g --defined-only
      "${_case_dir}/seeded.o"
      RESULT_VARIABLE _d_result OUTPUT_VARIABLE _d_out ERROR_VARIABLE _d_err
      TIMEOUT 60)
    if(NOT _u_result STREQUAL "0" OR NOT _d_result STREQUAL "0")
      message(FATAL_ERROR "DETERMINISM_LINT_FAIL: nm failed on the host seed")
    endif()
    twx_lint_check_symbols("${_u_out}" "${_d_out}" "${TWX_LINT_PLATFORM}"
      FALSE _ok _diag)
    if(_ok)
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: host was accepted")
    endif()
    if(NOT _diag MATCHES "host service symbol")
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: host produced an unexpected diagnostic: ${_diag}")
    endif()
    message(STATUS "DETERMINISM_LINT_CONTROL_HOST_PASS")
  elseif(TWX_LINT_CONTROL STREQUAL "global")
    set(_case_dir "${TWX_LINT_WORK_REAL}/control-global")
    file(MAKE_DIRECTORY "${_case_dir}")
    # Positive control: a true writable global in .data must be rejected.
    twx_lint_compile_seed("${_case_dir}" "writable"
      "int seeded_writable_global = 7;\nint *seeded_writable_address(void)\n{\n    return &seeded_writable_global;\n}\n"
      _compiled)
    if(NOT _compiled)
      message(FATAL_ERROR
        "DETERMINISM_LINT_FAIL: seeded global object is absent")
    endif()
    if(TWX_LINT_PLATFORM STREQUAL "Darwin")
      execute_process(COMMAND "${TWX_LINT_NM_EXE}" -m
        "${_case_dir}/writable.o"
        RESULT_VARIABLE _g_result OUTPUT_VARIABLE _g_out
        ERROR_VARIABLE _g_err TIMEOUT 60)
    else()
      execute_process(COMMAND "${TWX_LINT_OBJDUMP_EXE}" -t
        "${_case_dir}/writable.o"
        RESULT_VARIABLE _g_result OUTPUT_VARIABLE _g_out
        ERROR_VARIABLE _g_err TIMEOUT 60)
    endif()
    if(NOT _g_result STREQUAL "0")
      message(FATAL_ERROR "DETERMINISM_LINT_FAIL: symbol scan failed on the global seed")
    endif()
    twx_lint_check_globals("${_g_out}" "${TWX_LINT_PLATFORM}" _ok _diag)
    if(_ok)
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: global was accepted")
    endif()
    if(NOT _diag MATCHES "writable global")
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: global produced an unexpected diagnostic: ${_diag}")
    endif()
    # Negative control: a const pointer table lands in .data.rel.ro (RELRO,
    # read-only after load) on ELF and in (__DATA,__const) on Mach-O. It is not
    # a mutable global and must be accepted.
    twx_lint_compile_seed("${_case_dir}" "const_relro"
      "static const char *const seeded_const_table[] = { \"alpha\", \"beta\" };\nconst char *seeded_const_lookup(unsigned index)\n{\n    return seeded_const_table[index & 1u];\n}\n"
      _compiled)
    if(NOT _compiled)
      message(FATAL_ERROR
        "DETERMINISM_LINT_FAIL: seeded const table object is absent")
    endif()
    if(TWX_LINT_PLATFORM STREQUAL "Darwin")
      execute_process(COMMAND "${TWX_LINT_NM_EXE}" -m
        "${_case_dir}/const_relro.o"
        RESULT_VARIABLE _c_result OUTPUT_VARIABLE _c_out
        ERROR_VARIABLE _c_err TIMEOUT 60)
    else()
      execute_process(COMMAND "${TWX_LINT_OBJDUMP_EXE}" -t
        "${_case_dir}/const_relro.o"
        RESULT_VARIABLE _c_result OUTPUT_VARIABLE _c_out
        ERROR_VARIABLE _c_err TIMEOUT 60)
    endif()
    if(NOT _c_result STREQUAL "0")
      message(FATAL_ERROR
        "DETERMINISM_LINT_FAIL: symbol scan failed on the const table seed")
    endif()
    twx_lint_check_globals("${_c_out}" "${TWX_LINT_PLATFORM}" _ok _diag)
    if(NOT _ok)
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: read-only const table was rejected: ${_diag}")
    endif()
    if(TWX_LINT_PLATFORM STREQUAL "Linux" AND
       NOT _c_out MATCHES "\\.data\\.rel\\.ro")
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: const table seed is not in .data.rel.ro")
    endif()
    # Positive control: a tentative definition built with -fcommon is emitted
    # as a common symbol, which has no named section (`*COM*` on ELF,
    # `(__DATA,__common)` on Mach-O). It is writable and the linker would place
    # it in .bss, so the scan must reject it. -fcommon is explicit because
    # GCC 10+ and Clang 11+ default to -fno-common.
    twx_lint_compile_seed("${_case_dir}" "common"
      "int seeded_common;\nint seeded_common_value(void)\n{\n    return seeded_common;\n}\n"
      _compiled -fcommon)
    if(NOT _compiled)
      message(FATAL_ERROR
        "DETERMINISM_LINT_FAIL: seeded common-symbol object is absent")
    endif()
    if(TWX_LINT_PLATFORM STREQUAL "Darwin")
      execute_process(COMMAND "${TWX_LINT_NM_EXE}" -m
        "${_case_dir}/common.o"
        RESULT_VARIABLE _m_result OUTPUT_VARIABLE _m_out
        ERROR_VARIABLE _m_err TIMEOUT 60)
    else()
      execute_process(COMMAND "${TWX_LINT_OBJDUMP_EXE}" -t
        "${_case_dir}/common.o"
        RESULT_VARIABLE _m_result OUTPUT_VARIABLE _m_out
        ERROR_VARIABLE _m_err TIMEOUT 60)
    endif()
    if(NOT _m_result STREQUAL "0")
      message(FATAL_ERROR
        "DETERMINISM_LINT_FAIL: symbol scan failed on the common-symbol seed")
    endif()
    # Prove the seed actually exercised the common-symbol layout, so a
    # toolchain that silently defined it in .bss cannot make this control pass
    # without covering the `*COM*` branch.
    if(TWX_LINT_PLATFORM STREQUAL "Linux" AND NOT _m_out MATCHES "\\*COM\\*")
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: common seed did not emit a *COM* symbol")
    endif()
    twx_lint_check_globals("${_m_out}" "${TWX_LINT_PLATFORM}" _ok _diag)
    if(_ok)
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: common symbol was accepted")
    endif()
    if(NOT _diag MATCHES "writable global _?seeded_common")
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: common symbol produced an unexpected diagnostic: ${_diag}")
    endif()
    message(STATUS "DETERMINISM_LINT_CONTROL_GLOBAL_PASS")
  elseif(TWX_LINT_CONTROL STREQUAL "float")
    set(_case_dir "${TWX_LINT_WORK_REAL}/control-float")
    file(MAKE_DIRECTORY "${_case_dir}")
    twx_lint_compile_seed("${_case_dir}" "seeded"
      "float seeded_fp(float a, float b)\n{\n    return a * b;\n}\n"
      _compiled)
    if(NOT _compiled)
      message(FATAL_ERROR
        "DETERMINISM_LINT_FAIL: seeded float object is absent")
    endif()
    execute_process(COMMAND "${TWX_LINT_OBJDUMP_EXE}" -d
      "${_case_dir}/seeded.o"
      RESULT_VARIABLE _f_result OUTPUT_VARIABLE _f_out ERROR_VARIABLE _f_err
      TIMEOUT 60)
    if(NOT _f_result STREQUAL "0")
      message(FATAL_ERROR "DETERMINISM_LINT_FAIL: objdump failed on the float seed")
    endif()
    twx_lint_check_disassembly("${_f_out}" 500 _ok _diag _instructions)
    if(_ok)
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: float was accepted")
    endif()
    if(NOT _diag MATCHES "floating-point instruction")
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: float produced an unexpected diagnostic: ${_diag}")
    endif()
    message(STATUS "DETERMINISM_LINT_CONTROL_FLOAT_PASS")
  elseif(TWX_LINT_CONTROL STREQUAL "symbols")
    set(_case_dir "${TWX_LINT_WORK_REAL}/control-symbols")
    file(MAKE_DIRECTORY "${_case_dir}")
    # At -O0 the compiler emits the libc string/memory calls as undefined
    # symbols instead of inlining them as it may at -O2. The pinned allowlist
    # must accept them at both optimization levels, so the required lane cannot
    # silently depend on inlining.
    twx_lint_compile_seed("${_case_dir}" "seeded"
      "#include <stdlib.h>\n#include <string.h>\nvoid *seeded_alloc(size_t n)\n{\n    return calloc(1, n);\n}\nvoid seeded_free(void *p)\n{\n    free(p);\n}\nint seeded_symbols(const void *a, const void *b, void *c)\n{\n    memcpy(c, a, 4);\n    memmove(c, b, 4);\n    memset(c, 0, 4);\n    return memcmp(a, b, 4);\n}\n"
      _compiled)
    if(NOT _compiled)
      message(FATAL_ERROR
        "DETERMINISM_LINT_FAIL: seeded symbol object is absent")
    endif()
    execute_process(COMMAND "${TWX_LINT_NM_EXE}" -u
      "${_case_dir}/seeded.o"
      RESULT_VARIABLE _u_result OUTPUT_VARIABLE _u_out
      ERROR_VARIABLE _u_err TIMEOUT 60)
    execute_process(COMMAND "${TWX_LINT_NM_EXE}" -g --defined-only
      "${_case_dir}/seeded.o"
      RESULT_VARIABLE _d_result OUTPUT_VARIABLE _d_out
      ERROR_VARIABLE _d_err TIMEOUT 60)
    if(NOT _u_result STREQUAL "0" OR NOT _d_result STREQUAL "0")
      message(FATAL_ERROR
        "DETERMINISM_LINT_FAIL: nm failed on the symbol seed")
    endif()
    if(NOT "${_u_out}" MATCHES "memcmp")
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: -O0 seed did not emit memcmp")
    endif()
    twx_lint_check_symbols("${_u_out}" "${_d_out}" "${TWX_LINT_PLATFORM}"
      FALSE _ok _diag)
    if(NOT _ok)
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: symbol allowlist rejected ${_diag}")
    endif()
    message(STATUS "DETERMINISM_LINT_CONTROL_SYMBOLS_PASS")
  else()
    # refusals: five independent fail-closed paths. Each must refuse with its
    # named diagnostic, exit nonzero where it runs as a child process, and
    # never print a pass marker.
    set(_refusal_root "${TWX_LINT_WORK_REAL}/refusals")
    file(MAKE_DIRECTORY "${_refusal_root}")
    set(_cases 0)

    # 1. A nonexistent nm override must be reported as a missing tool.
    execute_process(COMMAND "${CMAKE_COMMAND}"
      "-DTWX_LINT_ARCHIVE=${TWX_LINT_ARCHIVE}"
      "-DTWX_LINT_CC=${TWX_LINT_CC}"
      "-DTWX_LINT_PLATFORM=${TWX_LINT_PLATFORM}"
      "-DTWX_LINT_WORK=${_refusal_root}/missing-nm"
      "-DTWX_LINT_BUILD=${TWX_LINT_BUILD}"
      "-DTWX_LINT_NM=${_refusal_root}/absent-nm"
      -P "${TWX_LINT_SCRIPT}"
      RESULT_VARIABLE _r OUTPUT_VARIABLE _o ERROR_VARIABLE _e TIMEOUT 60)
    if(_r STREQUAL "0" OR
       NOT "${_o}${_e}" MATCHES "DETERMINISM_LINT_TOOL_MISSING: nm" OR
       "${_o}${_e}" MATCHES "_PASS")
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: missing nm was accepted")
    endif()
    math(EXPR _cases "${_cases} + 1")

    # 2. A nonexistent objdump override must be reported as a missing tool.
    execute_process(COMMAND "${CMAKE_COMMAND}"
      "-DTWX_LINT_ARCHIVE=${TWX_LINT_ARCHIVE}"
      "-DTWX_LINT_CC=${TWX_LINT_CC}"
      "-DTWX_LINT_PLATFORM=${TWX_LINT_PLATFORM}"
      "-DTWX_LINT_WORK=${_refusal_root}/missing-objdump"
      "-DTWX_LINT_BUILD=${TWX_LINT_BUILD}"
      "-DTWX_LINT_OBJDUMP=${_refusal_root}/absent-objdump"
      -P "${TWX_LINT_SCRIPT}"
      RESULT_VARIABLE _r OUTPUT_VARIABLE _o ERROR_VARIABLE _e TIMEOUT 60)
    if(_r STREQUAL "0" OR
       NOT "${_o}${_e}" MATCHES "DETERMINISM_LINT_TOOL_MISSING: objdump" OR
       "${_o}${_e}" MATCHES "_PASS")
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: missing objdump was accepted")
    endif()
    math(EXPR _cases "${_cases} + 1")

    # 3. An empty archive must fail instead of scanning zero symbols.
    file(WRITE "${_refusal_root}/empty.a" "")
    execute_process(COMMAND "${CMAKE_COMMAND}"
      "-DTWX_LINT_ARCHIVE=${_refusal_root}/empty.a"
      "-DTWX_LINT_CC=${TWX_LINT_CC}"
      "-DTWX_LINT_PLATFORM=${TWX_LINT_PLATFORM}"
      "-DTWX_LINT_WORK=${_refusal_root}/empty"
      "-DTWX_LINT_BUILD=${TWX_LINT_BUILD}"
      -P "${TWX_LINT_SCRIPT}"
      RESULT_VARIABLE _r OUTPUT_VARIABLE _o ERROR_VARIABLE _e TIMEOUT 60)
    if(_r STREQUAL "0" OR
       NOT "${_o}${_e}" MATCHES "DETERMINISM_LINT_FAIL" OR
       "${_o}${_e}" MATCHES "_PASS")
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: empty archive was accepted")
    endif()
    math(EXPR _cases "${_cases} + 1")

    # 4. A defined set lacking an entry point must be refused by the symbol
    # checker. This exercises the same code the clean lane runs.
    set(_undefined_text
      "0000000000000000 U ${TWX_LINT_SYMBOL_PREFIX}calloc")
    string(CONCAT _defined_without_entry
      "0000000000000000 T ${TWX_LINT_SYMBOL_PREFIX}twx_machine_advance\n"
      "0000000000000000 T ${TWX_LINT_SYMBOL_PREFIX}twx_cpu_tick\n"
      "0000000000000000 T ${TWX_LINT_SYMBOL_PREFIX}twx_tia_tick\n")
    twx_lint_check_symbols("${_undefined_text}" "${_defined_without_entry}"
      "${TWX_LINT_PLATFORM}" TRUE _ok _diag)
    if(_ok OR NOT _diag MATCHES "DETERMINISM_LINT_FAIL")
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: absent entry point was accepted")
    endif()
    math(EXPR _cases "${_cases} + 1")

    # 5. A short disassembly must be refused by the instruction-count guard.
    set(_short_disassembly "")
    foreach(_index RANGE 1 10)
      string(APPEND _short_disassembly "       0:\tnop\n")
    endforeach()
    twx_lint_check_disassembly("${_short_disassembly}" 500 _ok _diag
      _instructions)
    if(_ok OR NOT _diag MATCHES "DETERMINISM_LINT_FAIL")
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: short disassembly was accepted")
    endif()
    math(EXPR _cases "${_cases} + 1")

    if(NOT _cases EQUAL 5)
      message(FATAL_ERROR
        "DETERMINISM_LINT_CONTROL_FAIL: expected 5 refusals, ran ${_cases}")
    endif()
    message(STATUS "DETERMINISM_LINT_CONTROL_REFUSALS_PASS: cases=${_cases}")
  endif()
  return()
endif()

# --- positive lane ---------------------------------------------------------

execute_process(COMMAND "${TWX_LINT_NM_EXE}" -u "${TWX_LINT_ARCHIVE}"
  RESULT_VARIABLE _undef_result OUTPUT_VARIABLE _undef_out
  ERROR_VARIABLE _undef_err TIMEOUT 60)
if(NOT _undef_result STREQUAL "0")
  message(FATAL_ERROR "DETERMINISM_LINT_FAIL: nm -u failed: ${_undef_err}")
endif()
if(_undef_out STREQUAL "")
  message(FATAL_ERROR "DETERMINISM_LINT_FAIL: nm -u emitted no output")
endif()

execute_process(COMMAND "${TWX_LINT_NM_EXE}" -g --defined-only
  "${TWX_LINT_ARCHIVE}"
  RESULT_VARIABLE _defined_result OUTPUT_VARIABLE _defined_out
  ERROR_VARIABLE _defined_err TIMEOUT 60)
if(NOT _defined_result STREQUAL "0")
  message(FATAL_ERROR
    "DETERMINISM_LINT_FAIL: nm --defined-only failed: ${_defined_err}")
endif()
if(_defined_out STREQUAL "")
  message(FATAL_ERROR
    "DETERMINISM_LINT_FAIL: nm --defined-only emitted no output")
endif()

twx_lint_check_members("${_defined_out}" _members_ok _members_diag)
if(NOT _members_ok)
  message(FATAL_ERROR "${_members_diag}")
endif()

twx_lint_check_symbols("${_undef_out}" "${_defined_out}"
  "${TWX_LINT_PLATFORM}" TRUE _symbols_ok _symbols_diag)
if(NOT _symbols_ok)
  message(FATAL_ERROR "${_symbols_diag}")
endif()

if(TWX_LINT_PLATFORM STREQUAL "Darwin")
  execute_process(COMMAND "${TWX_LINT_NM_EXE}" -m "${TWX_LINT_ARCHIVE}"
    RESULT_VARIABLE _globals_result OUTPUT_VARIABLE _globals_out
    ERROR_VARIABLE _globals_err TIMEOUT 60)
else()
  execute_process(COMMAND "${TWX_LINT_OBJDUMP_EXE}" -t "${TWX_LINT_ARCHIVE}"
    RESULT_VARIABLE _globals_result OUTPUT_VARIABLE _globals_out
    ERROR_VARIABLE _globals_err TIMEOUT 60)
endif()
if(NOT _globals_result STREQUAL "0")
  message(FATAL_ERROR
    "DETERMINISM_LINT_FAIL: writable-global scan failed: ${_globals_err}")
endif()
if(_globals_out STREQUAL "")
  message(FATAL_ERROR
    "DETERMINISM_LINT_FAIL: writable-global scan emitted no output")
endif()
twx_lint_check_globals("${_globals_out}" "${TWX_LINT_PLATFORM}"
  _globals_ok _globals_diag)
if(NOT _globals_ok)
  message(FATAL_ERROR "${_globals_diag}")
endif()

execute_process(COMMAND "${TWX_LINT_OBJDUMP_EXE}" -d "${TWX_LINT_ARCHIVE}"
  RESULT_VARIABLE _dis_result OUTPUT_VARIABLE _dis_out
  ERROR_VARIABLE _dis_err TIMEOUT 60)
if(NOT _dis_result STREQUAL "0")
  message(FATAL_ERROR
    "DETERMINISM_LINT_FAIL: objdump -d failed: ${_dis_err}")
endif()
if(_dis_out STREQUAL "")
  message(FATAL_ERROR "DETERMINISM_LINT_FAIL: objdump -d emitted no output")
endif()
twx_lint_check_disassembly("${_dis_out}" 500 _dis_ok _dis_diag _instructions)
if(NOT _dis_ok)
  message(FATAL_ERROR "${_dis_diag}")
endif()

message(STATUS
  "DETERMINISM_LINT_PASS: members=${TWX_LINT_MEMBER_COUNT} instructions=${_instructions}")
