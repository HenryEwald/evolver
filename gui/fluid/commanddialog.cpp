#include "../responsive.h"
#include "theme.h"
#include "commanddialog.h"
#include "commandwiring.h"
#include "evaluator.h"
#include "units.h"
#include "../shell.h"
#include "../theme.h"
#include "../viewcube.h"
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

// Task 44: draws `after` in the Design viewport.  `design`, designUndo and
// its clean state are untouched; only the viewport scene changes.
void Shell::previewDesign(const Fluid::FluidDesign &after)
{
    if (!designMode || !viewport)
        return;
    designPreviewing = true;
    QStringList errors;
    viewport->setDesignScene(designViewScene(after, &errors));
}

// Draws the current document again after a preview.
void Shell::endDesignPreview()
{
    if (!designPreviewing)
        return;
    designPreviewing = false;
    if (!designMode || !viewport)
        return;
    QStringList errors;
    viewport->setDesignScene(designViewScene(design, &errors));
}

namespace {
bool isExpression(const Fluid::CommandField &field)
{
    // D-259: Target and Up to face hold names, not expressions.
    return field.type == Fluid::CommandField::Expression && field.key != "name" && field.key != "targets" && field.key != "extent_to";
}
}

CommandDialog::CommandDialog(QWidget *viewportCentre, Shell *owner, Fluid::CommandKind kind,
                             const Fluid::CommandContext &context)
    : QFrame(viewportCentre), shell(owner), state(kind, owner->design, context)
{
    setObjectName("commandDialog");
    setFrameShape(QFrame::StyledPanel);
    setAutoFillBackground(true);
    setFixedWidth(280);
    setFocusPolicy(Qt::StrongFocus);
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 10, 12, 12);
    layout->setSpacing(6);
    auto heading = new QHBoxLayout;
    auto icon = new QLabel(this);
    icon->setPixmap(Theme::icon(state.iconName()).pixmap(20, 20));
    heading->addWidget(icon);
    auto title = new QLabel(state.title(), this);
    title->setObjectName("commandDialogTitle");
    auto font = title->font();
    font.setBold(true);
    title->setFont(font);
    heading->addWidget(title, 1);
    layout->addLayout(heading);
    rows = new QFormLayout;
    rows->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    layout->addLayout(rows);
    reason = new QLabel(this);
    reason->setObjectName("commandDialogReason");
    reason->setWordWrap(true);
    layout->addWidget(reason);
    measurement = new QLabel(this);
    measurement->setObjectName("commandDialogMeasurement");
    measurement->setWordWrap(true);
    measurement->hide();
    layout->addWidget(measurement);
    auto buttons = new QHBoxLayout;
    buttons->addStretch(1);
    ok = new QPushButton("OK", this);
    ok->setObjectName("commandDialogOk");
    auto cancel = new QPushButton("Cancel", this);
    cancel->setObjectName("commandDialogCancel");
    Theme::setRole(ok, "primary");
    Theme::setRole(cancel, "command");
    buttons->addWidget(ok);
    buttons->addWidget(cancel);
    layout->addLayout(buttons);
    connect(ok, &QPushButton::clicked, this, [this] { accept(); });
    connect(cancel, &QPushButton::clicked, this, [this] { reject(); });
    viewportCentre->installEventFilter(this);
    if (shell->viewport)
        shell->viewport->installEventFilter(this);
    buildRows();
    show();
    raise();
    reposition();
    refresh();
    // QA-020: the panel takes the keyboard focus (its first field), so Esc
    // cancels and Enter accepts right after a ribbon click; before, the focus
    // stayed in the Browser or the menu bar and Esc did nothing.
    QWidget *first = this;
    for (QWidget *w = nextInFocusChain(); w && w != this; w = w->nextInFocusChain())
        if (isAncestorOf(w) && w->isEnabled() && w->isVisibleTo(this) && (w->focusPolicy() & Qt::TabFocus)) {
            first = w;
            break;
        }
    first->setFocus(Qt::TabFocusReason);
}

void CommandDialog::buildRows()
{
    while (rows->rowCount() > 0)
        rows->removeRow(0);
    selectionBoxes.clear();
    const auto fields = state.fields();
    QString firstEmpty;
    for (const auto &field : fields) {
        if (field.type == Fluid::CommandField::Selection)
            addSelectionRow(field);
        else
            addRow(field);
        if (field.type == Fluid::CommandField::Selection && field.value.isEmpty() && firstEmpty.isEmpty())
            firstEmpty = field.key;
    }
    // "Liquid fill fraction" is too long a label beside a 160-wide field at 280.
    rows->setRowWrapPolicy(findChild<QComboBox *>("commandField_extent") ? QFormLayout::WrapLongRows : QFormLayout::DontWrapRows);
    if (!selectionBoxes.contains(selecting))
        selecting = firstEmpty;
    highlightSelection();
    adjustSize();
}

namespace {
// Plan 5.2 names the Tube wall rows; the other rows keep the commandField_ prefix.
QString fieldObjectName(const QString &key)
{
    static const QMap<QString, QString> named{{"result", "extrudeResult"}, {"contact_angle", "extrudeContactAngle"},
                                              {"gap_energy", "extrudeGapEnergy"}, {"gap_constant", "extrudeGapConstant"}};
    return named.value(key, "commandField_" + key);
}
}

void CommandDialog::addRow(const Fluid::CommandField &field)
{
    const QString name = fieldObjectName(field.key);
    if (field.type == Fluid::CommandField::Choice && field.key == "operation") {
        // D-259 Task 20: New, Join, Cut, Intersect as a segmented control.
        auto cell = new QWidget(this);
        cell->setObjectName(name);
        auto line = new QHBoxLayout(cell);
        line->setContentsMargins(0, 0, 0, 0);
        line->setSpacing(0);
        for (const auto &choice : field.choices) {
            auto button = new QPushButton(choice, cell);
            button->setObjectName("commandOperation_" + choice);
            button->setCheckable(true);
            button->setChecked(choice == field.value);
            button->setAccessibleName("Operation " + choice);
            Theme::setRole(button, "segment");
            line->addWidget(button);
            connect(button, &QPushButton::clicked, this, [this, cell, choice] {
                for (auto other : cell->findChildren<QPushButton *>())
                    other->setChecked(other->text() == choice);
                state.setValue("operation", choice);
                // Target and the rim rows follow the operation; rebuilt after this click.
                QMetaObject::invokeMethod(this, [this] {
                    buildRows();
                    refresh();
                }, Qt::QueuedConnection);
            });
        }
        rows->addRow(field.label, cell);
        return;
    }
    if (field.type == Fluid::CommandField::Choice) {
        auto box = new QComboBox(this);
        box->setObjectName(name);
        const bool axisSource = field.key == "axis_source";
        if (axisSource) {
            const auto &context = state.context();
            box->setPlaceholderText("Choose an axis");
            box->addItems(field.choices.mid(1));   // The model's first choice denotes a sketch line.
            int selected = context.axisRef.isEmpty() ? -1 : box->findText(field.value);
            for (const auto &sketch : state.before().sketches) {
                if (sketch.id != context.sketch)
                    continue;
                int line = 0;
                for (const auto &entity : sketch.entities) {
                    if (entity.kind != Fluid::EntityKind::Line)
                        continue;
                    const QString type = entity.construction ? "Construction line" : "Sketch line";
                    box->addItem(QString("%1 %2").arg(type).arg(++line), entity.id);
                    box->setItemData(box->count() - 1, Fluid::sketchLineDescription(sketch, entity.id), Qt::ToolTipRole);
                    if (context.axisRef.isEmpty() && entity.id == context.axisEntity)
                        selected = box->count() - 1;
                }
                break;
            }
            box->setCurrentIndex(selected);
        } else {
            box->addItems(field.choices);
            box->setCurrentIndex(field.choices.indexOf(field.value));
        }
        if (field.key == "extent")
            box->setMinimumSize(160, 28);
        connect(box, &QComboBox::activated, this, [this, box, field, axisSource](int index) {
            const auto line = box->itemData(index);
            if (axisSource && line.isValid()) {
                const auto &context = state.context();
                const auto picked = Fluid::routePick(state.kind(), "axis", state.before(), context,
                                                     {context.sketch, line.toInt()}, nullptr);
                if (!picked)
                    return;
                state.setContext(*picked);
                selecting.clear();
            } else {
                state.setValue(field.key, box->currentText());
            }
            // The Extent relabels the value row, and Role limits the Extent choices.
            const bool extent = field.key == "extent" || field.key == "result" || field.key == "rim" || field.key == "pattern" || (field.key == "role" && findChild<QComboBox *>("commandField_extent"));
            if (axisSource || extent) {
                const QString key = field.key;
                QMetaObject::invokeMethod(this, [this, key] {
                    buildRows();
                    refresh();
                    if (auto again = findChild<QWidget *>(fieldObjectName(key)))
                        again->setFocus();
                }, Qt::QueuedConnection);
                return;
            }
            refresh();
        });
        rows->addRow(field.label, box);
        return;
    }
    if (field.type == Fluid::CommandField::Check) {
        auto box = new QCheckBox(field.label, this);
        box->setObjectName(name);
        box->setChecked(field.value == "true");
        connect(box, &QCheckBox::toggled, this, [this, field](bool on) {
            state.setValue(field.key, on ? "true" : "false");
            // Gap energy shows or hides the Gap constant row.
            if (field.key == "gap_energy") {
                QMetaObject::invokeMethod(this, [this] {
                    buildRows();
                    refresh();
                }, Qt::QueuedConnection);
                return;
            }
            refresh();
        });
        rows->addRow(box);
        return;
    }
    auto cell = new QWidget(this);
    auto column = new QVBoxLayout(cell);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(2);
    auto input = new QLineEdit(field.value, cell);
    input->setObjectName(name);
    auto error = new QLabel(cell);
    error->setObjectName(name + "_error");
    error->setWordWrap(true);
    error->hide();
    column->addWidget(input);
    column->addWidget(error);
    if (field.key == "distance" && findChild<QComboBox *>("commandField_extent")) {
        // D-207: the length a volume or fill extent gives, read from the proposal.
        input->setMinimumWidth(160);
        auto derived = new QLabel(cell);
        derived->setObjectName("commandExtentDistance");
        derived->setWordWrap(true);
        derived->setMinimumHeight(20);
        QPalette muted = derived->palette();
        muted.setColor(QPalette::WindowText, Theme::tokens(Theme::current()).mutedText);
        derived->setPalette(muted);
        derived->hide();
        column->addWidget(derived);
    }
    const bool expression = isExpression(field);
    if(expression) Responsive::alignNumericInput(input);
    // An empty Display length means the automatic length (4 x the profile size).
    const bool optional = field.key == "display_length";
    if (optional)
        input->setPlaceholderText("auto: 4 x profile size");
    if (field.key == "targets")
        input->setPlaceholderText("the bodies it touches");
    auto validate = [this, input, error, expression, optional] {
        QString why;
        if (expression && !(optional && input->text().trimmed().isEmpty()))
            Fluid::Evaluator(shell->design).value(input->text(), &why);
        error->setText(why);
        error->setVisible(!why.isEmpty());
        input->setProperty("expressionError", why);
    };
    validate();
    connect(input, &QLineEdit::textChanged, this, [this, field, validate](const QString &text) {
        validate();
        state.setValue(field.key, text);
        refresh();
    });
    rows->addRow(field.label, cell);
}

void CommandDialog::addSelectionRow(const Fluid::CommandField &field)
{
    auto cell = new QWidget(this);
    auto line = new QHBoxLayout(cell);
    line->setContentsMargins(0, 0, 0, 0);
    line->setSpacing(2);
    auto box = new QPushButton(field.value.isEmpty() ? QString("Select") : field.value, cell);
    box->setObjectName(fieldObjectName(field.key));
    box->setCheckable(true);
    box->setProperty("picked", !field.value.isEmpty());
    auto clear = new QToolButton(cell);
    clear->setObjectName(fieldObjectName(field.key) + "_clear");
    clear->setText(QString(QChar(0x00d7)));
    clear->setToolTip("Clear " + field.label);
    clear->setEnabled(!field.value.isEmpty());
    clear->setText(QString());
    clear->setAccessibleName("Clear " + field.label);
    Theme::setRole(box, "command");
    Theme::setRole(clear, "help", "x");
    line->addWidget(box, 1);
    line->addWidget(clear);
    const QString key = field.key;
    connect(box, &QPushButton::clicked, this, [this, key] {
        selecting = key;
        highlightSelection();
    });
    // Queued: the rebuild deletes the button whose signal is running.
    connect(clear, &QToolButton::clicked, this, [this, key] {
        state.clearSelection(key);
        selecting = key;
        QMetaObject::invokeMethod(this, [this] {
            buildRows();
            refresh();
        }, Qt::QueuedConnection);
    });
    selectionBoxes[key] = box;
    rows->addRow(field.label, cell);
}

void CommandDialog::highlightSelection()
{
    for (auto it = selectionBoxes.cbegin(); it != selectionBoxes.cend(); ++it)
        it.value()->setChecked(it.key() == selecting);
}

void CommandDialog::setContext(const Fluid::CommandContext &context)
{
    state.setContext(context);
    // A fill moves the next pick to the first box still empty.
    selecting.clear();
    buildRows();
    refresh();
}

bool CommandDialog::beginGizmo()
{
    return state.beginGizmo();
}

void CommandDialog::dragGizmo(int axis, double distanceSI, double degrees)
{
    state.dragGizmo(axis, distanceSI, degrees);
    const auto fields = state.fields();
    for (const auto &field : fields) {
        auto input = findChild<QLineEdit *>(fieldObjectName(field.key));
        if (input)
            input->setText(field.value);
    }
    refresh();
}

bool CommandDialog::beginHandle(int index)
{
    const auto &handles = shell->viewport->commandHandles;
    return index >= 0 && index < handles.size() && state.beginHandle(handles[index].key);
}

void CommandDialog::dragHandle(double displacement)
{
    state.dragHandle(displacement);
    for (const auto &field : state.fields()) {
        auto input = findChild<QLineEdit *>(fieldObjectName(field.key));
        if (input && input->text() != field.value)
            input->setText(field.value);
    }
}

// Rebuilds the proposed design from the current values and shows it; an
// invalid proposal shows the current document and the reason, and disables OK.
void CommandDialog::refresh()
{
    QString why;
    const auto after = state.proposed(&why);
    const bool measure = state.kind() == Fluid::CommandKind::Measure;
    shell->designHighlights = Fluid::highlightedFaces(state.kind(), state.context());
    if (measure) {
        QString measureWhy;
        const auto result = Fluid::measureSelected(shell->design, state.context(), &measureWhy);
        measurement->setText(result ? Fluid::describeMeasurement(*result, shell->design) : measureWhy);
        measurement->show();
    }
    if (after)
        shell->previewDesign(*after);
    else
        shell->endDesignPreview();
    shell->viewport->commandHandles = after ? Fluid::commandHandles(state.kind(), *after, state.context()) : QVector<Fluid::CommandHandle>();
    shell->viewport->update();
    if (auto derived = findChild<QLabel *>("commandExtentDistance")) {
        // The handle of a volume or fill extent carries extrudeExtentLength's SI length.
        const QString mode = state.value("extent");
        QStringList lines;
        for (const auto &handle : shell->viewport->commandHandles) {
            if (handle.key != "distance" || mode == "Distance" || !after)
                continue;
            const auto units = Fluid::effectiveUnits(after->units);
            const QString unit = after->units.system == "dimensionless" ? QString("L") : units.length;
            lines << "Computed distance: " + QString::number(Fluid::fromSI(Fluid::Quantity::Length, units.length, handle.value), 'g', 10) + " " + unit;
        }
        if (mode == "Liquid fill fraction")
            lines << "Liquid fraction; gas volume = (1-fill) x tank volume";
        derived->setText(lines.join('\n'));
        derived->setVisible(mode != "Distance" && !lines.isEmpty());
    }
    reason->setText(measure ? QString() : why);
    reason->setVisible(!measure && !why.isEmpty());
    ok->setEnabled(measure || after.has_value());
    fitHeight();
    // Rows rebuilt by a pick are shown by a queued call from their layout; fit again once they are.
    QMetaObject::invokeMethod(this, [this] { fitHeight(); }, Qt::QueuedConnection);
}

// The height the rows and the wrapped labels need at the fixed 280 px width;
// adjustSize alone wraps at the size hint's width and clips the measurement.
void CommandDialog::fitHeight()
{
    layout()->invalidate();
    adjustSize();
    const int wrapped = heightForWidth(width());
    if (wrapped > 0)
        resize(width(), wrapped);
    reposition();
}

void CommandDialog::refreshPreview()
{
    if (isVisible() && !closing)
        refresh();
}

void CommandDialog::accept()
{
    if (finishedOnce)
        return;
    if (state.kind() == Fluid::CommandKind::Measure) {
        finish(true);
        return;
    }
    QString why;
    const auto after = state.proposed(&why);
    if (!after) {
        reason->setText(why);
        reason->show();
        return;
    }
    if (!shell->design.sameDocument(state.before())) {
        reason->setText("The design changed while this dialog was open; cancel and run the command again.");
        reason->show();
        return;
    }
    // The edit renders the document; the proposal must not be drawn again over it.
    closing = true;
    shell->applyDesignEdit(*after, state.title());
    finish(true);
}

void CommandDialog::reject()
{
    finish(false);
}

void CommandDialog::finish(bool accepted)
{
    if (finishedOnce)
        return;
    finishedOnce = true;
    closing = true;
    shell->viewport->commandHandles.clear();
    if (shell->commandDialog == this)
        shell->commandDialog = nullptr;
    shell->endDesignPreview();
    hide();
    if (finished)
        finished(accepted);
    deleteLater();
}

void CommandDialog::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        if (ok->isEnabled())
            accept();
        return;
    }
    if (event->key() == Qt::Key_Escape) {
        reject();
        return;
    }
    QFrame::keyPressEvent(event);
}

// Resizes follow the viewport; Enter and Esc in the viewport (after a pick)
// still answer the dialog.
bool CommandDialog::eventFilter(QObject *object, QEvent *event)
{
    if (object == parentWidget() && event->type() == QEvent::Resize && isVisible())
        reposition();
    if (object == shell->viewport && event->type() == QEvent::KeyPress && isVisible()) {
        const auto key = static_cast<QKeyEvent *>(event)->key();
        const bool answer = key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Escape;
        if (answer) {
            keyPressEvent(static_cast<QKeyEvent *>(event));
            return true;
        }
    }
    return QFrame::eventFilter(object, event);
}

// Top right of the viewport, below the view cube.
void CommandDialog::reposition()
{
    auto centre = parentWidget();
    if (!centre || !shell->viewport)
        return;
    const auto cube = ViewCube::layout(shell->viewport->rect());
    const auto cubeBottom = shell->viewport->mapTo(centre, QPoint(0, qRound(cube.cube.bottom())));
    move(qMax(0, centre->width() - width() - 14), cubeBottom.y() + 14);
}
