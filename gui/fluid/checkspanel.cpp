// gui/fluid/checkspanel.cpp
#include "theme.h"
#include "checkspanel.h"
#include "checksmodel.h"
#include "sketchcontroller.h"
#include "../ribbon.h"
#include "../shell.h"
#include "../theme.h"
#include <QDockWidget>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QStyle>
#include <QScrollArea>
#include <QStatusBar>
#include <QVBoxLayout>

namespace {
QColor severityColor(Fluid::DesignCheck::Severity s)
{
    const auto &tokens = Theme::tokens(Theme::current());
    return s == Fluid::DesignCheck::Error ? tokens.error : s == Fluid::DesignCheck::Warning ? tokens.warning : tokens.mutedText;
}
QString severityIcon(Fluid::DesignCheck::Severity s)
{
    return s == Fluid::DesignCheck::Error ? "octagon-x" : s == Fluid::DesignCheck::Warning ? "triangle-alert" : "info";
}
void fillPanel(Shell &shell, QWidget *panel, const QVector<Fluid::CheckRow> &rows)
{
    auto layout = static_cast<QVBoxLayout *>(panel->layout());
    while (auto item = layout->takeAt(0)) { delete item->widget(); delete item; }
    if (rows.isEmpty()) {
        auto none = new QLabel("No issues: the design can generate.");
        none->setObjectName("designChecksEmpty");
        layout->addWidget(none);
    }
    for (const auto &row : rows) {
        auto line = new QWidget;
        line->setObjectName("checkRow_" + row.check.code);
        auto h = new QHBoxLayout(line);
        h->setContentsMargins(4, 2, 4, 2);
        auto icon = new QLabel;
        icon->setPixmap(Theme::icon(severityIcon(row.check.severity), severityColor(row.check.severity)).pixmap(18, 18));
        h->addWidget(icon, 0, Qt::AlignTop);
        // Clicking the message selects the feature in the Browser and viewport;
        // a wrapped link label keeps long messages readable in a narrow dock.
        const auto &tokens = Theme::tokens(Theme::current());
        // D-297 Task 24: a fix guide is a link after the message, and in the row's menu.
        const auto guide = shell.fixGuide("design-check", row.check.message);
        auto message = new QLabel(QString("<a href='select' style='color:%1; text-decoration:none;'>%2</a>").arg(tokens.text.name(),
            (row.check.message + (row.featureName.isEmpty() ? QString() : "  (" + row.featureName + ")")).toHtmlEscaped())
            + (guide ? QString(" <a href='guide' style='color:%1;'>Fix&nbsp;guide</a>").arg(tokens.accent.name()) : QString()));
        message->setObjectName("checkSelect_" + row.check.code);
        message->setWordWrap(true);
        message->setToolTip(row.check.code);
        h->addWidget(message, 1);
        const auto feature = row.check.feature;
        QObject::connect(message, &QLabel::linkActivated, &shell, [&shell, feature, guide](const QString &link) {
            if (link == "guide") { if (guide) guide(); return; }
            if (feature.isEmpty() || !shell.design.feature(feature)) return;
            shell.designSelection = feature;
            shell.renderDesign();
        });
        if (guide)
            for (QWidget *part : {line, static_cast<QWidget *>(message)}) {
                part->setContextMenuPolicy(Qt::CustomContextMenu);
                QObject::connect(part, &QWidget::customContextMenuRequested, &shell, [&shell, part, guide](const QPoint &at) {
                    QMenu menu(&shell);
                    menu.addAction("Fix guide", &shell, guide);
                    menu.exec(part->mapToGlobal(at));   // a refresh may delete the row meanwhile
                });
            }
        if (!row.check.fix.isEmpty()) {
            auto fix = new QPushButton(row.check.fixLabel.isEmpty() ? QString("Fix") : row.check.fixLabel);
            fix->setObjectName("checkFix_" + row.check.code);
            fix->setEnabled(row.fixEnabled);
            Theme::setRole(fix, "command", "check");
            fix->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            h->addWidget(fix, 0, Qt::AlignTop);
            const auto check = row.check;
            QObject::connect(fix, &QPushButton::clicked, &shell, [&shell, check] {
                if (check.fix == "fillet_corners") {
                    // The corner is in the host's sketch: open its fillet tool, no speculative edit.
                    const auto *f = shell.design.feature(check.feature);
                    if (!f || f->sketch.isEmpty()) return;
                    shell.editSketch(f->sketch);
                    if (shell.sketchController) shell.sketchController->setTool(Fluid::SketchTool::Fillet);
                    return;
                }
                const auto after = Fluid::applyRowFix(shell.design, check);
                if (after) shell.applyDesignEdit(*after, check.fixLabel.isEmpty() ? QString("Fix ") + check.code : check.fixLabel);
            });
        }
        layout->addWidget(line);
    }
    layout->addStretch();
}
}

bool showDesignChecks(Shell &shell)
{
    if (!shell.browser) shell.buildDesignWorkspace();
    auto dock = shell.findChild<QDockWidget *>("designChecksDock");
    if (!dock) {
        dock = new QDockWidget("Checks", &shell);
        dock->setObjectName("designChecksDock");
        auto scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto panel = new QWidget;
        panel->setObjectName("designChecksPanel");
        new QVBoxLayout(panel);
        scroll->setWidget(panel);
        dock->setWidget(scroll);
        shell.addDockWidget(Qt::RightDockWidgetArea, dock);
        if (shell.propertiesDock) shell.tabifyDockWidget(shell.propertiesDock, dock);
    }
    dock->show();
    dock->raise();
    refreshDesignChecks(shell);
    return true;
}

void refreshDesignChecks(Shell &shell)
{
    QElapsedTimer clock;
    clock.start();
    const auto rows = Fluid::checkRows(shell.design);
    const auto counts = Fluid::checkCounts(rows);
    const double ms = clock.nsecsElapsed() / 1e6;
    auto chip = shell.findChild<QPushButton *>("designChecksChip");
    if (!chip) {
        chip = new QPushButton(&shell);
        chip->setObjectName("designChecksChip");
        chip->setFlat(true);
        shell.statusBar()->addPermanentWidget(chip);
        QObject::connect(chip, &QPushButton::clicked, &shell, [&shell] { showDesignChecks(shell); });
    }
    // D-253: an app rule colours the chip from its tone; no inline sheet.
    const QString tone = counts.errors ? "error" : counts.warnings ? "warning" : "muted";
    chip->setText(Fluid::checkChipText(counts));
    if (chip->property("role").toString() != "help") Theme::setRole(chip, "help", "triangle-alert");
    if (chip->property("tone").toString() != tone) {
        chip->setProperty("tone", tone);
        chip->style()->unpolish(chip);
        chip->style()->polish(chip);
    }
    chip->setToolTip("Design checks; click to open the Checks panel");
    chip->setProperty("checksMilliseconds", ms);
    chip->setVisible(shell.designMode);
    if (auto panel = shell.findChild<QWidget *>("designChecksPanel"))
        fillPanel(shell, panel, rows);
    // Generate refuses while an error shows; the tooltip names the first one.
    const QString block = Fluid::generateBlock(rows);
    if (shell.ribbon)
        shell.ribbon->setActionEnabled("design.study_generate", block.isEmpty(), block.isEmpty() ? QString() : "Fix the design checks first: " + block);
    if (auto generate = shell.findChild<QPushButton *>("designStudy_generate")) {
        generate->setEnabled(block.isEmpty());
        generate->setToolTip(block.isEmpty() ? QString() : "Fix the design checks first: " + block);
    }
}
