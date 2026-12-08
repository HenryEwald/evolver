#include "occtread.h"
#include "../recognise.h"
#include "../../fluid/vecmath.h"
#include <BRepAdaptor_Surface.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <IGESControl_Reader.hxx>
#include <IGESData_GlobalSection.hxx>
#include <IGESData_IGESModel.hxx>
#include <Poly_Triangulation.hxx>
#include <STEPControl_Reader.hxx>
#include <ShapeFix_Shape.hxx>
#include <Standard_Failure.hxx>
#include <TColStd_SequenceOfAsciiString.hxx>
#include <TopExp.hxx>
#include <TopLoc_Location.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Pln.hxx>
#include <gp_Sphere.hxx>
#include <gp_Torus.hxx>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <cmath>

namespace Cad {
namespace {
using Fluid::SurfaceType;
using Fluid::Vec3;
constexpr double Mm = 1e-3;   // OCCT works in millimetres here

Vec3 vec(const gp_XYZ &p, double scale = 1) { return {p.X() * scale, p.Y() * scale, p.Z() * scale}; }

// The exact surface of a face in SI, or Freeform.
Fluid::Surface exactSurface(const TopoDS_Face &face)
{
    Fluid::Surface s;
    s.type = SurfaceType::Freeform;
    BRepAdaptor_Surface a(face, false);
    switch (a.GetType()) {
    case GeomAbs_Plane: {
        const gp_Pln p = a.Plane();
        // The face's outward normal: XDir x YDir, turned with a reversed face.
        gp_XYZ n = p.Position().XDirection().XYZ().Crossed(p.Position().YDirection().XYZ());
        if (face.Orientation() == TopAbs_REVERSED)
            n.Reverse();
        s.type = SurfaceType::Plane;
        s.point = vec(p.Location().XYZ(), Mm);
        s.axis = Fluid::unit(vec(n));
        break;
    }
    case GeomAbs_Cylinder: {
        const gp_Cylinder c = a.Cylinder();
        s.type = SurfaceType::Cylinder;
        s.point = vec(c.Location().XYZ(), Mm);
        s.axis = Fluid::unit(vec(c.Axis().Direction().XYZ()));
        s.radius = c.Radius() * Mm;
        break;
    }
    case GeomAbs_Cone: {
        // OCCT: radius RefRadius at Location, growing by tan(SemiAngle) along
        // the axis. Surface: rho = k (s - s0) with s from point along axis.
        const gp_Cone c = a.Cone();
        const double k = std::tan(c.SemiAngle());
        if (!(std::fabs(k) > 1e-12))
            break;
        s.type = SurfaceType::Cone;
        s.point = vec(c.Location().XYZ(), Mm);
        s.axis = Fluid::unit(vec(c.Axis().Direction().XYZ()));
        s.k = k;
        s.s0 = -c.RefRadius() * Mm / k;
        break;
    }
    case GeomAbs_Sphere: {
        const gp_Sphere c = a.Sphere();
        s.type = SurfaceType::Sphere;
        s.point = vec(c.Location().XYZ(), Mm);
        s.axis = Fluid::unit(vec(c.Position().Direction().XYZ()));
        s.radius = c.Radius() * Mm;
        break;
    }
    case GeomAbs_Torus: {
        const gp_Torus c = a.Torus();
        s.type = SurfaceType::Torus;
        s.point = vec(c.Location().XYZ(), Mm);
        s.axis = Fluid::unit(vec(c.Axis().Direction().XYZ()));
        s.radius = c.MajorRadius() * Mm;
        s.minor = c.MinorRadius() * Mm;
        break;
    }
    default: break;
    }
    return s;
}

QString stepUnits(STEPControl_Reader &reader)
{
    TColStd_SequenceOfAsciiString lengths, angles, solids;
    reader.FileUnits(lengths, angles, solids);
    const QString name = lengths.IsEmpty() ? QString() : QString::fromLatin1(lengths.First().ToCString()).toUpper();
    if (name.contains("MILLI") || name == "MM")
        return "mm";
    if (name.contains("CENTI") || name == "CM")
        return "cm";
    if (name.contains("MICRO") || name == "UM")
        return "um";
    if (name.contains("INCH") || name == "IN")
        return "in";
    if (name.contains("FOOT") || name.contains("FEET") || name == "FT")
        return "ft";
    if (name.contains("METRE") || name.contains("METER") || name == "M")
        return "m";
    return "mm";
}

QString igesUnits(IGESControl_Reader &reader)
{
    const Handle(IGESData_IGESModel) model = reader.IGESModel();
    if (model.IsNull())
        return "mm";
    switch (model->GlobalSection().UnitFlag()) {
    case 1: return "in";
    case 4: return "ft";
    case 6: return "m";
    case 9: return "um";
    case 10: return "cm";
    default: return "mm";
    }
}
}

std::optional<RefData> shapeToRefData(const TopoDS_Shape &input, double accuracyMm, bool heal, QString *why)
{
    TopoDS_Shape shape = input;
    if (heal) {
        Handle(ShapeFix_Shape) fix = new ShapeFix_Shape(shape);
        fix->Perform();
        shape = fix->Shape();
    }
    TopTools_IndexedMapOfShape faces;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    if (faces.IsEmpty()) {
        if (why)
            *why = "no faces";
        return std::nullopt;
    }
    BRepMesh_IncrementalMesh mesher(shape, accuracyMm > 0 ? accuracyMm : 0.05, false, 0.5, false);
    RefData d;
    QVector<Fluid::Surface> exact(faces.Extent());
    for (int f = 1; f <= faces.Extent(); ++f) {
        const TopoDS_Face face = TopoDS::Face(faces(f));
        exact[f - 1] = exactSurface(face);
        TopLoc_Location loc;
        const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
        if (tri.IsNull())
            continue;
        const int base = d.mesh.v.size();
        const gp_Trsf place = loc.Transformation();
        for (int i = 1; i <= tri->NbNodes(); ++i)
            d.mesh.v << vec(tri->Node(i).Transformed(place).XYZ(), Mm);
        const bool reversed = face.Orientation() == TopAbs_REVERSED;
        for (int i = 1; i <= tri->NbTriangles(); ++i) {
            int a = 0, b = 0, c = 0;
            tri->Triangle(i).Get(a, b, c);
            if (reversed)
                std::swap(b, c);
            d.mesh.t.append({base + a - 1, base + b - 1, base + c - 1});
            d.mesh.faceOf << f - 1;
        }
    }
    if (d.mesh.t.isEmpty()) {
        if (why)
            *why = "the faces could not be meshed";
        return std::nullopt;
    }
    // Weld the faces' separate node sets at a millionth of the box diagonal.
    const MeshReport before = inspect(d.mesh);
    const double diagonal = Fluid::norm(before.boxMax - before.boxMin);
    d.report = heal ? Cad::heal(d.mesh, 1e-6 * diagonal, false) : Cad::heal(d.mesh, 1e-9 * diagonal, false);
    // B-rep faces are the regions; their exact surfaces replace the fits.
    d.faces = recognise(d.mesh, {});
    for (auto &face : d.faces) {
        if (face.triangles.isEmpty())
            continue;
        const int brep = d.mesh.faceOf.value(face.triangles.first(), -1);
        if (brep < 0 || brep >= exact.size())
            continue;
        face.surface = exact[brep];
        face.freeform = face.surface.type == SurfaceType::Freeform;
        face.exact = !face.freeform;
        if (face.exact)
            face.residual = 0;
        face.fingerprint = fingerprint(face);
    }
    return d;
}

int importCadFile(const QString &in, const QString &out, double accuracyMm, bool heal, QString *message)
{
    const auto fail = [&](int code, const QString &text) {
        if (message)
            *message = text;
        return code;
    };
    try {
        const QString suffix = QFileInfo(in).suffix().toLower();
        const QByteArray path = QFile::encodeName(in);
        TopoDS_Shape shape;
        QString units, format;
        if (suffix == "step" || suffix == "stp") {
            STEPControl_Reader reader;
            if (reader.ReadFile(path.constData()) != IFSelect_RetDone)
                return fail(ExitUnreadable, "not a readable STEP file: " + in);
            if (reader.TransferRoots() == 0)
                return fail(ExitNoShape, "the STEP file has no transferable shapes");
            shape = reader.OneShape();
            units = stepUnits(reader);
            format = "step";
        } else if (suffix == "iges" || suffix == "igs") {
            IGESControl_Reader reader;
            if (reader.ReadFile(path.constData()) != IFSelect_RetDone)
                return fail(ExitUnreadable, "not a readable IGES file: " + in);
            if (reader.TransferRoots() == 0)
                return fail(ExitNoShape, "the IGES file has no transferable shapes");
            shape = reader.OneShape();
            units = igesUnits(reader);
            format = "iges";
        } else {
            return fail(ExitUnreadable, "not a STEP or IGES file name: " + in);
        }
        if (shape.IsNull())
            return fail(ExitNoShape, "the file has no solids or shells");
        QString why;
        auto data = shapeToRefData(shape, accuracyMm, heal, &why);
        if (!data)
            return fail(ExitNoShape, "the file has no solids or shells: " + why);
        data->units = units;
        data->format = format;
        QFile file(in);
        if (!file.open(QIODevice::ReadOnly))
            return fail(ExitUnreadable, "cannot open " + in);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        hash.addData(&file);
        data->sha256 = QString::fromLatin1(hash.result().toHex());
        if (!writeCache(out, *data, &why))
            return fail(ExitInternal, "cannot write " + out + ": " + why);
        return ExitOk;
    } catch (const Standard_Failure &e) {
        return fail(ExitInternal, QString("OpenCASCADE: ") + e.GetMessageString());
    } catch (const std::exception &e) {
        return fail(ExitInternal, e.what());
    }
}
}
