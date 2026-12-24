#include "spinpanel.h"
#include "../shell.h"
#include "../theme.h"
#include "generator.h"
#include "spin.h"
#include "vecmath.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QSaveFile>
#include <cmath>
namespace Fluid {
namespace {
bool axisShown(const Shell &shell) { const auto v = shell.property("spinAxisShown"); return !v.isValid() || v.toBool(); }
QString axisName(const Vec3Expr &a)
{
    return a.x == "1" && a.y == "0" && a.z == "0" ? "Model X" : a.x == "0" && a.y == "1" && a.z == "0" ? "Model Y"
        : a.x == "0" && a.y == "0" && a.z == "1" ? "Model Z" : "Custom";
}
QString speedText(const FluidDesign &d, const SpinField &f)
{
    const auto &s = d.acceleration.spin;
    const double shown = s.unit == "rpm" ? f.omega * 30 / M_PI : s.unit == "deg/s" ? f.omega * 180 / M_PI : f.omega;
    return QString("ω = %1 %2").arg(shown, 0, 'g', 6).arg(s.unit);
}
void paint(Shell &shell, QPainter &p)
{
    auto &view = *shell.viewport;
    view.setProperty("spinPainted", false);
    if (!shell.designMode || !axisShown(shell) || !shell.design.acceleration.spin.enabled)
        return;
    const auto f = spinField(shell.design);
    const auto &g = view.designScene();
    if (!f.error.isEmpty() || g.triangles.isEmpty())
        return;
    // Along the axis: the reach of the drawn geometry and a margin. Across: a ring inside it.
    const Vec3 low{g.low[0], g.low[1], g.low[2]}, high{g.high[0], g.high[1], g.high[2]};
    double from = INFINITY, to = -INFINITY, wide = 0;
    for (int k = 0; k < 8; ++k) {
        const auto y = Vec3{k & 1 ? high.x : low.x, k & 2 ? high.y : low.y, k & 4 ? high.z : low.z} - f.origin;
        const double s = dot(y, f.axis);
        from = std::min(from, s);
        to = std::max(to, s);
        wide = std::max(wide, norm(y - f.axis * s));
    }
    const double length = to - from;
    const auto pixel = [&](const Vec3 &x, QPointF *at) { const double q[3]{x.x, x.y, x.z}; return view.projectPoint(q, at); };
    const auto colour = Theme::tokens(Theme::current()).warning;
    QPointF a, b;
    if (!pixel(f.origin + f.axis * (from - 0.12 * length), &a) || !pixel(f.origin + f.axis * (to + 0.12 * length), &b))
        return;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(colour, 2, Qt::DashLine));
    p.drawLine(a, b);
    if (QPointF o; pixel(f.origin, &o)) {
        p.setPen(QPen(colour, 2));
        p.drawEllipse(o, 4, 4);
    }
    QPointF label = b;
    if (f.active) {
        // Three quarters of a turn in the direction of rotation, right-handed about the axis.
        const auto basis = frame({}, f.axis);
        const Vec3 centre = f.origin + f.axis * (to - 0.1 * length);
        const double radius = 0.45 * wide, turn = f.omega > 0 ? 1.5 * M_PI : -1.5 * M_PI;
        QPolygonF ring;
        for (int i = 0; i <= 48; ++i) {
            const double t = turn * i / 48;
            QPointF at;
            if (pixel(centre + (basis.eu * std::cos(t) + basis.ev * std::sin(t)) * radius, &at)) {
                ring.append(at);
                if (at.x() > label.x())
                    label = at;
            }
        }
        if (ring.size() > 6) {
            p.setPen(QPen(colour, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(ring);
            const auto tip = ring.last();
            auto back = ring[ring.size() - 5] - tip;
            back *= 13 / std::max(1.0, std::hypot(back.x(), back.y()));
            const QPointF side(-back.y() * 0.5, back.x() * 0.5);
            p.drawPolyline(QPolygonF{tip + back + side, tip, tip + back - side});
        }
    }
    const auto text = speedText(shell.design, f);
    const auto metrics = p.fontMetrics();
    QRectF box(label + QPointF(12, -metrics.height()), QSizeF(metrics.horizontalAdvance(text) + 10, metrics.height() + 4));
    if (box.right() > view.width() - 4)
        box.moveRight(view.width() - 4);
    auto plate = Theme::tokens(Theme::current()).panel;
    plate.setAlpha(215);
    p.setPen(Qt::NoPen);
    p.setBrush(plate);
    p.drawRoundedRect(box, 3, 3);
    p.setPen(Theme::tokens(Theme::current()).text);
    p.drawText(box, Qt::AlignCenter, text);
    p.restore();
    view.setProperty("spinPainted", true);
}
}
void installSpinOverlay(Shell &shell)
{
    // The overlay layout calls this after a frame when the viewport controls are
    // narrowed, so an update on every call would redraw the viewport without end.
    if (shell.viewport->designOverlay)
        return;
    shell.viewport->designOverlay = [&shell](QPainter &p) { paint(shell, p); };
    shell.viewport->update();
}
bool saveSpinReview(Shell &shell, const QString &path, QString *why)
{
    const auto study = generate(shell.design, {false, true});
    const auto bytes = emitDatafile(study);
    if (!study.errors.isEmpty() || bytes.isEmpty()) {
        *why = study.errors.isEmpty() ? "The design has no fluid to write." : study.errors.join("; ");
        return false;
    }
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit())
        return true;
    *why = "Could not write " + path + ": " + file.errorString();
    return false;
}
void buildSpinSection(Shell &shell, QFormLayout *form)
{
    const auto &d = shell.design;
    const auto &s = d.acceleration.spin;
    auto on = new QCheckBox("Steady spin");
    on->setObjectName("spinEnabled");
    on->setChecked(s.enabled);
    form->addRow(on);
    QObject::connect(on, &QCheckBox::toggled, &shell, [&shell](bool checked) {
        auto after = shell.design;
        after.acceleration.spin.enabled = checked;
        shell.applyDesignEdit(after, checked ? "Turn on steady spin" : "Turn off steady spin");
    });
    if (!s.enabled)
        return;
    const auto field = spinField(d);
    auto status = new QLabel(field.error.isEmpty() ? field.active ? QString() : QString("The speed is zero, so the spin has no effect.") : field.error);
    status->setObjectName("spinStatus");
    status->setWordWrap(true);
    // A bad value stays in its field with the reason below; the design keeps the last good one.
    QPointer<QLabel> shown = status;
    const auto commit = [&shell, shown](const std::function<void(SteadySpin &)> &set, const QString &what) {
        auto after = shell.design;
        set(after.acceleration.spin);
        const auto checked = spinField(after);
        if (!checked.error.isEmpty()) {
            if (shown) {
                shown->setText(checked.error + " The design is unchanged.");
                shown->show();
            }
            return false;
        }
        if (after.serialize() != shell.design.serialize())
            shell.applyDesignEdit(after, what);
        else if (shown)
            shown->hide();
        return true;
    };
    const auto text = [&](const QString &label, const QString &name, const QString &value, std::function<void(SteadySpin &, const QString &)> set) {
        auto input = new QLineEdit(value);
        input->setObjectName(name);
        form->addRow(label, input);
        QObject::connect(input, &QLineEdit::editingFinished, &shell, [input, set, label, commit] {
            const auto entered = input->text().trimmed();
            commit([&](SteadySpin &x) { set(x, entered); }, "Set spin " + label.toLower());
        });
        return input;
    };
    auto axis = new QComboBox;
    axis->setObjectName("spinAxis");
    axis->addItems({"Model X", "Model Y", "Model Z", "Custom"});
    const auto named = axisName(s.axis);
    if (named != "Custom" && shell.property("spinAxisCustom").toBool())
        axis->setCurrentText("Custom");
    else
        axis->setCurrentText(named);
    form->addRow("Axis", axis);
    const QVector<QLineEdit *> components{
        text("Axis X", "spinAxisX", s.axis.x, [](auto &x, const QString &v) { x.axis.x = v; }),
        text("Axis Y", "spinAxisY", s.axis.y, [](auto &x, const QString &v) { x.axis.y = v; }),
        text("Axis Z", "spinAxisZ", s.axis.z, [](auto &x, const QString &v) { x.axis.z = v; })};
    const auto reveal = [form, components](bool custom) { for (auto c : components) form->setRowVisible(c, custom); };
    reveal(axis->currentText() == "Custom");
    QObject::connect(axis, &QComboBox::activated, &shell, [&shell, axis, reveal, commit](int i) {
        shell.setProperty("spinAxisCustom", i == 3);
        reveal(i == 3);
        if (i < 3)
            commit([&](SteadySpin &x) { x.axis = {i == 0 ? "1" : "0", i == 1 ? "1" : "0", i == 2 ? "1" : "0"}; }, "Set spin axis");
    });
    const auto length = effectiveUnits(d.units).length;
    const auto suffix = d.units.system == "dimensionless" ? QString() : " (" + length + ")";
    text("Origin X" + suffix, "spinOriginX", s.origin.x, [](auto &x, const QString &v) { x.origin.x = v; });
    text("Origin Y" + suffix, "spinOriginY", s.origin.y, [](auto &x, const QString &v) { x.origin.y = v; });
    text("Origin Z" + suffix, "spinOriginZ", s.origin.z, [](auto &x, const QString &v) { x.origin.z = v; });
    text("Angular speed", "spinSpeed", s.speed, [](auto &x, const QString &v) { x.speed = v; })
        ->setToolTip("Positive turns right-handed about the axis. The sign does not change the equilibrium.");
    auto unit = new QComboBox;
    unit->setObjectName("spinUnit");
    unit->addItems(spinUnits());
    unit->setCurrentText(s.unit);
    form->addRow("Speed unit", unit);
    QObject::connect(unit, &QComboBox::activated, &shell, [unit, commit] {
        const auto chosen = unit->currentText();
        commit([&](SteadySpin &x) { x.unit = chosen; }, "Set spin speed unit");
    });
    form->addRow(status);
    status->setVisible(!status->text().isEmpty());
    auto show = new QCheckBox("Show axis and direction");
    show->setObjectName("spinAxisShown");
    show->setChecked(axisShown(shell));
    form->addRow(show);
    QObject::connect(show, &QCheckBox::toggled, &shell, [&shell](bool checked) {
        shell.setProperty("spinAxisShown", checked);
        shell.viewport->update();
    });
    const auto &model = d.acceleration.model;
    auto tides = new QLabel(model == "gradient" || model == "both" ? "On, a separate field" : "Off");
    tides->setObjectName("spinTides");
    form->addRow("Orbital tides", tides);
    if (!SpinQualified) {
        auto notice = new QLabel(spinNotice());
        notice->setObjectName("spinNotice");
        notice->setWordWrap(true);
        const auto &t = Theme::tokens(Theme::current());
        notice->setStyleSheet(QString("QLabel { background: %1; border: none; border-left: 3px solid %2; padding: 6px 8px; }")
            .arg(t.raised.name(), t.warning.name()));
        notice->setProperty("tone", "warning");
        form->addRow(notice);
        auto save = new QPushButton("Save review datafile...");
        save->setObjectName("spinReview");
        save->setToolTip("Writes an Evolver datafile marked as unqualified, for a check in the CLI. The design and the engine do not change.");
        save->setEnabled(field.active);
        form->addRow(save);
        QObject::connect(save, &QPushButton::clicked, &shell, [&shell, shown] {
            auto path = shell.property("spinReviewPath").toString();   // set by the window test
            if (path.isEmpty())
                path = QFileDialog::getSaveFileName(&shell, "Save review datafile", "spin-review.fe", "Evolver datafile (*.fe)");
            if (path.isEmpty())
                return;
            QString why;
            QGuiApplication::setOverrideCursor(Qt::WaitCursor);
            const bool ok = saveSpinReview(shell, path, &why);
            QGuiApplication::restoreOverrideCursor();
            if (shown) {
                shown->setText(ok ? "Saved " + QDir::toNativeSeparators(path) : why);
                shown->show();
            }
        });
    }
    auto hint = new QLabel("The spin axis passes through the origin in model coordinates. Gravity and tides are held fixed in the turning model.");
    hint->setObjectName("spinHint");
    hint->setWordWrap(true);
    form->addRow(hint);
}
}
