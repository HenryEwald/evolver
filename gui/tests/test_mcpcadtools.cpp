// D-259 Task 29: MCP design_import, reference_faces, design_convert and the
// design_edit modify op, against a fake workspace.
#include "unit.h"
#include "mcp/tools_cad.h"
#include "cad/refcache.h"
#include "mcp/tools_design.h"
#include "mcp/sessions.h"
#include "mcp/schema.h"
#include "mcp/designops.h"
#include "mcp/enginepool.h"
#include "mcp/headlessworkspace.h"
#include "fluid/geometry.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
namespace {
class CadWorkspace : public Mcp::Workspace {
public:
    std::optional<Fluid::FluidDesign> document;
    QString savedPath;
    QString designPath() const override { return savedPath; }
    QString id() const override { return "fake"; }
    QString kind() const override { return "headless"; }
    bool busy() const override { return false; }
    void submit(const QString &, const QString &, std::function<void(Mcp::CommandOutcome)>) override {}
    void queryState(std::function<void(QJsonObject, QString)>) override {}
    void queryElements(const QJsonObject &, std::function<void(QJsonObject, QString)>) override {}
    void cancel() override {}
    QJsonObject capabilities() const override { return {}; }
    bool loadModel(const QString &, QString *) override { return false; }
    std::optional<Fluid::FluidDesign> design() const override { return document; }
    bool replaceDesign(const Fluid::FluidDesign &d, const QString &, QString *) override { document = d; return true; }
    QString transcriptPath() const override { return {}; }
};
}

UNIT_SUITE(mcpCadTools)
{
    using namespace Mcp;
    QTemporaryDir tmp;
    Policy policy;
    policy.addRoot(tmp.path(), true);
    EnginePool pool(policy, [] { return new HeadlessWorkspace; });
    SessionManager sessions(pool, policy, tmp.path());
    CadWorkspace w;
    sessions.addWorkspace(&w, "fake");
    ToolRegistry tools;
    registerDesignTools(tools, sessions);
    registerCadTools(tools, sessions);
    auto call = [&](const QString &name, QJsonObject args) {
        args["session"] = "fake";
        ToolResult result;
        QString why;
        u.check(validateArgs(tools.find(name)->inputSchema, args, &why), name + " arguments valid");
        tools.find(name)->handler(args, {}, [&](const ToolResult &r) { result = r; });
        if (!result.isError)
            u.check(validateArgs(tools.find(name)->outputSchema, result.structured, &why), name + " output matches its schema: " + why);
        return result;
    };
    for (const QString name : {"design_import", "reference_faces", "design_convert"})
        u.check(tools.find(name) && tools.find(name)->toolset == "design", name + " is in the design toolset");

    call("design_new", {{"name", "CAD"}});
    w.document->units = Fluid::Units{};   // millimetres
    const QString path = QDir(tmp.path()).filePath("vessel.stl");
    {
        QFile in(":/cad/vessel-binary.stl"), out(path);
        u.check(in.open(QIODevice::ReadOnly) && out.open(QIODevice::WriteOnly) && out.write(in.readAll()) > 0, "vessel fixture copied");
    }
    auto r = call("design_import", {{"path", path}, {"units", "mm"}});
    u.check(!r.isError && r.structured["faces"].toInt() == 4 && w.document->references.size() == 1, "import adds a reference with four faces: " + r.summary);
    u.check(call("design_import", {{"path", path}, {"units", "furlong"}}).isError, "unknown units are refused");
    u.check(call("design_import", {{"path", "C:/outside/vessel.stl"}}).isError, "a path outside the allowed roots is refused");
    if (w.document->references.isEmpty())
        return;
    const QString ref = w.document->references[0].id;

    r = call("reference_faces", {{"reference", ref}});
    const auto faces = r.structured["faces"].toArray();
    int cylinder = -1;
    for (const auto &f : faces)
        if (f.toObject()["type"] == "cylinder" && std::fabs(f.toObject()["radius"].toDouble() - 60) < 1e-3)
            cylinder = f.toObject()["index"].toInt();
    u.check(!r.isError && faces.size() == 4 && cylinder >= 0 && r.structured["units"] == "mm", "faces listed in mm with the R 60 cylinder");
    {
        // F4 (FIX-086): MCP finds a saved design's own <design>.refs cache,
        // through the same resolver as the desktop.
        const QString temp = Cad::resolveCachePath({}, w.document->id, w.document->references[0].cache);
        w.savedPath = QDir(tmp.path()).filePath("saved.evfd");
        const QString refs = QDir(tmp.path()).filePath("saved.refs");
        QDir().mkpath(refs);
        const QString moved = refs + "/" + QFileInfo(temp).fileName();
        u.check(!temp.isEmpty() && QFile::rename(temp, moved), "temp cache moved beside the saved design");
        u.check(!call("reference_faces", {{"reference", ref}}).isError, "reference_faces reads the saved design's own cache");
        w.savedPath.clear();
        u.check(call("reference_faces", {{"reference", ref}}).isError, "an unsaved design without a temp cache is refused");
        u.check(QFile::rename(moved, temp), "temp cache restored");
    }

    r = call("design_convert", {{"reference", "vessel.stl"}, {"faces", QJsonArray{cylinder}}, {"name", "Shell"}});
    const auto added = r.structured["added"].toArray();
    u.check(!r.isError && added.size() == 1 && added[0].toObject()["kind"] == "patch", "the cylinder becomes a Patch: " + r.summary);
    r = call("design_convert", {{"reference", ref}});
    bool revolve = false;
    for (const auto &a : r.structured["added"].toArray())
        revolve = revolve || a.toObject()["kind"] == "revolve";
    u.check(!r.isError && revolve && !r.structured["report"].toArray().isEmpty(), "the whole body becomes a Revolve wall with a report: " + r.summary);
    u.check(call("design_convert", {{"reference", ref}, {"faces", QJsonArray{99}}}).isError, "an unknown face is refused");

    r = call("design_get", {});
    const auto refs = r.structured["references"].toArray();
    bool linked = false;
    for (const auto &f : r.structured["features"].toArray())
        linked = linked || f.toObject()["link"].toObject()["reference"] == ref;
    u.check(refs.size() == 1 && refs[0].toObject()["units"] == "mm" && linked, "design_get lists the reference and the links");

    // design_edit modify: split a plate in half.
    auto plate = Fluid::Feature{};
    plate.id = Authoring::newAuthorId();
    plate.name = "Plate";
    plate.kind = Fluid::FeatureKind::Box;
    plate.role = Fluid::Role::Wall;
    plate.dims = {{"width", "20"}, {"depth", "20"}, {"height", "2"}};
    w.document->features = {plate};
    w.document->references.clear();
    r = call("design_edit", {{"ops", QJsonArray{QJsonObject{{"op", "modify"}, {"command", "split"}, {"feature", "Plate"},
                                                             {"values", QJsonObject{{"plane", "YZ"}, {"keep", "Both sides"}}}}}},
                             {"what", "Split"}});
    QStringList errors;
    u.check(!r.isError && Fluid::evaluate(*w.document, &errors).size() == 2, "modify split keeps both halves: " + r.summary);
    r = call("design_edit", {{"ops", QJsonArray{QJsonObject{{"op", "modify"}, {"command", "split"}, {"feature", "Plate"}, {"values", QJsonObject{{"side", "x"}}}}}},
                             {"what", "Bad"}});
    u.check(r.isError && r.summary.contains("Unknown field"), "an unknown modify field is refused: " + r.summary);
    r = call("design_edit", {{"ops", QJsonArray{QJsonObject{{"op", "modify"}, {"command", "pattern"}, {"feature", "Plate"},
                                                             {"values", QJsonObject{{"pattern", "Linear"}, {"count", "1"}}}}}},
                             {"what", "Bad count"}});
    u.check(r.isError && r.summary.contains("Count"), "the command's refusal is returned: " + r.summary);
}
