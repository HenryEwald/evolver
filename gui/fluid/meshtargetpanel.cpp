#include "meshtargetpanel.h"
#include "distributionplot.h"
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
#include <QEvent>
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
    MeshSamples samples; QString tag;        // the same final state as `measure`
    quint64 revision = 0, settled = 0;       // measured at; last revision known to hold the same mesh
    bool ended = false;                      // a later command may have changed the model; nothing makes it current again
    QString stage() const { return measure.stopped ? "stopped" : verdict.energy == Pass::Yes ? "relaxed" : "not converged"; }
};
QString shown(double x) { return std::isfinite(x) ? QString::number(x, 'g', 4) : QString("not available"); }
// A wrapped label with exactly the height of its text. QFormLayout sums rows by
// height for width but lays them out at the minimum hint, which can be a line
// more; the page is then too short and later rows overlap.
class WrappedLabel : public QLabel {
public:
    void fitHeight() { const int h = heightForWidth(width()); if (h > 0 && (minimumHeight() != h || maximumHeight() != h)) setFixedHeight(h); }
protected:
    void resizeEvent(QResizeEvent *e) override { QLabel::resizeEvent(e); fitHeight(); }
    void changeEvent(QEvent *e) override { QLabel::changeEvent(e); if (e->type() == QEvent::FontChange || e->type() == QEvent::StyleChange) fitHeight(); }
};
class Controller : public QObject {
public:
    Shell &shell;
    int rule = 0; QString edge = "0.1", vertices = "1000", cap = "20000", message;
    std::optional<Check> shownCheck, pending, before, latest; QString path; QTemporaryDir dir;
    MeshSample sample = MeshSample::FreeEdgeLength; QVector<double> bins[2];   // model units, kept from check to check
    QPointer<QComboBox> samples; QPointer<DistributionPlot> plot; QPointer<WrappedLabel> distribution, notice; QPointer<QPushButton> fit;
    QPointer<QLabel> targetLabel, energy, resolutionLabel, resolution, facets;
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
        if (!shell.dispatch(meshTargetCommand(*wall, *tolerance, shell.design.study.convergenceIterations, meshSamplesCommand(*wall)) + " >>> " + Actions::quoteString(path), "Mesh")) {
            path.clear(); message = "The engine did not take the command."; render(); return;
        }
        c.session = shell.engine->session; c.generation = shell.engine->stateGeneration; pending = c; message.clear(); render();
    }
    QVector<double> &binsOf(MeshSample k) { return bins[k == MeshSample::FreeEdgeLength ? 0 : 1]; }
    void keep(const Check &c)
    {
        // Two checks are compared only on one loaded model and in one unit.
        const bool same = latest && latest->session == c.session && latest->generation == c.generation && latest->unit == c.unit && latest->factor == c.factor;
        if (same) before = latest; else { before.reset(); bins[0].clear(); bins[1].clear(); }
        shownCheck = latest = c;
        for (auto k : {MeshSample::FreeEdgeLength, MeshSample::FreeFacetArea}) if (binsOf(k).isEmpty()) binsOf(k) = defaultBins(c.samples.values(k), shownFactor(k));
    }
    double shownFactor(MeshSample k) const { const double f = shownCheck ? shownCheck->factor : 1; return k == MeshSample::FreeEdgeLength ? f : f * f; }
    void finished(const QString &outcome, bool neutral)
    {
        if (!pending && shownCheck) {
            // The window's own queries follow an edit and are neutral themselves.
            if (!neutral || !shell.engine || surface() != shownCheck->surface) shownCheck->ended = true;
            else if (!shownCheck->ended) shownCheck->settled = shell.engine->stateRevision;
        }
        if (pending) {
            auto c = *pending; pending.reset(); shownCheck.reset();
            QFile file(path); QString text; if (file.open(QIODevice::ReadOnly)) { text = QString::fromUtf8(file.readAll()); file.close(); }
            QFile::remove(path); path.clear(); QString why;
            if (!shell.engine || shell.engine->session != c.session || shell.engine->stateGeneration != c.generation) message = "The model changed while the check ran. Check again.";
            else if (outcome != "ok") message = outcome == "error" ? "The check failed. History shows the engine's message." : "The check was stopped. Check again.";
            else if (const auto m = parseMeshMeasure(text, &why)) { c.measure = *m; c.verdict = judgeMesh(c.target, *m); c.surface = surface(); c.revision = c.settled = shell.engine->stateRevision;
                if (const auto s = parseMeshSamples(text, &why)) { c.samples = *s; keep(c); } else message = why + '.'; }
            else message = why + '.';
        }
        // A queued query may hold the engine until this callback returns.
        QTimer::singleShot(0, this, [this] { render(); });
    }
    // Another surface is published, or another model is loaded.
    bool changed() const
    {
        return shownCheck && (!shell.engine || shell.engine->session != shownCheck->session || shell.engine->stateGeneration != shownCheck->generation || surface() != shownCheck->surface);
    }
    // A swap or a move can keep the energy and the counts, so any later command
    // that is not known to leave the model alone also ends the check's validity.
    bool stale() const { return shownCheck && (shownCheck->ended || changed() || shell.engine->stateRevision != shownCheck->settled); }
    void renderDistribution()
    {
        const QString unit = shownCheck ? shownCheck->unit : units().first; const bool model = unit == "model length";
        const QStringList names{"Free edges · " + unit, "Free facets · " + (model ? QString("model area") : unit + "²")};
        for (int i = 0; i < 2; ++i) if (samples->itemText(i) != names[i]) samples->setItemText(i, names[i]);
        DistributionPlot::Content c; const auto &edges = binsOf(sample); const bool edge = sample == MeshSample::FreeEdgeLength; QString text;
        const auto part = [&](const Check &x, const Histogram &h, const QString &name) {
            const int n = x.samples.values(sample).size();
            return QString("%1: %2 %3, %4, revision %5. ").arg(name).arg(n).arg(edge ? (n == 1 ? "edge" : "edges") : (n == 1 ? "facet" : "facets"), x.stage()).arg(x.revision)
                + (h.outliers() ? QString("%1 below and %2 above the bins%3.").arg(h.below).arg(h.above).arg(h.notFinite ? QString(", %1 not finite").arg(h.notFinite) : QString()) : QString("None outside the bins."));
        };
        if (shownCheck && !edges.isEmpty()) {
            const auto &values = shownCheck->samples.values(sample); c.after = binValues(values, edges); c.factor = shownFactor(sample); c.outdated = stale() || pending;
            c.unit = edge ? unit : model ? QString("model area") : unit + "²";
            if (edge && shownCheck->target.rule == MeshRule::MaxFreeEdge) c.marker = shownCheck->target.maxEdge;
            text = part(*shownCheck, *c.after, c.outdated ? "Outdated" : before ? "After" : "This check");
            if (const auto t = sampleStatistics(values); t.count)
                text += QString("\nSmallest %1, mean %2, largest %3, total %4 %5.").arg(shown(t.min * c.factor), shown(t.mean * c.factor), shown(t.max * c.factor), shown(t.sum * c.factor), c.unit);
            if (before) { c.before = binValues(before->samples.values(sample), edges); text += '\n' + part(*before, *c.before, "Before"); }
        } else text = shownCheck ? QString("The free surface is empty.") : QString("Check the mesh target to measure it.");
        plot->setContent(c); distribution->setText(text); distribution->fitHeight(); fit->setEnabled(c.after && !c.outdated);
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
            text = old ? QString(changed() ? "The model changed after this check. Check again." : "A later command may have changed the model. Check again.") : o == "complete" ? "Complete. " + shownCheck->verdict.reason : (o == "unknown" ? "Unknown. " : "Incomplete. ") + shownCheck->verdict.reason;
            mark = old || o != "complete" ? t.warning : t.accent;
        } else if (!pending && text.isEmpty()) text = blocked;
        notice->setText(text); notice->setVisible(!text.isEmpty());
        notice->setStyleSheet(QString("QLabel { border-left: 3px solid %1; background: %2; color: %3; padding: 6px 10px; }").arg(mark.name(), t.raised.name(), t.text.name()));
        notice->fitHeight(); renderDistribution();
    }
    void build(QFormLayout *form)
    {
        const auto label = [](const char *name) {
            auto l = new WrappedLabel; l->setObjectName(name); l->setWordWrap(true); l->setTextFormat(Qt::PlainText); l->setTextInteractionFlags(Qt::TextSelectableByMouse); return l;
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
        samples = new QComboBox; samples->setObjectName("meshDistributionQuantity"); samples->addItems({"Free edges", "Free facets"}); samples->setCurrentIndex(sample == MeshSample::FreeEdgeLength ? 0 : 1);
        form->addRow("Distribution", samples);
        plot = new DistributionPlot; form->addRow(plot);
        distribution = label("meshDistributionSummary"); form->addRow(distribution);
        fit = new QPushButton("Fit bins to this check"); fit->setObjectName("meshDistributionFit"); Theme::setRole(fit, "command", "scan"); form->addRow(fit);
        connect(samples, &QComboBox::activated, this, [this](int i) { sample = i == 0 ? MeshSample::FreeEdgeLength : MeshSample::FreeFacetArea; render(); });
        connect(fit, &QPushButton::clicked, this, [this] {
            if (!shownCheck) return;
            const auto edges = defaultBins(shownCheck->samples.values(sample), shownFactor(sample)); if (!edges.isEmpty()) binsOf(sample) = edges;
            render();
        });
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
void meshTargetFinished(Shell &s, const QString &outcome, bool neutral) { if (auto c = controller(s, false)) c->finished(outcome, neutral); }
void meshTargetStateChanged(Shell &s) { if (auto c = controller(s, false)) c->render(); }
QJsonObject meshTargetRecord(Shell &s)
{
    const auto c = controller(s, false);
    if (!c || !c->shownCheck) return {};
    auto o = meshTargetJson(c->shownCheck->target, c->shownCheck->measure, c->shownCheck->verdict); o["stale"] = c->stale();
    const auto record = [&](const Check &x, bool current) {
        QJsonObject d{{"model_generation", QString::number(x.generation)}, {"state_revision", QString::number(x.revision)}, {"stage", x.stage()}, {"current", current}};
        for (auto k : {MeshSample::FreeEdgeLength, MeshSample::FreeFacetArea}) d[meshSampleName(k)] = distributionJson(k, x.samples, binValues(x.samples.values(k), c->binsOf(k)));
        return d;
    };
    o["distribution"] = record(*c->shownCheck, !c->stale());
    if (c->before) o["before"] = record(*c->before, false);
    return o;
}
