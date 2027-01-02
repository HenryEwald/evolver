#include "criticalpanel.h"
#include "commandhistory.h"
#include "criticalplot.h"
#include "criticalpoint.h"
#include "actions.h"
#include "docktitle.h"
#include "engine.h"
#include "shell.h"
#include "theme.h"
#include "responsive.h"
#include "fluid/regime.h"
#include "fluid/regimepanel.h"
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDirIterator>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSpinBox>
#include <QTabWidget>
#include <QTabBar>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace Critical {
namespace {

QString num(double v, int digits = 6) { return std::isfinite(v) ? QString::number(v, 'g', digits) : QString("-"); }
bool dark() { return Theme::current() == Theme::Scheme::Dark; }
QLabel *note(const QString &text, const QString &name = {})
{
    auto label = new QLabel(text); label->setWordWrap(true); label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    if (!name.isEmpty()) label->setObjectName(name);
    return label;
}
// FIX-484: what the dock's width must not depend on. A row of buttons wraps, a
// combo box may be narrower than its longest entry, and a plot may shrink.
FlowLayout *wrappingRow(QVBoxLayout *page) { auto row = new FlowLayout; page->addLayout(row); return row; }
void shrinkable(QComboBox *box) { box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon); box->setMinimumContentsLength(8); }
void shrinkable(LinePlot *plot) { plot->setMinimumWidth(200); }

// A dock page that scrolls only up and down: the dock cannot be narrower than
// the page's own minimum and the scroll bar.
class DockPage : public QScrollArea {
public:
    explicit DockPage(QWidget *page) { Responsive::makeVerticalScroll(this); setWidget(page); }
    QSize minimumSizeHint() const override
    {
        const int bar = style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, this);
        return {widget()->minimumSizeHint().width() + bar + 2 * frameWidth(), QScrollArea::minimumSizeHint().height()};
    }
protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (object == widget() && event->type() == QEvent::LayoutRequest) updateGeometry();
        return QScrollArea::eventFilter(object, event);
    }
};
void muted(QLabel *label) { label->setProperty("mutedNote", true); }

// ---- Convergence monitor -------------------------------------------------

struct Source {
    QString name;
    QVector<Trace> traces;
    QString tail;                // an incomplete last line
    QString path; qint64 offset = 0; bool skipLine = false;   // a transcript file
    int changes = 0;
};

class Monitor : public QObject {
public:
    Shell &shell;
    QMap<QString, Source> sources;
    QStringList order;           // first-seen order
    QString latest;              // the source that last gained a sample
    std::function<void()> changed;
    explicit Monitor(Shell &s) : QObject(&s), shell(s) { setObjectName("convergenceMonitor"); }
    Source &source(const QString &name)
    {
        if (!sources.contains(name)) { sources[name].name = name; order << name; }
        return sources[name];
    }
    static bool interesting(const QString &t)
    {
        return t.contains("energy:") || t.contains("gui_point") || t.contains("gui_residual_step") || t.contains("FLUID_SWEEP,");
    }
    static int samples(const Source &s) { int n = 0; for (const auto &t : s.traces) n += t.samples.size(); return n; }
    void feed(const QString &name, const QString &text)
    {
        auto &s = source(name);
        const QString all = s.tail + text;
        if (!interesting(all)) {
            const int cut = all.lastIndexOf('\n');
            s.tail = (cut < 0 ? all : all.mid(cut + 1)).right(4096);
            return;
        }
        const int before = samples(s), traces = s.traces.size();
        s.tail = appendTranscript(s.traces, all).right(4096);
        // Bounded memory: the newest 200 points of a source.
        if (s.traces.size() > 200) s.traces.remove(0, s.traces.size() - 200);
        if (samples(s) != before || s.traces.size() != traces) { latest = name; ++s.changes; notify(); }
    }
    // A command of the applied engine ended: its trace (if it has one) ends too.
    void boundary(const QString &name, const QString &context)
    {
        if (!sources.contains(name)) return;
        auto &s = sources[name];
        if (!s.tail.isEmpty()) { appendTranscript(s.traces, s.tail + "\n"); s.tail.clear(); }
        if (s.traces.isEmpty() || s.traces.last().finished) return;
        auto &t = s.traces.last();
        if (t.label.isEmpty()) t.label = context;
        t.finished = true; ++s.changes; notify();
    }
    // Regime-map workers write their engine's text to transcript files.
    void scan()
    {
        const auto root = regimeWorkRoot(shell);
        if (root.isEmpty()) return;
        QDirIterator it(QDir(root).filePath("runs"), {"mcp-*"}, QDir::Dirs | QDir::NoDotAndDotDot);
        QStringList files;
        while (it.hasNext()) { const auto dir = it.next(); const auto file = QDir(dir).filePath("transcript.txt"); if (QFileInfo::exists(file)) files << file; }
        files.sort();
        for (const auto &file : files) {
            QString name;
            for (const auto &key : order) if (sources[key].path == file) name = key;
            if (name.isEmpty()) {
                int workers = 0; for (const auto &key : order) workers += !sources[key].path.isEmpty();
                name = QString("Regime map worker %1").arg(workers + 1);
                auto &s = source(name); s.path = file;
                // The first read starts at most 8 MB from the end.
                const qint64 size = QFileInfo(file).size();
                if (size > 8 * 1024 * 1024) { s.offset = size - 8 * 1024 * 1024; s.skipLine = true; }
            }
            auto &s = sources[name];
            QFile f(file);
            if (!f.open(QIODevice::ReadOnly)) continue;
            if (f.size() < s.offset) { s.offset = 0; s.traces.clear(); s.tail.clear(); }
            if (f.size() == s.offset || !f.seek(s.offset)) continue;
            QByteArray bytes = f.read(4 * 1024 * 1024);
            s.offset += bytes.size();
            if (s.skipLine) { const int cut = bytes.indexOf('\n'); if (cut < 0) continue; bytes = bytes.mid(cut + 1); s.skipLine = false; }
            feed(name, QString::fromUtf8(bytes));
        }
    }
    void clear() { sources.clear(); order.clear(); latest.clear(); notify(); }
    void notify() { if (changed) changed(); }
};

// The monitor and the panel are found through a Shell property, not
// findChild: the engine's printed text reaches the monitor chunk by chunk.
Monitor *existingMonitor(Shell &s) { return static_cast<Monitor *>(s.property("criticalMonitor").value<QObject *>()); }
Monitor &monitor(Shell &s)
{
    if (auto m = existingMonitor(s)) return *m;
    auto m = new Monitor(s); s.setProperty("criticalMonitor", QVariant::fromValue<QObject *>(m));
    QObject::connect(m, &QObject::destroyed, &s, [&s] { s.setProperty("criticalMonitor", QVariant()); });
    return *m;
}

QString statusText(const Trace &t, TraceState state)
{
    if (state == TraceState::Converged) return "Converged";
    if (state == TraceState::Stalled) return "Stalled";
    return t.finished ? "Ended above tolerance" : "Running";
}

class MonitorView : public QWidget {
public:
    Shell &shell; Monitor &m;
    QComboBox *source, *show; QCheckBox *follow; QTableWidget *table; LinePlot *plot;
    QLineEdit *tolerance; QSpinBox *flat; QLabel *summary; QTimer *poll, *coalesce;
    QVector<int> rows;           // table row -> trace index
    explicit MonitorView(Shell &s) : shell(s), m(monitor(s))
    {
        setObjectName("convergenceView");
        auto layout = new QVBoxLayout(this);
        auto top = wrappingRow(layout);
        source = new QComboBox; source->setObjectName("convergenceSource"); source->setAccessibleName("Convergence source");
        top->addWidget(new QLabel("Source")); shrinkable(source); source->setMinimumContentsLength(20); top->addWidget(source);
        follow = new QCheckBox("Follow newest"); follow->setObjectName("convergenceFollow"); follow->setChecked(true);
        follow->setToolTip("Show the source and point that last gained a step"); top->addWidget(follow);
        show = new QComboBox; show->setObjectName("convergenceShow"); show->addItems({"All points in sequence", "Selected point"});
        top->addWidget(show);
        summary = note("", "convergenceSummary"); layout->addWidget(summary);
        plot = new LinePlot; plot->setObjectName("convergencePlot"); plot->setMinimumHeight(240); shrinkable(plot); plot->setLogY(true);
        plot->setAxisLabels("relax step", "relative change"); plot->setTitle("Convergence");
        plot->setEmptyText("No relax steps yet: run a sweep, a regime map or g");
        layout->addWidget(plot, 2);
        table = new QTableWidget; table->setObjectName("convergenceTable"); table->setColumnCount(5);
        table->setHorizontalHeaderLabels({"Point", "Steps", "Rel. ΔE", "Normal residual", "Status"});
        table->setEditTriggers(QAbstractItemView::NoEditTriggers); table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection); table->verticalHeader()->hide();
        table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        for (int c = 1; c < 5; ++c) table->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
        table->setMinimumHeight(160); layout->addWidget(table, 1);
        auto settings = wrappingRow(layout);
        tolerance = new QLineEdit("1e-7"); tolerance->setObjectName("convergenceTolerance"); tolerance->setMaximumWidth(90);
        tolerance->setToolTip("A point counts as converged when its last relative energy change is below this");
        flat = new QSpinBox; flat->setObjectName("convergenceFlat"); flat->setRange(10, 100000); flat->setValue(100);
        flat->setToolTip("A point counts as stalled when this many steps in a row stay above the tolerance but move the energy less than tolerance × steps in total");
        settings->addWidget(new QLabel("Converged below")); settings->addWidget(tolerance);
        settings->addWidget(new QLabel("Stalled after")); settings->addWidget(flat); settings->addWidget(new QLabel("flat steps"));
        auto clear = new QPushButton("Clear"); clear->setObjectName("convergenceClear"); settings->addWidget(clear);
        Theme::setRole(clear, "caution", "trash-2");
        auto hint = note("Reads the relax steps the engine already prints. The relative energy change comes from every relax; "
                         "the normal residual (|velocity · normal|, scaled by its first value) appears where the run prints it: "
                         "regime-map existence relaxes print it every 10 steps.");
        muted(hint); layout->addWidget(hint);
        coalesce = new QTimer(this); coalesce->setSingleShot(true); coalesce->setInterval(250);
        connect(coalesce, &QTimer::timeout, this, [this] { refresh(); });
        poll = new QTimer(this); poll->setInterval(1000);
        connect(poll, &QTimer::timeout, this, [this] { m.scan(); });
        m.changed = [this] { if (isVisible() && !coalesce->isActive()) coalesce->start(); };
        connect(source, &QComboBox::activated, this, [this] { follow->setChecked(false); refresh(); });
        connect(show, &QComboBox::activated, this, [this] { refresh(); });
        connect(follow, &QCheckBox::toggled, this, [this] { refresh(); });
        connect(tolerance, &QLineEdit::editingFinished, this, [this] { refresh(); });
        connect(flat, &QSpinBox::valueChanged, this, [this] { refresh(); });
        connect(clear, &QPushButton::clicked, this, [this] { m.clear(); refresh(); });
        connect(table, &QTableWidget::itemSelectionChanged, this, [this] {
            if (table->signalsBlocked()) return;
            follow->setChecked(false); show->setCurrentIndex(1); drawPlot();
        });
    }
    double tol() const { bool ok = false; const double t = tolerance->text().toDouble(&ok); return ok && t > 0 ? t : 1e-7; }
    void showEvent(QShowEvent *e) override { QWidget::showEvent(e); m.scan(); poll->start(); refresh(); }
    void hideEvent(QHideEvent *e) override { QWidget::hideEvent(e); poll->stop(); }
    const Source *current() const { const auto key = source->currentData().toString(); return m.sources.contains(key) ? &m.sources[key] : nullptr; }
    void refresh()
    {
        const QSignalBlocker block(source);
        QString key = source->currentData().toString();
        if (follow->isChecked() && !m.latest.isEmpty()) key = m.latest;
        source->clear();
        for (const auto &name : m.order) source->addItem(QString("%1 (%2 points)").arg(name).arg(m.sources[name].traces.size()), name);
        source->setCurrentIndex(std::max(0, source->findData(key)));
        fillTable();
        drawPlot();
    }
    void fillTable()
    {
        const QSignalBlocker block(table);
        const auto *s = current(); rows.clear();
        const int previous = table->currentRow();
        table->setRowCount(0);
        if (!s) { summary->setText("Nothing has printed relax steps yet."); return; }
        int converged = 0, stalled = 0, running = 0;
        for (int i = 0; i < s->traces.size(); ++i) {
            const auto &t = s->traces[i];
            const auto state = traceState(t, tol(), flat->value());
            converged += state == TraceState::Converged; stalled += state == TraceState::Stalled; running += state == TraceState::Running && !t.finished;
            const auto last = t.samples.isEmpty() ? Residual{} : t.samples.last();
            double normal = NAN; for (int k = t.samples.size() - 1; k >= 0 && !std::isfinite(normal); --k) normal = t.samples[k].normal;
            const int row = table->rowCount(); table->insertRow(row); rows.append(i);
            const QStringList cells{t.label.isEmpty() ? QString("Point %1").arg(i + 1) : t.label, QString::number(t.samples.size()),
                                    num(std::fabs(last.relativeChange), 3), num(normal, 3), statusText(t, state)};
            for (int c = 0; c < cells.size(); ++c) {
                auto item = new QTableWidgetItem(cells[c]);
                if (c == 4 && state == TraceState::Converged) item->setForeground(typeColor(PointType::Minimum, dark()));
                if (c == 4 && state == TraceState::Stalled) item->setForeground(Theme::tokens(Theme::current()).warning);
                table->setItem(row, c, item);
            }
        }
        summary->setText(QString("%1: %2 points, %3 converged, %4 stalled, %5 running.").arg(s->name).arg(s->traces.size()).arg(converged).arg(stalled).arg(running));
        if (follow->isChecked() && table->rowCount()) table->selectRow(table->rowCount() - 1);
        else if (previous >= 0 && previous < table->rowCount()) table->selectRow(previous);
    }
    void drawPlot()
    {
        const auto *s = current();
        plot->setMarkerY(tol(), "converged below " + num(tol(), 2));
        if (!s || s->traces.isEmpty()) { plot->setSeries({}); return; }
        const auto t = Theme::tokens(Theme::current());
        PlotSeries change{"relative ΔE", {}, t.accent, Qt::SolidLine, 1.5, false};
        PlotSeries normal{"normal residual / first", {}, typeColor(PointType::Saddle, dark()), Qt::DashLine, 1.5, false};
        auto add = [&](const Trace &trace, double offset) {
            double first = NAN;
            for (const auto &r : trace.samples) {
                const double x = offset + r.step;
                const double y = std::fabs(r.relativeChange);
                change.points.append(QPointF(x, std::isfinite(y) && y > 0 ? y : NAN));
                if (std::isfinite(r.normal)) {
                    if (!std::isfinite(first) && r.normal > 0) first = r.normal;
                    normal.points.append(QPointF(x, std::isfinite(first) && r.normal > 0 ? r.normal / first : NAN));
                }
            }
            change.points.append(QPointF(offset + (trace.samples.isEmpty() ? 0 : trace.samples.last().step) + 0.5, NAN));
            normal.points.append(QPointF(change.points.last().x(), NAN));
        };
        const int row = table->currentRow();
        if (show->currentIndex() == 1 && row >= 0 && row < rows.size()) {
            const auto &trace = s->traces[rows[row]];
            add(trace, 0);
            plot->setTitle(trace.label.isEmpty() ? QString("Point %1").arg(rows[row] + 1) : trace.label);
            plot->setAxisLabels("relax step", "relative change");
        } else {
            double offset = 0;
            for (int i = std::max(0, int(s->traces.size()) - 50); i < s->traces.size(); ++i) {
                add(s->traces[i], offset);
                offset += s->traces[i].samples.isEmpty() ? 0 : s->traces[i].samples.last().step;
            }
            plot->setTitle(s->name + ": last " + QString::number(std::min<int>(50, s->traces.size())) + " points in sequence");
            plot->setAxisLabels("relax step (all points)", "relative change");
        }
        QVector<PlotSeries> lines{change};
        bool residual = false; for (const auto &p : normal.points) residual |= std::isfinite(p.y());
        if (residual) lines.append(normal);
        plot->setSeries(lines);
    }
};

// ---- Stability panel -----------------------------------------------------

enum class Op { None, Classify, PutBack, Mode, Restore, Perturb, Load };

class Panel : public QWidget {
public:
    Shell &shell;
    QTemporaryDir dir;
    Op pending = Op::None; QString pendingPath, pendingSession; quint64 pendingGeneration = 0;
    QString session, ownSurface; quint64 generation = 0, ownRevision = 0;
    // Classify
    std::optional<ClassifyResult> last; Verdict now; bool stale = false; QString classifyMessage;
    // Modes and perturb
    bool saved = false, displaced = false; int shownMode = 0; QString modeMessage;   // shownMode: 0 while no mode is shown
    std::optional<PerturbResult> perturb; QString perturbMessage;
    QVector<Sample> samples;
    Thresholds thresholds;

    QTabWidget *tabs;
    QLabel *verdict, *certificate, *explanation, *ready, *classifyStatus;
    QCheckBox *linear, *normalModes; QSpinBox *newton, *ritzCount; QPushButton *classify, *putBack; QTableWidget *results;
    QListWidget *modes; QDoubleSpinBox *amplitude; QComboBox *direction; QPushButton *showMode, *restore; QLabel *modeStatus;
    QComboBox *perturbMode; QCheckBox *plus, *minus, *classifySides; QLineEdit *perturbTolerance; QSpinBox *maxSteps;
    QPushButton *perturbRun, *loadPlus, *loadMinus, *perturbRestore; QLabel *perturbStatus, *perturbNote; LinePlot *perturbPlot;
    QComboBox *lambdaSource, *lambdaTheta, *lambdaFamily; QTableWidget *lambdaTable; LinePlot *lambdaPlot; QLabel *lambdaStatus;
    QPushButton *lambdaClear;

    explicit Panel(Shell &s) : shell(s)
    {
        setObjectName("stabilityPanel");
        auto layout = new QVBoxLayout(this);
        tabs = new QTabWidget; tabs->setObjectName("stabilityTabs"); layout->addWidget(tabs);
        tabs->tabBar()->setProperty("accentTabs", true);   // D-253: as designRibbonTabs
        tabs->addTab(classifyTab(), "Classify");
        tabs->addTab(modesTab(), "Modes");
        tabs->addTab(perturbTab(), "Perturb");
        tabs->addTab(lambdaTab(), "λ_min");
        connect(tabs, &QTabWidget::currentChanged, this, [this] { render(); });
        render();
    }

    // ---- building ----
    QWidget *classifyTab()
    {
        auto page = new QWidget; auto layout = new QVBoxLayout(page);
        verdict = new QLabel("Not classified"); verdict->setObjectName("stabilityVerdict"); verdict->setWordWrap(true);
        auto f = verdict->font(); f.setPointSizeF(f.pointSizeF() + 4); f.setBold(true); verdict->setFont(f);
        layout->addWidget(verdict);
        certificate = note("", "stabilityCertificate"); layout->addWidget(certificate);
        explanation = note("Classify point runs a few Newton steps, counts the Hessian's negative, zero and positive "
                           "eigenvalues and finds the lowest ones, then puts the surface back exactly.", "stabilityExplanation");
        layout->addWidget(explanation);
        auto box = new QGroupBox("Check"); auto form = new QFormLayout(box); form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        linear = new QCheckBox("Use linear_metric"); linear->setObjectName("stabilityLinearMetric"); linear->setChecked(true);
        linear->setToolTip("Eigenvalues with the linear interpolation metric, so they approximate the smooth surface's (Evolver manual, linear_metric)");
        normalModes = new QCheckBox("Normal modes only (hessian_normal)"); normalModes->setObjectName("stabilityNormalModes"); normalModes->setChecked(true);
        normalModes->setToolTip("Leaves out tangential vertex motion, which only reshuffles the mesh");
        newton = new QSpinBox; newton->setObjectName("stabilityNewtonSteps"); newton->setRange(1, 10); newton->setValue(3);
        ritzCount = new QSpinBox; ritzCount->setObjectName("stabilityRitzCount"); ritzCount->setRange(1, 20); ritzCount->setValue(5);
        form->addRow(linear); form->addRow(normalModes); form->addRow("Newton steps", newton); form->addRow("Lowest eigenvalues", ritzCount);
        layout->addWidget(box);
        auto buttons = wrappingRow(layout);
        classify = new QPushButton("Classify point"); classify->setObjectName("stabilityClassify"); buttons->addWidget(classify);
        putBack = new QPushButton("Put surface back"); putBack->setObjectName("stabilityPutBack");
        putBack->setToolTip("The last check stopped before it restored the surface; this puts back the copy it saved"); buttons->addWidget(putBack);
        Theme::setRole(classify, "primary", "play");
        Theme::setRole(putBack, "caution", "rotate-ccw");
        ready = note("", "stabilityReady"); muted(ready); layout->addWidget(ready);
        classifyStatus = note("", "stabilityClassifyStatus"); layout->addWidget(classifyStatus);
        results = new QTableWidget; results->setObjectName("stabilityResults"); results->setColumnCount(2);
        results->setHorizontalHeaderLabels({"Quantity", "Engine value"}); results->verticalHeader()->hide();
        results->setEditTriggers(QAbstractItemView::NoEditTriggers); results->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        results->horizontalHeader()->setStretchLastSection(true); results->setMinimumHeight(220);
        layout->addWidget(results, 1);
        connect(classify, &QPushButton::clicked, this, [this] { runClassify(); });
        connect(putBack, &QPushButton::clicked, this, [this] { send(restoreClassifyCommand(engineState(shell.publishedValues())), Op::PutBack); });
        return page;
    }
    QWidget *modesTab()
    {
        auto page = new QWidget; auto layout = new QVBoxLayout(page);
        layout->addWidget(note("Moves the surface along one Hessian eigenvector so you can see the mode. Facets are coloured "
                               "by how far they move along their normal: blue inward, red outward. Restore puts the saved surface "
                               "and its colours back."));
        modes = new QListWidget; modes->setObjectName("stabilityModeList"); modes->setMinimumHeight(110); layout->addWidget(modes);
        auto form = new QFormLayout; form->setRowWrapPolicy(QFormLayout::WrapLongRows); layout->addLayout(form);
        amplitude = new QDoubleSpinBox; amplitude->setObjectName("stabilityAmplitude"); amplitude->setRange(0.001, 2); amplitude->setDecimals(3);
        amplitude->setSingleStep(0.01); amplitude->setValue(0.05); amplitude->setSuffix(" mean edges");
        amplitude->setToolTip("The largest vertex move, in mean edge lengths");
        direction = new QComboBox; direction->setObjectName("stabilityDirection"); direction->addItems({"+ (along the eigenvector)", "− (against it)"});
        shrinkable(direction); form->addRow("Largest move", amplitude); form->addRow("Direction", direction);
        auto buttons = wrappingRow(layout);
        showMode = new QPushButton("Show mode"); showMode->setObjectName("stabilityShowMode"); buttons->addWidget(showMode);
        restore = new QPushButton("Restore surface"); restore->setObjectName("stabilityRestore"); buttons->addWidget(restore);
        Theme::setRole(showMode, "command", "eye");
        Theme::setRole(restore, "caution", "rotate-ccw");
        modeStatus = note("", "stabilityModeStatus"); layout->addWidget(modeStatus);
        layout->addStretch(1);
        connect(showMode, &QPushButton::clicked, this, [this] { runMode(); });
        connect(restore, &QPushButton::clicked, this, [this] { send(restoreCommand(engineState(shell.publishedValues())), Op::Restore); });
        connect(modes, &QListWidget::currentRowChanged, this, [this](int row) { if (row >= 0 && perturbMode->currentIndex() != row) perturbMode->setCurrentIndex(row); render(); });
        return page;
    }
    QWidget *perturbTab()
    {
        auto page = new QWidget; auto layout = new QVBoxLayout(page);
        layout->addWidget(note("Pushes the surface a little along a mode, both ways, relaxes each push with plain g, and "
                               "reports whether it comes back or falls away. The surface is put back afterwards; Load shows "
                               "a side's relaxed result."));
        auto form = new QFormLayout; form->setRowWrapPolicy(QFormLayout::WrapLongRows); layout->addLayout(form);
        perturbMode = new QComboBox; perturbMode->setObjectName("stabilityPerturbMode"); shrinkable(perturbMode); form->addRow("Mode", perturbMode);
        auto sides = new QHBoxLayout;
        plus = new QCheckBox("+"); plus->setObjectName("stabilityPerturbPlus"); plus->setChecked(true);
        minus = new QCheckBox("−"); minus->setObjectName("stabilityPerturbMinus"); minus->setChecked(true);
        sides->addWidget(plus); sides->addWidget(minus); sides->addStretch(1); form->addRow("Sides", sides);
        perturbTolerance = new QLineEdit("1e-7"); perturbTolerance->setObjectName("stabilityPerturbTolerance");
        perturbTolerance->setToolTip("Each relax stops when the relative energy change of one g step is below this");
        maxSteps = new QSpinBox; maxSteps->setObjectName("stabilityPerturbSteps"); maxSteps->setRange(10, 100000); maxSteps->setValue(500);
        classifySides = new QCheckBox("Count negative eigenvalues of each result"); classifySides->setObjectName("stabilityPerturbClassify"); classifySides->setChecked(true);
        form->addRow("Stop below", perturbTolerance); form->addRow("At most", maxSteps); form->addRow(classifySides);
        auto buttons = wrappingRow(layout);
        perturbRun = new QPushButton("Perturb and relax"); perturbRun->setObjectName("stabilityPerturbRun"); buttons->addWidget(perturbRun);
        Theme::setRole(perturbRun, "primary", "play");
        // D-253: the two loads are one joined box of commands.
        auto loads = new QWidget; auto loadBox = new QHBoxLayout(loads); loadBox->setContentsMargins(0, 0, 0, 0); loadBox->setSpacing(0);
        loadPlus = new QPushButton("Load +"); loadPlus->setObjectName("stabilityLoadPlus"); loadBox->addWidget(loadPlus);
        loadMinus = new QPushButton("Load −"); loadMinus->setObjectName("stabilityLoadMinus"); loadBox->addWidget(loadMinus);
        loadPlus->setProperty("joined", "left"); loadMinus->setProperty("joined", "right");
        Theme::setRole(loadPlus, "command"); Theme::setRole(loadMinus, "command");
        buttons->addWidget(loads);
        perturbRestore = new QPushButton("Restore"); perturbRestore->setObjectName("stabilityPerturbRestore"); buttons->addWidget(perturbRestore);
        Theme::setRole(perturbRestore, "caution", "rotate-ccw");
        perturbNote = note("", "stabilityPerturbNote"); muted(perturbNote); layout->addWidget(perturbNote);
        perturbStatus = note("", "stabilityPerturbStatus"); layout->addWidget(perturbStatus);
        perturbPlot = new LinePlot; perturbPlot->setObjectName("stabilityPerturbPlot"); perturbPlot->setMinimumHeight(200); shrinkable(perturbPlot);
        perturbPlot->setAxisLabels("relax step", "energy"); perturbPlot->setTitle("Energy while each side relaxes");
        perturbPlot->setEmptyText("Run Perturb and relax to see each side");
        layout->addWidget(perturbPlot, 1);
        connect(perturbRun, &QPushButton::clicked, this, [this] { runPerturb(); });
        connect(loadPlus, &QPushButton::clicked, this, [this] { send(loadSideCommand(engineState(shell.publishedValues()), 1), Op::Load); });
        connect(loadMinus, &QPushButton::clicked, this, [this] { send(loadSideCommand(engineState(shell.publishedValues()), -1), Op::Load); });
        connect(perturbRestore, &QPushButton::clicked, this, [this] { send(restoreCommand(engineState(shell.publishedValues())), Op::Restore); });
        connect(perturbMode, &QComboBox::currentIndexChanged, this, [this](int row) { if (row >= 0 && modes->currentRow() != row) modes->setCurrentRow(row); });
        return page;
    }
    QWidget *lambdaTab()
    {
        auto page = new QWidget; auto layout = new QVBoxLayout(page);
        auto top = wrappingRow(layout);
        lambdaSource = new QComboBox; lambdaSource->setObjectName("stabilityLambdaSource");
        lambdaSource->addItems({"This surface: one sample per Classify", "Regime map points"});
        shrinkable(lambdaSource); lambdaSource->setMinimumContentsLength(20); top->addWidget(lambdaSource);
        lambdaTheta = new QComboBox; lambdaTheta->setObjectName("stabilityLambdaTheta"); top->addWidget(lambdaTheta);
        lambdaFamily = new QComboBox; lambdaFamily->setObjectName("stabilityLambdaFamily"); top->addWidget(lambdaFamily);
        lambdaClear = new QPushButton("Clear samples"); lambdaClear->setObjectName("stabilityLambdaClear"); top->addWidget(lambdaClear);
        Theme::setRole(lambdaClear, "caution", "trash-2");
        lambdaStatus = note("", "stabilityLambdaStatus"); layout->addWidget(lambdaStatus);
        lambdaPlot = new LinePlot; lambdaPlot->setObjectName("stabilityLambdaPlot"); lambdaPlot->setMinimumHeight(220); shrinkable(lambdaPlot); lambdaPlot->setZeroLine(true);
        layout->addWidget(lambdaPlot, 2);
        lambdaTable = new QTableWidget; lambdaTable->setObjectName("stabilityLambdaTable"); lambdaTable->verticalHeader()->hide();
        lambdaTable->setEditTriggers(QAbstractItemView::NoEditTriggers); lambdaTable->setMinimumHeight(140);
        layout->addWidget(lambdaTable, 1);
        connect(lambdaSource, &QComboBox::activated, this, [this] { renderLambda(); });
        connect(lambdaTheta, &QComboBox::activated, this, [this] { renderLambda(); });
        connect(lambdaFamily, &QComboBox::activated, this, [this] { renderLambda(); });
        connect(lambdaClear, &QPushButton::clicked, this, [this] { samples.clear(); renderLambda(); });
        return page;
    }

    // ---- state ----
    bool matched() const
    {
        return shell.engine && shell.generatedStudy && shell.generatedDesignHash == shell.design.sha256Hex()
            && shell.loadedDesignHash == shell.generatedDesignHash && shell.loadedDesignGeneration == shell.engine->stateGeneration;
    }
    StudyHooks hooks() const
    {
        StudyHooks h;
        if (!matched()) return h;
        for (const auto &list : shell.generatedStudy->pinQuantities) h.pins += list;
        h.gapConstant = shell.generatedStudy->gapConstant;
        return h;
    }
    QString notReady() const
    {
        if (!shell.engine) return "No engine is running.";
        if (!shell.haveEngineState()) return "Waiting for the engine's first published state.";
        if (pending != Op::None) return "Waiting for the last check to finish.";
        if (!shell.engine->ready || shell.engine->busy()) return "The engine is running a command.";
        if (!shell.engine->inputContext().isEmpty()) return "The engine is waiting for input.";
        if (!shell.publishedValues().value("model_present").toBool(true)) return "Load a model first.";
        const auto *spec = Actions::find("analysis.eigenprobe");
        if (spec) { const auto status = Actions::availability(*spec, shell.publishedValues(), shell.haveEngineState()); if (!status.usable()) return status.explanation; }
        return {};
    }
    QString surfaceKey() const
    {
        const auto v = shell.publishedValues();
        return v.value("total_energy").toString() + '|' + QString::fromUtf8(QJsonDocument(v.value("counts").toObject()).toJson(QJsonDocument::Compact));
    }
    double perturbTol() const { bool ok = false; const double t = perturbTolerance->text().toDouble(&ok); return ok && t > 0 ? t : 1e-7; }
    bool send(const QString &command, Op op)
    {
        const auto why = notReady();
        if (!why.isEmpty() || !dir.isValid()) { classifyMessage = why; render(); return false; }
        pendingPath = dir.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces) + ".txt");
        // Definitions (and convert_to_quantities) go outside the redirected block.
        const auto lines = command.split('\n');
        const QString lead = lines.size() > 1 ? QStringList(lines.mid(0, lines.size() - 1)).join('\n') + "\n" : QString();
        if (!shell.dispatch(lead + "{ " + lines.last() + "; } >>> " + Actions::quoteString(pendingPath), "Stability")) {
            pendingPath.clear(); classifyMessage = "The engine did not take the command."; render(); return false;
        }
        pending = op; pendingSession = shell.engine->session; pendingGeneration = shell.engine->stateGeneration;
        render();
        return true;
    }
    void reset(const QString &why)
    {
        last.reset(); perturb.reset(); samples.clear(); saved = false; displaced = false; shownMode = 0; stale = false;
        classifyMessage = why; modeMessage.clear(); perturbMessage.clear();
        session = shell.engine ? shell.engine->session : QString(); generation = shell.engine ? shell.engine->stateGeneration : 0;
        ownSurface = shell.engine ? surfaceKey() : QString();
    }
    ClassifyOptions asked;   // what the pending Classify was built from
    void runClassify()
    {
        ClassifyOptions &o = asked; o = {};
        o.engine = engineState(shell.publishedValues()); o.study = hooks();
        o.linearMetric = linear->isChecked(); o.normalModes = normalModes->isChecked();
        o.newtonSteps = newton->value(); o.ritzCount = ritzCount->value();
        send(classifyCommand(o), Op::Classify);
    }
    double selectedLambda(int *mode) const
    {
        const int row = modes->currentRow();
        if (!last || row < 0 || row >= last->ritz.size()) return NAN;
        *mode = row + 1; return last->ritz[row];
    }
    void runMode()
    {
        int mode = 0; const double lambda = selectedLambda(&mode);
        if (!std::isfinite(lambda)) return;
        ModeOptions o; o.engine = engineState(shell.publishedValues()); o.study = hooks();
        o.lambda = lambda; o.mode = mode; o.amplitude = amplitude->value(); o.sign = direction->currentIndex() == 0 ? 1 : -1;
        o.linearMetric = last->linearMetric; o.normalModes = last->normalModes; o.saved = saved;
        send(modeCommand(o), Op::Mode);
    }
    void runPerturb()
    {
        int mode = 0; const double lambda = selectedLambda(&mode);
        if (!std::isfinite(lambda) || (!plus->isChecked() && !minus->isChecked())) return;
        PerturbOptions o; o.engine = engineState(shell.publishedValues()); o.study = hooks();
        o.lambda = lambda; o.mode = mode; o.amplitude = amplitude->value(); o.plus = plus->isChecked(); o.minus = minus->isChecked();
        o.tolerance = perturbTol(); o.maxSteps = maxSteps->value(); o.classify = classifySides->isChecked();
        o.linearMetric = last->linearMetric; o.normalModes = last->normalModes; o.saved = saved;
        send(perturbCommand(o), Op::Perturb);
    }

    // ---- engine hooks ----
    void finished(const QString &outcome)
    {
        // A user's own command, or a query the shell queued behind ours, ends
        // here too: the panel's buttons follow the engine back to idle.
        if (pending == Op::None) { render(); return; }
        const Op op = pending; pending = Op::None;
        QString text;
        { QFile file(pendingPath); if (file.open(QIODevice::ReadOnly)) text = QString::fromUtf8(file.readAll()); }
        QFile::remove(pendingPath); pendingPath.clear();
        if (!shell.engine || outcome == "engine replaced" || shell.engine->session != pendingSession || shell.engine->stateGeneration != pendingGeneration) {
            reset(outcome == "engine replaced" ? "The engine was replaced; classify again." : "The model changed while the check ran; classify again.");
            render(); return;
        }
        session = shell.engine->session; generation = shell.engine->stateGeneration; ownRevision = shell.engine->stateRevision; ownSurface = surfaceKey();
        const bool ok = outcome == "ok";
        switch (op) {
        case Op::Classify: {
            const auto r = parseClassify(text, thresholds.zero, asked);
            if (r.valid) {
                last = r; now = Critical::verdict(r, thresholds); stale = false;
                classifyMessage = r.restored ? QString("Checked at revision %1; the surface was put back.").arg(ownRevision)
                                             : "The surface was not put back: " + (r.error.isEmpty() ? QString("press Put surface back.") : r.error);
                Sample s; s.vertices = r.vertices; s.facets = r.facets; s.meanEdge = r.meanEdge; s.lambdaMin = r.lambdaMin;
                s.linearMetric = r.linearMetric; s.type = now.type; s.energy = r.energy;
                samples.append(s);
                perturb.reset(); perturbMessage.clear();
                if (!displaced) saved = false;
            } else {
                classifyMessage = "Classify did not finish: " + (r.error.isEmpty() ? QString("the engine stopped with %1.").arg(outcome) : r.error);
                if (r.restored) classifyMessage += " The surface was put back.";
                else last = r;   // keeps Put surface back visible
            }
            if ((!ok || r.restoreTried) && !r.restored) classifyMessage += " Press Put surface back to restore the copy it saved.";
            break;
        }
        case Op::PutBack: {
            const auto r = parseRestore(text);
            classifyMessage = r.restored ? "The surface was put back." : "Could not put the surface back: " + r.error;
            if (r.restored && last) last->restored = true;
            break;
        }
        case Op::Mode: {
            const auto r = parseMode(text);
            if (text.contains("gui_cp_restore_failed")) { modeMessage = "The mesh changed since the surface was saved; Classify again."; saved = false; displaced = false; break; }
            saved = true; displaced = true;
            shownMode = r.valid ? r.mode : 0;
            if (r.valid) {
                modeMessage = QString("Mode %1 (λ %2): largest move %3 mean edges, energy change %4.").arg(r.mode).arg(num(r.lambda)).arg(num(r.moved, 3)).arg(num(r.energyChange));
                if (!r.bins.isEmpty() && r.bins.size() == 5)
                    modeMessage += QString(" Facets: %1 blue, %2 light blue, %3 grey, %4 light red, %5 red.").arg(r.bins[0]).arg(r.bins[1]).arg(r.bins[2]).arg(r.bins[3]).arg(r.bins[4]);
            } else modeMessage = "Show mode did not finish: " + (r.error.isEmpty() ? outcome : r.error) + ". Restore surface puts the saved copy back.";
            break;
        }
        case Op::Restore: {
            const auto r = parseRestore(text);
            if (r.restored) { displaced = false; saved = false; shownMode = 0; modeMessage = perturbMessage = QString("Surface restored (energy %1).").arg(num(r.energy, 12)); }
            else modeMessage = perturbMessage = "Could not restore: " + r.error;
            break;
        }
        case Op::Perturb: {
            const auto r = parsePerturb(text, perturbTol());
            if (text.contains("gui_cp_restore_failed") && r.sides.isEmpty()) { perturbMessage = "The mesh changed since the surface was saved; Classify again."; saved = false; displaced = false; break; }
            saved = true; displaced = !r.restored; shownMode = 0; perturb = r;
            perturbMessage = r.valid ? r.summary : "Perturb did not finish: " + (r.error.isEmpty() ? outcome : r.error) + (r.restored ? QString() : QString(" Restore puts the saved copy back."));
            break;
        }
        case Op::Load: {
            const auto m = QRegularExpression("gui_cp_loaded\\s+(-?\\d+)\\s+(\\S+)").match(text);
            if (m.hasMatch()) { displaced = true; shownMode = 0; perturbMessage = QString("Showing the %1 side's relaxed surface (energy %2). Restore puts the start back.").arg(m.captured(1).toInt() > 0 ? "+" : "−").arg(m.captured(2)); }
            else perturbMessage = "Could not load that side: the mesh changed.";
            break;
        }
        case Op::None: break;
        }
        render();
    }
    void stateChanged()
    {
        if (pending != Op::None || !shell.engine) return;
        if (shell.engine->session != session || shell.engine->stateGeneration != generation) {
            const bool had = last.has_value() || !samples.isEmpty();
            reset(had ? "A new model was loaded; classify again." : QString());
            render(); return;
        }
        if (shell.engine->stateRevision == ownRevision) return;
        ownRevision = shell.engine->stateRevision;
        // A new revision is not always a new surface: the shell's own element
        // and constraint queries publish one too. Only a change in the energy
        // or the element counts the engine publishes makes the verdict stale.
        const auto key = surfaceKey();
        if (key == ownSurface) return;
        ownSurface = key;
        // The user changed the surface. A classification describes the old one;
        // an undisplaced surface is the user's now, so the next mode saves it.
        if (last && last->valid && !stale) { stale = true; }
        if (!displaced) saved = false;
        render();
    }

    // ---- rendering ----
    void render()
    {
        const auto why = notReady();
        const bool idle = why.isEmpty();
        const bool have = last && last->valid && !stale;
        // Classify
        classify->setEnabled(idle);
        ready->setText(idle ? (matched() && hooks().gapConstant != 0 ? "Ready. This study has a gap energy: the check converts quantities and turns the gap off while it runs (R-5)." : QString("Ready."))
                            : why);
        putBack->setVisible(last && !last->restored && pending == Op::None);
        putBack->setEnabled(idle);
        if (last && last->valid) {
            verdict->setText(now.label + (stale ? " (surface changed since)" : QString()));
            verdict->setStyleSheet(QString("color: %1;").arg(typeColor(now.type, dark()).name()));
            certificate->setText(now.certificate);
            explanation->setText(now.explanation);
        } else {
            verdict->setText("Not classified"); verdict->setStyleSheet({});
            certificate->clear();
        }
        classifyStatus->setText(pending == Op::Classify ? QString("Classifying...") : classifyMessage);
        fillResults();
        // Modes
        const int row = modes->currentRow();
        { const QSignalBlocker a(modes), b(perturbMode); modes->clear(); perturbMode->clear();
          if (last && last->valid) for (int i = 0; i < last->ritz.size(); ++i) {
              const double v = last->ritz[i];
              const QString tag = v < -thresholds.zero ? " (negative: energy goes down)" : std::fabs(v) <= thresholds.marginal ? " (near zero)" : QString();
              const auto text = QString("Mode %1: λ = %2%3").arg(i + 1).arg(num(v, 8)).arg(tag);
              modes->addItem(text); perturbMode->addItem(text);
          }
          const int pick = row >= 0 && row < modes->count() ? row : modes->count() ? 0 : -1;
          modes->setCurrentRow(pick); perturbMode->setCurrentIndex(pick); }
        const bool mode = have && modes->currentRow() >= 0;
        showMode->setEnabled(idle && mode);
        showMode->setToolTip(mode ? "Moves the surface along the selected mode (History shows the command)" : stale ? "The surface changed: Classify again" : "Classify first");
        restore->setEnabled(idle && saved && displaced);
        modeStatus->setText(pending == Op::Mode ? QString("Moving along the mode...") : pending == Op::Restore ? QString("Restoring...")
                          : !have && !displaced ? QString(stale ? "The surface changed since the last Classify: classify again to list its modes." : "Classify first to list the modes.") : modeMessage);
        // Perturb
        perturbRun->setEnabled(idle && mode && (plus->isChecked() || minus->isChecked()));
        bool keptPlus = false, keptMinus = false;
        if (perturb) for (const auto &s : perturb->sides) { keptPlus |= s.sign > 0 && s.kept; keptMinus |= s.sign < 0 && s.kept; }
        loadPlus->setEnabled(idle && keptPlus && saved); loadMinus->setEnabled(idle && keptMinus && saved);
        perturbRestore->setEnabled(idle && saved && displaced);
        perturbNote->setText(have && now.type == PointType::NotCritical
                             ? "The last Classify did not find a critical point, so a relax from here mostly finishes the relax; converge first."
                             : have && now.type == PointType::Saddle ? "On a saddle, pushing along a negative mode should fall away on at least one side." : QString());
        perturbStatus->setText(pending == Op::Perturb ? QString("Relaxing each side...") : pending == Op::Load ? QString("Loading...") : perturbMessage);
        drawPerturb();
        renderLambda();
    }
    void fillResults()
    {
        results->setRowCount(0);
        if (!last) return;
        const auto &r = *last;
        auto row = [this](const QString &name, const QString &value) {
            const int at = results->rowCount(); results->insertRow(at);
            results->setItem(at, 0, new QTableWidgetItem(name)); results->setItem(at, 1, new QTableWidgetItem(value));
        };
        QStringList steps; for (double s : r.newtonSteps) steps << num(s, 3);
        row("Newton steps (largest move, mean edges)", steps.isEmpty() ? QString("-") : steps.join(", "));
        row("Hessian inertia (negative / zero / positive)", QString("%1 / %2 / %3").arg(r.negative).arg(r.zero).arg(r.positive));
        row("λ_min", num(r.lambdaMin, 10));
        row("λ nearest zero", num(r.lambdaNearZero, 10));
        QStringList ritz; for (double v : r.ritz) ritz << num(v, 8);
        row("Lowest eigenvalues", ritz.join(", "));
        row("Residual (normal / tangential)", num(r.normalResidual, 4) + " / " + num(r.tangentialResidual, 4));
        row("Energy", num(r.energy, 15) + (std::isfinite(r.restoredEnergy) ? " (after restore " + num(r.restoredEnergy, 15) + ")" : QString()));
        row("Mesh", QString("%1 vertices, %2 edges, %3 facets, mean edge %4").arg(r.vertices).arg(r.edges).arg(r.facets).arg(num(r.meanEdge, 4)));
        row("Settings", QString("linear_metric %1, hessian_normal %2%3").arg(r.linearMetric ? "on" : "off", r.normalModes ? "on" : "off", r.gapOff ? ", gap energy off (R-5)" : ""));
    }
    void drawPerturb()
    {
        if (!perturb || perturb->sides.isEmpty()) { perturbPlot->setSeries({}); perturbPlot->setMarkerY(NAN, {}); return; }
        QVector<PlotSeries> lines;
        for (const auto &s : perturb->sides) {
            PlotSeries line{s.sign > 0 ? "+ side" : "− side", {}, s.sign > 0 ? typeColor(PointType::Saddle, dark()) : Theme::tokens(Theme::current()).accent,
                            s.sign > 0 ? Qt::SolidLine : Qt::DashLine, 2, false};
            if (std::isfinite(s.pushEnergy)) line.points.append(QPointF(0, s.pushEnergy));
            for (int i = 0; i < s.energies.size(); ++i) line.points.append(QPointF(i + 1, s.energies[i]));
            lines.append(line);
        }
        perturbPlot->setSeries(lines);
        perturbPlot->setMarkerY(perturb->startEnergy, "start " + num(perturb->startEnergy, 10));
    }
    void renderLambda()
    {
        const bool regime = lambdaSource->currentIndex() == 1;
        lambdaTheta->setVisible(regime); lambdaFamily->setVisible(regime); lambdaClear->setVisible(!regime);
        lambdaTable->setRowCount(0);
        const auto t = Theme::tokens(Theme::current());
        if (!regime) {
            lambdaTable->setColumnCount(6); lambdaTable->setHorizontalHeaderLabels({"Level", "Vertices", "Mean edge", "λ_min", "Type", "Energy"});
            const auto levels = refinementLevels(samples);
            QVector<double> x, y;
            PlotSeries line{"λ_min", {}, t.accent, Qt::SolidLine, 2, true};
            for (int i = 0; i < samples.size(); ++i) {
                const auto &s = samples[i];
                lambdaTable->insertRow(i);
                const QStringList cells{QString::number(levels.value(i)), QString::number(s.vertices), num(s.meanEdge, 4), num(s.lambdaMin, 8), typeName(s.type), num(s.energy, 12)};
                for (int c = 0; c < cells.size(); ++c) lambdaTable->setItem(i, c, new QTableWidgetItem(cells[c]));
                x.append(levels.value(i)); y.append(s.lambdaMin); line.points.append(QPointF(levels.value(i), s.lambdaMin));
            }
            lambdaPlot->setTitle("λ_min as the mesh refines"); lambdaPlot->setAxisLabels("refinement level (each r halves the mean edge)", "λ_min");
            lambdaPlot->setEmptyText("Classify, refine (r) and classify again to add samples");
            lambdaPlot->setSeries(samples.isEmpty() ? QVector<PlotSeries>{} : QVector<PlotSeries>{line});
            const double cross = zeroCrossing(x, y);
            lambdaPlot->setMarkerX(cross, std::isfinite(cross) ? "λ_min crosses zero" : QString());
            bool mixed = false; for (const auto &s : samples) mixed |= s.linearMetric != samples.first().linearMetric;
            lambdaStatus->setText(samples.isEmpty() ? QString("Each Classify on this model adds one sample. A λ_min that heads for zero as the mesh refines points to a marginal point; one that settles away from zero is a mesh-converged answer.")
                                  : QString("%1 samples on this model%2.").arg(samples.size()).arg(mixed ? "; some used linear_metric and some did not, so their λ values are not comparable" : QString()));
            lambdaTable->resizeColumnsToContents();
            return;
        }
        // Regime map points: lambda_min against V* for one contact angle.
        lambdaTable->setColumnCount(5); lambdaTable->setHorizontalHeaderLabels({"Family", "Points", "Lowest λ_min", "λ_min = 0 near V*", "Negative at"});
        const auto folder = regimeResultsFolder(shell);
        QVector<Fluid::RegimePoint> points;
        for (const auto &name : {"points.csv", "derived-points.csv"}) {
            QFile f(QDir(folder).filePath(name));
            if (!folder.isEmpty() && f.open(QIODevice::ReadOnly) && f.size() < 64 * 1024 * 1024) points += Fluid::regimePointsFromCsv(f.readAll());
        }
        QVector<double> thetas; QStringList families;
        for (const auto &p : points) { if (!thetas.contains(p.theta)) thetas.append(p.theta); if (!families.contains(p.family)) families.append(p.family); }
        std::sort(thetas.begin(), thetas.end());
        { const QSignalBlocker a(lambdaTheta), b(lambdaFamily);
          const auto theta = lambdaTheta->currentData(); const auto family = lambdaFamily->currentData().toString();
          lambdaTheta->clear(); for (double th : thetas) lambdaTheta->addItem(QString("θ %1°").arg(th), th);
          lambdaTheta->setCurrentIndex(std::max(0, lambdaTheta->findData(theta)));
          lambdaFamily->clear(); lambdaFamily->addItem("All families", QString());
          for (const auto &f : families) { const auto *feature = shell.design.feature(f); lambdaFamily->addItem(feature ? feature->name : f, f); }
          lambdaFamily->setCurrentIndex(std::max(0, lambdaFamily->findData(family))); }
        const double theta = lambdaTheta->currentData().toDouble();
        const auto only = lambdaFamily->currentData().toString();
        QVector<PlotSeries> lines; double marker = NAN;
        const QVector<PointType> palette{PointType::Minimum, PointType::Saddle, PointType::Marginal, PointType::NotCritical, PointType::Unknown};
        for (int k = 0; k < families.size(); ++k) {
            const auto &family = families[k];
            if (!only.isEmpty() && family != only) continue;
            QVector<Fluid::RegimePoint> list; for (const auto &p : points) if (p.family == family && p.theta == theta && std::isfinite(p.lambdaMin)) list.append(p);
            if (list.isEmpty()) continue;
            std::sort(list.begin(), list.end(), [](const auto &a, const auto &b) { return a.v < b.v; });
            const auto *feature = shell.design.feature(family);
            PlotSeries line{feature ? feature->name : family, {}, typeColor(palette[k % palette.size()], dark()), Qt::SolidLine, 2, true};
            QVector<double> x, y; double low = INFINITY; QString negative;
            for (const auto &p : list) {
                x.append(p.v); y.append(p.lambdaMin); line.points.append(QPointF(p.v, p.lambdaMin)); low = std::min(low, p.lambdaMin);
                if (p.negative > 0 && negative.isEmpty()) negative = num(p.v, 6);
            }
            // A fold (a turning point of the branch) shows as lambda_min reaching zero.
            const double cross = zeroCrossing(x, y);
            if (!only.isEmpty()) marker = cross;
            lines.append(line);
            const int at = lambdaTable->rowCount(); lambdaTable->insertRow(at);
            const QStringList cells{line.name, QString::number(list.size()), num(low, 6), std::isfinite(cross) ? num(cross, 6) : QString("no crossing"), negative.isEmpty() ? QString("none") : "V* " + negative};
            for (int c = 0; c < cells.size(); ++c) lambdaTable->setItem(at, c, new QTableWidgetItem(cells[c]));
        }
        lambdaPlot->setTitle(QString("λ_min against V* at θ %1°").arg(theta)); lambdaPlot->setAxisLabels("V*", "λ_min");
        lambdaPlot->setEmptyText(folder.isEmpty() ? "No regime map yet: run one from STUDY > MAP" : "No λ_min recorded at this angle");
        lambdaPlot->setSeries(lines);
        lambdaPlot->setMarkerX(marker, std::isfinite(marker) ? "fold: λ_min = 0" : QString());
        lambdaStatus->setText(folder.isEmpty() ? QString("Run a regime map to compare branches.")
                                               : QString("%1 points from the last regime map. A branch whose λ_min reaches zero is at a fold: past it the branch is unstable or ends.").arg(points.size()));
        lambdaTable->resizeColumnsToContents();
    }
};

Panel *panel(Shell &s) { return static_cast<Panel *>(s.property("criticalPanel").value<QObject *>()); }

void addToWindowMenu(Shell &s, QDockWidget *dock)
{
    auto toggle = dock->toggleViewAction();
    Theme::themed(toggle, dock->objectName() == "stabilityDock" ? "shield-half" : "chart-area");
    if (auto panels = s.findChild<QMenu *>("panelsMenu")) panels->addAction(toggle);
}

QDockWidget *placeDock(Shell &s, QDockWidget *dock)
{
    DockTitle::install(dock);
    s.addDockWidget(Qt::RightDockWidgetArea, dock);
    for (auto beside : {s.propertiesDock, s.analysisDock, s.modelPanelDock})
        if (beside && beside != dock) { s.tabifyDockWidget(beside, dock); break; }
    addToWindowMenu(s, dock);
    return dock;
}

QDockWidget *stabilityDock(Shell &s)
{
    if (auto dock = s.findChild<QDockWidget *>("stabilityDock")) return dock;
    auto dock = new QDockWidget("Stability", &s); dock->setObjectName("stabilityDock");
    auto p = new Panel(s); s.setProperty("criticalPanel", QVariant::fromValue<QObject *>(p));
    QObject::connect(p, &QObject::destroyed, &s, [&s] { s.setProperty("criticalPanel", QVariant()); });
    dock->setWidget(new DockPage(p));
    return placeDock(s, dock);
}

QDockWidget *convergenceDock(Shell &s)
{
    if (auto dock = s.findChild<QDockWidget *>("convergenceDock")) return dock;
    auto dock = new QDockWidget("Convergence", &s); dock->setObjectName("convergenceDock");
    dock->setWidget(new DockPage(new MonitorView(s)));
    return placeDock(s, dock);
}

}

bool runAction(Shell &s, const QString &id)
{
    if (!id.startsWith("stability.")) return false;
    if (id == "stability.convergence") { auto dock = convergenceDock(s); dock->show(); dock->raise(); return true; }
    auto dock = stabilityDock(s); dock->show(); dock->raise();
    auto *p = panel(s);
    const QMap<QString, int> tab{{"stability.classify", 0}, {"stability.modes", 1}, {"stability.perturb", 2}, {"stability.track", 3}};
    if (p && tab.contains(id)) p->tabs->setCurrentIndex(tab.value(id));
    if (p && id == "stability.classify" && p->notReady().isEmpty()) p->runClassify();
    else if (p) p->render();
    return true;
}

bool showControl(Shell &s, const QString &object)
{
    if (!object.startsWith("stability") || object.contains('.')) return false;
    auto dock = stabilityDock(s);
    auto *p = panel(s);
    auto *control = p ? p->findChild<QWidget *>(object) : nullptr;
    if (!control) return false;
    dock->show(); dock->raise();
    for (int i = 0; i < p->tabs->count(); ++i)
        if (p->tabs->widget(i)->isAncestorOf(control)) p->tabs->setCurrentIndex(i);
    return true;
}

std::optional<QString> panelValue(Shell &s, const QString &what)
{
    const auto *p = panel(s);
    const bool have = p && p->last && p->last->valid;
    if (what == "verdict") {
        if (!have) return QString("none");
        if (p->stale) return QString("outdated");
        switch (p->now.type) {
        case PointType::NotCritical: return QString("not critical");
        case PointType::Minimum: return QString("minimum");
        case PointType::Saddle: return QString("saddle");
        case PointType::Marginal: return QString("marginal");
        case PointType::Unknown: break;
        }
        return QString("unknown");
    }
    if (what == "mode") return QString::number(p ? p->shownMode : 0);
    if (what == "surface") return QString(p && p->displaced ? "moved" : "own");
    if (what == "perturb") return QString(p && p->perturb && p->perturb->valid ? "done" : "none");
    if (p && p->perturb && p->perturb->valid)
        for (const auto &side : p->perturb->sides)
            if (side.valid && what == (side.sign > 0 ? "plusEnergy" : "minusEnergy")) return QString::number(side.energy, 'g', 17);
    if (!have || p->stale) return std::nullopt;
    if (what == "negative") return QString::number(p->last->negative);
    if (what == "lowest") return QString::number(p->last->lambdaMin, 'g', 17);
    if (what == "newton" && !p->last->newtonSteps.isEmpty()) return QString::number(p->last->newtonSteps.last(), 'g', 17);
    return std::nullopt;
}

void engineFinished(Shell &s, const QString &outcome)
{
    if (auto p = panel(s)) {
        p->finished(outcome);
        // The shell may start a queued query from this same callback; look
        // again once the event loop has settled who holds the engine.
        QTimer::singleShot(0, p, [p] { p->render(); });
    }
    QString context = "Command";
    if (!s.historyRecords.isEmpty()) {
        const auto &record = s.historyRecords.last();
        QString command = record.command.simplified(); if (command.size() > 60) command = command.left(57) + "...";
        context = record.origin.isEmpty() ? command : record.origin + ": " + command;
    }
    if (auto m = existingMonitor(s)) m->boundary("Engine", context);
    if (outcome == "engine replaced")
        if (auto p = panel(s)) { p->reset("The engine was replaced; classify again."); p->render(); }
}

void engineStateChanged(Shell &s) { if (auto p = panel(s)) p->stateChanged(); }

void engineIdle(Shell &s) { if (auto p = panel(s)) p->render(); }

void engineOutput(Shell &s, const QString &text) { monitor(s).feed("Engine", text); }

void childOutput(Shell &s, const QString &source, const QString &text) { monitor(s).feed(source, text); }

int monitorTraceCount(Shell &s, const QString &source)
{
    auto m = existingMonitor(s);
    return m && m->sources.contains(source) ? m->sources[source].traces.size() : 0;
}

}
