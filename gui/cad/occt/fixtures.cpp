// D-259 Task 12: --make-fixtures writes the STEP and IGES test parts from
// OCCT primitives, with fixed header dates so the bytes repeat.
#include "fixtures.h"
#include <APIHeaderSection_MakeHeader.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <IGESControl_Controller.hxx>
#include <IGESControl_Writer.hxx>
#include <IGESData_GlobalSection.hxx>
#include <IGESData_IGESModel.hxx>
#include <Interface_Static.hxx>
#include <STEPControl_Writer.hxx>
#include <StepData_StepModel.hxx>
#include <TCollection_HAsciiString.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax2.hxx>
#include <QDir>
#include <QFile>
#include <cmath>

namespace Cad {
namespace {
Handle(TCollection_HAsciiString) text(const char *s) { return new TCollection_HAsciiString(s); }

// The revolved vessel of plan 6 (G-CAD3), as scripts/cad/make-mesh-fixtures.py
// builds it: flat lid at z = 160, R 60 shell from z = 0, R 12 knuckle and R 120
// dish, axis +z, in millimetres.
TopoDS_Shape vessel()
{
    const double R = 60, rk = 12, Rd = 120, H = 160;
    const double zc = std::sqrt((Rd - rk) * (Rd - rk) - (R - rk) * (R - rk));
    const double dx = (R - rk) / (Rd - rk), dz = -zc / (Rd - rk);
    const double phi = std::atan2(dz, dx);                     // knuckle angle at the tangent point
    const gp_Pnt pole(0, 0, zc - Rd), tangent(R - rk + rk * dx, 0, rk * dz), shellFoot(R, 0, 0), rim(R, 0, H), top(0, 0, H);
    const double theta = std::atan2(tangent.X(), zc - tangent.Z());   // dish angle from -z at the tangent point
    const gp_Pnt dishMid(Rd * std::sin(theta / 2), 0, zc - Rd * std::cos(theta / 2));
    const gp_Pnt knuckleMid(R - rk + rk * std::cos(phi / 2), 0, rk * std::sin(phi / 2));
    BRepBuilderAPI_MakeWire wire;
    wire.Add(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(pole, dishMid, tangent).Value()));
    wire.Add(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(tangent, knuckleMid, shellFoot).Value()));
    wire.Add(BRepBuilderAPI_MakeEdge(shellFoot, rim));
    wire.Add(BRepBuilderAPI_MakeEdge(rim, top));
    wire.Add(BRepBuilderAPI_MakeEdge(top, pole));
    const TopoDS_Face profile = BRepBuilderAPI_MakeFace(wire.Wire(), true);
    return BRepPrimAPI_MakeRevol(profile, gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 2 * M_PI).Shape();
}

TopoDS_Shape plateWithHole()
{
    // 100 x 60 x 5 plate with a R 10 hole through its centre.
    const TopoDS_Shape plate = BRepPrimAPI_MakeBox(gp_Pnt(-50, -30, 0), gp_Pnt(50, 30, 5)).Shape();
    const TopoDS_Shape hole = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, -1), gp_Dir(0, 0, 1)), 10, 7).Shape();
    return BRepAlgoAPI_Cut(plate, hole).Shape();
}

bool writeStep(const TopoDS_Shape &shape, const QString &path, const char *name)
{
    Interface_Static::SetCVal("write.step.unit", "MM");
    STEPControl_Writer writer;
    if (writer.Transfer(shape, STEPControl_AsIs) != IFSelect_RetDone)
        return false;
    APIHeaderSection_MakeHeader header(writer.Model());
    header.SetName(text(name));
    header.SetTimeStamp(text("2026-12-06T00:00:00"));
    header.SetAuthorValue(1, text("evolver-cadimport"));
    header.SetOrganizationValue(1, text("Surface Evolver"));
    header.SetOriginatingSystem(text("evolver-cadimport --make-fixtures"));
    header.SetAuthorisation(text("D-259"));
    return writer.Write(QFile::encodeName(path).constData()) == IFSelect_RetDone;
}

bool writeIges(const TopoDS_Shape &shape, const QString &path)
{
    IGESControl_Controller::Init();
    IGESControl_Writer writer("MM", 1);   // B-rep mode
    if (!writer.AddShape(shape))
        return false;
    writer.ComputeModel();
    IGESData_GlobalSection g = writer.Model()->GlobalSection();
    g.SetDate(text("20261206.000000"));
    g.SetLastChangeDate();
    g.SetAuthorName(text("evolver-cadimport"));
    g.SetCompanyName(text("Surface Evolver"));
    g.SetSendName(text("vessel"));
    g.SetFileName(text("vessel.igs"));
    writer.Model()->SetGlobalSection(g);
    return writer.Write(QFile::encodeName(path).constData());
}
}

bool makeCup(const QString &path, const double base[3], const double axis[3], double inner, double outer, double height, double floor)
{
    const gp_Dir a(axis[0], axis[1], axis[2]);
    const gp_Pnt p(base[0], base[1], base[2]);
    const TopoDS_Shape body = BRepPrimAPI_MakeCylinder(gp_Ax2(p, a), outer, height).Shape();
    const gp_Pnt f = p.Translated(gp_Vec(a) * floor);
    const TopoDS_Shape bore = BRepPrimAPI_MakeCylinder(gp_Ax2(f, a), inner, height - floor + 1).Shape();
    return writeStep(BRepAlgoAPI_Cut(body, bore).Shape(), path, "cup");
}

bool makeFixtures(const QString &directory, QString *why)
{
    const QDir dir(directory);
    if (!dir.exists() && !QDir().mkpath(directory)) {
        if (why)
            *why = "cannot create " + directory;
        return false;
    }
    const TopoDS_Shape v = vessel();
    const struct {
        const char *file;
        bool ok;
    } written[] = {
        {"vessel.step", writeStep(v, dir.filePath("vessel.step"), "vessel")},
        {"vessel.igs", writeIges(v, dir.filePath("vessel.igs"))},
        {"cylinder.step", writeStep(BRepPrimAPI_MakeCylinder(60, 186).Shape(), dir.filePath("cylinder.step"), "cylinder")},
        {"plate-with-hole.step", writeStep(plateWithHole(), dir.filePath("plate-with-hole.step"), "plate-with-hole")},
    };
    for (const auto &w : written)
        if (!w.ok) {
            if (why)
                *why = QString("cannot write ") + w.file;
            return false;
        }
    return true;
}
}
