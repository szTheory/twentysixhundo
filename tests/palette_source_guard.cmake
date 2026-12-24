cmake_minimum_required(VERSION 3.21)

# T-61-01: the PAL palette derivation and its frozen table site must stay
# integer-only. This guard is intentionally textual: it refuses a <math.h>
# include and a standalone float or double token in either source. It does not
# forbid trigonometric names and does not strip comments, because the generator
# documents "no runtime trigonometry" in prose and both files are already
# integer-only at the real tree. After the real files pass, the same predicate
# is run over two in-memory mutations of the generator text, so a vacuously
# permissive scan cannot report success.
function(twx_palette_guard_violation content_var role out_var)
  set(_text "${${content_var}}")
  set(_violation "")
  if(_text MATCHES "#[ \t]*include[ \t]*<math\\.h>")
    set(_violation "${role} includes <math.h>")
  elseif(_text MATCHES "(^|[^A-Za-z0-9_])(float|double)([^A-Za-z0-9_]|$)")
    set(_violation "${role} carries a standalone float or double token")
  endif()
  set(${out_var} "${_violation}" PARENT_SCOPE)
endfunction()

foreach(PAIR IN ITEMS
    "TWX_PALETTE_GENERATOR;generator"
    "TWX_PALETTE_PRESENTATION;presentation")
  list(GET PAIR 0 _path_var)
  list(GET PAIR 1 _role)
  if(NOT DEFINED ${_path_var} OR NOT EXISTS "${${_path_var}}")
    message(FATAL_ERROR
      "PALETTE_SOURCE_GUARD_FAIL: ${_role} source path is absent")
  endif()
  file(READ "${${_path_var}}" ${_path_var}_TEXT)
  twx_palette_guard_violation(${_path_var}_TEXT "${_role}" _violation)
  if(NOT "${_violation}" STREQUAL "")
    message(FATAL_ERROR "PALETTE_SOURCE_GUARD_FAIL: ${_violation}")
  endif()
endforeach()

# Non-vacuity: a planted fractional type must be rejected.
set(_planted "${TWX_PALETTE_GENERATOR_TEXT}")
string(APPEND _planted "\nstatic double twx_palette_guard_control;\n")
twx_palette_guard_violation(_planted generator _control_type)
if("${_control_type}" STREQUAL "")
  message(FATAL_ERROR
    "PALETTE_SOURCE_GUARD_FAIL: planted fractional type was accepted")
endif()

# Non-vacuity: a planted <math.h> include must be rejected.
set(_planted "${TWX_PALETTE_GENERATOR_TEXT}")
string(APPEND _planted "\n#include <math.h>\n")
twx_palette_guard_violation(_planted generator _control_math)
if("${_control_math}" STREQUAL "")
  message(FATAL_ERROR
    "PALETTE_SOURCE_GUARD_FAIL: planted math.h include was accepted")
endif()

message(STATUS "PALETTE_SOURCE_GUARD_CONTROL_PASS")
message(STATUS "PALETTE_SOURCE_GUARD_PASS")
