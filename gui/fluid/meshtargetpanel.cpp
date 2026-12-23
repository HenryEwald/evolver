#include "meshtargetpanel.h"
#include "evaluator.h"
#include "generator.h"
#include "meshtarget.h"
#include "units.h"
#include "../actions.h"
#include "../engine.h"
#include "../responsive.h"
#include "../shell.h"
#include "../theme.h"
#include <QComboBox>
#include <QFile>
#include <QFormLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QUuid>

namespace {
using namespace Fluid;
struct Check {
    MeshTarget target; MeshMeasure measure; MeshVerdict verdict;
    QString unit; double factor = 1;     // shown length = model length * factor
    QString session, surface; quint64 generation = 0;
};
QString shown(double x) { return std::isfinite(x) ? QString::number(x, 'g', 4) : QString("not available"); }
class Controller : public QObject {
public:
    Shell &shell;
    int rule = 0; QString edge = "0.1", vertices = "1000", cap = "20000", message;
    std::optional<Check> shownCheck, pending; QString path; QTemporaryDir dir;
    QPointer<QLabel> targetLabel, energy, resolutionLabel, resolution, facets, notice;
    QPointer<QComboBox> rules; QPointer<QLineEdit> targetField, capField; QPointer<QPushButton> run;
    explicit Controller(Shell &s) : QObject(&s), shell(s) { setObjectName("meshTargetController"); }
    // The design's length unit when the engine holds this design, else model lengths.
    std::pair<QString, double> units() const
    {
        const auto &d = shell.design;
        if (shell.engine && shell.generatedStudy && shell.generatedDesignHash == d.sha256Hex() && shell.loadedDesignHash == shell.generatedDesignHash
            && shell.loadedDesignGeneration == shell.engine->stateGeneration) {
            const QString unit = effectiveUnits(d.units).length;
            const double f = fromSI(Quantity::Length, unit, shell.generatedStudy->scales.L0);
            if (std::isfinite(f) && f > 0 && unit != "1") return {unit, f};
        }
        return {"model length", 1};
    }
    QString surface() const
    {
        const auto v = shell.publishedValues();
        return v.value("total_energy").toString() + '|' + QString::fromUtf8(QJsonDocument(v.value("counts").toObject()).toJson(QJsonDocument::Compact));
    }
    std::optional<MeshTarget> target(double factor, QString *why) const
    {
        MeshTarget t; bool ok = false; t.rule = rule == 0 ? MeshRule::MaxFreeEdge : MeshRule::MinFreeVertices;
        if (rule == 0) t.maxEdge = edge.trimmed().toDouble(&ok) / factor; else t.minVertices = vertices.trimmed().toInt(&ok);
        if (!ok) { *why = rule == 0 ? "Enter a length as the target" : "Enter a whole number of vertices"; return std::nullopt; }
        t.facetCap = cap.trimmed().toInt(&ok);
        if (!ok) { *why = "Enter a whole number of facets as the cap"; return std::nullopt; }
        *why = t.problem(); return why->isEmpty() ? std::optional(t) : std::nullopt;
    }
    QString unavailable() const
    {
        if (pending) return "The check is running.";
        if (!shell.engine || !shell.haveEngineState()) return "The engine is not running.";
        if (!shell.engine->ready || shell.engine->busy()) return "The engine is running a command.";
        if (!shell.engine->inputContext().isEmpty()) return "The engine is waiting for input.";
        if (!shell.publishedValues().value("model_present").toBool()) return "Apply the design or load a model first.";
        QString why; target(units().second, &why); return why.isEmpty() ? QString() : why + '.';
    }
    void start()
    {
        if (!unavailable().isEmpty()) { render(); return; }
        QString why; const auto [unit, factor] = units();
        Check c; c.target = *target(factor, &why); c.unit = unit; c.factor = factor;
        const auto wall = meshWallCondition(shell.publishedValues(), &why);
        const auto tolerance = Evaluator(shell.design).value(shell.design.study.tolerance, nullptr);
        if (!wall || !tolerance || !(*tolerance > 0) || !dir.isValid()) { message = !wall ? why + '.' : "The study tolerance is not a positive number."; shownCheck.reset(); render(); return; }
        path = dir.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces) + ".txt");
        if (!shell.dispatch(meshTargetCommand(*wall, *tolerance, shell.design.study.convergenceIterations) + " >>> " + Actions::quoteString(path), "Mesh")) {
            path.clear(); message = "The engine did not take the command."; render(); return;
        }
        c.session = shell.engine->session; c.generation = shell.engine->stateGeneration; pending = c; message.clear(); render();
    }
    void finished(const QString &outcome)
    {
        if (pending) {
            auto c = *pending; pending.reset(); shownCheck.reset();
            QFile file(path); QString text; if (file.open(QIODevice::ReadOnly)) { text = QString::fromUtf8(file.readAll()); file.close(); }
            QFile::remove(path); path.clear(); QString why;
            if (!shell.engine || shell.engine->session != c.session || shell.engine->stateGeneration != c.generation) message = "The model changed while the check ran. Check again.";
            else if (outcome != "ok") message = outcome == "error" ? "The check failed. History shows the engine's message." : "The check was stopped. Check again.";
            else if (const auto m = parseMeshMeasure(text, &why)) { c.measure = *m; c.verdict = judgeMesh(c.target, *m); c.surface = surface(); shownCheck = c; }
            else message = why + '.';
        }
        // A queued query may hold the engine until this callback returns.
        QTimer::singleShot(0, this, [this] { render(); });
    }
    bool stale() const
    {
        return shownCheck && (!shell.engine || shell.engine->session != shownCheck->session || shell.engine->stateGeneration != shownCheck->generation || surface() != shownCheck->surface);
    }
    void render()
    {
        if (!run) return;
        const auto &t = Theme::tokens(Theme::current()); const auto unit = units().first;
        targetLabel->setText(rule == 0 ? "Target (" + unit + ")" : QString("Target (vertices)"));
        const auto blocked = unavailable();
        run->setEnabled(blocked.isEmpty()); run->setText(pending ? "Checking..." : "Check mesh target"); run->setToolTip(blocked);
        const auto put = [&](QLabel *label, const QString &text, Pass pass) {
            label->setText(text);
            label->setStyleSheet(pass == Pass::No && !stale() ? QString("color: %1;").arg(t.cautionText.name()) : QString());
        };
        if (shownCheck) {
            const auto &c = *shownCheck; const auto &m = c.measure; const bool edges = c.target.rule == MeshRule::MaxFreeEdge;
            put(energy, m.stopped ? QString("Stopped") : shown(m.energyChange) + (m.energyChange <= m.tolerance ? " ≤ " : " > ") + shown(m.tolerance), c.verdict.energy);
            resolutionLabel->setText(edges ? "Max free edge" : "Free vertices");
            if (c.verdict.resolution == Pass::Unknown) put(resolution, "Unknown", Pass::Unknown);
            else if (edges) put(resolution, QString("%1%2 %3 %4%2").arg(shown(m.maxEdge * c.factor), c.factor == 1 ? QString() : ' ' + c.unit, c.verdict.resolution == Pass::Yes ? "≤" : ">", shown(c.target.maxEdge * c.factor)), c.verdict.resolution);
            else put(resolution, QString("%1 %2 %3").arg(m.freeVertices).arg(c.verdict.resolution == Pass::Yes ? "≥" : "<").arg(c.target.minVertices), c.verdict.resolution);
            put(facets, QString("%1 of at most %2").arg(m.facets).arg(c.target.facetCap), c.verdict.withinCap);
        } else {
            resolutionLabel->setText(rule == 0 ? "Max free edge" : "Free vertices");
            for (auto label : {energy, resolution, facets}) put(label, "Not checked", Pass::Unknown);
        }
        QString text = pending ? QString("Relaxing the current mesh. Stop in the engine controls ends the check.") : message; QColor mark = t.border;
        if (shownCheck && !pending) {
            const auto &o = shownCheck->verdict.outcome; const bool old = stale();
            text = old ? "The model changed after this check. Check again." : o == "complete" ? "Complete. " + shownCheck->verdict.reason : (o == "unknown" ? "Unknown. " : "Incomplete. ") + shownCheck->verdict.reason;
            mark = old || o != "complete" ? t.warning : t.accent;
        } else if (!pending && text.isEmpty()) text = blocked;
        notice->setText(text); notice->setVisible(!text.isEmpty());
        notice->setStyleSheet(QString("QLabel { border-left: 3px solid %1; background: %2; color: %3; padding: 6px 10px; }").arg(mark.name(), t.raised.name(), t.text.name()));
    }
    void build(QFormLayout *form)
    {
        const auto label = [](const char *name) {
            auto l = new QLabel; l->setObjectName(name); l->setWordWrap(true); l->setTextFormat(Qt::PlainText); l->setTextInteractionFlags(Qt::TextSelectableByMouse); return l;
        };
        auto heading = new QLabel("Mesh target"); auto font = heading->font(); font.setBold(true); heading->setFont(font); form->addRow(heading);
        rules = new QComboBox; rules->setObjectName("meshTargetRule"); rules->addItems({"Max free-edge length", "Min free vertices"}); rules->setCurrentIndex(rule);
        form->addRow("Resolution rule", rules);
        targetLabel = new QLabel; targetField = new QLineEdit(rule == 0 ? edge : vertices); targetField->setObjectName("meshTargetValue"); Responsive::alignNumericInput(targetField);
        targetLabel->setBuddy(targetField); form->addRow(targetLabel, targetField);
        capField = new QLineEdit(cap); capField->setObjectName("meshTargetCap"); Responsive::alignNumericInput(capField); form->addRow("Facet cap (budget)", capField);
        run = new QPushButton("Check mesh target"); run->setObjectName("meshTargetCheck"); Theme::setRole(run, "command", "ruler"); form->addRow(run);
        energy = label("meshTargetEnergy"); form->addRow("Energy change", energy);
        resolutionLabel = new QLabel; resolution = label("meshTargetResolution"); form->addRow(resolutionLabel, resolution);
        facets = label("meshTargetFacets"); form->addRow("Facets", facets);
        notice = label("meshTargetNotice"); form->addRow(notice);
        connect(rules, &QComboBox::activated, this, [this](int i) { rule = i; targetField->setText(i == 0 ? edge : vertices); render(); });
        connect(targetField, &QLineEdit::textChanged, this, [this](const QString &t) { (rule == 0 ? edge : vertices) = t; render(); });
        connect(capField, &QLineEdit::textChanged, this, [this](const QString &t) { cap = t; render(); });
        connect(run, &QPushButton::clicked, this, [this] { start(); });
        render();
    }
};
Controller *controller(Shell &s, bool create)
{
    auto found = s.findChild<QObject *>("meshTargetController", Qt::FindDirectChildrenOnly);
    return found ? static_cast<Controller *>(found) : create ? new Controller(s) : nullptr;
}
}
void buildMeshTargetForm(Shell &s, QFormLayout *form) { controller(s, true)->build(form); }
void meshTargetFinished(Shell &s, const QString &outcome) { if (auto c = controller(s, false)) c->finished(outcome); }
void meshTargetStateChanged(Shell &s) { if (auto c = controller(s, false)) c->render(); }
QJsonObject meshTargetRecord(Shell &s)
{
    const auto c = controller(s, false);
    if (!c || !c->shownCheck) return {};
    auto o = meshTargetJson(c->shownCheck->target, c->shownCheck->measure, c->shownCheck->verdict); o["stale"] = c->stale(); return o;
}
