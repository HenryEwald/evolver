// Name, handler, runner scheduling, fixture, initial workspace.
// Also read by planning/gui/validation/verification-routes.ps1.
{"mesh", verifyMesh, Parallel, Cube, Verify},
{"selection", verifySelection, Serial, Cube, Verify},
{"design-start", verifyDesignStart, Parallel, NoModel, Preference},
{"settings", verifySettings, Parallel, Cube, Verify},
{"model-history", verifyModelHistory, Parallel, Cube, Verify},
{"evolve-history", verifyEvolveHistory, Serial, Cube, Verify},
{"model-tree", verifyModelTree, Serial, Cube, Verify},
{"about", verifyAbout, Serial, Cube, Verify},
{"pointer", verifyPointer, Serial, Cube, Verify},
{"viewport-image", verifyViewportImage, Serial, Cube, Verify},
{"section", verifySection, Parallel, Cube, Verify},
{"stl-export", verifyStlExport, Parallel, Cube, Verify},
