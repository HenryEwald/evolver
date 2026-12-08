cmake_minimum_required(VERSION 2.8.0)

set (CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake" 
  ${CMAKE_MODULE_PATH})

project(evolver)

set (EVOLVER_OUTPUT_DIRECTORY "${PROJECT_SOURCE_DIR}/bin" CACHE PATH
  "Directory for Evolver executables")
set (CMAKE_RUNTIME_OUTPUT_DIRECTORY "${EVOLVER_OUTPUT_DIRECTORY}")

option(EVOLVER_BUILD_CLI "Build the legacy C executable" ON)
option(EVOLVER_BUILD_GUI "Build the provisional Qt desktop shell" OFF)
option(EVOLVER_BUILD_MCP "Build the evolver-mcp server (needs EVOLVER_BUILD_GUI)" OFF)
option(EVOLVER_WITH_OCCT "Build evolver-cadimport, the STEP and IGES helper (needs EVOLVER_BUILD_GUI and OCCT 7.8.1)" OFF)

if (EVOLVER_BUILD_CLI)
  add_subdirectory(src)
endif ()
if (EVOLVER_BUILD_GUI)
  enable_testing()
  add_subdirectory(gui)
endif ()
