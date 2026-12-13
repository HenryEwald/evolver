// Name, handler, runner scheduling, fixture, initial workspace.
// Also read by planning/gui/validation/verification-routes.ps1.
{"mesh", verifyMesh, Parallel, Cube, Verify},
{"selection", verifySelection, Serial, Cube, Verify},
{"design-start", verifyDesignStart, Parallel, NoModel, Preference},
{"settings", verifySettings, Parallel, Cube, Verify},
