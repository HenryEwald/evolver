#include "tankfamilypanel.h"
#include "tankfamily.h"
#include "units.h"
#include "../responsive.h"
#include "../shell.h"
#include "../theme.h"
#include "../authoring/modeldocument.h"
#include <QDockWidget>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <cmath>

namespace {
using namespace Fluid;
// Exactly the height of its text, so the rows below never overlap it (see meshtargetpanel.cpp).
class StatusLabel : public QLabel {
public:
    void fitHeight() { const int h = heightForWidth(width()); if (h > 0 && (minimumHeight() != h || maximumHeight() != h)) setFixedHeight(h); }
protected:
    void resizeEvent(QResizeEvent *e) override { QLabel::resizeEvent(e); fitHeight(); }
};
class Controller : public QObject {
public:
    Shell &shell;
    bool active = false;
    Id tank, selection;
    QStringList newIds;
    QMap<QString, QString> values;
    FluidDesign document;      // the design the draft started from
    QPointer<StatusLabel> status;
    QPointer<QLabel> capacity;
    QPointer<QPushButton> apply;
    QMap<QString, QPointer<QLineEdit>> inputs;
    explicit Controller(Shell &s) : QObject(&s), shell(s) { setObjectName("tankFamilyController"); }

    void start(const Id &id)
    {
        active = true;
        tank = id;
        selection = shell.designSelection;
        document = shell.design;
        values = tankFamilyValues(document, tank);
        newIds = {Authoring::newAuthorId(), Authoring::newAuthorId(), Authoring::newAuthorId()};
    }
    // Follows the document and the selection; false once the draft is over.
    bool current()
    {
        if (!active)
            return false;
        if (!shell.sketchEditing.isEmpty() || shell.commandDialog
            || (shell.designSelection != selection && (tank.isEmpty() || tankFamilyOf(shell.design, shell.designSelection) != tank))
            || (!tank.isEmpty() && tankFamilyOf(shell.design, tank).isEmpty())) {
            active = false;
            return false;
        }
        selection = shell.designSelection;
        // Another edit or an Undo: a tank's draft starts again from the document, a new tank keeps its values.
        if (!shell.design.sameDocument(document)) {
            document = shell.design;
            if (!tank.isEmpty())
                values = tankFamilyValues(document, tank);
        }
        return true;
    }
    TankFamilyResult result() const { return tankFamily(shell.design, values, tank, newIds); }
    void rebuild() { QMetaObject::invokeMethod(this, [this] { shell.renderDesign(); }, Qt::QueuedConnection); }
    void refresh(bool preview = true)
    {
        const auto r = result();
        const auto &t = Theme::tokens(Theme::current());
        const bool bare = effectiveUnits(shell.design.units).length == "1";
        const QString unit = bare ? QString() : effectiveUnits(shell.design.units).length;
        auto shown = [&](double x) { return QString::number(x, 'g', 4) + (bare ? QString() : " " + unit); };
        if (capacity)
            capacity->setText(r.report.capacity > 0 ? QString::number(r.report.capacity, 'g', 6) + (bare ? QString() : " " + unit + QString(QChar(0x00b3))) : QString("not available"));
        QString text = r.why;
        if (r.design) {
            if (std::isfinite(r.report.wallClear))
                text = "The seed clears the walls by " + shown(r.report.wallClear)
                    + (std::isfinite(r.report.baffleClear) ? " and the baffle by " + shown(r.report.baffleClear) + "." : QString("."));
            else
                text = "The tank is valid. It has no gas start.";
            if (!r.note.isEmpty())
                text += " " + r.note;
        } else
            text += ".";
        if (status) {
            status->setText(text);
            const QColor mark = r.design ? t.finish : t.warning, ink = r.design ? t.text : t.cautionText;
            status->setStyleSheet(QString("QLabel { border-left: 3px solid %1; background: %2; color: %3; padding: 6px 10px; }")
                .arg(mark.name(), t.raised.name(), ink.name()));
            status->fitHeight();
        }
        for (auto it = inputs.cbegin(); it != inputs.cend(); ++it)
            if (it.value()) {
                const bool bad = !r.design && it.key() == r.field;
                it.value()->setProperty("expressionError", bad ? r.why : QString());
                it.value()->setToolTip(bad ? r.why : QString());
            }
        if (apply) {
            const bool changes = r.design && !r.design->sameDocument(shell.design);
            apply->setEnabled(changes);
            apply->setToolTip(r.design ? changes ? QString() : QString("The tank already has these values.") : r.why);
        }
        if (!preview)
            return;
        if (r.design)
            shell.previewDesign(*r.design);
        else
            shell.endDesignPreview();
    }
    void commit()
    {
        const auto r = result();
        if (!r.design) {
            refresh();
            return;
        }
        const bool made = tank.isEmpty();
        tank = selection = shell.designSelection = r.tank;
        document = *r.design;
        values = tankFamilyValues(document, tank);
        shell.applyDesignEdit(*r.design, made ? "Create tank" : "Configure tank");
    }
    void build(QFormLayout *form)
    {
        inputs.clear();
        form->setProperty("compactNumericRows", true);
        const auto &t = Theme::tokens(Theme::current());
        auto section = [&](const QString &title) {
            auto label = new QLabel(title);
            auto font = label->font();
            font.setBold(true);
            label->setFont(font);
            label->setStyleSheet(QString("color: %1; padding-top: 4px;").arg(t.mutedText.name()));
            form->addRow(label);
        };
        section("Tank family");
        for (const auto &field : tankFamilyFields(shell.design, values)) {
            const QString key = field.key;
            if (key == "baffle")
                section("Internal features");
            if (key == "start")
                section("Initial gas region");
            if (field.type == CommandField::Choice) {
                auto box = new QComboBox;
                box->setObjectName("tankField_" + key);
                box->setAccessibleName(field.label);
                box->addItems(field.choices);
                box->setCurrentIndex(field.choices.indexOf(field.value));
                form->addRow(field.label, box);
                connect(box, &QComboBox::activated, this, [this, key, box] {
                    if (key == "template")
                        setTankTemplate(values, box->currentText());
                    else
                        values[key] = box->currentText();
                    rebuild();
                });
            } else if (field.type == CommandField::Check) {
                auto box = new QCheckBox(field.label);
                box->setObjectName("tankField_" + key);
                box->setChecked(field.value == "true");
                form->addRow(box);
                connect(box, &QCheckBox::clicked, this, [this, key](bool on) {
                    values[key] = on ? "true" : "false";
                    rebuild();
                });
            } else {
                auto input = new QLineEdit(field.value);
                input->setObjectName("tankField_" + key);
                input->setAccessibleName(key.startsWith("high_") ? "Upper aspect ratio" : key.startsWith("low_") ? "Lower aspect ratio" : field.label);
                input->setMinimumWidth(Responsive::FieldMin);
                Responsive::alignNumericInput(input);
                inputs[key] = input;
                form->addRow(field.label, input);
                connect(input, &QLineEdit::textEdited, this, [this, key](const QString &text) {
                    values[key] = text;
                    refresh();
                });
            }
        }
        capacity = new QLabel;
        capacity->setObjectName("tankCapacity");
        capacity->setToolTip("The volume inside the walls. The baffle is not subtracted.");
        capacity->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addRow("Capacity", capacity);
        status = new StatusLabel;
        status->setObjectName("tankStatus");
        status->setWordWrap(true);
        status->setTextFormat(Qt::PlainText);
        form->addRow(status);
        auto row = new QWidget;
        auto buttons = new QHBoxLayout(row);
        buttons->setContentsMargins(0, 0, 0, 0);
        auto close = new QPushButton("Close");
        close->setObjectName("tankClose");
        Theme::setRole(close, "command");
        auto reset = new QPushButton("Reset");
        reset->setObjectName("tankReset");
        Theme::setRole(reset, "command");
        apply = new QPushButton("Apply");
        apply->setObjectName("tankApply");
        Theme::setRole(apply, "primary");
        buttons->addWidget(close);
        buttons->addStretch(1);
        buttons->addWidget(reset);
        buttons->addWidget(apply);
        form->addRow(row);
        connect(close, &QPushButton::clicked, this, [this] {
            active = false;
            shell.endDesignPreview();
            rebuild();
            QMetaObject::invokeMethod(this, [this] { shell.layoutDesignOverlays(); }, Qt::QueuedConnection);
        });
        connect(reset, &QPushButton::clicked, this, [this] {
            values = tankFamilyValues(shell.design, tank);
            rebuild();
        });
        connect(apply, &QPushButton::clicked, this, [this] { commit(); });
        refresh(false);
    }
};
Controller *controller(Shell &s, bool create)
{
    auto found = s.findChild<QObject *>("tankFamilyController", Qt::FindDirectChildrenOnly);
    return found ? static_cast<Controller *>(found) : create ? new Controller(s) : nullptr;
}
}
bool openTankFamily(Shell &s)
{
    if (s.commandDialog)
        s.commandDialog->reject();
    controller(s, true)->start(Fluid::tankFamilyOf(s.design, s.designSelection));
    if (s.propertiesCollapsed)
        s.setPropertiesCollapsed(false);
    s.renderDesign();
    s.propertiesDock->show();
    s.propertiesDock->raise();
    s.layoutDesignOverlays();
    // A new tank's draft is the first thing drawn at its size: bring it into view.
    if (controller(s, true)->tank.isEmpty() && s.viewport)
        s.viewport->fit();
    return true;
}
bool tankFamilyFormOpen(Shell &s)
{
    const auto c = controller(s, false);
    return c && c->active;
}
bool buildTankFamilyForm(Shell &s, QFormLayout *form)
{
    auto c = controller(s, false);
    if (!c || !c->current())
        return false;
    c->build(form);
    return true;
}
void refreshTankFamilyPreview(Shell &s)
{
    auto c = controller(s, false);
    if (c && c->active)
        c->refresh();
}
