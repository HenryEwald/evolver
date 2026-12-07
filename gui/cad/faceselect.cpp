#include "faceselect.h"
#include "recognise.h"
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

}
