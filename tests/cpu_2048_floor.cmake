if(NOT EXISTS "${TWX_CPU_2048_EXECUTABLE}")
  message(FATAL_ERROR "cpu_2048 floor executable is missing")
endif()
if(NOT EXISTS "${TWX_CPU_MANIFEST}")
  message(FATAL_ERROR "admitted CPU manifest is missing")
endif()

file(READ "${TWX_CPU_MANIFEST}" manifest_json)
string(JSON manifest_instruction_count ERROR_VARIABLE json_error
  GET "${manifest_json}" instruction_count
)
if(json_error)
  message(FATAL_ERROR "CPU manifest instruction_count is invalid: ${json_error}")
endif()
string(JSON manifest_pair_count ERROR_VARIABLE json_error
  GET "${manifest_json}" pair_count
)
if(json_error)
  message(FATAL_ERROR "CPU manifest pair_count is invalid: ${json_error}")
endif()
string(JSON manifest_array_length ERROR_VARIABLE json_error
  LENGTH "${manifest_json}" instructions
)
if(json_error)
  message(FATAL_ERROR "CPU manifest instructions are invalid: ${json_error}")
endif()
if(NOT manifest_instruction_count EQUAL 691 OR
   NOT manifest_pair_count EQUAL 57 OR
   NOT manifest_array_length EQUAL 57)
  message(FATAL_ERROR
    "CPU manifest inventory changed: instructions=${manifest_instruction_count} "
    "pair_count=${manifest_pair_count} entries=${manifest_array_length}")
endif()

set(manifest_pairs)
math(EXPR last_manifest_index "${manifest_array_length} - 1")
foreach(index RANGE 0 ${last_manifest_index})
  string(JSON opcode ERROR_VARIABLE json_error
    GET "${manifest_json}" instructions ${index} opcode
  )
  if(json_error)
    message(FATAL_ERROR "CPU manifest opcode ${index} is invalid: ${json_error}")
  endif()
  string(JSON mode ERROR_VARIABLE json_error
    GET "${manifest_json}" instructions ${index} mode
  )
  if(json_error)
    message(FATAL_ERROR "CPU manifest mode ${index} is invalid: ${json_error}")
  endif()
  list(APPEND manifest_pairs "${opcode}:${mode}")
endforeach()
set(sorted_manifest_pairs ${manifest_pairs})
list(SORT sorted_manifest_pairs)
list(REMOVE_DUPLICATES sorted_manifest_pairs)
list(LENGTH sorted_manifest_pairs unique_manifest_pair_count)
if(NOT unique_manifest_pair_count EQUAL 57)
  message(FATAL_ERROR "CPU manifest does not contain 57 unique opcode/mode pairs")
endif()

execute_process(
  COMMAND "${TWX_CPU_2048_EXECUTABLE}" --case=floor
  RESULT_VARIABLE cpu_result
  OUTPUT_VARIABLE cpu_output
  ERROR_VARIABLE cpu_error
  TIMEOUT 10
)
if(NOT cpu_result EQUAL 0)
  message(FATAL_ERROR
    "cpu_2048 floor execution failed (${cpu_result})\n${cpu_output}${cpu_error}")
endif()

string(REGEX MATCHALL "FLOOR_PAIR:[^\r\n]+" pair_lines "${cpu_output}")
set(exercised_pairs)
foreach(line IN LISTS pair_lines)
  string(REGEX REPLACE "^FLOOR_PAIR:" "" pair "${line}")
  list(APPEND exercised_pairs "${pair}")
endforeach()
set(sorted_exercised_pairs ${exercised_pairs})
list(SORT sorted_exercised_pairs)
list(REMOVE_DUPLICATES sorted_exercised_pairs)
list(LENGTH exercised_pairs exercised_pair_count)
list(LENGTH sorted_exercised_pairs unique_exercised_pair_count)
if(NOT exercised_pair_count EQUAL 57 OR
   NOT unique_exercised_pair_count EQUAL 57)
  message(FATAL_ERROR
    "CPU floor emitted ${exercised_pair_count} cases and "
    "${unique_exercised_pair_count} unique pairs; expected 57 of each")
endif()
if(NOT sorted_manifest_pairs STREQUAL sorted_exercised_pairs)
  message(FATAL_ERROR
    "CPU floor pair set differs from the admitted manifest\n"
    "manifest=${sorted_manifest_pairs}\n"
    "exercised=${sorted_exercised_pairs}")
endif()

message(STATUS "Verified exact CPU floor set: 57 opcode/mode pairs from 691 instructions")
