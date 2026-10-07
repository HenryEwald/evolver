#include "sketchpalette.h"
#include "../shell.h"
#include "../actions.h"
#include "../ribbon.h"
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

SketchPalette::SketchPalette(QWidget *viewportCentre, Shell *owner)
    : QWidget(viewportCentre), shell(owner)
{
    setObjectName("sketchPalette");
    setFixedWidth(240);
    setStyleSheet("QWidget#sketchPalette { background: #1a202c; border: 1px solid #344055; border-radius: 8px; }"
                  "QToolButton { border: 1px solid #3a465c; border-radius: 4px; padding: 4px; }"
                  "QToolButton:checked { background: #29436b; color: #e7ebf3; }"
                  "QLabel, QCheckBox { color: #d5dbe6; }");
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 12);
    layout->setSpacing(6);
    layout->addWidget(new QLabel("SKETCH PALETTE", this));
    layout->addWidget(new QLabel("OPTIONS", this));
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
    layout->addWidget(new QLabel("SNAPS", this));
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
    finish->setStyleSheet("background: #1f7a48; color: white; border-radius: 6px; padding: 7px;");
    layout->addWidget(finish);
    connect(finish, &QPushButton::clicked, this, [this] {
        shell->runRibbonAction("design.sketch_finish");
    });

    hint = new QLabel(viewportCentre);
    hint->setObjectName("sketchHint");
    hint->setAttribute(Qt::WA_TransparentForMouseEvents);
    hint->setStyleSheet("background: #1a202c; color: #c9d1de; border: 1px solid #344055; border-radius: 6px; padding: 6px 12px;");
    status = new QLabel(viewportCentre);
    status->setObjectName("sketchStatusChip");
    status->setAttribute(Qt::WA_TransparentForMouseEvents);
    driven = new QWidget(viewportCentre);
    driven->setObjectName("sketchDrivenOffer");
    driven->setStyleSheet("background: #1a202c; color: #e7ebf3;");
    auto drivenLayout = new QHBoxLayout(driven);
    drivenLayout->setContentsMargins(6, 6, 6, 6);
    auto makeDriven = new QPushButton("Make driven", driven);
    makeDriven->setObjectName("sketchMakeDriven");
    drivenLayout->addWidget(makeDriven);
    connect(makeDriven, &QPushButton::clicked, this, [this] {
        if (shell->sketchController)
            shell->sketchController->makeDriven();
        shell->viewport->setFocus();
        changed();
    });
    auto cancel = new QPushButton("Cancel", driven);
    cancel->setObjectName("sketchCancelDriven");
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
        for (int i = 0; i < view.inputs.size(); ++i) {
            auto input = new QLineEdit(parentWidget());
            input->setObjectName("sketchInput_" + QString::number(i));
            input->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
            input->setStyleSheet("QLineEdit { background: #141922; color: #e7ebf3; border: 1px solid #3a465c; border-radius: 4px; padding: 3px 6px; }"
                                 "QLineEdit:focus { border: 1px solid #7fb2ff; }");
            input->setFixedWidth(112);
            input->installEventFilter(this);
            inputs.append(input);
            inputKinds.append(view.inputs[i].kind);
            connect(input, &QLineEdit::returnPressed, this, [this, input, i] {
                if (!shell->sketchController)
                    return;
                const bool accepted = shell->sketchController->setInput(i, input->text());
                input->setProperty("sketchInputRejected", !accepted);
                if (accepted)
                    shell->sketchController->key(Qt::Key_Return, {});
                shell->viewport->setFocus();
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
    }
    hint->setText(view.hint);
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
    if (shell->viewport->hud)
        shell->viewport->hud->hide();
    reposition();
    raise();
}

void SketchPalette::reposition()
{
    auto centre = parentWidget();
    const auto cube = ViewCube::layout(shell->viewport->rect());
    const auto cubeBottom = shell->viewport->mapTo(centre, QPoint(0, qRound(cube.cube.bottom())));
    adjustSize();
    move(qMax(0, centre->width() - width() - 14), cubeBottom.y() + 14);
    hint->adjustSize();
    hint->move(qMax(0, (centre->width() - hint->width()) / 2), qMax(0, centre->height() - hint->height() - 14));
    status->adjustSize();
    status->move(12, qMax(0, centre->height() - status->height() - 14));
    if (!shell->sketchController)
        return;
    const auto &view = shell->sketchController->view();
    for (int i = 0; i < inputs.size() && i < view.inputs.size(); ++i) {
        const auto pixel = shell->viewport->sketchPixel(view.inputs[i].anchor).toPoint();
        const auto anchor = shell->viewport->mapTo(centre, pixel);
        QPoint position = anchor - QPoint(inputs[i]->width() / 2, inputs[i]->height() / 2);
        if (view.inputs[i].kind == Fluid::SketchInputKind::Diameter) {
            // Match the viewport's 96 projected circle segments, including rotated planes.
            position = anchor - QPoint(0, inputs[i]->height() + 18);
            const QRect available(shell->viewport->mapTo(centre, QPoint()), shell->viewport->size());
            if (!view.pendingCurves.isEmpty()) {
                const auto &curve = view.pendingCurves.first();
                const QPointF origin = shell->viewport->sketchPixel(curve.centre) + available.topLeft();
                QRectF bounds(origin, QSizeF());
                for (int step = 0; step <= 96; ++step) {
                    const double angle = 2 * M_PI * step / 96;
                    const QPointF point = shell->viewport->sketchPixel(curve.centre + QPointF(std::cos(angle), std::sin(angle)) * curve.radius) + available.topLeft();
                    bounds.setLeft(qMin(bounds.left(), point.x()));
                    bounds.setRight(qMax(bounds.right(), point.x()));
                    bounds.setTop(qMin(bounds.top(), point.y()));
                    bounds.setBottom(qMax(bounds.bottom(), point.y()));
                }
                position.setX(qMax(position.x(), int(std::ceil(bounds.right())) + 18));
                position.setY(qMin(position.y(), int(std::floor(bounds.top())) - inputs[i]->height() - 18));
                if (position.x() + inputs[i]->width() > available.right() + 1 && bounds.left() - inputs[i]->width() - 18 >= available.left())
                    position.setX(int(std::floor(bounds.left())) - inputs[i]->width() - 18);
                if (position.y() < available.top() && bounds.bottom() + 18 + inputs[i]->height() <= available.bottom() + 1)
                    position.setY(int(std::ceil(bounds.bottom())) + 18);
            }
            position.setX(qBound(available.left(), position.x(), qMax(available.left(), available.right() + 1 - inputs[i]->width())));
            position.setY(qBound(available.top(), position.y(), qMax(available.top(), available.bottom() + 1 - inputs[i]->height())));
        }
        inputs[i]->move(position);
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
            shell->viewport->setFocus();
            refresh();
            return true;
        }
        if (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) {
            if (!shell->sketchController)
                return true;
            const bool accepted = shell->sketchController->setInput(inputs.indexOf(input), input->text());
            input->setProperty("sketchInputRejected", !accepted);
            if (!accepted) {
                changed();
                return true;
            }
            const int step = key->key() == Qt::Key_Backtab || key->modifiers().testFlag(Qt::ShiftModifier) ? -1 : 1;
            const int next = (inputs.indexOf(input) + step + inputs.size()) % inputs.size();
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
    hint->hide();
    status->hide();
    driven->hide();
}

void SketchPalette::openContextMenu(QPoint point)
{
    if (!shell->sketchController)
        return;
    QMenu menu;
    const auto add = [this, &menu](const QString &id, const QString &title = {}) {
        const auto spec = Actions::find(id);
        if (!spec)
            return;
        auto entry = menu.addAction(Theme::icon(spec->icon), title.isEmpty() ? spec->title : title);
        entry->setObjectName(id);
        connect(entry, &QAction::triggered, &menu, [this, id] {
            shell->runRibbonAction(id);
        });
    };
    for (const auto &tool : QStringList{"line", "rectangle", "circle", "arc", "dimension"})
        add("design.sketch_tool_" + tool, tool.left(1).toUpper() + tool.mid(1));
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
    menu.exec(point);
}
