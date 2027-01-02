#include <QScrollArea>
#include "theme.h"
#include "sketchpalette.h"
#include "valueboxplacement.h"
#include "../shell.h"
#include "historybar.h"
#include "../actions.h"
#include "../ribbon.h"
#include "../quickwheel.h"
#include "../theme.h"
#include "../viewporthud.h"
#include <QAction>
#include <QButtonGroup>
#include <QCheckBox>
#include <QEvent>
#include <QFontDatabase>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

namespace {
QString inputCaption(Fluid::SketchInputKind kind)
{
    using Fluid::SketchInputKind;
    switch (kind) {
    case SketchInputKind::Length: return "Length";
    case SketchInputKind::Angle: return "Angle";
    case SketchInputKind::Width: return "Width";
    case SketchInputKind::Height: return "Height";
    case SketchInputKind::Diameter: return "Diameter";
    case SketchInputKind::Value: return "Value";
    case SketchInputKind::Sides: return "Sides";
    case SketchInputKind::Distance: return "Distance";
    case SketchInputKind::Radius: return "Radius";
    case SketchInputKind::Count: return "Count";
    case SketchInputKind::Spacing: return "Spacing";
    case SketchInputKind::Count2: return "Count 2";
    case SketchInputKind::Spacing2: return "Spacing 2";
    }
    return {};
}

// The R4 value kinds show a caption beside their box; the R3 boxes keep
// their unlabelled layout.
bool captioned(Fluid::SketchInputKind kind)
{
    return kind >= Fluid::SketchInputKind::Sides;
}
}

SketchPalette::SketchPalette(QWidget *viewportCentre, Shell *owner)
    : QWidget(viewportCentre), shell(owner)
{
    setObjectName("sketchPalette");
    setMaximumWidth(240);
    // D-253: the palette follows the theme (palette roles track Theme::apply);
    // its buttons take their look from the app's role rules.
    setStyleSheet("QWidget#sketchPalette { background: palette(base); border: 1px solid palette(mid); border-radius: 8px; }");
    auto outer = new QVBoxLayout(this);
    outer->setSizeConstraint(QLayout::SetNoConstraint);
    outer->setContentsMargins(0,0,0,0);
    auto scroll = new QScrollArea;
    scroll->setObjectName("sketchPaletteScroll");
    scroll->setFocusPolicy(Qt::NoFocus);
    scroll->setFrameShape(QFrame::NoFrame);scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    content = new QWidget;scroll->setWidget(content);outer->addWidget(scroll);
    auto layout = new QVBoxLayout(content);
    layout->setContentsMargins(12, 10, 12, 12);
    layout->setSpacing(6);
    auto caption = [this](const QString &text) { auto label = new QLabel(this); Theme::setCaption(label, text); return label; };
    layout->addWidget(caption("SKETCH PALETTE"));
    layout->addWidget(caption("OPTIONS"));
    auto lineTypes = new QHBoxLayout;
    lineTypes->setSpacing(0);
    auto group = new QButtonGroup(this);
    normal = new QToolButton(this);
    normal->setObjectName("sketchLinetypeNormal");
    normal->setText("Normal");
    construction = new QToolButton(this);
    construction->setObjectName("sketchLinetypeConstruction");
    construction->setText("Construction");
    for (auto button : {normal, construction}) {
        button->setCheckable(true);
        Theme::setRole(button, "segment");
        button->setSizePolicy(QSizePolicy::Expanding, button->sizePolicy().verticalPolicy());
        group->addButton(button);
        lineTypes->addWidget(button, 1);
        connect(button, &QToolButton::clicked, this, [this, button] {
            if (!shell->sketchController)
                return;
            shell->sketchController->setConstruction(button == construction);
            changed();
        });
    }
    layout->addLayout(lineTypes);
    auto look = new QPushButton("Look at sketch plane", this);
    look->setObjectName("sketchLookAt");
    Theme::setRole(look, "command", "scan");
    layout->addWidget(look);
    connect(look, &QPushButton::clicked, this, [this] {
        const auto n = shell->viewport->sketchFrame.n;
        const double direction[] = {n.x, n.y, n.z};
        shell->viewport->standardView(direction);
        refresh();
    });
    struct DisplayOption {
        const char *name;
        const char *label;
        bool Viewport::*flag;
    };
    const DisplayOption options[] = {
        {"sketchShowGrid", "Sketch grid", &Viewport::sketchShowGrid},
        {"sketchShowProfile", "Show profile", &Viewport::sketchShowProfile},
        {"sketchShowPoints", "Show points", &Viewport::sketchShowPoints},
        {"sketchShowDimensions", "Show dimensions", &Viewport::sketchShowDimensions},
        {"sketchShowConstraints", "Show constraints", &Viewport::sketchShowConstraints},
    };
    auto snap = new QCheckBox("Snap", this);
    snap->setObjectName("sketchSnap");
    snap->setChecked(snaps.enabled);
    connect(snap, &QCheckBox::toggled, this, [this](bool on) {
        snaps.enabled = on;
        if (shell->sketchController)
            shell->sketchController->setSnapSettings(snaps);
        changed();
    });
    for (const auto &option : options) {
        auto check = new QCheckBox(option.label, this);
        check->setObjectName(option.name);
        check->setChecked(shell->viewport->*(option.flag));
        layout->addWidget(check);
        if (option.flag == &Viewport::sketchShowGrid)
            layout->addWidget(snap);
        connect(check, &QCheckBox::toggled, this, [this, option](bool on) {
            shell->viewport->*(option.flag) = on;
            shell->viewport->update();
        });
    }
    layout->addWidget(caption("SNAPS"));
    auto snapButtons = new QGridLayout;
    struct SnapOption {
        const char *name;
        const char *label;
        bool Fluid::SnapSettings::*flag;
    };
    const SnapOption snapOptions[] = {
        {"endpoint", "Endpoint", &Fluid::SnapSettings::endpoint},
        {"centre", "Centre", &Fluid::SnapSettings::centre},
        {"midpoint", "Midpoint", &Fluid::SnapSettings::midpoint},
        {"intersection", "Intersection", &Fluid::SnapSettings::intersection},
        {"tangent", "Tangent", &Fluid::SnapSettings::tangent},
        {"nearest", "Nearest", &Fluid::SnapSettings::nearest},
        {"grid", "Grid", &Fluid::SnapSettings::grid},
    };
    int index = 0;
    for (const auto &option : snapOptions) {
        auto button = new QToolButton(this);
        button->setObjectName("sketchSnap_" + QString(option.name));
        button->setText(option.label);
        button->setCheckable(true);
        button->setChecked(snaps.*(option.flag));
        Theme::setRole(button, "segment");
        button->setSizePolicy(QSizePolicy::Expanding, button->sizePolicy().verticalPolicy());
        snapButtons->addWidget(button, index / 2, index % 2);
        ++index;
        connect(button, &QToolButton::toggled, this, [this, option](bool on) {
            snaps.*(option.flag) = on;
            if (shell->sketchController)
                shell->sketchController->setSnapSettings(snaps);
            changed();
        });
    }
    layout->addLayout(snapButtons);
    auto finish = new QPushButton("Finish Sketch", this);
    finish->setObjectName("sketchFinishButton");
    Theme::setRole(finish, "primary", "check");
    finish->setSizePolicy(QSizePolicy::Expanding, finish->sizePolicy().verticalPolicy());
    layout->addWidget(finish);
    connect(finish, &QPushButton::clicked, this, [this] {
        shell->runRibbonAction("design.sketch_finish");
    });

    hint = new QLabel(viewportCentre);
    hint->setObjectName("sketchHint");
    hint->setWordWrap(true);
    hint->setMinimumWidth(0);
    hint->setAttribute(Qt::WA_TransparentForMouseEvents);
    hint->setStyleSheet("background: #1a202c; color: #c9d1de; border: 1px solid #344055; border-radius: 6px; padding: 6px 12px;");
    status = new QLabel(viewportCentre);
    status->setObjectName("sketchStatusChip");
    status->setWordWrap(true);
    status->setMinimumWidth(0);
    status->setAttribute(Qt::WA_TransparentForMouseEvents);
    driven = new QWidget(viewportCentre);
    driven->setObjectName("sketchDrivenOffer");
    driven->setAttribute(Qt::WA_StyledBackground, true);
    driven->setStyleSheet("QWidget#sketchDrivenOffer { background: palette(base); border: 1px solid palette(mid); border-radius: 6px; }");
    auto drivenLayout = new QHBoxLayout(driven);
    drivenLayout->setContentsMargins(6, 6, 6, 6);
    auto makeDriven = new QPushButton("Make driven", driven);
    makeDriven->setObjectName("sketchMakeDriven");
    Theme::setRole(makeDriven, "primary");
    drivenLayout->addWidget(makeDriven);
    connect(makeDriven, &QPushButton::clicked, this, [this] {
        const int value = inputKinds.indexOf(Fluid::SketchInputKind::Value);
        if (!shell->sketchController || value < 0 || value >= inputs.size())
            return;
        auto input = inputs[value];
        const bool committed = shell->sketchController->makeDriven(input->text());
        input->setProperty("sketchInputRejected", !committed);
        if (committed)
            shell->viewport->setFocus();
        else
            input->setFocus();
        changed();
    });
    auto cancel = new QPushButton("Cancel", driven);
    cancel->setObjectName("sketchCancelDriven");
    Theme::setRole(cancel, "command");
    drivenLayout->addWidget(cancel);
    connect(cancel, &QPushButton::clicked, this, [this] {
        if (shell->sketchController)
            shell->sketchController->key(Qt::Key_Escape, {});
        shell->viewport->setFocus();
        changed();
    });
    viewportCentre->installEventFilter(this);
    shell->viewport->sketchFocusInput = [this] {
        if (!isVisible() || inputs.isEmpty())
            return false;
        inputs.first()->setFocus(Qt::TabFocusReason);
        inputs.first()->selectAll();
        return true;
    };
    shell->viewport->sketchContextMenu = [this](QPoint point) {
        openContextMenu(point);
    };
    connect(shell->viewport, &QOpenGLWidget::frameSwapped, this, [this] {
        if (isVisible())
            reposition();
    });
    hide();
    hint->hide();
    status->hide();
    driven->hide();
}

void SketchPalette::changed()
{
    if (shell->viewport->sketchChanged)
        shell->viewport->sketchChanged();
    shell->viewport->update();
}

void SketchPalette::refresh()
{
    if (!shell->sketchController || !isVisible())
        return;
    shell->sketchController->setSnapSettings(snaps);
    const auto &view = shell->sketchController->view();
    normal->setChecked(!shell->sketchController->constructionMode());
    construction->setChecked(shell->sketchController->constructionMode());
    bool rebuild = inputs.size() != view.inputs.size();
    for (int i = 0; !rebuild && i < inputKinds.size(); ++i)
        rebuild = inputKinds[i] != view.inputs[i].kind;
    if (rebuild) {
        for (auto input : inputs) {
            input->hide();
            input->setObjectName({});
            input->deleteLater();
        }
        inputs.clear();
        inputKinds.clear();
        for (auto label : inputLabels) {
            label->hide();
            label->setObjectName({});
            label->deleteLater();
        }
        inputLabels.clear();
        labelledInputs = false;
        for (const auto &in : view.inputs)
            labelledInputs |= captioned(in.kind);
        for (int i = 0; i < view.inputs.size(); ++i) {
            auto input = new QLineEdit(parentWidget());
            input->setObjectName("sketchInput_" + QString::number(i));
            input->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
            input->setStyleSheet("QLineEdit { background: #141922; color: #e7ebf3; border: 1px solid #3a465c; border-radius: 4px; padding: 3px 6px; }"
                                 "QLineEdit:focus { border: 1px solid #7fb2ff; }");
            input->setFixedWidth(112);
            input->setAccessibleName(inputCaption(view.inputs[i].kind));
            input->installEventFilter(this);
            if (labelledInputs) {
                auto label = new QLabel(inputCaption(view.inputs[i].kind), parentWidget());
                label->setObjectName("sketchInputLabel_" + QString::number(i));
                label->setAttribute(Qt::WA_TransparentForMouseEvents);
                label->setStyleSheet("background: #1a202c; color: #c9d1de; border: 1px solid #344055; border-radius: 4px; padding: 2px 6px;");
                label->setBuddy(input);
                inputLabels.append(label);
            }
            inputs.append(input);
            inputKinds.append(view.inputs[i].kind);
            connect(input, &QLineEdit::returnPressed, this, [this, input, i] {
                if (!shell->sketchController)
                    return;
                const bool accepted = shell->sketchController->setInput(i, input->text());
                input->setProperty("sketchInputRejected", !accepted);
                const bool committed = accepted && shell->sketchController->key(Qt::Key_Return, {});
                if (committed)
                    shell->viewport->setFocus();
                else
                    input->setFocus();
                changed();
            });
        }
    }
    for (int i = 0; i < inputs.size(); ++i) {
        auto input = inputs[i];
        if (!input->hasFocus() && !input->property("sketchInputRejected").toBool())
            input->setText(view.inputs[i].text);
        auto font = input->font();
        font.setBold(view.inputs[i].locked);
        input->setFont(font);
        input->show();
        input->raise();
        if (i < inputLabels.size()) {
            inputLabels[i]->adjustSize();
            inputLabels[i]->show();
            inputLabels[i]->raise();
        }
    }
    // Placement completes the pick/place phase. The next keys belong to the
    // dimension expression without requiring the user to discover Tab first.
    if (rebuild && inputs.size() == 1 && inputKinds.first() == Fluid::SketchInputKind::Value) {
        inputs.first()->setFocus(Qt::OtherFocusReason);
        inputs.first()->selectAll();
    }
    hint->setText(shell->sketchController->tool() == Fluid::SketchTool::Select
                      ? "Choose a constraint, then pick its geometry; or select geometry first (Shift adds)"
                      : view.hint);
    hint->show();
    hint->raise();
    const auto &solved = shell->sketchController->status();
    QString text = Fluid::sketchStatusName(solved.status) + QString::fromUtf8(" \xc2\xb7 ") + QString::number(solved.freedoms) + " DOF";
    if (!view.message.isEmpty())
        text += " - " + view.message;
    status->setText(text);
    const QString colour = solved.status == Fluid::SketchStatus::FullyConstrained ? "#ffffff" :
        solved.status == Fluid::SketchStatus::Conflicting || solved.status == Fluid::SketchStatus::Redundant ? "#ff6b6b" : "#5aa9ff";
    status->setStyleSheet("background: #1a202c; color: " + colour + "; border: 1px solid " + colour + "; border-radius: 6px; padding: 5px 8px;");
    status->show();
    status->raise();
    driven->setVisible(view.offerDriven);
    if (view.offerDriven)
        driven->raise();
    reposition();
    raise();
}

QSize SketchPalette::sizeHint() const
{
    return QSize(240,content?content->sizeHint().height():0);
}

void SketchPalette::reposition()
{
    auto centre = parentWidget();
    shell->layoutDesignOverlays();
    if (!shell->sketchController)
        return;
    const auto &view = shell->sketchController->view();
    for (int i = 0; i < inputs.size() && i < view.inputs.size(); ++i) {
        const auto pixel = shell->viewport->sketchPixel(view.inputs[i].anchor).toPoint();
        const auto anchor = shell->viewport->mapTo(centre, pixel);
        QPoint position = anchor - QPoint(inputs[i]->width() / 2, inputs[i]->height() / 2);
        if (view.inputs[i].kind == Fluid::SketchInputKind::Diameter) {
            // Match the viewport's 96 projected circle segments, including rotated planes.
            const QRect available(shell->viewport->mapTo(centre, QPoint()), shell->viewport->size());
            const bool hasBounds = !view.pendingCurves.isEmpty();
            QRectF bounds;
            if (hasBounds) {
                const auto &curve = view.pendingCurves.first();
                const QPointF origin = shell->viewport->sketchPixel(curve.centre) + available.topLeft();
                bounds = QRectF(origin, QSizeF());
                for (int step = 0; step <= 96; ++step) {
                    const double angle = 2 * M_PI * step / 96;
                    const QPointF point = shell->viewport->sketchPixel(curve.centre + QPointF(std::cos(angle), std::sin(angle)) * curve.radius) + available.topLeft();
                    bounds.setLeft(qMin(bounds.left(), point.x()));
                    bounds.setRight(qMax(bounds.right(), point.x()));
                    bounds.setTop(qMin(bounds.top(), point.y()));
                    bounds.setBottom(qMax(bounds.bottom(), point.y()));
                }
            }
            position = Fluid::placeDiameterBox(anchor, inputs[i]->size(), available, hasBounds, bounds);
        }
        if (labelledInputs) {
            // Captioned boxes stack under the first anchor so captions never
            // overlap the neighbouring box.
            const auto first = shell->viewport->mapTo(centre, shell->viewport->sketchPixel(view.inputs.first().anchor).toPoint());
            position = first + QPoint(0, i * (inputs[i]->height() + 4)) - QPoint(0, inputs[i]->height() / 2);
        }
        inputs[i]->move(position);
        if (i < inputLabels.size()) {
            auto label = inputLabels[i];
            label->move(position.x() - label->width() - 4, position.y() + (inputs[i]->height() - label->height()) / 2);
        }
    }
    if (view.offerDriven && !view.inputs.isEmpty()) {
        driven->adjustSize();
        const auto pixel = shell->viewport->sketchPixel(view.inputs.last().anchor).toPoint();
        driven->move(shell->viewport->mapTo(centre, pixel) + QPoint(0, 22));
    }
}

bool SketchPalette::eventFilter(QObject *object, QEvent *event)
{
    if (object == parentWidget() && event->type() == QEvent::Resize && isVisible())
        reposition();
    auto input = qobject_cast<QLineEdit *>(object);
    if (input && event->type() == QEvent::KeyPress) {
        const auto key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Escape) {
            input->setProperty("sketchInputRejected", false);
            if (shell->sketchController && inputKinds.value(inputs.indexOf(input)) == Fluid::SketchInputKind::Value)
                shell->sketchController->key(Qt::Key_Escape, {});
            shell->viewport->setFocus();
            changed();
            return true;
        }
        if (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) {
            if (!shell->sketchController)
                return true;
            const bool accepted = shell->sketchController->setInput(inputs.indexOf(input), input->text());
            input->setProperty("sketchInputRejected", !accepted);
            const int step = key->key() == Qt::Key_Backtab || key->modifiers().testFlag(Qt::ShiftModifier) ? -1 : 1;
            const int next = Fluid::tabTarget(accepted, inputs.indexOf(input), inputs.size(), step);
            if (next < 0) {
                changed();
                return true;
            }
            inputs[next]->setFocus(Qt::TabFocusReason);
            inputs[next]->selectAll();
            return true;
        }
    }
    return QWidget::eventFilter(object, event);
}

void SketchPalette::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refresh();
}

void SketchPalette::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    for (auto input : inputs)
        input->hide();
    for (auto label : inputLabels)
        label->hide();
    hint->hide();
    status->hide();
    driven->hide();
}

void SketchPalette::openContextMenu(QPoint point)
{
    if (!shell->sketchController)
        return;
    QuickWheel menu(shell);
    menu.setObjectName("sketchContextMenu");
    const auto add = [this, &menu](const QString &id, const QString &title = {}) {
        const auto spec = Actions::find(id);
        if (!spec)
            return;
        auto entry = menu.addAction(title.isEmpty() ? spec->title : title);
        Theme::themed(entry,spec->icon);
        entry->setObjectName(id);
        if (const auto button = shell->ribbon->button(id)) {
            entry->setCheckable(button->isCheckable());
            entry->setChecked(button->isChecked());
        }
        connect(entry, &QAction::triggered, &menu, [this, id] {
            shell->runRibbonAction(id);
        });
    };
    const QStringList tools = Fluid::sketchToolNames();
    for (int i = 0; i < tools.size(); ++i) {
        // The R3 tools keep their short titles; R4 create and edit tools
        // follow in two separated runs with their registry titles. The
        // appended Ellipse sits with the create tools, after Slot.
        if (i == int(Fluid::SketchTool::Ellipse))
            continue;
        const bool early = i <= int(Fluid::SketchTool::Dimension);
        if (i == int(Fluid::SketchTool::CentreRectangle) || i == int(Fluid::SketchTool::Trim))
            menu.addSeparator();
        add("design.sketch_tool_" + tools[i], early ? tools[i].left(1).toUpper() + tools[i].mid(1) : QString());
        if (i == int(Fluid::SketchTool::Slot))
            add("design.sketch_tool_" + tools[int(Fluid::SketchTool::Ellipse)], QString());
    }
    menu.addSeparator();
    for (const auto &spec : Actions::all()) {
        if (!spec.id.startsWith("design.sketch_constraint_"))
            continue;
        const auto button = shell->ribbon->button(spec.id);
        if (button && button->isEnabled())
            add(spec.id);
    }
    add("design.sketch_construction", "Toggle construction");
    add("design.sketch_delete_constraint", "Delete");
    menu.addSeparator();
    add("design.sketch_finish", "Finish Sketch");
    const QStringList ids = {"select","line","rectangle","circle","arc","dimension","trim","finish"};
    for (int i=0; i<ids.size(); ++i) {
        const QString id = i==7 ? "design.sketch_finish" : "design.sketch_tool_" + ids[i];
        auto label = ids[i];
        label[0] = label[0].toUpper();
        menu.bind(i, label, "ev-" + ids[i], menu.findChild<QAction *>(id));
    }
    menu.openWheel(point, "Sketch");
}
