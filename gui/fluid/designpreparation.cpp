// gui/fluid/designpreparation.cpp: FIX-508, the generator and the datafile drawing off the interface thread.
#include "designpreparation.h"
#include "vecmath.h"
#include "../shell.h"
#include "../theme.h"
#include "../viewport.h"
#include <QCoreApplication>
#include <QHash>
#include <QLabel>
#include <QStatusBar>
#include <exception>

namespace Fluid {
MeshPreview meshPreview(const GeneratedStudy &generated)
{
    MeshPreview out;
    if (!generated.errors.isEmpty())
        return out;
    QHash<Id, Vec3> vertices;
    for (const auto &v : generated.model.vertices) {
        const auto coordinates = generated.model.vertexPosition(v);
        double values[3];
        for (int k = 0; k < 3; ++k)
            values[k] = generated.model.advisoryValue(coordinates.value(k)).value_or(0) * generated.scales.L0;
        vertices[v.authorId] = {values[0], values[1], values[2]};
    }
    QHash<Id, QPair<Id, Id>> edges;
    for (const auto &edge : generated.model.edges) {
        edges[edge.authorId] = {edge.tail, edge.head};
        const auto a = vertices.value(edge.tail), b = vertices.value(edge.head);
        const std::array<float, 6> line = {float(a.x), float(a.y), float(a.z), float(b.x), float(b.y), float(b.z)};
        out.lines << line;
        // One-sided guard constraints cover the free mesh as well.
        // Only two-sided contact constraints belong to the contact line.
        bool contact = false;
        for (const auto &id : edge.properties.constraints)
            if (const auto c = generated.model.constraint(id))
                contact |= !c->nonnegative && !c->nonpositive;
        if (contact)
            out.contactLines << line;
    }
    for (const auto &facet : generated.model.facets) {
        if (facet.boundary.size() != 3)
            continue;
        DesignTriangle t{};
        Vec3 points[3];
        for (int i = 0; i < 3; ++i) {
            const auto ref = facet.boundary[i];
            const auto edge = edges.value(ref.target);
            points[i] = vertices.value(ref.reversed ? edge.second : edge.first);
            t.p[i][0] = float(points[i].x);
            t.p[i][1] = float(points[i].y);
            t.p[i][2] = float(points[i].z);
        }
        const auto n = unit(cross(points[1] - points[0], points[2] - points[0]));
        t.n[0] = float(n.x);
        t.n[1] = float(n.y);
        t.n[2] = float(n.z);
        out.triangles << t;
    }
    return out;
}

PreparedDesign prepareDesign(const FluidDesign &design)
{
    PreparedDesign out;
    try {
        out.study = generate(design);
        out.text = generatedTextOf(out.study);
        out.mesh = meshPreview(out.study);
        out.fileUserText = design.userText;
        out.file = composeDatafile(design, out.text, &out.fileProblems);
    } catch (const std::exception &e) {
        out = {};
        out.study.errors << QString("The design could not be generated: %1").arg(QString::fromLocal8Bit(e.what()));
        out.text.errors = out.study.errors;
        out.fileUserText = design.userText;
        out.file = composeDatafile(design, out.text, &out.fileProblems);
    }
    return out;
}
}

namespace {
const QString preparing = QStringLiteral("Preparing the design. You can keep working.");
}

Fluid::DesignPreparation &Shell::preparation() const
{
    if (!designPreparation) {
        auto shell = const_cast<Shell *>(this);
        designPreparation = std::make_shared<Fluid::DesignPreparation>(
            [shell] { QMetaObject::invokeMethod(shell, [shell] { shell->designPrepared(); }, Qt::QueuedConnection); },
            [shell] { QMetaObject::invokeMethod(shell, [shell] { shell->datafileGenerated(); }, Qt::QueuedConnection); });
    }
    return *designPreparation;
}

void Shell::showPreparing()
{
    const auto &p = preparation();
    if (p.study.pending() || p.scene.pending())
        statusLine(preparing);
    else if (statusBar()->currentMessage() == preparing)
        statusBar()->clearMessage();
}

// The study, text and mesh of the design as it is now, or null while they are
// prepared; designPrepared() runs when they arrive. Never waits long.
std::shared_ptr<const Fluid::PreparedDesign> Shell::preparedDesign() const
{
    const QString hash = design.sha256Hex();
    const Fluid::FluidDesign snapshot = design;
    const auto result = preparation().study.get(hash.toUtf8(), [snapshot] { return Fluid::prepareDesign(snapshot); }, designWaitMs);
    if (!result)
        const_cast<Shell *>(this)->showPreparing();
    else if (!generatedCache.find(hash))
        generatedCache.store(hash, result->text);
    return result;
}

// For an action that cannot go on without the study, such as Save or Apply.
// The window keeps painting and reading the engine. Clicks and keys wait
// until the action is done, so it acts on the design the user saw.
std::shared_ptr<const Fluid::PreparedDesign> Shell::waitForDesign() const
{
    auto &p = preparation();
    for (;;) {
        if (const auto result = preparedDesign()) {
            if (!p.waiting && p.arrived) {
                p.arrived = false;
                auto shell = const_cast<Shell *>(this);
                QMetaObject::invokeMethod(shell, [shell] { shell->designPrepared(); }, Qt::QueuedConnection);
            }
            return result;
        }
        ++p.waiting;
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 20);
        --p.waiting;
        p.study.wait(10);
    }
}

void Shell::designPrepared()
{
    auto &p = preparation();
    // Do not rebuild panels under the action that waits.
    if (p.waiting) {
        p.arrived = true;
        return;
    }
    showPreparing();
    const QString hash = design.sha256Hex();
    const auto result = p.study.find(hash.toUtf8());
    if (!result)
        return;   // the design changed; whoever needs the new one asks for it
    if (!generatedCache.find(hash))
        generatedCache.store(hash, result->text);
    refreshMeshPreview();
    if (ghostStudyPending)
        refreshDesignGhosts();
    regenerateDatafile();
}

void Shell::adoptStudy(const Fluid::PreparedDesign &prepared)
{
    generatedStudy = prepared.study;
    generatedDesignHash = design.sha256Hex();
}

void Shell::refreshMeshPreview()
{
    if (!designMeshPreview || !designMode)
        return;
    auto label = findChild<QLabel *>("designMeshDiagnostics");
    const auto hash = design.sha256Hex();
    const auto accent = Theme::tokens(Theme::current()).accent;
    const auto colour = accent.name(QColor::HexArgb);
    auto scene = viewport->designScene();
    const bool shown = !scene.meshLines.isEmpty() && viewport->property("designMeshPreviewHash").toString() == hash;
    const auto prepared = preparedDesign();
    if (!prepared) {
        if (label)
            label->setText("Preparing the mesh preview...");
        if (!shown && !scene.meshLines.isEmpty()) {   // the mesh of an earlier design
            scene.meshLines.clear();
            scene.contactLines.clear();
            scene.meshTriangles.clear();
            viewport->setDesignScene(scene);
        }
        return;
    }
    if (label)
        label->setText((prepared->study.errors + prepared->study.warnings).join('\n'));
    if (shown && viewport->property("designMeshPreviewColour").toString() == colour)
        return;
    scene.meshLines = prepared->mesh.lines;
    scene.contactLines = prepared->mesh.contactLines;
    scene.meshTriangles = prepared->mesh.triangles;
    for (auto &t : scene.meshTriangles) {
        t.rgba[0] = float(accent.redF());
        t.rgba[1] = float(accent.greenF());
        t.rgba[2] = float(accent.blueF());
        t.rgba[3] = 0.15f;
    }
    viewport->setDesignScene(scene);
    viewport->setProperty("designMeshPreviewHash", hash);
    viewport->setProperty("designMeshPreviewColour", colour);
}
