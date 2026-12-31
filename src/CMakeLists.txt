find_package (Threads)
find_package (Metis)

option(EVOLVER_HEADLESS "Build without the GLUT screen graphics backend" OFF)

if (NOT EVOLVER_HEADLESS)
  find_package (OpenGL REQUIRED)
  find_package (GLUT REQUIRED)
  set (screenGraphicsSource glutgraph.c)
else ()
  set (screenGraphicsSource nulgraph.c)
  add_definitions(-DEVOLVER_HEADLESS)
endif ()

if (NOT WIN32 OR CYGWIN)
  set (allocaSource alloca.c)
endif ()

# Keep a*b+c as two rounded operations on every target processor.  Take square
# roots with the processor instruction: sqrt() of the MinGW library rounds
# twice, so the same formula gave other digits in one file than in another.
if (CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  set (CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -ffp-contract=off -fno-math-errno")
endif ()

# Link-time optimization, in Release builds with GCC only.
option(EVOLVER_LTO "Use link-time optimization in GCC Release builds" ON)
set (ltoLaunch)
if (EVOLVER_LTO AND CMAKE_C_COMPILER_ID STREQUAL "GNU")
  set (ltoFlag -flto)
  if (CMAKE_GENERATOR MATCHES "Makefiles")
    # GCC runs the parallel part of the link through make, which Windows kits
    # call mingw32-make. A serial link takes six times as long.
    set (ltoFlag -flto=8)
    set (ltoLaunch "\"${CMAKE_COMMAND}\" -E env \"MAKE=${CMAKE_MAKE_PROGRAM}\"")
  endif ()
  # CMake passes the compile flags to the link step too.
  set (CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE} ${ltoFlag}")
endif ()

set (targetName evolver)

include_directories (
  ${CMAKE_CURRENT_SOURCE_DIR}
)

if (NOT EVOLVER_HEADLESS)
  include_directories (
    ${GLUT_INCLUDE_DIR}
    ${OPENGL_INCLUDE_DIR}
  )
endif ()

if (APPLE)
  add_definitions(-DLINUX -DPTHREADS -DOOGL -DMAC_OS_X)
endif (APPLE)

if (CYGWIN)
  add_definitions(-DLINUX -DOOGL -DPTHREADS)
endif(CYGWIN)

if (UNIX AND NOT CYGWIN)
  add_definitions(-DLINUX -DOOGL -DPTHREADS)
endif ()

if (WIN32 AND NOT CYGWIN)
  add_definitions(-DWIN32 -DWINTHREADS)
endif ()

add_executable (evolver
  alice.c
  ${allocaSource}
  bk.c
  boundary.c
  calcforc.c
  check.c
  cnstrnt.c
  command.c
  curtest.c
  diffuse.c
  display.c
  dodecGroup.c
  dump.c
  eval_all.c
  eval_sec.c
  evalfast.c
  evalmore.c
  evaltree.c
  exprint.c
  filgraph.c
  filml.c
  filmq.c
  fixvol.c
  gauss.c
  geomgraph.c
  ${screenGraphicsSource}
  grapher.c
  graphgen.c
  help.c
  hessian.c
  hessian2.c
  hessian3.c
  hidim.c
  iterate.c
  khyp.c
  klein.c
  knot1.c
  knot2.c
  knot3.c
  kusner.c
  lagrange.c
  lexinit.c
  lexinit2.c
  lexyy.c
  machine.c
  matrix.c
  meanint.c
  meshcache.c
  method1.c
  method2.c
  method3.c
  method4.c
  method5.c
  metis.c
  metric.c
  mindeg.c
  model.c
  modify.c
  mvgraph.c
  odrv.c
  painter.c
  perfstat.c
  pixgraph.c
  popfilm.c
  psgraph.c
  quantblk.c
  reuse.c
  quantity.c
  query.c
  quotient.c
  readline.c
  registry.c
  runs.c
  sdrv.c
  simequi2.c
  simplex.c
  skeleton.c
  softimag.c
  solve.c
  sqcurve.c
  sqcurve2.c
  sqcurve3.c
  storage.c
  stringl.c
  stringq.c
  symtable.c
  teix.c
  thpool.c
  dumptext.c
  tmain.c
  tordup.c
  torus.c
  torvol.c
  trirevis.c
  userfunc.c
  userio.c
  utility.c
  variable.c
  veravg.c
  verpopst.c
  wulff.c
  yexparse.c
  ytab.c
  zoom.c
)

if (ltoFlag)
  # The checks that take --objects link these files without LTO.
  target_compile_options(evolver PRIVATE $<$<CONFIG:Release>:-ffat-lto-objects>)
  set_target_properties(evolver PROPERTIES RULE_LAUNCH_LINK "${ltoLaunch}")
endif ()

if (METIS_FOUND)
  add_definitions(-DMETIS)
  include_directories(${METIS_INCLUDE_DIR})
endif (METIS_FOUND)

target_link_libraries (evolver
  ${CMAKE_THREAD_LIBS_INIT}
  ${METIS_LIBRARIES}
)

if (NOT EVOLVER_HEADLESS)
  target_link_libraries (evolver
    ${GLUT_LIBRARIES}
    ${OPENGL_LIBRARIES}
  )
endif ()

if (UNIX)
  target_link_libraries (evolver m)
endif ()

# 2.70 tmain.c enumerates processes (EnumProcesses, GetModuleBaseNameA).
if (WIN32 AND NOT CYGWIN)
  target_link_libraries (evolver psapi)
endif ()

# Reuse the exact C source inventory in a separate headless process target.
option(EVOLVER_BUILD_ENGINE "Build the real protocol engine" OFF)
if (EVOLVER_BUILD_ENGINE)
  get_target_property(engineSources evolver SOURCES)
  list(REMOVE_ITEM engineSources ${screenGraphicsSource})
  add_executable(evolver-engine ${engineSources} nulgraph.c bridge.c geomsnap.c constraintvis.c
    ../gui/protocol/protocol.c ../gui/protocol/vendor/cJSON.c)
  target_compile_definitions(evolver-engine PRIVATE EVOLVER_BRIDGE EVOLVER_HEADLESS
    CJSON_NESTING_LIMIT=16)
  target_link_libraries(evolver-engine ${CMAKE_THREAD_LIBS_INIT} ${METIS_LIBRARIES})
  if (ltoFlag)
    set_target_properties(evolver-engine PROPERTIES RULE_LAUNCH_LINK "${ltoLaunch}")
  endif ()
  if (WIN32 AND NOT CYGWIN)
    target_link_libraries(evolver-engine ws2_32 shell32 psapi)
  elseif (UNIX)
    target_link_libraries(evolver-engine m)
  endif ()
endif ()
