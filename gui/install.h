#pragma once
#include <QString>

// Phase 23: the packaged layout. An installed GUI finds the engine, the
// sample datafiles and the HTML manual next to its own executable, so it
// never depends on a developer shell's EVOLVERPATH. In a build tree none of
// these directories sit beside the executable and every function below
// leaves the existing behavior unchanged.
namespace Install {

// The install root (the GUI executable's directory) when it holds the
// packaged engine, fe/ and doc/; empty otherwise.
QString root();
// <root>/fe and <root>/doc of a packaged GUI; empty otherwise.
QString samplesDirectory();
QString documentationDirectory();
// The repository's doc/ for a development build (bin/ or a build tree's
// gui/bin), found by walking up from the executable; empty otherwise.
QString sourceDocumentationDirectory();
// The engine search path: the working directory's fe and doc (as before),
// then the packaged fe and doc when they are different directories.
QString evolverPath(const QString &workingDirectory);
// The engine working directory when the command line names none. A packaged
// GUI started in its install directory or in a directory it cannot write
// uses <Documents>/Surface Evolver, created on demand; otherwise `current`.
QString defaultWorkingDirectory(const QString &current);
// Where Open model starts: `current`, except that a packaged GUI whose
// current directory holds no datafile starts in the sample directory.
QString openDirectory(const QString &current);

}
