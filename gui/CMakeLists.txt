# This directory is intentionally independent of the engine's C flags and ABI.
cmake_minimum_required(VERSION 3.21)
find_package(Qt6 6.8.3 EXACT REQUIRED COMPONENTS Widgets OpenGLWidgets Test Network Svg PrintSupport)
if (WIN32 AND NOT (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND
                  CMAKE_CXX_COMPILER_VERSION VERSION_EQUAL "13.1.0"))
  message(FATAL_ERROR "The phase-03 Windows GUI kit is Qt 6.8.3 / MinGW-w64 GCC 13.1.0")
endif ()
add_executable(evolver-gui WIN32 main.cpp verificationroutes.cpp install.cpp shell.cpp viewport.cpp camera.cpp snapshot.cpp detailregion.cpp
  workflow.cpp startpanel.cpp actions.cpp menulayout.cpp menuorganizer.cpp actionform.cpp actionshell.cpp constraintview.cpp
  selection.cpp inspector.cpp evolution.cpp mesh.cpp model.cpp analysis.cpp
  display.cpp files.cpp checkpoints.cpp startup.cpp session.cpp sessionfiles.cpp externalio.cpp
  authoring/modeldocument.cpp authoring/sourceimport.cpp authoring/validation.cpp
  authoring/editordocument.cpp authoring/expression.cpp authorbinding.cpp
  authoring/methodcatalog.cpp authoring/symmetrycatalog.cpp
  authoring/programdocument.cpp authoring/programsource.cpp
  verify.cpp engine.cpp verify_bridge.cpp verify_tankreference.cpp verify_livegeometry.cpp verify_constraintsurfaces.cpp verify_viewport.cpp verify_presentation.cpp
  verify_workflow.cpp verify_actions.cpp verify_selection.cpp verify_evolution.cpp
  verify_mesh.cpp verify_model.cpp verify_analysis.cpp verify_display.cpp verify_files.cpp verify_checkpoints.cpp
 
  verify_startup.cpp verify_session.cpp verify_sessionfiles.cpp verify_externalio.cpp
  verify_displayentry.cpp verify_displaytext.cpp verify_displaybackend.cpp verify_cameracommands.cpp verify_jiggle.cpp verify_gravity.cpp verify_optimization.cpp verify_topologysettings.cpp verify_topologytoggles.cpp verify_torusduplicate.cpp verify_mergerebody.cpp verify_deletedissolve.cpp verify_modelorder.cpp verify_runtimeattributes.cpp verify_elementcreation.cpp verify_elementorientation.cpp verify_quantitytools.cpp verify_elementreports.cpp verify_energyforce.cpp verify_infoqueries.cpp verify_geometryqueries.cpp verify_curvaturesettings.cpp verify_secondorder.cpp verify_flowmodels.cpp verify_numericsettings.cpp verify_outputsettings.cpp verify_memorydiagnostics.cpp verify_platformtoggles.cpp verify_optionalbuilds.cpp verify_usability.cpp verify_layout.cpp verify_package.cpp verify_qainventory.cpp verify_qaexplore.cpp verify_qaforms.cpp verify_qapairwise.cpp verify_uisweep.cpp protocol/protocol.c protocol/vendor/cJSON.c)
target_compile_features(evolver-gui PRIVATE cxx_std_17)
target_link_libraries(evolver-gui PRIVATE Qt6::Widgets Qt6::OpenGLWidgets Qt6::Test Qt6::Network)
add_subdirectory(third_party/qscintilla)
target_link_libraries(evolver-gui PRIVATE evolver-qscintilla)
target_compile_definitions(evolver-gui PRIVATE CJSON_NESTING_LIMIT=16)
set_target_properties(evolver-gui PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gui/bin")
target_compile_options(evolver-gui PRIVATE
  $<$<CXX_COMPILER_ID:GNU>:-Wall;-Wextra;-Wpedantic>)

# Pure-logic unit tests (viewport plan VP1). No Shell, no engine, no window.
set(EVOLVER_GUI_UNIT_SOURCES tests/unit_main.cpp tests/test_camera.cpp camera.cpp)
list(APPEND EVOLVER_GUI_UNIT_SOURCES tests/test_constraintgeometry.cpp snapshot.cpp
    tests/test_detailregion.cpp detailregion.cpp)
add_executable(evolver-gui-unit ${EVOLVER_GUI_UNIT_SOURCES})
target_compile_features(evolver-gui-unit PRIVATE cxx_std_17)
target_include_directories(evolver-gui-unit PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(evolver-gui-unit PRIVATE Qt6::Gui)
set_target_properties(evolver-gui-unit PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gui/bin")
target_compile_options(evolver-gui-unit PRIVATE $<$<CXX_COMPILER_ID:GNU>:-Wall;-Wextra;-Wpedantic>)
add_test(NAME gui-unit COMMAND evolver-gui-unit)
# Keep per-target compile definitions, resources and unit registration.
set(fluid_plot_models
  fluid/sweepplotmodel.cpp fluid/regimeplotmodel.cpp fluid/regimeviewmodel.cpp)
target_sources(evolver-gui PRIVATE ${fluid_plot_models}
  fluid/sweepdialog.cpp fluid/sweeppanel.cpp fluid/sweepplot.cpp verify_fluidsweep.cpp
  fluid/regimeplot.cpp fluid/regimeview.cpp)
target_sources(evolver-gui-unit PRIVATE ${fluid_plot_models}
  tests/test_sweepplot.cpp tests/test_regimeplot.cpp tests/test_regimeview.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_startchoice.cpp)

target_sources(evolver-gui PRIVATE responsive.cpp numberdisplay.cpp)

target_sources(evolver-gui-unit PRIVATE responsive.cpp numberdisplay.cpp tests/test_responsive.cpp tests/test_numberdisplay.cpp)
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
# The application icon: PNG sizes for the window and taskbar through Qt, and an
# .ico compiled into the Windows executable (resources/app/make-icon.py).
qt_add_resources(evolver-gui app-icon PREFIX "/" BASE resources FILES
  resources/app/png/16.png resources/app/png/24.png resources/app/png/32.png resources/app/png/48.png
  resources/app/png/64.png resources/app/png/128.png resources/app/png/256.png)
if(WIN32)
  target_sources(evolver-gui PRIVATE resources/app/evolver.rc)
  set_source_files_properties(resources/app/evolver.rc PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/app/evolver.ico")
endif()
target_sources(evolver-gui-unit PRIVATE tests/test_fluiddesign.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_designreferences.cpp)
target_sources(evolver-gui PRIVATE fluid/fluiddesign.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/fluiddesign.cpp
  authoring/modeldocument.cpp authoring/expression.cpp authoring/methodcatalog.cpp authoring/symmetrycatalog.cpp)
target_sources(evolver-gui-unit PRIVATE authoring/programdocument.cpp authoring/programsource.cpp authoring/sourceimport.cpp
  tests/test_programoperands.cpp)
target_sources(evolver-gui-unit PRIVATE actions.cpp menulayout.cpp tests/test_menulayout.cpp)
target_sources(evolver-gui-unit PRIVATE install.cpp selection.cpp)
set(fluid_calculations
  fluid/units.cpp fluid/oracles.cpp fluid/evaluator.cpp fluid/poly.cpp fluid/wallfields.cpp)
set(fluid_geometry
  fluid/geometry.cpp fluid/booleans.cpp fluid/featuremods.cpp fluid/mesher.cpp fluid/generator.cpp)
target_sources(evolver-gui PRIVATE ${fluid_calculations} ${fluid_geometry}
  verify_designbooleans.cpp verify_fluidcore.cpp)
target_sources(evolver-gui-unit PRIVATE ${fluid_calculations} ${fluid_geometry}
  tests/test_units.cpp tests/test_dimensionless.cpp tests/test_evaluator.cpp
  tests/test_poly.cpp tests/test_wallfields.cpp tests/test_geometry.cpp
  tests/test_booleans.cpp tests/test_mesher.cpp tests/test_generator.cpp)
qt_add_resources(evolver-gui fluid PREFIX "/fluid" BASE fluid FILES fluid/fluids.json)
qt_add_resources(evolver-gui-unit fluid-unit PREFIX "/fluid" BASE fluid FILES fluid/fluids.json)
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
target_sources(evolver-gui PRIVATE verify_designworkspace.cpp)   # D-238 Task 34: adjusted
target_sources(evolver-gui-unit PRIVATE tests/test_designcommands.cpp fluid/designcommands.cpp)

target_sources(evolver-gui-unit PRIVATE tests/test_renderrules.cpp)
target_sources(evolver-gui PRIVATE renderrules.cpp)
target_sources(evolver-gui-unit PRIVATE renderrules.cpp)

target_sources(evolver-gui PRIVATE verify_visualstyles.cpp)
target_sources(evolver-gui PRIVATE verify_densemesh.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_consoletext.cpp)

target_sources(evolver-gui PRIVATE verify_fluidphysics.cpp verify_fluidwalls.cpp verify_fluidgg.cpp)
target_sources(evolver-gui PRIVATE verify_channelphysics.cpp verify_channelui.cpp)
target_sources(evolver-gui PRIVATE verify_vaneprofiles.cpp)
target_sources(evolver-gui PRIVATE verify_fluidmultiphase.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_sectiontool.cpp)
target_sources(evolver-gui-unit PRIVATE sectiontool.cpp)
target_sources(evolver-gui PRIVATE sectiontool.cpp enginesectionpanel.cpp)

target_sources(evolver-gui PRIVATE verify_section.cpp)


target_sources(evolver-gui-unit PRIVATE tests/test_sketch.cpp)
target_sources(evolver-gui PRIVATE fluid/sketch.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/sketch.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_sketchsolver.cpp)
target_sources(evolver-gui PRIVATE fluid/sketchsolver.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/sketchsolver.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_profiles.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_ellipse.cpp)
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
target_sources(evolver-gui PRIVATE verifycapture.cpp verify_designlayout.cpp verify_visualfixes.cpp verify_designstart.cpp verify_settings.cpp verify_menus.cpp)
target_sources(evolver-gui PRIVATE verify_evolvestart.cpp about.cpp verify_about.cpp)
target_sources(evolver-gui PRIVATE verify_viewportimage.cpp)
target_sources(evolver-gui PRIVATE verify_evolvehistory.cpp)
target_sources(evolver-gui PRIVATE modelhistory.cpp verify_modelhistory.cpp historypolicy.cpp historystore.cpp)
target_sources(evolver-gui-unit PRIVATE historypolicy.cpp historystore.cpp tests/test_historystore.cpp tests/test_historypolicy.cpp tests/test_commandjournal.cpp tests/test_routeengine.cpp)
target_sources(evolver-gui PRIVATE verify_evolvedrop.cpp)
target_sources(evolver-gui PRIVATE verify_pointer.cpp)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/VERSION")
file(STRINGS "${PROJECT_SOURCE_DIR}/VERSION" EVOLVER_RELEASE_VERSION)
if(NOT EVOLVER_RELEASE_VERSION MATCHES "^[0-9]+\\.[0-9]+[a-z]?$")
  message(FATAL_ERROR "VERSION must contain a release such as 2.70a")
endif()
target_sources(evolver-gui PRIVATE github.cpp bugreport.cpp reportlog.cpp verify_github.cpp)
# D-314: updates in place.
qt6_wrap_cpp(EVOLVER_UPDATE_MOC update/updates.h)
target_sources(evolver-gui PRIVATE ${EVOLVER_UPDATE_MOC} update/package.cpp update/apply.cpp update/system.cpp update/updater.cpp
  update/updates.cpp update/updatepanel.cpp verify_updates.cpp)
target_sources(evolver-gui-unit PRIVATE update/package.cpp update/apply.cpp tests/test_update.cpp)
# Keep the installer base VERSION separate from the GitHub prerelease tag.
set(EVOLVER_DESKTOP_SUFFIX "-beta.5")
set_property(SOURCE main.cpp APPEND PROPERTY COMPILE_DEFINITIONS
  EVOLVER_RELEASE_VERSION="${EVOLVER_RELEASE_VERSION}${EVOLVER_DESKTOP_SUFFIX}")
target_sources(evolver-gui-unit PRIVATE tests/test_originplanes.cpp)
target_sources(evolver-gui PRIVATE fluid/originplanes.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/originplanes.cpp)
target_sources(evolver-gui PRIVATE viewportsketch.cpp)

target_sources(evolver-gui-unit PRIVATE tests/test_modeltree.cpp modeltree.cpp)
target_sources(evolver-gui PRIVATE modeltree.cpp)
target_sources(evolver-gui PRIVATE contextmenus.cpp quickwheel.cpp)
target_sources(evolver-gui PRIVATE verify_modeltree.cpp)
target_sources(evolver-gui PRIVATE manualbrowser.cpp verify_manualbrowser.cpp)
target_sources(evolver-gui PRIVATE verify_quickwheel.cpp)

# D-309: the loading screen.
target_sources(evolver-gui PRIVATE boot/bootscene.cpp boot/bootsplash.cpp boot/bootstart.cpp verify_bootscreen.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_boottiming.cpp)
if(WIN32)
  target_link_libraries(evolver-gui PRIVATE dwmapi gdi32 opengl32)
endif()

target_sources(evolver-gui-unit PRIVATE tests/test_report.cpp)
target_sources(evolver-gui PRIVATE fluid/report.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/report.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_results.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/results.cpp)
target_sources(evolver-gui PRIVATE fluid/results.cpp fluid/resultspanel.cpp)
target_sources(evolver-gui PRIVATE verify_fluidresults.cpp)
# D-243: critical-point tools (Classify point, modes, perturb, lambda_min, convergence).
# criticalpoint.cpp is in EVOLVER_MCP_SOURCES: the regime-map workers use its monitored relax.
target_sources(evolver-gui PRIVATE criticalplot.cpp criticalpanel.cpp verify_criticalpoint.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_criticalpoint.cpp)

target_sources(evolver-gui-unit PRIVATE tests/test_templates.cpp)
target_sources(evolver-gui PRIVATE fluid/templates.cpp verify_fluidtemplates.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/templates.cpp)
file(GLOB EVOLVER_FLUID_TEMPLATES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} fluid/templates/*.fe fluid/templates/*.evfd)
qt_add_resources(evolver-gui fluid-templates PREFIX "/fluid" BASE fluid FILES ${EVOLVER_FLUID_TEMPLATES})
qt_add_resources(evolver-gui-unit fluid-templates-unit PREFIX "/fluid" BASE fluid FILES ${EVOLVER_FLUID_TEMPLATES})
# The pre-R7 .evfd templates, kept as test data: each .fe template must yield the same design.
file(GLOB EVOLVER_OLD_TEMPLATES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} tests/data/old-templates/*.evfd)
qt_add_resources(evolver-gui-unit old-templates-unit PREFIX "/" BASE tests/data FILES ${EVOLVER_OLD_TEMPLATES})
# D-259: CAD import readers, healing and fixtures (scripts/cad/make-mesh-fixtures.py).
target_sources(evolver-gui-unit PRIVATE cad/trimesh.cpp cad/meshreaders.cpp tests/test_meshreaders.cpp)
target_sources(evolver-gui-unit PRIVATE cad/dxfreader.cpp tests/test_dxfreader.cpp)
qt6_wrap_cpp(EVOLVER_CAD_MOC cad/importjob.h)
target_sources(evolver-gui-unit PRIVATE cad/refcache.cpp cad/importjob.cpp ${EVOLVER_CAD_MOC} tests/test_refcache.cpp)
file(GLOB EVOLVER_CAD_FIXTURES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} tests/data/cad/*.stl tests/data/cad/*.obj tests/data/cad/*.ply tests/data/cad/*.dxf tests/data/cad/*.step tests/data/cad/*.igs)
qt_add_resources(evolver-gui-unit cad-fixtures-unit PREFIX "/" BASE tests/data FILES ${EVOLVER_CAD_FIXTURES})
# D-259 Task 5: Import dialog, reference bodies in the Design workspace, route.
target_sources(evolver-gui-unit PRIVATE cad/refplacement.cpp tests/test_refplacement.cpp)
target_sources(evolver-gui PRIVATE cad/trimesh.cpp cad/meshreaders.cpp cad/dxfreader.cpp cad/refcache.cpp
  cad/importjob.cpp ${EVOLVER_CAD_MOC} cad/refplacement.cpp cad/importdialog.cpp cad/cadshell.cpp verify_cadimport.cpp)
qt_add_resources(evolver-gui cad-fixtures-gui PREFIX "/" BASE tests/data FILES ${EVOLVER_CAD_FIXTURES})
# D-259 Task 6: primitive fitting.
target_sources(evolver-gui-unit PRIVATE cad/fit.cpp tests/test_cadfit.cpp)
# D-259 Task 7: segmentation and recognised faces (ImportJob carries the faces).
target_sources(evolver-gui-unit PRIVATE cad/recognise.cpp tests/test_recognise.cpp)
target_sources(evolver-gui PRIVATE cad/fit.cpp cad/recognise.cpp)
# D-259 Task 8: Patch feature geometry (charts in fluid/constraintrole.cpp).
target_sources(evolver-gui-unit PRIVATE tests/test_patchgeometry.cpp tests/test_cadgate1.cpp)
# D-259 Task 9: Faces panel, colours and picking.
target_sources(evolver-gui-unit PRIVATE cad/faceselect.cpp tests/test_faceselect.cpp)
target_sources(evolver-gui PRIVATE cad/faceselect.cpp cad/facespanel.cpp verify_cadconvert.cpp)
# D-259 Task 10: Convert face and Fit as (fluid/faceconvert.cpp backs CommandKind::ConvertFace).
target_sources(evolver-gui-unit PRIVATE fluid/faceconvert.cpp tests/test_faceconvert.cpp)
target_sources(evolver-gui PRIVATE fluid/faceconvert.cpp)
# D-259 Task 28: re-import review, links and the --verify-cad-reimport route.
target_sources(evolver-gui-unit PRIVATE cad/reimport.cpp tests/test_reimport.cpp)
target_sources(evolver-gui PRIVATE cad/reimport.cpp verify_cadreimport.cpp)
# D-259 Task 14: plane sections of reference meshes.
target_sources(evolver-gui-unit PRIVATE cad/section.cpp tests/test_section.cpp)
target_sources(evolver-gui PRIVATE cad/section.cpp)
# D-259 Task 15: curve fitting and Section to sketch.
target_sources(evolver-gui-unit PRIVATE cad/curvefit.cpp tests/test_curvefit.cpp)
target_sources(evolver-gui PRIVATE cad/curvefit.cpp verify_cadsection.cpp)
# D-259 Tasks 11-12: the optional STEP and IGES helper (OCCT only there).
if (EVOLVER_WITH_OCCT)
  add_subdirectory(cad/occt)
endif ()
target_sources(evolver-gui-unit PRIVATE tests/test_cadhelper.cpp tests/test_cadgate2.cpp tests/test_cadgate3.cpp)
# D-259 Task 16: imported edges and silhouettes for Project.
target_sources(evolver-gui-unit PRIVATE cad/projectedges.cpp tests/test_projectedges.cpp)
# D-259 Task 21: whole-body classification and profiles.
target_sources(evolver-gui-unit PRIVATE cad/bodyconvert.cpp tests/test_bodyconvert.cpp)
target_sources(evolver-gui PRIVATE cad/bodyconvert.cpp verify_cadbody.cpp)
target_sources(evolver-gui PRIVATE cad/projectedges.cpp)

target_sources(evolver-gui-unit PRIVATE ribbonmodel.cpp tests/test_ribbonmodel.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_quickwheel.cpp)
target_sources(evolver-gui PRIVATE ribbonmodel.cpp)

target_sources(evolver-gui PRIVATE ribbon.cpp)

target_sources(evolver-gui PRIVATE fluid/datafiledoc.cpp fluid/datafilepanel.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/datafiledoc.cpp tests/test_datafiledoc.cpp)

target_sources(evolver-gui PRIVATE fluid/datafilescene.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/datafilescene.cpp tests/test_datafilescene.cpp
  authoring/editordocument.cpp)
target_sources(evolver-gui PRIVATE fluid/designpreparation.cpp verify_designpreparation.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_latestjob.cpp)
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

target_sources(evolver-gui-unit PRIVATE tests/test_designcommandmodel.cpp fluid/designcommandmodel.cpp fluid/designcommandedit.cpp fluid/designmeasure.cpp fluid/modify.cpp tests/test_modify.cpp)
target_sources(evolver-gui PRIVATE fluid/designcommandmodel.cpp fluid/designcommandedit.cpp fluid/designmeasure.cpp fluid/modify.cpp verify_designmodify.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_commandsession.cpp fluid/commandsession.cpp)
target_sources(evolver-gui PRIVATE fluid/commandsession.cpp fluid/commanddialog.cpp fluid/commandwiring.cpp)
target_sources(evolver-gui PRIVATE fluid/placefluidpanel.cpp fluid/checkspanel.cpp)
target_sources(evolver-gui PRIVATE fluid/regimepanel.cpp)
target_sources(evolver-gui PRIVATE fluid/savereview.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/savereview.cpp tests/test_savereview.cpp)
target_sources(evolver-gui PRIVATE fluid/commandhandles.cpp fluid/designsketchscene.cpp viewporthandles.cpp)
target_sources(evolver-gui PRIVATE verify_designinteraction.cpp)
target_sources(evolver-gui PRIVATE verify_designsavefollow.cpp)
# D-244: workspace redesign control ledger and navigation/handoff route.
target_sources(evolver-gui PRIVATE verify_controlledger.cpp verify_workspacenavigation.cpp)
# D-244: the fixed workspace bar and the workspace-selection entry point.
target_sources(evolver-gui PRIVATE workspacebar.cpp workspacechrome.cpp workspaces.cpp)
# D-244 stage 5: the Apply and open Evolve request tracker and its unit suite.
target_sources(evolver-gui PRIVATE handoff.cpp)
target_sources(evolver-gui-unit PRIVATE handoff.cpp tests/test_handoff.cpp)
# D-244 stage 6: announcements and the visual, DPI and keyboard route.
target_sources(evolver-gui PRIVATE announce.cpp energytrace.cpp verify_workspacevisual.cpp verify_visualoverhaul.cpp)
# Guided tutorials (planning/gui/tutorial-preview/tutorial-system-plan.md):
# lesson loader, session, tag placement, native player and its route.
# Milestone 3: Editor exercises (tutorial/exercise*.cpp) and their route.
target_sources(evolver-gui PRIVATE tutorial/lesson.cpp tutorial/session.cpp tutorial/placement.cpp
    tutorial/exercise.cpp tutorial/exerciseview.cpp
    tutorial/practice.cpp tutorial/schema.cpp tutorial/catalogview.cpp   # milestone 5
    tutorial/player.cpp tutorial/targetwatch.cpp tutorial/tutorialshell.cpp verify_tutorial.cpp verify_tutorialexercise.cpp
    verify_tutorialtube.cpp   # milestone 4: the cross-workspace tube lesson
    verify_tutorialpractice.cpp verify_tutorialauthor.cpp)   # milestone 5
target_sources(evolver-gui PRIVATE verify_learnwalk.cpp)   # D-297 Task 10: the learn-walk-* routes
# Overlay coach (overlay-coach-plan.md, D-251).
target_sources(evolver-gui PRIVATE tutorial/coachplace.cpp tutorial/activity.cpp tutorial/designvalue.cpp tutorial/studyvalue.cpp tutorial/coach.cpp tutorial/card.cpp tutorial/cardstyle.cpp
    tutorial/playercard.cpp tutorial/lessonmap.cpp tutorial/quizview.cpp tutorial/tryview.cpp verify_tutorialcoach.cpp verify_tutorialp5.cpp)
target_sources(evolver-gui-unit PRIVATE tutorial/lesson.cpp tutorial/session.cpp tutorial/placement.cpp
    tutorial/exercise.cpp tests/test_tutorial.cpp tests/test_tutorialexercise.cpp
    tutorial/practice.cpp tutorial/schema.cpp tests/test_tutorialpractice.cpp)   # milestone 5
target_sources(evolver-gui-unit PRIVATE tutorial/coachplace.cpp tutorial/activity.cpp tutorial/designvalue.cpp tutorial/targetwatch.cpp
    tutorial/card.cpp tutorial/cardstyle.cpp announce.cpp tests/test_targetwatch.cpp tests/test_tutorialcoach.cpp)   # overlay coach
include(tutorials/files.cmake)   # EVOLVER_TUTORIAL_FILES
qt_add_resources(evolver-gui tutorials PREFIX "/tutorials" BASE tutorials FILES ${EVOLVER_TUTORIAL_FILES})
qt_add_resources(evolver-gui-unit tutorials-unit PREFIX "/tutorials" BASE tutorials FILES ${EVOLVER_TUTORIAL_FILES})
# AAE 518 Project 5 course: the lesson and the five submitted datafiles it practises on,
# bundled from research/aae518-project5 so Help > Tutorials lists it.
set(EVOLVER_P5_COURSE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../research/aae518-project5)
set(EVOLVER_P5_COURSE_FILES ${EVOLVER_P5_COURSE_DIR}/project5-lesson.json
    ${EVOLVER_P5_COURSE_DIR}/submission/p5_AR1.5_th40_plug.fe
    ${EVOLVER_P5_COURSE_DIR}/submission/p5_AR1.5_th40_enddrop.fe
    ${EVOLVER_P5_COURSE_DIR}/submission/p5_AR1.1_th40_sleeve.fe
    ${EVOLVER_P5_COURSE_DIR}/submission/p5_AR1.5_th40_sleeve.fe
    ${EVOLVER_P5_COURSE_DIR}/submission/p5_AR3.0_th40_plug.fe)
qt_add_resources(evolver-gui tutorials-p5-course PREFIX "/tutorials/aae518-project5" BASE ${EVOLVER_P5_COURSE_DIR}
    FILES ${EVOLVER_P5_COURSE_FILES})
qt_add_resources(evolver-gui-unit tutorials-p5-course-unit PREFIX "/tutorials/aae518-project5" BASE ${EVOLVER_P5_COURSE_DIR}
    FILES ${EVOLVER_P5_COURSE_FILES})
# Learn (D-297): the tutorial index, search and progress.
qt6_wrap_cpp(EVOLVER_LEARN_MOC learn/progress.h)
target_sources(evolver-gui PRIVATE learn/index.cpp learn/search.cpp learn/progress.cpp learn/quickguide.cpp learn/levelbadge.cpp learn/link.cpp learn/draft.cpp learn/package.cpp learn/library.cpp learn/autosave.cpp learn/stepchoices.cpp learn/exercisemake.cpp learn/advice.cpp learn/recorder.cpp ${EVOLVER_LEARN_MOC}
  learn/learnwindow.cpp learn/learncard.cpp learn/learnpages.cpp learn/learndetail.cpp learn/learnresults.cpp learn/learnshell.cpp
  learn/maker.cpp learn/makerabout.cpp learn/makerstep.cpp learn/makerrows.cpp learn/makerquiz.cpp learn/makerpredict.cpp learn/makerexercise.cpp learn/makertry.cpp learn/picker.cpp learn/makerstage.cpp learn/recordstage.cpp learn/share.cpp verify_learn.cpp verify_learnaccess.cpp verify_learnown.cpp verify_learnagent.cpp verify_learnmaker.cpp verify_learnpick.cpp verify_learnforms.cpp verify_learnexercise.cpp verify_learngoals.cpp verify_learntest.cpp verify_learnrecord.cpp verify_learnshare.cpp verify_learnwhole.cpp)   # Task 12: the window and its route
target_sources(evolver-gui-unit PRIVATE learn/index.cpp learn/search.cpp learn/progress.cpp learn/quickguide.cpp learn/levelbadge.cpp learn/link.cpp learn/draft.cpp learn/package.cpp learn/library.cpp learn/autosave.cpp learn/stepchoices.cpp learn/exercisemake.cpp learn/advice.cpp learn/recorder.cpp ${EVOLVER_LEARN_MOC}
  tests/test_learnindex.cpp tests/test_learnsearch.cpp tests/test_learnprogress.cpp tests/test_learnquickguide.cpp
  tests/test_learnlevelbadge.cpp tests/test_learnlinks.cpp tests/test_learnfixoffer.cpp tests/test_learndraft.cpp tests/test_learnstepchoices.cpp tests/test_learnpackage.cpp
  tests/test_learnadvice.cpp tests/test_learnrecorder.cpp)
set_source_files_properties(tests/test_learnsearch.cpp tests/test_mcplearn.cpp PROPERTIES
  COMPILE_DEFINITIONS "EVOLVER_SOURCE_ROOT=\"${PROJECT_SOURCE_DIR}\"")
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
target_sources(evolver-gui PRIVATE fluid/filmgen.cpp fluid/newtonsolve.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/filmgen.cpp fluid/newtonsolve.cpp tests/test_newtonsolve.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_constraintrole.cpp)
target_sources(evolver-gui PRIVATE fluid/constraintrole.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/constraintrole.cpp)

# Zero-thickness vane logic (D-206/D-207).
target_sources(evolver-gui PRIVATE fluid/vaneset.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/vaneset.cpp tests/test_zerovanes.cpp)
target_sources(evolver-gui PRIVATE fluid/vaneprofiles.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/vaneprofiles.cpp tests/test_vaneprofiles.cpp)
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
set(EVOLVER_MCP_SOURCES mcp/version.cpp mcp/jsonrpc.cpp mcp/toolregistry.cpp mcp/tools_catalog.cpp mcp/schema.cpp mcp/mcpserver.cpp mcp/policy.cpp mcp/headlessworkspace.cpp mcp/enginepool.cpp mcp/stdiotransport.cpp mcp/sessions.cpp mcp/tools_core.cpp mcp/tools_actions.cpp mcp/designops.cpp ${EVOLVER_MCP_MOC})
set(EVOLVER_MCP_HEADLESS_SOURCES engine.cpp install.cpp protocol/protocol.c protocol/vendor/cJSON.c fluid/fluiddesign.cpp fluid/sketch.cpp fluid/evaluator.cpp fluid/units.cpp fluid/datafiledoc.cpp fluid/geometry.cpp fluid/booleans.cpp fluid/featuremods.cpp fluid/profiles.cpp fluid/revolvedprofile.cpp fluid/containment.cpp fluid/tankvolume.cpp fluid/sketchgeom.cpp fluid/sketchsolver.cpp fluid/spline.cpp fluid/historymodel.cpp fluid/constraintrole.cpp authoring/modeldocument.cpp authoring/expression.cpp authoring/methodcatalog.cpp authoring/symmetrycatalog.cpp authoring/programdocument.cpp authoring/programsource.cpp actions.cpp menulayout.cpp selection.cpp)
list(APPEND EVOLVER_MCP_HEADLESS_SOURCES fluid/wallrepresentation.cpp fluid/chebfit.cpp fluid/poly.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/tools_design.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/tools_study.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/jobs.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/criticalfill.cpp)
# SE-FIT 1a/1b: signed limit search core, A1 body extent and signed Bond adapter.
list(APPEND EVOLVER_MCP_SOURCES fluid/limitsearch.cpp fluid/bodyextent.cpp fluid/limitadapter.cpp)
# SE-FIT C1: mesh resolution rule for the free surface.
list(APPEND EVOLVER_MCP_SOURCES fluid/meshtarget.cpp fluid/meshdistribution.cpp fluid/meshcleanup.cpp mcp/meshcleanup.cpp fluid/meshloop.cpp mcp/meshloop.cpp mcp/tools_mesh.cpp mcp/pointclassify.cpp mcp/tools_classify.cpp)
list(APPEND EVOLVER_MCP_SOURCES finalpath.cpp)   # FIX-194: path checks follow junctions
list(APPEND EVOLVER_MCP_SOURCES fluid/orbit.cpp fluid/spin.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/topology.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/clipmesh.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/designchecks.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/interface.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/interfaceevents.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/rigidpins.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_rigidpins.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_quantityrole.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_interfaceevents.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_interface.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_designchecks.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_finedesign.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_clipmesh.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/reportscales.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/meniscus.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/continuation.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/regime.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/prismwall.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/prismfield.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/fluidshape.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_prismfield.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_fluidshape.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_prismwall.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_tubewall.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_reportscales.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_meniscus.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_continuation.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_regime.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_topology.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/tools_physics.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/tools_topology.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/interfaceacquire.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/existence.cpp criticalpoint.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/regimerun.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/regimesetup.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/tools_criticalfill.cpp mcp/tools_limitsearch.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/tools_channel.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/placefluid.cpp)
list(APPEND EVOLVER_MCP_SOURCES fluid/checksmodel.cpp)
list(APPEND EVOLVER_MCP_SOURCES research/project.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/tools_research.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/discovery.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/relay.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/interaction.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/interactive.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/hosttools.cpp)
list(APPEND EVOLVER_MCP_SOURCES mcp/studyhost.cpp)   # S4 study host
list(APPEND EVOLVER_MCP_SOURCES mcp/tools_cad.cpp)   # D-259 Task 29
list(APPEND EVOLVER_MCP_SOURCES assist/fixledger.cpp mcp/tools_issues.cpp)   # D-258 Tasks 9-10
list(APPEND EVOLVER_MCP_SOURCES mcp/resources_learn.cpp mcp/tools_learn.cpp)   # D-297 Tasks 50, 51
list(APPEND EVOLVER_MCP_SOURCES mcp/tools_assist.cpp)   # D-258 Task 12
list(APPEND EVOLVER_MCP_SOURCES assist/chatqueue.cpp)   # D-258 Task 13
list(APPEND EVOLVER_MCP_SOURCES assist/consentgate.cpp)   # D-258 Task 15
list(APPEND EVOLVER_MCP_SOURCES assist/planbook.cpp)   # D-258 Task 20
list(APPEND EVOLVER_MCP_SOURCES assist/sessionsummary.cpp)   # D-258 Task 16
target_sources(evolver-gui PRIVATE agentlog.cpp agentdock.cpp verify_agent.cpp
    automationpreferences.cpp consentdialog.cpp automation.cpp verify_automation.cpp)
target_sources(evolver-gui-unit PRIVATE agentlog.cpp tests/test_agentlog.cpp
    automationpreferences.cpp tests/test_automationpreferences.cpp)
target_sources(evolver-gui PRIVATE automationhost.cpp shellworkspace.cpp)
# D-258 Task 1: control help catalog.
target_sources(evolver-gui PRIVATE help/controlhelp.cpp)
target_sources(evolver-gui-unit PRIVATE help/controlhelp.cpp tests/test_controlhelp.cpp)
qt_add_resources(evolver-gui control-help PREFIX "/help" BASE help FILES help/controls.json)
qt_add_resources(evolver-gui-unit control-help-unit PREFIX "/help" BASE help FILES help/controls.json)
# D-258 Task 3: help lint and the Help > Control help coverage dialog.
target_sources(evolver-gui PRIVATE help/coveragedialog.cpp)
# D-258 Task 7: the help card and its triggers (hover, F1, context menu).
target_sources(evolver-gui PRIVATE help/helpcard.cpp help/helpfilter.cpp verify_controlhelp.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_controlhelp_lint.cpp)
set_source_files_properties(tests/test_controlhelp_lint.cpp PROPERTIES
  COMPILE_DEFINITIONS "EVOLVER_SOURCE_ROOT=\"${PROJECT_SOURCE_DIR}\"")
# D-258 Task 9: the fix ledger (its class is in EVOLVER_MCP_SOURCES).
target_sources(evolver-gui-unit PRIVATE tests/test_fixledger.cpp)
# D-258 Task 10: Report broken on the help card.
target_sources(evolver-gui PRIVATE assist/reportdialog.cpp)
# D-297 Task 3: finds a catalogued control for the overlay and the tutorials.
target_sources(evolver-gui PRIVATE help/controllocator.cpp)
# D-258 Task 11: the agent overlay.
target_sources(evolver-gui PRIVATE assist/agentoverlay.cpp)
# D-258 Task 12: the GUI's assist host and route --verify-agent-overlay.
target_sources(evolver-gui PRIVATE assist/assisthostimpl.cpp verify_agentoverlay.cpp)
# D-258 Task 13: chat queue, chat_wait and chat_reply.
target_sources(evolver-gui-unit PRIVATE tests/test_chatqueue.cpp)
# D-258 Task 14: the Agent dock's Chat tab.
target_sources(evolver-gui PRIVATE assist/chatpanel.cpp assist/lessonoffer.cpp)   # lessonoffer: D-297 Task 53
# D-258 Task 16: route --verify-agent-chat (session_summary is in tools_issues.cpp).
target_sources(evolver-gui PRIVATE verify_agentchat.cpp)
# Route --verify-early-fixes: FIX-001, 017 to 020 and 028 without keyboard focus.
target_sources(evolver-gui PRIVATE verify_earlyfixes.cpp)
# D-258 Task 18: Editor help (editor_get, editor_outline, editor_mark, editor_reveal).
target_sources(evolver-gui PRIVATE assist/editorassist.cpp)
# D-258 Task 19: Explain selection, Explain error, editor_propose, route --verify-editor-assist.
target_sources(evolver-gui PRIVATE assist/editorexplain.cpp verify_editorassist.cpp)
# D-258 Task 21: ui_act and the agent's ghost pointer.
target_sources(evolver-gui PRIVATE assist/agentdrive.cpp assist/ghostpointer.cpp)
# D-258 Task 22: route --verify-agent-drive.
target_sources(evolver-gui PRIVATE verify_agentdrive.cpp)
target_sources(evolver-gui PRIVATE verify_testmode.cpp)
target_sources(evolver-gui PRIVATE crashguard.cpp)
target_sources(evolver-gui PRIVATE filehash.cpp)
target_sources(evolver-gui-unit PRIVATE filehash.cpp tests/test_filehash.cpp)
if(WIN32)
  target_link_libraries(evolver-gui PRIVATE dbghelp)
endif()
target_sources(evolver-gui PRIVATE assist/uiinventory.cpp assist/uilayout.cpp)
target_sources(evolver-gui-unit PRIVATE assist/uiinventory.cpp assist/uilayout.cpp tests/test_uilayout.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpassist.cpp tests/test_testwritepolicy.cpp)
# D-258 Task 24: tools.csv, instructions and guides drift test.
target_sources(evolver-gui-unit PRIVATE tests/test_mcpdrift.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcplearn.cpp)   # D-297 Task 50
set_source_files_properties(tests/test_mcpdrift.cpp PROPERTIES
  COMPILE_DEFINITIONS "EVOLVER_SOURCE_ROOT=\"${PROJECT_SOURCE_DIR}\"")
target_sources(evolver-gui-unit PRIVATE automationhost.cpp tests/test_mcpautomationhost.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpinteraction.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpdiscovery.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpresearch.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_research.cpp tests/test_atomicwrite.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpcriticalfill.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpchannel.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_placefluid.cpp tests/test_checksmodel.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcptopology.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_interfaceacquire.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_existence.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_regimerun.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_regimesetup.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpphysics.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_orbit.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_generatorgradient.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_criticalfill.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_limitsearch.cpp tests/test_mcplimitsearch.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_meshtarget.cpp tests/test_meshdistribution.cpp tests/test_meshcleanup.cpp tests/test_meshloop.cpp tests/test_pointclassify.cpp)
set_source_files_properties(tests/test_limitsearch.cpp PROPERTIES
  COMPILE_DEFINITIONS "EVOLVER_SOURCE_ROOT=\"${PROJECT_SOURCE_DIR}\"")
list(APPEND EVOLVER_MCP_SOURCES mcp/runstore.cpp mcp/tools_sweep.cpp mcp/casequeue.cpp mcp/tools_export.cpp mcp/tools_replay.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpreplay.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpsweepplan.cpp tests/test_casequeue.cpp tests/test_mcpexport.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcprunstore.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpjobs.cpp)
list(APPEND EVOLVER_MCP_HEADLESS_SOURCES fluid/results.cpp fluid/centroidresults.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpstudytools.cpp)
list(APPEND EVOLVER_MCP_HEADLESS_SOURCES fluid/templates.cpp fluid/designscene.cpp
  fluid/generator.cpp fluid/mesher.cpp fluid/wallfields.cpp fluid/paramwall.cpp
  fluid/convexpieces.cpp fluid/obstacle.cpp fluid/freebody.cpp fluid/freebodyclearance.cpp
  fluid/freebodyintegration.cpp fluid/bodymoments.cpp fluid/obstacleunion.cpp
  fluid/obstacleprojection.cpp fluid/seedmesh.cpp fluid/obstacleprofiles.cpp fluid/filmgen.cpp
  fluid/vaneset.cpp fluid/vaneprofiles.cpp fluid/zerovanegen.cpp fluid/seamseed.cpp fluid/seamprogram.cpp fluid/seedvariants.cpp fluid/newtonsolve.cpp)
list(APPEND EVOLVER_MCP_HEADLESS_SOURCES fluid/oracles.cpp fluid/report.cpp fluid/sweep.cpp fluid/sweepload.cpp
  fluid/sweepprocedure.cpp fluid/sweepintegration.cpp authoring/sourceimport.cpp authoring/validation.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpdesigntools.cpp tests/test_mcpcadtools.cpp)
target_sources(evolver-gui-unit PRIVATE engine.cpp install.cpp protocol/protocol.c protocol/vendor/cJSON.c tests/test_mcppool.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_engineframes.cpp tests/test_jobstate.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_mcpcoretools.cpp tests/test_facetloop.cpp)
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
  # D-259 Task 29: CAD import tools and the design_edit modify op (the GUI hosts already compile these).
  target_sources(evolver-mcp PRIVATE cad/trimesh.cpp cad/meshreaders.cpp cad/refcache.cpp cad/importjob.cpp ${EVOLVER_CAD_MOC}
    cad/refplacement.cpp cad/fit.cpp cad/recognise.cpp cad/faceselect.cpp cad/bodyconvert.cpp cad/curvefit.cpp cad/section.cpp
    fluid/faceconvert.cpp fluid/designcommandmodel.cpp fluid/designcommandedit.cpp fluid/designmeasure.cpp fluid/modify.cpp
    fluid/commandwiring.cpp fluid/gizmo.cpp)
  qt_add_resources(evolver-mcp fluid-templates-mcp PREFIX "/fluid" BASE fluid FILES ${EVOLVER_FLUID_TEMPLATES})
  # D-297 Task 50: the Learn resources read the bundled tutorials and the control help (the GUI hosts have both).
  target_sources(evolver-mcp PRIVATE learn/index.cpp learn/search.cpp learn/draft.cpp learn/stepchoices.cpp learn/quickguide.cpp help/controlhelp.cpp
    learn/advice.cpp learn/exercisemake.cpp learn/package.cpp
    ide/manualindex.cpp ide/fekeywords.cpp
    tutorial/lesson.cpp tutorial/exercise.cpp tutorial/practice.cpp tutorial/activity.cpp)
  qt_add_resources(evolver-mcp tutorials-mcp PREFIX "/tutorials" BASE tutorials FILES ${EVOLVER_TUTORIAL_FILES})
  qt_add_resources(evolver-mcp tutorials-p5-course-mcp PREFIX "/tutorials/aae518-project5" BASE ${EVOLVER_P5_COURSE_DIR}
    FILES ${EVOLVER_P5_COURSE_FILES})
  qt_add_resources(evolver-mcp control-help-mcp PREFIX "/help" BASE help FILES help/controls.json)
  target_compile_definitions(evolver-mcp PRIVATE CJSON_NESTING_LIMIT=16)
  set_target_properties(evolver-mcp PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gui/bin")
  target_compile_options(evolver-mcp PRIVATE $<$<CXX_COMPILER_ID:GNU>:-Wall;-Wextra;-Wpedantic>)
endif ()

if(WIN32)
  target_link_libraries(evolver-gui PRIVATE advapi32 bcrypt)
  target_link_libraries(evolver-gui-unit PRIVATE advapi32 bcrypt)
  if(TARGET evolver-mcp)
    target_link_libraries(evolver-mcp PRIVATE advapi32)
  endif()
endif()

# D-221 console aids: completion, history, check, detailed and AI help.
target_sources(evolver-gui PRIVATE console/assist.cpp console/consoleinput.cpp console/aihelp.cpp console/shellconsole.cpp console/transcriptview.cpp verify_console.cpp)
target_sources(evolver-gui-unit PRIVATE console/assist.cpp console/transcriptview.cpp tests/test_consoleassist.cpp tests/test_transcriptcards.cpp)
set_source_files_properties(tests/test_consoleassist.cpp PROPERTIES
  COMPILE_DEFINITIONS "EVOLVER_SOURCE_ROOT=\"${PROJECT_SOURCE_DIR}\"")

# D-275 settings overhaul: registry, store, bindings and the Settings window.
qt6_wrap_cpp(EVOLVER_SETTINGS_MOC settings/settingsstore.h)
target_sources(evolver-gui PRIVATE settings/settingsregistry.cpp settings/settingsstore.cpp settings/settingsprofile.cpp settings/settingssearch.cpp settings/settingbinding.cpp settings/viewportsettings.cpp settings/enginesettings.cpp settings/enginesettingssend.cpp settings/settingswindow.cpp settings/settingrow.cpp settings/pagepopover.cpp settings/profilemenu.cpp settings/historysheet.cpp settings/previews.cpp ${EVOLVER_SETTINGS_MOC})
target_sources(evolver-gui-unit PRIVATE settings/settingsregistry.cpp settings/settingsstore.cpp settings/settingsprofile.cpp settings/settingssearch.cpp settings/settingbinding.cpp settings/viewportsettings.cpp settings/enginesettings.cpp settings/previews.cpp settings/historysheet.cpp ${EVOLVER_SETTINGS_MOC}
  tests/test_settingsregistry.cpp tests/test_settingsstore.cpp tests/test_settingsprofile.cpp tests/test_settingssearch.cpp tests/test_settingbinding.cpp tests/test_viewportsettings.cpp tests/test_enginesettings.cpp tests/test_settingspreviews.cpp)
set_source_files_properties(tests/test_settingsregistry.cpp tests/test_enginesettings.cpp PROPERTIES
  COMPILE_DEFINITIONS "EVOLVER_SOURCE_ROOT=\"${PROJECT_SOURCE_DIR}\"")
# Task 26: built-in settings profiles, at :/settings/profiles/<name>.json.
set(EVOLVER_SETTINGS_PROFILES settings/profiles/default.json settings/profiles/projector.json
  settings/profiles/teaching.json settings/profiles/large-meshes.json)
qt_add_resources(evolver-gui settings-profiles PREFIX "/" FILES ${EVOLVER_SETTINGS_PROFILES})
qt_add_resources(evolver-gui-unit unit-settings-profiles PREFIX "/" FILES ${EVOLVER_SETTINGS_PROFILES})

target_sources(evolver-gui PRIVATE fluid/accelerationpanel.cpp fluid/accelerationreference.cpp fluid/fieldarrows.cpp verify_accelerationui.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/accelerationreference.cpp tests/test_accelerationreference.cpp)

target_sources(evolver-gui PRIVATE fluid/criticalfillpanel.cpp verify_criticalfill.cpp)
target_sources(evolver-gui PRIVATE fluid/limitsearchpanel.cpp fluid/casequeuepanel.cpp fluid/meshtargetpanel.cpp fluid/distributionplot.cpp verify_limitsearch.cpp)
target_sources(evolver-gui PRIVATE researchpanel.cpp verify_researchui.cpp)
target_sources(evolver-gui PRIVATE figurespanel.cpp connectdialog.cpp)
target_sources(evolver-gui PRIVATE verify_agentattach.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_generatedauthorids.cpp)
foreach(agent_guide_target IN ITEMS evolver-gui evolver-gui-unit evolver-mcp)
  if(TARGET ${agent_guide_target})
    qt_add_resources(${agent_guide_target} agent-guides-${agent_guide_target}
      PREFIX "/agent-guides" BASE "${PROJECT_SOURCE_DIR}/doc/agent"
      FILES "${PROJECT_SOURCE_DIR}/doc/agent/research.md"
            "${PROJECT_SOURCE_DIR}/doc/agent/fluid-statics.md"
            "${PROJECT_SOURCE_DIR}/doc/agent/cad-import.md"
            "${PROJECT_SOURCE_DIR}/doc/agent/index.md"
            "${PROJECT_SOURCE_DIR}/doc/agent/ui-assist.md"
            "${PROJECT_SOURCE_DIR}/doc/agent/tutorials.md"
            "${PROJECT_SOURCE_DIR}/doc/agent/editor.md"
            "${PROJECT_SOURCE_DIR}/doc/agent/design.md"
            "${PROJECT_SOURCE_DIR}/doc/agent/testing.md"
            "${PROJECT_SOURCE_DIR}/doc/agent/sketch-operations.md")
    # tool_describe reports each tool's UI location from tools.csv.
    qt_add_resources(${agent_guide_target} mcp-catalog-${agent_guide_target}
      PREFIX "/mcp-catalog" BASE "${CMAKE_CURRENT_SOURCE_DIR}/mcp"
      FILES "${CMAKE_CURRENT_SOURCE_DIR}/mcp/tools.csv")
  endif()
endforeach()
if(TARGET evolver-mcp)
  set_source_files_properties(connectdialog.cpp PROPERTIES
    COMPILE_DEFINITIONS "EVOLVER_MCP_BUILD_PATH=\"$<TARGET_FILE:evolver-mcp>\"")
endif()
set_source_files_properties(verify_researchui.cpp PROPERTIES
  COMPILE_DEFINITIONS "EVOLVER_SOURCE_ROOT=\"${PROJECT_SOURCE_DIR}\"")

# D-238 Editor workspace (planning/ide/). Pure files go in both targets.
target_include_directories(evolver-gui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_sources(evolver-gui PRIVATE ide/felexer.cpp ide/fekeywords.cpp ide/documentstate.cpp ide/festylerpalette.cpp ide/festyler.cpp ide/feeditor.cpp ide/editorworkspace.cpp ideshell.cpp verify_ideeditor.cpp)
target_sources(evolver-gui-unit PRIVATE ide/felexer.cpp ide/fekeywords.cpp tests/test_fekeywords.cpp tests/test_felexer.cpp ide/documentstate.cpp tests/test_documentstate.cpp ide/festylerpalette.cpp tests/test_festyler.cpp)
target_sources(evolver-gui PRIVATE ide/mathtree.cpp)
target_sources(evolver-gui-unit PRIVATE ide/mathtree.cpp tests/test_mathtree.cpp)
target_sources(evolver-gui PRIVATE ide/mathspans.cpp)
target_sources(evolver-gui-unit PRIVATE ide/mathspans.cpp tests/test_mathspans.cpp)
target_sources(evolver-gui PRIVATE ide/mathlayout.cpp)
target_sources(evolver-gui-unit PRIVATE ide/mathlayout.cpp tests/test_mathlayout.cpp)
target_sources(evolver-gui PRIVATE ide/mathedit.cpp ide/mathfield.cpp)
target_sources(evolver-gui-unit PRIVATE ide/mathedit.cpp tests/test_mathedit.cpp)
target_sources(evolver-gui PRIVATE verify_idemath.cpp)
set_source_files_properties(tests/test_mathspans.cpp PROPERTIES
  COMPILE_DEFINITIONS "EVOLVER_SOURCE_ROOT=\"${PROJECT_SOURCE_DIR}\"")
set(EVOLVER_IDE_TEST_SOURCES tests/test_felexer.cpp tests/test_fekeywords.cpp tests/test_documentstate.cpp tests/test_feindex.cpp tests/test_fetopology.cpp tests/test_ideoutline.cpp tests/test_fecompletion.cpp tests/test_snippets.cpp tests/test_manualindex.cpp tests/test_fehover.cpp tests/test_idenavigation.cpp tests/test_gotobox.cpp tests/test_fesearch.cpp tests/test_ferename.cpp tests/test_felint.cpp tests/test_problemsmodel.cpp tests/test_feformat.cpp)
target_sources(evolver-gui PRIVATE ide/feindex.cpp)
target_sources(evolver-gui PRIVATE ide/previewmodel.cpp)
target_sources(evolver-gui-unit PRIVATE ide/previewmodel.cpp tests/test_previewmodel.cpp)
target_sources(evolver-gui-unit PRIVATE ide/feindex.cpp tests/test_feindex.cpp)
target_sources(evolver-gui PRIVATE ide/fetopology.cpp)
target_sources(evolver-gui-unit PRIVATE ide/fetopology.cpp tests/test_fetopology.cpp)
target_sources(evolver-gui PRIVATE ide/outlinemodel.cpp)
target_sources(evolver-gui-unit PRIVATE ide/outlinemodel.cpp tests/test_ideoutline.cpp)
target_sources(evolver-gui PRIVATE ide/outlinepanel.cpp ide/breadcrumbbar.cpp)
target_sources(evolver-gui PRIVATE ide/fecompletion.cpp)
target_sources(evolver-gui-unit PRIVATE ide/fecompletion.cpp tests/test_fecompletion.cpp)
target_sources(evolver-gui PRIVATE ide/snippets.cpp ide/fehover.cpp ide/completionpopup.cpp ide/structurehelp.cpp)
target_sources(evolver-gui-unit PRIVATE ide/snippets.cpp tests/test_snippets.cpp ide/fehover.cpp)
target_sources(evolver-gui PRIVATE ide/manualindex.cpp ide/hovercard.cpp ide/minimap.cpp verify_idewriting.cpp verify_idenavigation.cpp verify_idediagnostics.cpp verify_idesession.cpp verify_ide_preview.cpp)
target_sources(evolver-gui-unit PRIVATE ide/manualindex.cpp tests/test_manualindex.cpp tests/test_fehover.cpp)
target_sources(evolver-gui PRIVATE ide/idenavigation.cpp ide/referencespanel.cpp ide/peekview.cpp)
target_sources(evolver-gui-unit PRIVATE ide/idenavigation.cpp tests/test_idenavigation.cpp)
target_sources(evolver-gui PRIVATE ide/fegoto.cpp ide/gotobox.cpp)
target_sources(evolver-gui-unit PRIVATE ide/fegoto.cpp tests/test_gotobox.cpp)
target_sources(evolver-gui PRIVATE ide/fesearch.cpp ide/findbar.cpp ide/searchpanel.cpp)
target_sources(evolver-gui-unit PRIVATE ide/fesearch.cpp tests/test_fesearch.cpp)
target_sources(evolver-gui PRIVATE ide/ferename.cpp ide/renamepreview.cpp)
target_sources(evolver-gui-unit PRIVATE ide/ferename.cpp tests/test_ferename.cpp)
target_sources(evolver-gui PRIVATE ide/felint.cpp)
target_sources(evolver-gui-unit PRIVATE ide/felint.cpp tests/test_felint.cpp)
target_sources(evolver-gui PRIVATE ide/problemsmodel.cpp ide/problemspanel.cpp)
target_sources(evolver-gui-unit PRIVATE ide/problemsmodel.cpp tests/test_problemsmodel.cpp)
target_sources(evolver-gui PRIVATE ide/feformat.cpp)
target_sources(evolver-gui-unit PRIVATE ide/feformat.cpp tests/test_feformat.cpp)
target_sources(evolver-gui PRIVATE ide/runstate.cpp ide/programrunner.cpp)
# D-238 Task 34: the ide-port-* routes.
target_sources(evolver-gui PRIVATE verify_ideport.cpp verify_ideport_definitions.cpp verify_ideport_chrome.cpp verify_ideport_debugger.cpp verify_ideport_aliases.cpp verify_ideport_arrays.cpp verify_ideport_attributes.cpp verify_ideport_elementflags.cpp verify_ideport_elementops.cpp verify_ideport_elementvalues.cpp verify_ideport_evolutionsettings.cpp verify_ideport_filecommands.cpp verify_ideport_geometrycalls.cpp verify_ideport_legacyenergies.cpp verify_ideport_integrands.cpp verify_ideport_lexical.cpp verify_ideport_internals.cpp verify_ideport_macros.cpp verify_ideport_metricview.cpp verify_ideport_physicalsettings.cpp verify_ideport_output.cpp verify_ideport_quantities.cpp verify_ideport_quantitymethods.cpp verify_ideport_references.cpp verify_ideport_periodic.cpp verify_ideport_runtime.cpp verify_ideport_variables.cpp verify_ideport_targets.cpp verify_ideport_simplex.cpp verify_ideport_special.cpp verify_ideport_strings.cpp verify_ideport_torusdisplay.cpp verify_ideport_viewtransforms.cpp verify_ideport_tolerances.cpp verify_ideport_transformdefs.cpp verify_ideport_selectors.cpp)
target_sources(evolver-gui-unit PRIVATE ide/runstate.cpp tests/test_runstate.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_largefile.cpp)
set(EVOLVER_IDE_SNIPPETS ide/snippets/datafile.json ide/snippets/read.json)
qt_add_resources(evolver-gui ide-snippets PREFIX "/ide" BASE ide FILES ${EVOLVER_IDE_SNIPPETS})
qt_add_resources(evolver-gui-unit ide-snippets-unit PREFIX "/ide" BASE ide FILES ${EVOLVER_IDE_SNIPPETS})
set_source_files_properties(${EVOLVER_IDE_TEST_SOURCES} PROPERTIES
  COMPILE_DEFINITIONS "EVOLVER_SOURCE_ROOT=\"${PROJECT_SOURCE_DIR}\"")

# D-252 motion and polish: the shared motion vocabulary (pure logic on the unit target).
target_sources(evolver-gui PRIVATE motion.cpp)
target_sources(evolver-gui-unit PRIVATE motion.cpp tests/test_motion.cpp)
target_sources(evolver-gui PRIVATE appearancedialog.cpp)
target_sources(evolver-gui PRIVATE motionwidgets.cpp reshape.cpp)
# D-313: a model's entrance in the Evolve view.
target_sources(evolver-gui PRIVATE entrance.cpp viewportarrival.cpp curtain.cpp verify_entrance.cpp verify_pagemotion.cpp)
target_sources(evolver-gui-unit PRIVATE entrance.cpp tests/test_entrance.cpp tests/test_reshape.cpp)
target_sources(evolver-gui PRIVATE feedback.cpp shellfeedback.cpp)
target_sources(evolver-gui PRIVATE motionstyle.cpp verify_motion.cpp)

# D-259: the running pill's progress ring and run details.
target_sources(evolver-gui PRIVATE tutorial/runprogress.cpp)
target_sources(evolver-gui-unit PRIVATE tutorial/runprogress.cpp tests/test_runprogress.cpp)

# SE-FIT-EXPORT E1 (D-EXP-1): validated STL export core.
qt6_wrap_cpp(EVOLVER_EXPORT_MOC export/stlexportpanel.h)
target_sources(evolver-gui PRIVATE export/stlexport.cpp export/stlexportpanel.cpp export/verify_stlexport.cpp ${EVOLVER_EXPORT_MOC})
target_sources(evolver-gui PRIVATE export/stlpreview.cpp export/stlpreviewchip.cpp)
target_sources(evolver-gui-unit PRIVATE export/stlexport.cpp tests/test_stlexport.cpp)
target_sources(evolver-gui-unit PRIVATE export/stlpreview.cpp)
# SE-FIT-EXPORT E3 (D-EXP-7): saved-sequence ordering, gaps and playback.
target_sources(evolver-gui PRIVATE export/sequence.cpp)
target_sources(evolver-gui-unit PRIVATE export/sequence.cpp tests/test_sequence.cpp)
qt6_wrap_cpp(EVOLVER_SEQUENCE_MOC export/sequencepanel.h)
target_sources(evolver-gui PRIVATE export/sequencepanel.cpp export/verify_sequence.cpp ${EVOLVER_SEQUENCE_MOC})
# SE-FIT-EXPORT E4 (D-EXP-9): read-only viewer window.
target_sources(evolver-gui PRIVATE export/readonlyviewer.cpp export/verify_viewer.cpp)
# SE-FIT-EXPORT E5 (D-EXP-8): curvature, centroid and mass-center overlays.
target_sources(evolver-gui PRIVATE export/reviewoverlay.cpp export/previewoverlay.cpp)
target_sources(evolver-gui-unit PRIVATE export/reviewoverlay.cpp tests/test_reviewoverlay.cpp)

# SE-FIT D1 cylindrical tank family (Screen 09)
target_sources(evolver-gui PRIVATE fluid/tankfamily.cpp fluid/tankfamilypanel.cpp verify_tankfamily.cpp)
target_sources(evolver-gui-unit PRIVATE fluid/tankfamily.cpp tests/test_tankfamily.cpp)

# SE-FIT D2 planar cavity from an STL shell (Screen 10)
target_sources(evolver-gui PRIVATE cad/planarcavity.cpp cad/planarcavitypanel.cpp verify_planarcavity.cpp)
target_sources(evolver-gui-unit PRIVATE cad/planarcavity.cpp tests/test_planarcavity.cpp)

# SE-FIT D3 steady spin (Screen 11)
target_sources(evolver-gui PRIVATE fluid/spinpanel.cpp verify_spin.cpp)
target_sources(evolver-gui-unit PRIVATE tests/test_spin.cpp)
