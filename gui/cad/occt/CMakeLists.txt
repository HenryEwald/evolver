# D-259 Tasks 11-12: evolver-cadimport, the optional STEP and IGES helper.
# Qt Core plus OpenCASCADE (OCCT 7.8.1, LGPL-2.1 with the OCCT exception);
# the GUI never links OCCT. Recipe: gui/README.md "CAD import component".
find_package(OpenCASCADE 7.8.1 REQUIRED CONFIG)
add_executable(evolver-cadimport main.cpp occtread.cpp fixtures.cpp
  ../refcache.cpp ../trimesh.cpp ../recognise.cpp ../fit.cpp)
target_include_directories(evolver-cadimport PRIVATE ${OpenCASCADE_INCLUDE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../..)
# Reading and meshing (TKDESTEP, TKDEIGES, TKXSBase, TKShHealing, TKMesh and
# their bases); TKPrim and TKBO only build the --make-fixtures solids.
target_link_libraries(evolver-cadimport PRIVATE Qt6::Core
  TKDESTEP TKDEIGES TKDE TKXSBase TKShHealing TKMesh TKBO TKPrim TKTopAlgo TKGeomAlgo TKBRep
  TKGeomBase TKG3d TKG2d TKMath TKernel)
set_target_properties(evolver-cadimport PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gui/bin")
# The linked OCCT DLLs (only those: a Qt DLL there would move Qt's plugin
# search away from the kit) go beside the helper, where the GUI starts it.
add_custom_command(TARGET evolver-cadimport POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "$<FILTER:$<TARGET_RUNTIME_DLLS:evolver-cadimport>,INCLUDE,libTK[A-Za-z0-9]*\.dll$>" $<TARGET_FILE_DIR:evolver-cadimport>
  COMMAND_EXPAND_LISTS)
