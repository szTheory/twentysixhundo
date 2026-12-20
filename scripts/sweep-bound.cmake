# Phase 51 gap-closure D-01: the authored-sweep per-program timeout.
#
# The bound is a liveness limit, not a performance assertion. It exists so a
# hung guest program fails the stage instead of hanging the canonical check;
# the sweep's correctness checks, fault taxonomy and controls are unchanged
# (D-02). Only this liveness bound moves with the build mode.
#
# Measured rationale: the slowest program in the regular authored run took
# 0.69 s on this host, so 10 s is already a wide regular-mode bound. ASan+UBSan
# adds substantial per-program overhead, and the first remote tag run exceeded
# the old 10 s bound at input-probe.a26, so sanitized mode gets 60 s.

function(twx_resolve_sweep_timeout out_var sanitizers)
  if("${sanitizers}" STREQUAL "ON")
    set(twx_resolved_sweep_timeout 60)
  else()
    set(twx_resolved_sweep_timeout 10)
  endif()
  set(${out_var} "${twx_resolved_sweep_timeout}" PARENT_SCOPE)
endfunction()

# Direct probe: `cmake -DTWX_ENABLE_SANITIZERS=<ON|OFF> -P scripts/sweep-bound.cmake`
# prints the resolved bound. The branch is inert when check.cmake includes this
# module, because the script-mode file is then check.cmake itself.
if(DEFINED CMAKE_SCRIPT_MODE_FILE AND
   "${CMAKE_SCRIPT_MODE_FILE}" STREQUAL "${CMAKE_CURRENT_LIST_FILE}")
  if(DEFINED TWX_ENABLE_SANITIZERS AND
     NOT "${TWX_ENABLE_SANITIZERS}" STREQUAL "")
    set(twx_probe_sanitizers "${TWX_ENABLE_SANITIZERS}")
  else()
    set(twx_probe_sanitizers OFF)
  endif()
  twx_resolve_sweep_timeout(twx_probe_timeout "${twx_probe_sanitizers}")
  message(STATUS "SWEEP_TIMEOUT_BOUND: ${twx_probe_timeout}")
endif()
