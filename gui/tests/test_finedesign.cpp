// FIX-508: reading back the text of a fine design handles each line and element about once.
#include "unit.h"
#include "authoring/editordocument.h"
#include "fluid/datafilescene.h"
#include "fluid/generator.h"
#include "fluid/templates.h"
using namespace Fluid;
namespace {
struct Read { qint64 facets = 0, lines = 0, steps = 0; };
Read read(Unit &u, const QString &mesh)
{
    QString why;
    auto d = loadTemplate(":/fluid/templates/10-two-layer.fe", &why);
    if (!d) { u.check(false, "template 10 loads: " + why); return {}; }
    for (auto &p : d->parameters) if (p.name == "oil_depth") p.expression = mesh == "0.25" ? "1" : "0.6";
    d->mesh.targetLength = mesh;
    const auto study = generate(*d);
    u.check(study.errors.isEmpty(), "mesh " + mesh + " generates: " + study.errors.join("; "));
    const auto scene = datafileScene(emitDatafile(study), Theme::tokens(Theme::Scheme::Dark));
    u.check(scene.problems.isEmpty() && scene.triangleOwner.size() == study.model.facets.size(), "mesh " + mesh + " is drawn whole");
    u.check(scene.ownerLines.contains("facet " + study.model.facets.last().sourceLabel), "mesh " + mesh + ": the last facet has its line");
    return {study.model.facets.size(), scene.lineOwners.size(), scene.ownerSteps};
}
}
UNIT_SUITE(fineDesign)
{
    const auto coarse = read(u, "0.25"), fine = read(u, "0.15");
    u.check(fine.facets > 2 * coarse.facets, QString("the fine mesh is finer: %1 and %2 facets").arg(coarse.facets).arg(fine.facets));
    for (const auto &r : {coarse, fine})
        u.check(r.steps > 0 && r.steps <= 5 * r.lines, QString("%1 steps for %2 lines").arg(r.steps).arg(r.lines));
}
UNIT_SUITE(textOwners)
{
    // The first owner in the list wins where two overlap, and a gap belongs to the header.
    const QByteArray text =
        "#define SIDE 2\nparameter angle = 90\nconstraint 1\nformula: z = 0\nvertices\n1 0 0 0\n2 SIDE 0 0 constraint 1\n3 0 1 0\n"
        "edges\n1 1 2\n2 2 3\n3 3 1\nfaces\n1 1 2 3\nbodies\n1 1 volume 1\nread\ng := { }\n";
    Authoring::EditorDocument document;
    QString why;
    u.check(document.openSource(text, {}, &why), "the text opens: " + why);
    QVector<qsizetype> starts{0};
    for (qsizetype at = 0; at + 1 < text.size(); ++at) if (text[at] == '\n') starts << at + 1;
    const QStringList expected{"macro SIDE", "parameter angle", "constraint 1", "the header", "the header", "vertex 1", "vertex 2", "vertex 3",
        "the header", "edge 1", "edge 2", "edge 3", "the header", "facet 1", "the header", "body 1", "the read section", "the read section"};
    const auto owners = document.ownersAt(starts);
    u.check(owners == expected, "owners: " + owners.join(", "));
    u.check(document.ownersAt({}).isEmpty(), "no offsets, no owners");
}
