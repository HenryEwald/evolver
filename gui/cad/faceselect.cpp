#include "faceselect.h"
#include "recognise.h"
#include "fit.h"
#include "section.h"
#include "../fluid/vecmath.h"
#include <cmath>
#include <algorithm>

namespace Cad {
QColor faceTypeColour(Fluid::SurfaceType type, bool freeform)
{
    if (freeform)
        return QColor("#D55E00");
    switch (type) {
    case Fluid::SurfaceType::Plane: return QColor("#E69F00");
    case Fluid::SurfaceType::Cylinder: return QColor("#0072B2");
    case Fluid::SurfaceType::Torus: return QColor("#56B4E9");
    case Fluid::SurfaceType::Sphere: return QColor("#CC79A7");
    case Fluid::SurfaceType::Cone: return QColor("#009E73");
    default: return QColor("#D55E00");
    }
}

QSet<int> helperSelection(const RefData &data, const QSet<int> &selection, Helper helper)
{
    const RecogniseOptions defaults;
    QSet<int> out;
    if (helper == Helper::WettedSide) {
        for (int f : wettedSide(data.mesh, data.faces))
            out.insert(f);
        return out;
    }
    for (int face : selection) {
        if (face < 0 || face >= data.faces.size())
            continue;
        out.insert(face);
        const double tolerance = std::max(defaults.tolerance, 4 * data.faces[face].residual);
        const auto more = helper == Helper::SameType ? sameType(data.faces, face, tolerance)
                        : helper == Helper::Coplanar ? coplanar(data.faces, face, tolerance)
                                                     : tangentChain(data.mesh, data.faces, face, defaults.angleDegrees);
        for (int f : more)
            out.insert(f);
    }
    return out;
}

QVector<int> triangleFaces(const RefData &data)
{
    QVector<int> out(data.mesh.t.size(), -1);
    for (int f = 0; f < data.faces.size(); ++f)
        for (int t : data.faces[f].triangles)
            if (t >= 0 && t < out.size())
                out[t] = f;
    return out;
}


QVector<Fluid::SourceFace> sourceFaces(const RefData &data, const Placement &place, const QVector<int> &faces)
{
    QVector<Fluid::SourceFace> out;
    const QVector<int> facing = facingCavity(data.mesh, data.faces);
    const Fluid::Vec3 zero = Cad::place(place, {});
    const auto direction = [&](const Fluid::Vec3 &d) { return Fluid::unit(Cad::place(place, d) - zero); };
    for (int index : faces) {
        if (index < 0 || index >= data.faces.size())
            continue;
        const auto &r = data.faces[index];
        Fluid::SourceFace s;
        s.index = index;
        s.key = QString::fromUtf8(r.fingerprint);
        s.freeform = r.freeform || r.surface.type == Fluid::SurfaceType::Freeform;
        s.fluidAlongNormal = facing.contains(r.index);
        auto &surface = s.face.surface;
        surface = r.surface;
        surface.point = Cad::place(place, r.surface.point);
        surface.axis = direction(r.surface.axis);
        surface.radius = r.surface.radius * place.scale;
        surface.minor = r.surface.minor * place.scale;
        surface.s0 = r.surface.s0 * place.scale;
        for (const auto &l : r.loops) {
            Fluid::Loop loop = l;
            for (auto &p : loop.points)
                p = Cad::place(place, p);
            s.face.loops << loop;
        }
        Fluid::Vec3 c;
        int n = 0;
        for (int t : r.triangles)
            if (t >= 0 && t < data.mesh.t.size())
                for (int k : data.mesh.t[t]) {
                    c = c + data.mesh.v[k];
                    ++n;
                }
        s.sample = Cad::place(place, n ? c * (1.0 / n) : Fluid::Vec3{});
        out << s;
    }
    return out;
}

QVector<QVector<QPointF>> referenceSection(const RefData &data, const Placement &place, const Fluid::PlaneFrame &frame)
{
    TriMesh mesh = data.mesh;
    for (auto &p : mesh.v)
        p = Cad::place(place, p);
    QVector<int> all;
    for (int i = 0; i < data.faces.size(); ++i)
        all << i;
    QVector<RefFace> faces = data.faces;
    const auto placed = sourceFaces(data, place, all);
    for (int i = 0; i < placed.size() && i < faces.size(); ++i)
        faces[i].surface = placed[i].face.surface;
    // Weld at a millionth of the placed box diagonal.
    const Fluid::Vec3 lo = Cad::place(place, data.report.boxMin), hi = Cad::place(place, data.report.boxMax);
    // Only exact (B-rep) faces snap: a mesh fit can be ambiguous on thin walls (FIX-002).
    return toPlane(sectionMesh(mesh, faces, frame, 1e-6 * Fluid::norm(hi - lo), false), frame);
}

std::optional<RefFace> fitFaceAs(const RefData &data, int face, Fluid::SurfaceType type, QString *why)
{
    const auto refuse = [&](const QString &text) -> std::optional<RefFace> { if (why) *why = text; return std::nullopt; };
    if (face < 0 || face >= data.faces.size())
        return refuse("Select one face to fit.");
    // Vertices of the face with area-weighted normals.
    QHash<int, Fluid::Vec3> normals;
    for (int t : data.faces[face].triangles) {
        if (t < 0 || t >= data.mesh.t.size())
            continue;
        const auto &tri = data.mesh.t[t];
        const Fluid::Vec3 n = Fluid::cross(data.mesh.v[tri[1]] - data.mesh.v[tri[0]], data.mesh.v[tri[2]] - data.mesh.v[tri[0]]);
        for (int k : tri)
            normals[k] = normals.value(k) + n;
    }
    QVector<Fluid::Vec3> p, n;
    for (auto it = normals.cbegin(); it != normals.cend(); ++it) {
        p << data.mesh.v[it.key()];
        n << (Fluid::norm(it.value()) > 0 ? Fluid::unit(it.value()) : Fluid::Vec3{0, 0, 1});
    }
    if (p.size() < 4)
        return refuse("The face has too few vertices to fit.");
    FitResult fit;
    switch (type) {
    case Fluid::SurfaceType::Plane: fit = fitPlane(p); break;
    case Fluid::SurfaceType::Cylinder: fit = fitCylinder(p, n); break;
    case Fluid::SurfaceType::Sphere: fit = fitSphere(p); break;
    case Fluid::SurfaceType::Cone: fit = fitCone(p, n); break;
    case Fluid::SurfaceType::Torus: fit = fitTorus(p, n); break;
    default: return refuse("Choose a plane, cylinder, sphere, cone or torus.");
    }
    if (!fit.ok || fit.surface.type != type)
        return refuse("The face does not fit that surface.");
    RefFace out = data.faces[face];
    out.surface = fit.surface;
    out.residual = fit.maxError;
    out.freeform = false;
    out.exact = false;
    out.fingerprint = fingerprint(out);
    return out;
}
}
