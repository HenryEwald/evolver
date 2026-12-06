#pragma once
// D-259 (CAD import): built-in readers for STL (ASCII and binary), OBJ and
// PLY (ASCII, binary little and big endian). Untrusted input: explicit size
// and triangle limits, no recursion, a cancel poll, and errors that name the
// line (text) or the byte offset (binary). Coordinates stay in file units.
#include "trimesh.h"
#include <QIODevice>
#include <optional>
namespace Cad {
std::optional<TriMesh> readStl(QIODevice &, const ReadLimits &, QString *error);   // ASCII and binary
std::optional<TriMesh> readObj(QIODevice &, const ReadLimits &, QString *error);
std::optional<TriMesh> readPly(QIODevice &, const ReadLimits &, QString *error);   // ascii, binary LE/BE
// By extension (.stl, .obj, .ply); format receives "stl", "obj" or "ply".
std::optional<TriMesh> readMesh(const QString &path, const ReadLimits &, QString *format, QString *error);
// The extensions readMesh accepts, lower case without the dot.
QStringList meshFormats();
}
