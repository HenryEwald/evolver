#pragma once
// D-259 Task 12: STEP and IGES to the reference cache (plan 4.4). Reads with
// STEPControl_Reader or IGESControl_Reader, heals with ShapeFix_Shape,
// meshes each face with BRepMesh_IncrementalMesh (TriMesh::faceOf is the
// face), maps planes, cylinders, cones, spheres and tori to exact RefFaces
// (residual 0) and marks other surfaces freeform. Loops are the face
// boundaries of the welded mesh, so they sample the face wires.
#include "../refcache.h"
#include <TopoDS_Shape.hxx>
namespace Cad {
enum HelperExit { ExitOk = 0, ExitUsage = 1, ExitUnreadable = 2, ExitNoShape = 3, ExitInternal = 4 };
// The part in SI from an OCCT shape in millimetres; accuracy is the chord
// tolerance in mm. units and format are recorded as given.
std::optional<RefData> shapeToRefData(const TopoDS_Shape &, double accuracyMm, bool heal, QString *why);
// The whole helper run; returns the exit code and sets message on failure.
int importCadFile(const QString &in, const QString &out, double accuracyMm, bool heal, QString *message);
}
