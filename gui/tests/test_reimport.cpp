// D-259 Task 28: re-import review (cad/reimport.h) on the vessel fixture.
#include "unit.h"
#include "cad/faceselect.h"
#include "cad/meshreaders.h"
#include "cad/recognise.h"
#include "cad/reimport.h"
#include "fluid/faceconvert.h"
#include "fluid/vecmath.h"
#include "authoring/testauthorids.h"
#include <cmath>

using namespace Fluid;
using namespace Cad;

namespace {
// The vessel in SI; widened scales x and y (the cylinder's radius).
std::optional<RefData> vessel(double widened = 1)
{
    QString format, error;
    auto m = readMesh(":/cad/vessel-binary.stl", {}, &format, &error);
    if (!m)
        return std::nullopt;
    heal(*m, 1e-6, true);
    for (auto &p : m->v)
        p = Vec3{p.x * widened, p.y * widened, p.z} * 1e-3;
    RefData d;
    d.mesh = *m;
    d.faces = recognise(d.mesh, {});
    d.units = "mm";
    d.sha256 = widened == 1 ? "old" : "new";
    return d;
}
int find(const RefData &d, SurfaceType t)
{
    for (const auto &f : d.faces)
        if (f.surface.type == t)
            return f.index;
    return -1;
}
const LinkedValue *row(const ReimportReview &r, const QString &key)
{
    for (const auto &v : r.values)
        if (v.key == key)
            return &v;
    return nullptr;
}
}

UNIT_SUITE(reimportReview)
{
    Authoring::ScopedTestAuthorIds ids;
    const auto before = vessel(), after = vessel(1.02);
    u.check(before && after && before->faces.size() == after->faces.size(), "both vessels recognise");
    if (!before || !after)
        return;
    const int cylinder = find(*before, SurfaceType::Cylinder);
    u.check(cylinder >= 0 && matchFace(*before, cylinder, *before) == cylinder, "an unchanged face matches itself");
    const int moved = matchFace(*before, cylinder, *after);
    u.check(moved >= 0 && after->faces[moved].surface.type == SurfaceType::Cylinder, "the widened cylinder is matched");

    auto d = FluidDesign::empty();
    d.units = Units{};   // millimetres
    ReferenceBody r;
    r.id = "ref-1";
    r.name = "vessel.stl";
    r.source.path = "vessel.stl";
    r.source.sha256 = "old";
    r.cache = "ref-1.evref";
    d.references = {r};
    QString why;
    const auto converted = convertFaces(d, r.id, sourceFaces(*before, Placement{}, {cylinder}), ConvertTarget::Wall, "Shell", "", &why);
    u.check(converted && converted->features.size() == 1, "the cylinder converts to a Patch wall: " + why);
    if (!converted)
        return;
    d = *converted;
    const Feature &patch = d.features[0];

    const auto none = reviewReimport(d, r, *before, *before);
    u.check(none.linked == 1 && none.differences == 0 && none.notes.isEmpty(), "the same file shows no differences");

    const auto review = reviewReimport(d, r, *before, *after);
    const auto *radius = row(review, "radius");
    const double was = patch.dims.value("radius").toDouble();
    u.check(radius && radius->changed && !radius->kept && std::fabs(radius->file.toDouble() - 1.02 * was) < 1e-6 * was,
            "radius changes by 2 % and was not edited: " + (radius ? radius->now + " -> " + radius->file : QString("none")));
    const auto *outline = row(review, "outline");
    u.check(outline && outline->changed && outline->file.contains("moved"), "the outline moved: " + (outline ? outline->file : QString()));
    u.check(review.differences >= 2, QString("%1 differences").arg(review.differences));

    // Accept everything: the values, the link and the source move to the file.
    QVector<bool> all(review.values.size(), true);
    const auto applied = applyReimport(d, r.id, review, all, "new", "ref-1-new.evref");
    const Feature *a = applied.feature(patch.id);
    u.check(a && radius && a->dims.value("radius") == radius->file && a->link.face == QString::number(moved)
                && a->link.key == QString::fromUtf8(after->faces[moved].fingerprint),
            "accepted rows apply and the link follows the new face");
    u.check(applied.references[0].source.sha256 == "new" && applied.references[0].cache == "ref-1-new.evref", "the reference takes the new hash and cache");
    // Accept nothing: the values stay, the link still moves.
    const auto kept = applyReimport(d, r.id, review, QVector<bool>(review.values.size(), false), "new", {});
    u.check(kept.feature(patch.id)->dims == patch.dims && kept.feature(patch.id)->loops.size() == patch.loops.size(), "rejected rows change nothing");

    // A value edited by hand since import is kept.
    auto edited = d;
    edited.features[0].dims["radius"] = "61";
    const auto review2 = reviewReimport(edited, r, *before, *after);
    const auto *r2 = row(review2, "radius");
    u.check(r2 && r2->kept && r2->now == "61", "a hand-edited value is marked kept");

    // A whole-body link is listed as a note.
    auto body = d;
    Feature wall;
    wall.id = Authoring::newAuthorId();
    wall.name = "Tank";
    wall.kind = FeatureKind::Revolve;
    wall.role = Role::Wall;
    wall.link = {r.id, "", "profile"};
    body.features << wall;
    const auto review3 = reviewReimport(body, r, *before, *after);
    u.check(review3.linked == 2 && review3.notes.size() == 1 && review3.notes[0].contains("Convert body"), "a body link asks for Convert body again");

    // Unlink makes every linked feature plain.
    const auto plain = unlinkReference(body, r.id);
    bool linked = false;
    for (const auto &f : plain.features)
        linked = linked || !f.link.isEmpty();
    u.check(!linked && plain.references.size() == 1, "Unlink clears the links and keeps the reference");
}
