# Threaded Hessians must equal the serial one (D-279). Run from any directory:
#   cmake -P /path/to/evolver/scripts/threaded-hessian.cmake
# Optional: -DEVOLVER_EXECUTABLE=<path> -DREPEAT=<runs per thread count>,
# before -P. REPEAT looks for races, which show up in only some runs.
cmake_minimum_required(VERSION 3.10)
set(ENV{EVOLVER_THREAD_LIMIT} 0)  # the surface is small; use the threads anyway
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
if(NOT DEFINED REPEAT)
  set(REPEAT 5)
endif()

# Prints the CHECK lines of one run, or fails.
function(run_check out)
  execute_process(
    COMMAND "${EVOLVER_EXECUTABLE}" ${ARGN} -x "${CMAKE_CURRENT_LIST_DIR}/threaded-hessian.fe"
    WORKING_DIRECTORY "${repo}"
    INPUT_FILE "${CMAKE_CURRENT_LIST_DIR}/threaded-hessian.cmd"
    OUTPUT_VARIABLE output ERROR_VARIABLE errors RESULT_VARIABLE result TIMEOUT 60)
  string(REGEX MATCHALL "CHECK BOND [^\n\r]*" lines "${output}")
  list(LENGTH lines count)
  if(NOT "${result}" STREQUAL "0" OR NOT count EQUAL 3)
    message(FATAL_ERROR "Run with '${ARGN}' failed (${result}).\n${output}\n${errors}")
  endif()
  string(REPLACE ";" "\n" lines "${lines}")
  set(${out} "${lines}" PARENT_SCOPE)
endfunction()

run_check(serial)
message(STATUS "serial:\n${serial}")
if(NOT serial MATCHES "BOND 0.5 neg 0 .*BOND 8.0 neg 0 .*BOND 8.5 neg 2 ")
  message(FATAL_ERROR "Serial negative-mode counts are not 0, 0, 2.")
endif()
foreach(threads 1 2 4)
  foreach(i RANGE 1 ${REPEAT})
    run_check(threaded -p${threads})
    if(NOT threaded STREQUAL serial)
      message(FATAL_ERROR "-p${threads} run ${i} differs from serial:\n${threaded}")
    endif()
  endforeach()
  message(STATUS "-p${threads}: ${REPEAT} runs equal serial")
endforeach()
message(STATUS "Evolver threaded Hessian check passed")
