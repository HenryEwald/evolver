# This directory is intentionally independent of the engine's C flags and ABI.
cmake_minimum_required(VERSION 3.21)
find_package(Qt6 6.8.3 EXACT REQUIRED COMPONENTS Widgets OpenGLWidgets Test Network Svg)
if (WIN32 AND NOT (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND
                  CMAKE_CXX_COMPILER_VERSION VERSION_EQUAL "13.1.0"))
  message(FATAL_ERROR "The phase-03 Windows GUI kit is Qt 6.8.3 / MinGW-w64 GCC 13.1.0")
endif ()
add_executable(evolver-gui WIN32 main.cpp install.cpp shell.cpp viewport.cpp camera.cpp snapshot.cpp
  workflow.cpp actions.cpp actionform.cpp actionshell.cpp constraintview.cpp
  selection.cpp inspector.cpp evolution.cpp mesh.cpp model.cpp analysis.cpp
  display.cpp sourceeditor.cpp files.cpp checkpoints.cpp startup.cpp session.cpp sessionfiles.cpp externalio.cpp
  authoring/modeldocument.cpp authoring/sourceimport.cpp authoring/validation.cpp
  authoring/editordocument.cpp authoring/expression.cpp author.cpp authorbinding.cpp expressions.cpp declarations.cpp
  authoring/methodcatalog.cpp quantities.cpp modelsettings.cpp authoring/symmetrycatalog.cpp
  authoring/programdocument.cpp authoring/programsource.cpp programs.cpp
  verify.cpp engine.cpp verify_bridge.cpp verify_tankreference.cpp verify_livegeometry.cpp verify_constraintsurfaces.cpp verify_viewport.cpp verify_presentation.cpp
  verify_workflow.cpp verify_actions.cpp verify_selection.cpp verify_evolution.cpp
  verify_mesh.cpp verify_model.cpp verify_analysis.cpp verify_display.cpp verify_source.cpp verify_files.cpp verify_checkpoints.cpp verify_authoring.cpp verify_expressions.cpp verify_constraints.cpp verify_quantities.cpp
  verify_modelsettings.cpp verify_periodic.cpp verify_simplex.cpp verify_programs.cpp verify_control.cpp verify_procedures.cpp verify_roundtrip.cpp verify_integration.cpp verify_acceptance.cpp
  verify_modeltext.cpp verify_binding.cpp verify_lexical.cpp verify_aliases.cpp verify_macros.cpp verify_internals.cpp verify_special.cpp verify_strings.cpp verify_references.cpp verify_integrands.cpp verify_elementvalues.cpp verify_elementflags.cpp verify_attributes.cpp verify_tolerances.cpp verify_evolutionsettings.cpp verify_quantitymethods.cpp verify_legacyenergies.cpp verify_physicalsettings.cpp verify_torusdisplay.cpp verify_viewtransforms.cpp verify_metricview.cpp verify_selectors.cpp verify_elementops.cpp verify_variables.cpp verify_arrays.cpp verify_targets.cpp verify_definitions.cpp verify_output.cpp verify_filecommands.cpp verify_startup.cpp verify_session.cpp verify_sessionfiles.cpp verify_externalio.cpp verify_runtime.cpp verify_geometrycalls.cpp verify_transformdefs.cpp
  verify_displayentry.cpp verify_displaytext.cpp verify_displaybackend.cpp verify_cameracommands.cpp verify_jiggle.cpp verify_gravity.cpp verify_optimization.cpp verify_topologysettings.cpp verify_topologytoggles.cpp verify_torusduplicate.cpp verify_mergerebody.cpp verify_deletedissolve.cpp verify_modelorder.cpp verify_runtimeattributes.cpp verify_elementcreation.cpp verify_elementorientation.cpp verify_quantitytools.cpp verify_elementreports.cpp verify_energyforce.cpp verify_infoqueries.cpp verify_geometryqueries.cpp verify_curvaturesettings.cpp verify_secondorder.cpp verify_flowmodels.cpp verify_numericsettings.cpp verify_outputsettings.cpp verify_debugger.cpp verify_memorydiagnostics.cpp verify_platformtoggles.cpp verify_optionalbuilds.cpp verify_usability.cpp verify_layout.cpp verify_package.cpp protocol/protocol.c protocol/vendor/cJSON.c)
target_compile_features(evolver-gui PRIVATE cxx_std_17)
target_link_libraries(evolver-gui PRIVATE Qt6::Widgets Qt6::OpenGLWidgets Qt6::Test Qt6::Network)
target_compile_definitions(evolver-gui PRIVATE CJSON_NESTING_LIMIT=16)
set_target_properties(evolver-gui PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gui/bin")
target_compile_options(evolver-gui PRIVATE
  $<$<CXX_COMPILER_ID:GNU>:-Wall;-Wextra;-Wpedantic>)

# Pure-logic unit tests (viewport plan VP1). No Shell, no engine, no window.
set(EVOLVER_GUI_UNIT_SOURCES tests/unit_main.cpp tests/test_camera.cpp camera.cpp)
list(APPEND EVOLVER_GUI_UNIT_SOURCES tests/test_constraintgeometry.cpp snapshot.cpp)
add_executable(evolver-gui-unit ${EVOLVER_GUI_UNIT_SOURCES})
target_compile_features(evolver-gui-unit PRIVATE cxx_std_17)
target_include_directories(evolver-gui-unit PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(evolver-gui-unit PRIVATE Qt6::Gui)
set_target_properties(evolver-gui-unit PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gui/bin")
target_compile_options(evolver-gui-unit PRIVATE $<$<CXX_COMPILER_ID:GNU>:-Wall;-Wextra;-Wpedantic>)
add_test(NAME gui-unit COMMAND evolver-gui-unit)
target_sources(evolver-gui PRIVATE fluid/sweepdialog.cpp fluid/sweeppanel.cpp fluid/sweepplot.cpp fluid/sweepplotmodel.cpp verify_fluidsweep.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/sweepplotmodel.cpp tests/test_sweepplot.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_startchoice.cpp)

target_sources(evolver-gui PRIVATE responsive.cpp)

target_sources(evolver-gui-unit PRIVATE responsive.cpp tests/test_responsive.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_presentation.cpp)
target_sources(evolver-gui PRIVATE presentation.cpp)
target_sources(evolver-gui-unit PRIVATE presentation.cpp)
target_sources(evolver-gui PRIVATE scenerenderer.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_theme.cpp)

target_sources(evolver-gui PRIVATE theme.cpp)
target_sources(evolver-gui PRIVATE viewporthud.cpp)
target_sources(evolver-gui PRIVATE docktitle.cpp)
target_sources(evolver-gui-unit PRIVATE theme.cpp)
target_link_libraries(evolver-gui PRIVATE Qt6::Svg)
target_link_libraries(evolver-gui-unit PRIVATE Qt6::Svg Qt6::Widgets)
file(GLOB EVOLVER_ICON_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} resources/icons/*/*.svg)
qt_add_resources(evolver-gui icons PREFIX "/" BASE resources FILES ${EVOLVER_ICON_FILES})
qt_add_resources(evolver-gui-unit unit-icons PREFIX "/" BASE resources FILES ${EVOLVER_ICON_FILES})
target_sources(evolver-gui-unit PRIVATE tests/test_fluiddesign.cpp)
target_sources(evolver-gui PRIVATE fluid/fluiddesign.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/fluiddesign.cpp
  authoring/modeldocument.cpp authoring/expression.cpp authoring/methodcatalog.cpp authoring/symmetrycatalog.cpp)
target_sources(evolver-gui-unit PRIVATE authoring/programdocument.cpp authoring/programsource.cpp authoring/sourceimport.cpp)
target_sources(evolver-gui-unit PRIVATE actions.cpp)
target_sources(evolver-gui-unit PRIVATE install.cpp selection.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_units.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_dimensionless.cpp)
target_sources(evolver-gui PRIVATE fluid/units.cpp fluid/oracles.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/units.cpp fluid/oracles.cpp)
qt_add_resources(evolver-gui fluid PREFIX "/fluid" BASE fluid FILES fluid/fluids.json)
qt_add_resources(evolver-gui-unit fluid-unit PREFIX "/fluid" BASE fluid FILES fluid/fluids.json)
target_sources(evolver-gui-unit PRIVATE tests/test_evaluator.cpp)
target_sources(evolver-gui PRIVATE fluid/evaluator.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/evaluator.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_poly.cpp)
target_sources(evolver-gui PRIVATE fluid/poly.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/poly.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_wallfields.cpp)
target_sources(evolver-gui PRIVATE fluid/wallfields.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/wallfields.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_geometry.cpp)
target_sources(evolver-gui PRIVATE fluid/geometry.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/geometry.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mesher.cpp)
target_sources(evolver-gui PRIVATE fluid/mesher.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/mesher.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_generator.cpp)
target_sources(evolver-gui PRIVATE fluid/generator.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/generator.cpp)
target_sources(evolver-gui PRIVATE verify_fluidcore.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_viewcube.cpp)
target_sources(evolver-gui PRIVATE viewcube.cpp)
target_sources(evolver-gui-unit PRIVATE viewcube.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_navigation.cpp)
target_sources(evolver-gui PRIVATE navigation.cpp)
target_sources(evolver-gui-unit PRIVATE navigation.cpp)
target_sources(evolver-gui PRIVATE navigationcontroller.cpp)
target_sources(evolver-gui PRIVATE verify_navigation.cpp)
target_sources(evolver-gui PRIVATE fluid/designpanel.cpp fluid/designcommands.cpp fluid/designworkspace.cpp fluid/designpanels.cpp fluid/browseroverlay.cpp fluid/roleproperties.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_designscene.cpp)
target_sources(evolver-gui PRIVATE fluid/designscene.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/designscene.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_gizmo.cpp)
target_sources(evolver-gui PRIVATE fluid/gizmo.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/gizmo.cpp)
target_sources(evolver-gui PRIVATE verify_designworkspace.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_designcommands.cpp fluid/designcommands.cpp)

target_sources(evolver-gui-unit PRIVATE tests/test_renderrules.cpp)
target_sources(evolver-gui PRIVATE renderrules.cpp)
target_sources(evolver-gui-unit PRIVATE renderrules.cpp)

target_sources(evolver-gui PRIVATE verify_visualstyles.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_consoletext.cpp)

target_sources(evolver-gui PRIVATE verify_fluidphysics.cpp verify_fluidwalls.cpp)
target_sources(evolver-gui PRIVATE verify_fluidmultiphase.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_sectiontool.cpp)
target_sources(evolver-gui-unit PRIVATE sectiontool.cpp)
target_sources(evolver-gui PRIVATE sectiontool.cpp)

target_sources(evolver-gui PRIVATE verify_section.cpp)

target_sources(evolver-gui PRIVATE verify_chrome.cpp)

target_sources(evolver-gui-unit PRIVATE tests/test_sketch.cpp)
target_sources(evolver-gui PRIVATE fluid/sketch.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/sketch.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_sketchsolver.cpp)
target_sources(evolver-gui PRIVATE fluid/sketchsolver.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/sketchsolver.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_profiles.cpp)
target_sources(evolver-gui PRIVATE fluid/profiles.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/profiles.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_sketchsnap.cpp)
target_sources(evolver-gui PRIVATE fluid/sketchsnap.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/sketchsnap.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_sketchinfer.cpp)
target_sources(evolver-gui PRIVATE fluid/sketchinfer.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/sketchinfer.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_sketchcontroller.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_valueboxplacement.cpp)
target_sources(evolver-gui PRIVATE fluid/sketchcontroller.cpp fluid/sketchpick.cpp fluid/sketchshapes.cpp fluid/sketchdimension.cpp fluid/sketchselect.cpp fluid/sketchannotate.cpp)
target_sources(evolver-gui PRIVATE fluid/sketchpalette.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/sketchcontroller.cpp fluid/sketchpick.cpp fluid/sketchshapes.cpp fluid/sketchdimension.cpp fluid/sketchselect.cpp fluid/sketchannotate.cpp)
target_sources(evolver-gui PRIVATE verify_sketch.cpp)
target_sources(evolver-gui PRIVATE verifycapture.cpp verify_designlayout.cpp verify_visualfixes.cpp verify_designstart.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_originplanes.cpp)
target_sources(evolver-gui PRIVATE fluid/originplanes.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/originplanes.cpp)
target_sources(evolver-gui PRIVATE viewportsketch.cpp)

target_sources(evolver-gui-unit PRIVATE tests/test_modeltree.cpp modeltree.cpp)
target_sources(evolver-gui PRIVATE modeltree.cpp)
target_sources(evolver-gui PRIVATE contextmenus.cpp)
target_sources(evolver-gui PRIVATE verify_modeltree.cpp)

target_sources(evolver-gui-unit PRIVATE tests/test_report.cpp)
target_sources(evolver-gui PRIVATE fluid/report.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/report.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_results.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/results.cpp)
target_sources(evolver-gui PRIVATE fluid/results.cpp fluid/resultspanel.cpp)
target_sources(evolver-gui PRIVATE verify_fluidresults.cpp)

target_sources(evolver-gui-unit PRIVATE tests/test_templates.cpp)
target_sources(evolver-gui PRIVATE fluid/templates.cpp verify_fluidtemplates.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/templates.cpp)
file(GLOB EVOLVER_FLUID_TEMPLATES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} fluid/templates/*.fe fluid/templates/*.evfd)
qt_add_resources(evolver-gui fluid-templates PREFIX "/fluid" BASE fluid FILES ${EVOLVER_FLUID_TEMPLATES})
qt_add_resources(evolver-gui-unit fluid-templates-unit PREFIX "/fluid" BASE fluid FILES ${EVOLVER_FLUID_TEMPLATES})
# The pre-R7 .evfd templates, kept as test data: each .fe template must yield the same design.
file(GLOB EVOLVER_OLD_TEMPLATES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} tests/data/old-templates/*.evfd)
qt_add_resources(evolver-gui-unit old-templates-unit PREFIX "/" BASE tests/data FILES ${EVOLVER_OLD_TEMPLATES})

target_sources(evolver-gui-unit PRIVATE ribbonmodel.cpp tests/test_ribbonmodel.cpp)
target_sources(evolver-gui PRIVATE ribbonmodel.cpp)

target_sources(evolver-gui PRIVATE ribbon.cpp)

target_sources(evolver-gui PRIVATE fluid/datafiledoc.cpp fluid/datafilepanel.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/datafiledoc.cpp tests/test_datafiledoc.cpp)

target_sources(evolver-gui PRIVATE fluid/datafilescene.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/datafilescene.cpp tests/test_datafilescene.cpp
  authoring/editordocument.cpp)
target_sources(evolver-gui PRIVATE verify_designdatafile.cpp)
target_sources(evolver-gui PRIVATE verify_sketchtools.cpp)
target_sources(evolver-gui PRIVATE verify_designcommands.cpp)

# R4 sketch entities and edit tools
target_sources(evolver-gui PRIVATE fluid/sketcheditcopies.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/sketcheditcopies.cpp tests/test_sketchcopies.cpp)
target_sources(evolver-gui PRIVATE fluid/spline.cpp fluid/sketchgeom.cpp)
target_sources(evolver-gui PRIVATE fluid/sketchedit.cpp fluid/sketcheditround.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/sketchedit.cpp fluid/sketcheditround.cpp tests/test_sketchedit.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/spline.cpp fluid/sketchgeom.cpp tests/test_spline.cpp tests/test_splinesketch.cpp)
target_sources(evolver-gui PRIVATE fluid/sketchshapes2.cpp fluid/sketchshapes3.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/sketchshapes2.cpp fluid/sketchshapes3.cpp tests/test_sketchshapes.cpp)

target_sources(evolver-gui-unit PRIVATE tests/test_sketchcontrolleredit.cpp)

target_sources(evolver-gui PRIVATE fluid/sketchedittools.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/sketchedittools.cpp)

target_sources(evolver-gui-unit PRIVATE tests/test_designcommandmodel.cpp fluid/designcommandmodel.cpp fluid/designcommandedit.cpp fluid/designmeasure.cpp)
target_sources(evolver-gui PRIVATE fluid/designcommandmodel.cpp fluid/designcommandedit.cpp fluid/designmeasure.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_commandsession.cpp fluid/commandsession.cpp)
target_sources(evolver-gui PRIVATE fluid/commandsession.cpp fluid/commanddialog.cpp fluid/commandwiring.cpp)
target_sources(evolver-gui PRIVATE fluid/savereview.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/savereview.cpp tests/test_savereview.cpp)
target_sources(evolver-gui PRIVATE fluid/commandhandles.cpp fluid/designsketchscene.cpp viewporthandles.cpp)
target_sources(evolver-gui PRIVATE verify_designinteraction.cpp)
target_sources(evolver-gui PRIVATE verify_designsavefollow.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/commandhandles.cpp fluid/designsketchscene.cpp tests/test_commandhandles.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_commandwiring.cpp fluid/commandwiring.cpp)

# Task 46: the local Design section plane.
target_sources(evolver-gui PRIVATE fluid/designsection.cpp fluid/sectionpanel.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_designsection.cpp fluid/designsection.cpp)

# Task 47: the Design History bar.
target_sources(evolver-gui PRIVATE fluid/historymodel.cpp fluid/historybar.cpp)
target_sources(evolver-gui PRIVATE fluid/startcard.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_historymodel.cpp fluid/historymodel.cpp)

# R6 revolved wall profiles and checked Chebyshev fits
target_sources(evolver-gui PRIVATE fluid/chebfit.cpp fluid/revolvedprofile.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/chebfit.cpp fluid/revolvedprofile.cpp tests/test_revolvedprofile.cpp)

# R6 spline-wall fields (RD-11)
target_sources(evolver-gui PRIVATE fluid/paramwall.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/paramwall.cpp tests/test_paramwall.cpp)

# PT1 exact closed-container level sets (D-181)
target_sources(evolver-gui PRIVATE fluid/containment.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/containment.cpp tests/test_containment.cpp)
target_sources(evolver-gui PRIVATE fluid/tankvolume.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/tankvolume.cpp tests/test_tankvolume.cpp)
target_sources(evolver-gui PRIVATE fluid/convexpieces.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/convexpieces.cpp tests/test_convexpieces.cpp)
target_sources(evolver-gui PRIVATE fluid/obstacle.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/obstacle.cpp tests/test_obstacle.cpp tests/test_obstacletext.cpp)
target_sources(evolver-gui PRIVATE fluid/freebody.cpp fluid/freebodyclearance.cpp fluid/freebodyintegration.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/freebody.cpp fluid/freebodyclearance.cpp fluid/freebodyintegration.cpp tests/test_freebody.cpp tests/test_freebody_budget.cpp)
target_sources(evolver-gui PRIVATE fluid/bodymoments.cpp fluid/centroidresults.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/bodymoments.cpp fluid/centroidresults.cpp tests/test_bodymoments.cpp tests/test_containmentmoments.cpp)
target_sources(evolver-gui PRIVATE fluid/sweep.cpp fluid/sweepload.cpp fluid/sweepprocedure.cpp fluid/sweepintegration.cpp fluid/obstacleunion.cpp fluid/obstacleprojection.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/sweep.cpp fluid/sweepload.cpp fluid/sweepprocedure.cpp fluid/sweepintegration.cpp fluid/obstacleunion.cpp fluid/obstacleprojection.cpp tests/test_sweep.cpp tests/test_obstacleunion.cpp tests/test_obstacleprojection.cpp)
target_sources(evolver-gui PRIVATE fluid/seedmesh.cpp fluid/obstacleprofiles.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/seedmesh.cpp fluid/obstacleprofiles.cpp tests/test_seedmesh.cpp tests/test_tankphysics.cpp tests/test_tankphysicsgate.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_wallrepresentation.cpp)
target_sources(evolver-gui PRIVATE fluid/wallrepresentation.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/wallrepresentation.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_filmgen.cpp)
target_sources(evolver-gui PRIVATE fluid/filmgen.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/filmgen.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_constraintrole.cpp)
target_sources(evolver-gui PRIVATE fluid/constraintrole.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/constraintrole.cpp)

# Zero-thickness vane logic (D-206/D-207).
target_sources(evolver-gui PRIVATE fluid/vaneset.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/vaneset.cpp tests/test_zerovanes.cpp)
target_sources(evolver-gui PRIVATE fluid/zerovanegen.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/zerovanegen.cpp)

target_sources(evolver-gui PRIVATE fluid/seamseed.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/seamseed.cpp)

target_sources(evolver-gui PRIVATE fluid/seamprogram.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/seamprogram.cpp tests/test_seamrows.cpp)
target_sources(evolver-gui PRIVATE fluid/seedsweeprunner.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_seedsweepstate.cpp)

target_sources(evolver-gui-unit PRIVATE tests/test_zerovanegen.cpp)

target_sources(evolver-gui-unit PRIVATE tests/test_zeroextent.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_zerovanescene.cpp)
target_sources(evolver-gui PRIVATE fluid/seedmap.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/seedmap.cpp tests/test_seedmap.cpp)
target_sources(evolver-gui PRIVATE fluid/seedvariants.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/seedvariants.cpp tests/test_seedvariants.cpp)
target_sources(evolver-gui PRIVATE verify_fluidvanes.cpp)

target_sources(evolver-gui PRIVATE fluid/overlaylayout.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/overlaylayout.cpp tests/test_overlaylayout.cpp)

target_sources(evolver-gui PRIVATE fluid/lifecycle.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/lifecycle.cpp tests/test_lifecycle.cpp)

target_sources(evolver-gui PRIVATE fluid/fieldlabels.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/fieldlabels.cpp tests/test_fieldlabels.cpp)

# MCP server sources (plan MR-1): compiled into all three hosts.
qt6_wrap_cpp(EVOLVER_MCP_MOC mcp/mcpserver.h mcp/workspace.h)
add_custom_target(evolver-mcp-metaobjects DEPENDS ${EVOLVER_MCP_MOC})
set(EVOLVER_MCP_SOURCES mcp/version.cpp mcp/jsonrpc.cpp mcp/toolregistry.cpp mcp/schema.cpp mcp/mcpserver.cpp mcp/policy.cpp mcp/headlessworkspace.cpp mcp/enginepool.cpp mcp/stdiotransport.cpp mcp/sessions.cpp mcp/tools_core.cpp mcp/tools_actions.cpp mcp/designops.cpp ${EVOLVER_MCP_MOC})
set(EVOLVER_MCP_HEADLESS_SOURCES engine.cpp install.cpp protocol/protocol.c protocol/vendor/cJSON.c fluid/fluiddesign.cpp fluid/sketch.cpp fluid/evaluator.cpp fluid/units.cpp fluid/datafiledoc.cpp fluid/geometry.cpp fluid/profiles.cpp fluid/revolvedprofile.cpp fluid/containment.cpp fluid/tankvolume.cpp fluid/sketchgeom.cpp fluid/sketchsolver.cpp fluid/spline.cpp fluid/historymodel.cpp fluid/constraintrole.cpp authoring/modeldocument.cpp authoring/expression.cpp authoring/methodcatalog.cpp authoring/symmetrycatalog.cpp authoring/programdocument.cpp authoring/programsource.cpp actions.cpp selection.cpp)
list(APPEND EVOLVER_MCP_HEADLESS_SOURCES fluid/wallrepresentation.cpp fluid/chebfit.cpp fluid/poly.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/tools_design.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/tools_study.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/jobs.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/runstore.cpp mcp/tools_sweep.cpp mcp/tools_export.cpp mcp/tools_replay.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpreplay.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpsweepplan.cpp tests/test_mcpexport.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcprunstore.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpjobs.cpp)
list(APPEND EVOLVER_MCP_HEADLESS_SOURCES fluid/results.cpp fluid/centroidresults.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpstudytools.cpp)
list(APPEND EVOLVER_MCP_HEADLESS_SOURCES fluid/templates.cpp fluid/designscene.cpp
  fluid/generator.cpp fluid/mesher.cpp fluid/wallfields.cpp fluid/paramwall.cpp
  fluid/convexpieces.cpp fluid/obstacle.cpp fluid/freebody.cpp fluid/freebodyclearance.cpp
  fluid/freebodyintegration.cpp fluid/bodymoments.cpp fluid/obstacleunion.cpp
  fluid/obstacleprojection.cpp fluid/seedmesh.cpp fluid/obstacleprofiles.cpp fluid/filmgen.cpp
  fluid/vaneset.cpp fluid/zerovanegen.cpp fluid/seamseed.cpp fluid/seamprogram.cpp fluid/seedvariants.cpp)
list(APPEND EVOLVER_MCP_HEADLESS_SOURCES fluid/oracles.cpp fluid/report.cpp fluid/sweep.cpp fluid/sweepload.cpp
  fluid/sweepprocedure.cpp fluid/sweepintegration.cpp authoring/sourceimport.cpp authoring/validation.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpdesigntools.cpp)
target_sources(evolver-gui-unit PRIVATE engine.cpp install.cpp protocol/protocol.c protocol/vendor/cJSON.c tests/test_mcppool.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpcoretools.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpactions.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpdesignops.cpp)
target_link_libraries(evolver-gui-unit PRIVATE Qt6::Network)
target_compile_definitions(evolver-gui-unit PRIVATE CJSON_NESTING_LIMIT=16)
target_sources(evolver-gui PRIVATE ${EVOLVER_MCP_SOURCES})
add_dependencies(evolver-gui evolver-mcp-metaobjects)
target_sources(evolver-gui-unit PRIVATE ${EVOLVER_MCP_SOURCES} tests/test_mcpversion.cpp tests/test_mcpjsonrpc.cpp tests/test_mcpregistry.cpp tests/test_mcpserver.cpp tests/test_mcppolicy.cpp)
add_dependencies(evolver-gui-unit evolver-mcp-metaobjects)
if (EVOLVER_BUILD_MCP)
  add_executable(evolver-mcp mcp/app/main.cpp ${EVOLVER_MCP_SOURCES} ${EVOLVER_MCP_HEADLESS_SOURCES})
  add_dependencies(evolver-mcp evolver-mcp-metaobjects)
  target_compile_features(evolver-mcp PRIVATE cxx_std_17)
  target_include_directories(evolver-mcp PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(evolver-mcp PRIVATE Qt6::Core Qt6::Network Qt6::Gui Qt6::Widgets Qt6::Svg)
  qt_add_resources(evolver-mcp fluid-templates-mcp PREFIX "/fluid" BASE fluid FILES ${EVOLVER_FLUID_TEMPLATES})
  target_compile_definitions(evolver-mcp PRIVATE CJSON_NESTING_LIMIT=16)
  set_target_properties(evolver-mcp PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gui/bin")
  target_compile_options(evolver-mcp PRIVATE $<$<CXX_COMPILER_ID:GNU>:-Wall;-Wextra;-Wpedantic>)
endif ()
