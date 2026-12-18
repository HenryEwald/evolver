#include "tools_cad.h"
#include "sessions.h"
#include "schema.h"
#include "../cad/bodyconvert.h"
#include "../cad/faceselect.h"
#include "../cad/importjob.h"
#include "../cad/refplacement.h"
#include "../fluid/designcommandmodel.h"
#include "../fluid/faceconvert.h"
#include "../fluid/units.h"
#include "../fluid/vecmath.h"
#include "../authoring/modeldocument.h"
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <cmath>

// D-259 Task 29: CAD import tools (toolset design). The reference cache goes
// where the desktop looks for an unsaved design's caches
// (<temp>/evolver-refs/<design id>/<reference id>.evref); the desktop copies
// it beside the design when the design is saved there.
namespace Mcp {
namespace {
ToolResult failure(const QString &why) { return {{{"error", why}}, why, {}, true}; }
QString cacheFolder(const Fluid::FluidDesign &d)
{
    return QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/evolver-refs/" + d.id;
}
// F4 (FIX-086): the same lookup as the desktop (Cad::resolveCachePath), so a
// saved design's <design>.refs cache is found and wins over the temp store.
std::optional<Cad::RefData> loadCache(const Fluid::FluidDesign &d, const QString &designPath, const Fluid::ReferenceBody &r, QString *why)
{
    const QString path = Cad::resolveCachePath(designPath, d.id, r.cache);
    if (path.isEmpty()) {
        *why = "The reference cache is not available to this server; import the file with design_import";
        return std::nullopt;
    }
    return Cad::readCache(path, why);
}
const Fluid::ReferenceBody *findReference(const Fluid::FluidDesign &d, const QString &key)
{
    for (const auto &r : d.references)
        if (r.id == key || r.name == key)
            return &r;
    return nullptr;
}
QString surfaceName(Fluid::SurfaceType t)
{
    switch (t) {
    case Fluid::SurfaceType::Plane: return "plane";
    case Fluid::SurfaceType::Cylinder: return "cylinder";
    case Fluid::SurfaceType::Cone: return "cone";
    case Fluid::SurfaceType::Sphere: return "sphere";
    case Fluid::SurfaceType::Torus: return "torus";
    default: return "freeform";
    }
}
}

void registerCadTools(ToolRegistry &tools, SessionManager &sessions)
{
    const auto session = prop("string", "Session id");
    QMap<QString, QJsonObject> schemas{
        {"design_import", objectSchema({{"session", session}, {"path", prop("string", "STL, OBJ, PLY, STEP or IGES file")},
                                        {"units", prop("string", "File length unit: m, cm, mm, um, in or ft (default mm)")},
                                        {"up", prop("string", "File axis that becomes +z: +x, -x, +y, -y, +z or -z (default +z)")},
                                        {"accuracy", prop("number", "STEP and IGES tessellation accuracy in mm (default 0.05)")}},
                                       {"session", "path"})},
        {"reference_faces", objectSchema({{"session", session}, {"reference", prop("string", "Reference id or name")}}, {"session", "reference"})},
        {"design_convert", objectSchema({{"session", session}, {"reference", prop("string", "Reference id or name")},
                                         {"faces", prop("array", "Face indices from reference_faces; omit to convert the whole body")},
                                         {"target", prop("string", "Faces: Wall, Constraint, Pinned edge or Plate obstacle (default Wall)")},
                                         {"classify", prop("string", "Body: Detected, Axisymmetric or Prismatic (default Detected)")},
                                         {"name", prop("string", "Name of the new feature")},
                                         {"contact_angle", prop("string", "Faces: contact angle in degrees for a new wall")}},
                                        {"session", "reference"})}};
    const QMap<QString, QString> descriptions{
        {"design_import", "Import a CAD file as a reference body with recognised faces; it is never generated. Returns the reference id and face count."},
        {"reference_faces", "List a reference's recognised faces: index, surface type and parameters in design units, residual and area."},
        {"design_convert", "Convert reference faces into exact Patch features, or the whole body into a Revolve or Extrude Tube wall, in one edit."}};
    for (auto it = schemas.begin(); it != schemas.end(); ++it) {
        ToolSpec s;
        s.name = it.key();
        s.title = it.key();
        s.description = descriptions.value(it.key());
        s.toolset = "design";
        s.inputSchema = it.value();
        s.readOnly = s.name == "reference_faces";
        s.destructive = !s.readOnly;
        if (s.name == "design_import")
            s.outputSchema = objectSchema({{"id", prop("string", {})}, {"reference", prop("string", {})}, {"faces", prop("integer", {})},
                                           {"triangles", prop("integer", {})}, {"units", prop("string", {})}}, {"id", "reference", "faces"});
        else if (s.name == "reference_faces")
            s.outputSchema = objectSchema({{"reference", prop("string", {})}, {"units", prop("string", {})}, {"faces", prop("array", {})}}, {"reference", "faces"});
        else
            s.outputSchema = objectSchema({{"id", prop("string", {})}, {"added", prop("array", {})}, {"report", prop("array", {})}}, {"id", "added"});
        const QString name = s.name;
        s.handler = [&sessions, name](const QJsonObject &a, ToolContext ctx, ToolReply reply) {
            auto *w = sessions.find(a.value("session").toString());
            if (!w) { reply(failure("Unknown session")); return; }
            if (w->busy()) { reply(failure("busy")); return; }
            if (ctx.cancelled()) { reply(failure("Cancelled")); return; }
            auto d = w->design();
            if (!d) { reply(failure("Session has no design")); return; }
            QString why;
            const double perUnit = Fluid::toSI(Fluid::Quantity::Length, Fluid::effectiveUnits(d->units).length, 1);
            if (name == "design_import") {
                const QString path = sessions.policy.resolve(a.value("path").toString(), sessions.project);
                if (!sessions.policy.canRead(path, &why)) { reply(failure(why)); return; }
                const QString units = a.value("units").toString("mm"), up = a.value("up").toString("+z");
                if (!(Cad::metresPerUnit(units) > 0)) { reply(failure("Unknown units: " + units)); return; }
                if (!QStringList{"+x", "-x", "+y", "-y", "+z", "-z"}.contains(up)) { reply(failure("Unknown up axis: " + up)); return; }
                const Cad::ImportJob::Request request{path, units, up, a.value("accuracy").toDouble(0.05), true, true};
                const auto cancelled = [ctx] { return ctx.cancelled(); };
                const auto progress = [](int, const QString &) {};
                std::optional<Cad::RefData> data;
                if (QStringList{"step", "stp", "iges", "igs"}.contains(QFileInfo(path).suffix().toLower())) {
                    if (Cad::cadHelperPath().isEmpty()) { reply(failure("STEP and IGES need the CAD import component (evolver-cadimport)")); return; }
                    data = Cad::importWithHelper(Cad::cadHelperPath(), {}, request, 120000, cancelled, progress, &why);
                } else {
                    data = Cad::importMesh(request, cancelled, progress, &why);
                }
                if (!data) { reply(failure(why)); return; }
                Fluid::ReferenceBody r;
                r.id = Authoring::newAuthorId();
                r.name = QFileInfo(path).fileName();
                r.source = {QFileInfo(path).absoluteFilePath(), data->sha256, data->format, units};
                r.up = up;
                r.cache = r.id + ".evref";
                const QString folder = cacheFolder(*d);
                if (!QDir().mkpath(folder) || !Cad::writeCache(folder + "/" + r.cache, *data, &why)) { reply(failure("Cache write failed: " + why)); return; }
                auto after = *d;
                after.references << r;
                if (!w->replaceDesign(after, "Import " + r.name, &why)) { reply(failure(why)); return; }
                reply({{{"id", after.id}, {"reference", r.id}, {"faces", int(data->faces.size())}, {"triangles", int(data->mesh.t.size())}, {"units", units}},
                       QString("Imported %1: %2 faces").arg(r.name).arg(data->faces.size()), {}, false});
                return;
            }
            const auto *r = findReference(*d, a.value("reference").toString());
            if (!r) { reply(failure("Unknown reference: " + a.value("reference").toString())); return; }
            const auto data = loadCache(*d, w->designPath(), *r, &why);
            if (!data) { reply(failure(why)); return; }
            const auto place = Cad::placement(*d, *r, &why);
            if (!place) { reply(failure(why)); return; }
            if (name == "reference_faces") {
                QJsonArray faces;
                QVector<int> all;
                for (const auto &f : data->faces)
                    all << f.index;
                const auto placed = Cad::sourceFaces(*data, *place, all);
                for (int i = 0; i < placed.size(); ++i) {
                    const auto &f = data->faces[placed[i].index];
                    const auto &s = placed[i].face.surface;
                    QJsonObject face{{"index", placed[i].index}, {"type", f.freeform ? QString("freeform") : surfaceName(f.surface.type)},
                                     {"residual", f.residual / perUnit}, {"area", f.area / (perUnit * perUnit)}, {"exact", f.exact},
                                     {"point", QJsonArray{s.point.x / perUnit, s.point.y / perUnit, s.point.z / perUnit}},
                                     {"axis", QJsonArray{s.axis.x, s.axis.y, s.axis.z}}};
                    if (s.type == Fluid::SurfaceType::Cylinder || s.type == Fluid::SurfaceType::Sphere || s.type == Fluid::SurfaceType::Torus)
                        face["radius"] = s.radius / perUnit;
                    if (s.type == Fluid::SurfaceType::Torus)
                        face["minor"] = s.minor / perUnit;
                    if (s.type == Fluid::SurfaceType::Cone)
                        face["k"] = s.k;
                    faces.append(face);
                }
                const QString units = Fluid::effectiveUnits(d->units).length;
                reply({{{"reference", r->id}, {"units", units}, {"faces", faces}}, QString("%1 faces of %2 (lengths in %3)").arg(faces.size()).arg(r->name, units), {}, false});
                return;
            }
            // design_convert
            QStringList report;
            std::optional<Fluid::FluidDesign> after;
            const QString featureName = a.value("name").toString();
            if (a.contains("faces")) {
                QVector<int> indices;
                for (const auto &v : a.value("faces").toArray()) {
                    const int i = v.toInt(-1);
                    if (!v.isDouble() || i < 0 || i >= data->faces.size()) { reply(failure("Unknown face index")); return; }
                    indices << i;
                }
                const QMap<QString, QString> targets{{"Wall", "Wall (exact surface)"}, {"Constraint", "Constraint"}, {"Pinned edge", "Pinned edge (rim)"},
                                                     {"Plate obstacle", "Plate obstacle"}};
                const QString target = a.value("target").toString("Wall");
                if (!targets.contains(target)) { reply(failure("Unknown target: " + target)); return; }
                Fluid::CommandContext c;
                c.feature = r->id;
                c.sourceFaces = Cad::sourceFaces(*data, *place, indices);
                after = Fluid::applyCommand(*d, Fluid::CommandKind::ConvertFace,
                                            {{"target", targets.value(target)}, {"name", featureName.isEmpty() ? QString("Face") : featureName},
                                             {"contact_angle", a.value("contact_angle").toString()}}, c, &why);
            } else {
                QMap<QString, QString> values{{"classify", a.value("classify").toString("Detected")}, {"surface", "Wetted"},
                                              {"tolerance", QString::number(5e-5 / perUnit, 'g', 6)},
                                              {"name", featureName.isEmpty() ? QString("Converted wall") : featureName}};
                after = Cad::convertBody(*d, *r, *data, values, &why, &report);
            }
            if (!after) { reply(failure(why)); return; }
            QJsonArray added;
            for (const auto &v : after->toJson().value("features").toArray()) {
                const auto f = v.toObject();
                if (!d->feature(f.value("id").toString()))
                    added.append(QJsonObject{{"id", f.value("id")}, {"name", f.value("name")}, {"kind", f.value("kind")}});
            }
            if (!w->replaceDesign(*after, "Convert " + r->name, &why)) { reply(failure(why)); return; }
            reply({{{"id", after->id}, {"added", added}, {"report", QJsonArray::fromStringList(report)}},
                   QString("Converted %1: %2 new feature(s)").arg(r->name).arg(added.size()), {}, false});
        };
        tools.add(s);
    }
}
}
