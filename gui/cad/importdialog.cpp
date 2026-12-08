#include "importdialog.h"
#include "meshreaders.h"
#include "recognise.h"
#include "refplacement.h"
#include "../fluid/vecmath.h"
#include "../theme.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace Cad {
using Fluid::Vec3;
// A shaded isometric preview of the mesh (display only, sampled to 20000
// triangles), drawn with the metal shading of the mockup.
class MeshPreview : public QWidget {
public:
    explicit MeshPreview(QWidget *parent) : QWidget(parent) { setMinimumSize(260, 200); }
    void setMesh(const TriMesh *m, const QString &up) { mesh = m; upAxis = up; update(); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto tokens = Theme::tokens(Theme::current());
        p.fillRect(rect(), tokens.panel);
        if (!mesh || mesh->t.isEmpty()) {
            p.setPen(tokens.mutedText);
            p.drawText(rect(), Qt::AlignCenter, "Reading...");
            return;
        }
        // Isometric view: x right-down, y left-down, z up.
        const Vec3 ex = Fluid::unit({1, -1, 0}), ey = Fluid::unit({-1, -1, 2}), view = Fluid::unit({1, 1, 1});
        const int stride = std::max(1, int(mesh->t.size() / 20000));
        struct Tri { QPolygonF poly; double depth; double shade; };
        QVector<Tri> tris;
        double lo[2] = {1e300, 1e300}, hi[2] = {-1e300, -1e300};
        for (int i = 0; i < mesh->t.size(); i += stride) {
            Vec3 c[3];
            for (int k = 0; k < 3; ++k)
                c[k] = turnUp(upAxis, mesh->v[mesh->t[i][k]]);
            const Vec3 n = Fluid::unit(Fluid::cross(c[1] - c[0], c[2] - c[0]));
            Tri t;
            for (const auto &q : c) {
                const QPointF s(Fluid::dot(q, ex), -Fluid::dot(q, ey));
                t.poly << s;
                lo[0] = std::min(lo[0], s.x()); hi[0] = std::max(hi[0], s.x());
                lo[1] = std::min(lo[1], s.y()); hi[1] = std::max(hi[1], s.y());
            }
            t.depth = Fluid::dot((c[0] + c[1] + c[2]) * (1.0 / 3), view);
            t.shade = std::fabs(Fluid::dot(n, Fluid::unit({0.3, 0.5, 0.8})));
            tris << t;
        }
        std::sort(tris.begin(), tris.end(), [](const Tri &a, const Tri &b) { return a.depth < b.depth; });
        const double w = hi[0] - lo[0], h = hi[1] - lo[1];
        const double s = 0.9 * std::min(width() / std::max(w, 1e-300), height() / std::max(h, 1e-300));
        p.translate(width() / 2.0, height() / 2.0);
        p.scale(s, s);
        p.translate(-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2);
        p.setPen(Qt::NoPen);
        for (const auto &t : tris) {
            const int g = int(110 + 120 * t.shade);
            p.setBrush(QColor(g, g + 4, g + 10));
            p.drawPolygon(t.poly);
        }
    }
private:
    const TriMesh *mesh = nullptr;
    QString upAxis = "+z";
};

bool isMeshFile(const QString &path) { return meshFormats().contains(QFileInfo(path).suffix().toLower()); }
bool isCadFile(const QString &path) { return QStringList{"step", "stp", "iges", "igs"}.contains(QFileInfo(path).suffix().toLower()); }

QString ImportDialog::formatsLine(bool helper)
{
    return helper ? "Reads STL, OBJ, PLY, STEP and IGES. DXF goes to a sketch."
                  : "Reads STL, OBJ and PLY. STEP and IGES need the CAD import component. DXF goes to a sketch.";
}

QString ImportDialog::fileFilter(bool helper)
{
    QString all = "*.stl *.obj *.ply";
    if (helper)
        all += " *.step *.stp *.iges *.igs";
    return "CAD and mesh files (" + all + ");;STL (*.stl);;OBJ (*.obj);;PLY (*.ply)" + (helper ? QString(";;STEP (*.step *.stp);;IGES (*.iges *.igs)") : QString());
}

QString ImportDialog::guessUnits(const MeshReport &r)
{
    const double extent = std::max({r.boxMax.x - r.boxMin.x, r.boxMax.y - r.boxMin.y, r.boxMax.z - r.boxMin.z});
    return extent > 0 && extent < 5 ? QStringLiteral("m") : QStringLiteral("mm");
}

QStringList ImportDialog::checkLines(const MeshReport &r)
{
    QStringList out;
    out << QString("%1 triangles, %2 vertices").arg(r.triangles).arg(r.vertices);
    out << (r.watertight ? QStringLiteral("Closed surface (watertight)") : QStringLiteral("Not closed"));
    if (r.openEdges)
        out << QString("%1 open edges").arg(r.openEdges);
    if (r.nonManifoldEdges)
        out << QString("%1 non-manifold edges").arg(r.nonManifoldEdges);
    if (r.flipped)
        out << QString("%1 triangles reoriented").arg(r.flipped);
    out << QString("%1 %2").arg(r.components).arg(r.components == 1 ? "body" : "separate bodies");
    for (const auto &w : r.warnings)
        if (!out.contains(w) && !w.contains("open edges") && !w.contains("more than two"))
            out << w;
    return out;
}

ImportDialog::ImportDialog(const QString &file, double lengthSI, QWidget *parent)
    : QDialog(parent), path(file), designLengthSI(lengthSI > 0 ? lengthSI : 1e-3)
{
    setObjectName("cadImportDialog");
    setWindowTitle("Import CAD: " + QFileInfo(file).fileName());
    auto layout = new QHBoxLayout(this);
    auto left = new QVBoxLayout;
    preview = new MeshPreview(this);
    preview->setObjectName("cadImportPreview");
    left->addWidget(preview, 1);
    sizeLabel = new QLabel(this);
    sizeLabel->setObjectName("cadImportSize");
    left->addWidget(sizeLabel);
    layout->addLayout(left, 1);
    auto right = new QVBoxLayout;
    auto form = new QFormLayout;
    unitsBox = new QComboBox(this);
    unitsBox->setObjectName("cadImportUnits");
    for (const QString u : {"mm", "cm", "m", "um", "in", "ft"})
        unitsBox->addItem(u, u);
    form->addRow("Units", unitsBox);
    upBox = new QComboBox(this);
    upBox->setObjectName("cadImportUp");
    for (const QString u : {"+z", "+y", "+x", "-z", "-y", "-x"})
        upBox->addItem(u, u);
    form->addRow("Up axis", upBox);
    placeBox = new QComboBox(this);
    placeBox->setObjectName("cadImportPlace");
    placeBox->addItem("At the file origin", "file");
    placeBox->addItem("Centre on the origin", "centre");
    placeBox->addItem("Base on the XY plane", "base");
    form->addRow("Place", placeBox);
    accuracyBox = new QDoubleSpinBox(this);
    accuracyBox->setObjectName("cadImportAccuracy");
    accuracyBox->setDecimals(3);
    accuracyBox->setRange(0.001, 10);
    accuracyBox->setValue(0.05);
    accuracyBox->setSuffix(" mm");
    accuracyBox->setToolTip("Tessellation accuracy for STEP and IGES; a mesh keeps its own triangles");
    accuracyBox->setEnabled(isCadFile(file));
    form->addRow("Display accuracy", accuracyBox);
    healBox = new QCheckBox("Weld, drop degenerate triangles and fix orientation", this);
    healBox->setObjectName("cadImportHeal");
    healBox->setChecked(true);
    form->addRow("Heal", healBox);
    bodies = new QLabel(this);
    bodies->setObjectName("cadImportBodies");
    form->addRow("Bodies", bodies);
    right->addLayout(form);
    right->addWidget(new QLabel("File check", this));
    checks = new QListWidget(this);
    checks->setObjectName("cadImportChecks");
    right->addWidget(checks, 1);
    progressBar = new QProgressBar(this);
    progressBar->setObjectName("cadImportProgress");
    right->addWidget(progressBar);
    status = new QLabel(this);
    status->setObjectName("cadImportStatus");
    status->setWordWrap(true);
    right->addWidget(status);
    formats = new QLabel(formatsLine(!cadHelperPath().isEmpty()), this);
    formats->setObjectName("cadImportFormats");
    formats->setWordWrap(true);
    right->addWidget(formats);
    buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText("Import");
    buttons->button(QDialogButtonBox::Ok)->setObjectName("cadImportOk");
    buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    right->addWidget(buttons);
    layout->addLayout(right, 1);
    connect(upBox, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
    connect(unitsBox, &QComboBox::currentIndexChanged, this, [this] {
        refresh();
        startFaces();
    });
    connect(&job, &ImportJob::progress, this, [this](int percent, const QString &stage) {
        progressBar->setValue(percent);
        status->setText(stage + "...");
    });
    connect(&job, &ImportJob::finished, this, [this](const RefData &d) {
        if (fromHelper) {
            // STEP and IGES arrive in SI with exact faces; the file's own
            // unit is kept (the box shows it, not editable).
            const QString unit = unitsBox->findData(d.units) >= 0 ? d.units : QStringLiteral("mm");
            const double m = metresPerUnit(unit);
            RefData file = d;
            file.faces.clear();
            for (auto &p : file.mesh.v)
                p = p * (1 / m);
            file.report.boxMin = file.report.boxMin * (1 / m);
            file.report.boxMax = file.report.boxMax * (1 / m);
            loaded = file;
            {
                const QSignalBlocker quiet(unitsBox);
                unitsBox->setCurrentIndex(unitsBox->findData(unit));
            }
            unitsBox->setEnabled(false);
            faces = d.faces;
            facesUnits = unit;
            status->setText(QString("Read with the CAD import component; units from the file (%1).").arg(unit));
            refresh();
            if (!settledOnce) {
                settledOnce = true;
                if (settled)
                    settled();
            }
            return;
        }
        loaded = d;
        {
            const QSignalBlocker quiet(unitsBox);
            unitsBox->setCurrentIndex(unitsBox->findData(guessUnits(d.report)));
        }
        refresh();
        startFaces();
    });
    // Faces are recognised in SI with the chosen units, off the GUI thread;
    // a units change starts again and OK waits for the current units' faces.
    connect(&faceJob, &ImportJob::progress, this, [this](int percent, const QString &stage) {
        progressBar->setValue(percent);
        status->setText(stage + "...");
    });
    connect(&faceJob, &ImportJob::finished, this, [this](const RefData &d) {
        if (facesUnits != units())
            return;
        faces = d.faces;
        status->setText("Units guessed from the size (" + unitsBox->itemText(unitsBox->findData(guessUnits(loaded->report)))
                        + "); check them before importing.");
        refresh();
        if (!settledOnce) {
            settledOnce = true;
            if (settled)
                settled();
        }
    });
    connect(&job, &ImportJob::failed, this, [this](const QString &reason) {
        why = reason;
        status->setText("Cannot import: " + reason);
        progressBar->hide();
        if (settled)
            settled();
    });
    connect(this, &QDialog::rejected, this, [this] {
        job.cancel();
        faceJob.cancel();
    });
    if (isCadFile(file) && !cadHelperPath().isEmpty()) {
        // D-259 Task 12: the helper reads, heals, meshes and maps exact faces.
        fromHelper = true;
        formats->setText(formatsLine(true));
        const auto read = [this] {
            loaded.reset();
            faces.reset();
            why.clear();
            refresh();
            job.startHelper(cadHelperPath(), {}, {path, "", "+z", accuracyBox->value(), healBox->isChecked(), true});
        };
        connect(accuracyBox, &QDoubleSpinBox::editingFinished, this, read);
        connect(healBox, &QCheckBox::toggled, this, read);
        read();
    } else if (isCadFile(file)) {
        why = "STEP and IGES need the CAD import component (evolver-cadimport), which is not installed.";
        status->setText(why);
        progressBar->hide();
    } else if (!isMeshFile(file)) {
        why = "Unsupported file type '." + QFileInfo(file).suffix() + "'. " + formatsLine(false);
        status->setText(why);
        progressBar->hide();
    } else {
        // Read in file units ("m" keeps the numbers); OK converts with the chosen units.
        job.start({file, "m", "+z", 0.05, healBox->isChecked(), false});
    }
    resize(720, 440);
}

ImportDialog::~ImportDialog() = default;

void ImportDialog::startFaces()
{
    if (!loaded)
        return;
    faces.reset();
    facesUnits = units();
    RefData si = data();
    si.faces.clear();
    faceJob.recogniseFaces(si);
    refresh();
}

QString ImportDialog::facesLine(const QVector<RefFace> &faces)
{
    if (faces.isEmpty())
        return "No faces recognised";
    const QPair<Fluid::SurfaceType, const char *> names[] = {
        {Fluid::SurfaceType::Plane, "plane"}, {Fluid::SurfaceType::Cylinder, "cylinder"}, {Fluid::SurfaceType::Cone, "cone"},
        {Fluid::SurfaceType::Sphere, "sphere"}, {Fluid::SurfaceType::Torus, "torus"}, {Fluid::SurfaceType::Freeform, "freeform"}};
    QStringList parts;
    for (const auto &[type, name] : names) {
        int n = 0;
        for (const auto &f : faces)
            n += f.surface.type == type;
        if (n)
            parts << QString("%1 %2").arg(n).arg(n == 1 ? QString(name) : QString(name) + (type == Fluid::SurfaceType::Torus ? "es" : "s"));
    }
    return QString("%1 faces recognised: %2").arg(faces.size()).arg(parts.join(", "));
}

void ImportDialog::refresh()
{
    const bool ok = loaded.has_value() && faces.has_value();
    buttons->button(QDialogButtonBox::Ok)->setEnabled(ok);
    progressBar->setVisible(!ok && why.isEmpty());
    if (!loaded)
        return;
    preview->setMesh(&loaded->mesh, upBox->currentData().toString());
    checks->clear();
    for (const auto &line : checkLines(loaded->report))
        checks->addItem(line);
    checks->addItem(faces ? facesLine(*faces) : QStringLiteral("Recognising faces..."));
    bodies->setText(loaded->report.components == 1 ? QStringLiteral("1 body") : QString("%1 bodies").arg(loaded->report.components));
    const auto &r = loaded->report;
    sizeLabel->setText(QString("Size %1 x %2 x %3 %4")
                           .arg(r.boxMax.x - r.boxMin.x, 0, 'g', 6).arg(r.boxMax.y - r.boxMin.y, 0, 'g', 6)
                           .arg(r.boxMax.z - r.boxMin.z, 0, 'g', 6).arg(unitsBox->currentText()));
}

QString ImportDialog::units() const { return unitsBox->currentData().toString(); }

RefData ImportDialog::data() const
{
    RefData d = loaded.value_or(RefData{});
    const double m = metresPerUnit(units());
    for (auto &p : d.mesh.v)
        p = p * m;
    d.report.boxMin = d.report.boxMin * m;
    d.report.boxMax = d.report.boxMax * m;
    d.units = units();
    if (faces && facesUnits == d.units)
        d.faces = *faces;
    return d;
}

Fluid::ReferenceBody ImportDialog::body() const
{
    Fluid::ReferenceBody b;
    b.name = QFileInfo(path).fileName();
    b.source.path = QFileInfo(path).absoluteFilePath();
    b.source.sha256 = loaded ? loaded->sha256 : QString();
    b.source.format = loaded ? loaded->format : QFileInfo(path).suffix().toLower();
    b.source.units = units();
    b.up = upBox->currentData().toString();
    const QString mode = placeBox->currentData().toString();
    if (loaded && mode != "file") {
        const double m = metresPerUnit(units());
        double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300};
        for (const auto &v : loaded->mesh.v) {
            const Vec3 q = turnUp(b.up, v * m);
            const double c[3] = {q.x, q.y, q.z};
            for (int k = 0; k < 3; ++k) {
                lo[k] = std::min(lo[k], c[k]);
                hi[k] = std::max(hi[k], c[k]);
            }
        }
        const auto text = [this](double si) {
            const double v = si / designLengthSI;
            return QString::number(std::fabs(v) < 1e-12 ? 0.0 : v, 'g', 12);
        };
        b.origin = {text(-(lo[0] + hi[0]) / 2), text(-(lo[1] + hi[1]) / 2), text(mode == "base" ? -lo[2] : -(lo[2] + hi[2]) / 2)};
    }
    return b;
}
}
