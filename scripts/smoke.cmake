# Run from any directory: cmake -P /path/to/evolver/scripts/smoke.cmake
cmake_minimum_required(VERSION 3.10)
get_filename_component(repo "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
if(NOT DEFINED EVOLVER_EXECUTABLE)
  set(EVOLVER_EXECUTABLE "${repo}/bin/evolver")
  if(WIN32)
    set(EVOLVER_EXECUTABLE "${EVOLVER_EXECUTABLE}.exe")
  endif()
endif()
if(NOT EXISTS "${EVOLVER_EXECUTABLE}")
  message(FATAL_ERROR "Evolver not found: ${EVOLVER_EXECUTABLE}. Build first; see AGENTS.md.")
endif()
if(WIN32)
  set(ENV{EVOLVERPATH} "${repo}/fe;${repo}/doc")
else()
  set(ENV{EVOLVERPATH} "${repo}/fe:${repo}/doc")
endif()
execute_process(
  COMMAND "${EVOLVER_EXECUTABLE}" -x "${repo}/fe/cube.fe"
  WORKING_DIRECTORY "${repo}"
  INPUT_FILE "${CMAKE_CURRENT_LIST_DIR}/smoke.cmd"
  OUTPUT_VARIABLE output
  ERROR_VARIABLE errors
  RESULT_VARIABLE result
  TIMEOUT 60
)
if(NOT "${result}" STREQUAL "0" OR NOT output MATCHES "EVOLVER_SMOKE_OK")
  message(FATAL_ERROR "Smoke check failed (${result}).\n${output}\n${errors}")
endif()
message(STATUS "${output}")
message(STATUS "Evolver smoke check passed")
