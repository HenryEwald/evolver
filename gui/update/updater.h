#pragma once
// D-314: the updater's own process. It is the new version's program, run from
// the update folder (or the installed one, to put a version back):
//   --apply-update INSTALL    exchange the files of INSTALL by this release
//   --restore-previous INSTALL
//   --recover-update INSTALL  undo an exchange that was cut off; no window
//   --pack-update STAGE OUT [--cad CADSTAGE]
//                             write an update package (packaging/windows/stage.ps1)
// with --from V, --wait PID, --relaunch and, for tests, --window-at X,Y and
// --report FILE (one line with the outcome).

namespace Update {
// The exit code, or -1 when the arguments ask for something else. Call it
// before QApplication exists.
int runUpdater(int argc, char **argv, const char *version);
}
