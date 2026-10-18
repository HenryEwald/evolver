#include "shell.h"
#include "engine.h"
#include "responsive.h"
#include "theme.h"
#include "verifycapture.h"
#include "viewport.h"
#include "viewporthud.h"
#include "fluid/browseroverlay.h"
#include "fluid/sectionpanel.h"
#include "fluid/sketchpalette.h"
#include <QAction>
#include <QComboBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTextStream>
#include <QTableWidget>
#include <QWindow>
#include <QtTest/QTest>

int verifyVisualFixes(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return 2;
    QTextStream log(&file);
    log.setRealNumberPrecision(17);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << '\n';
        log.flush();
        passed &= ok;
    };
    auto wait = [&](auto predicate, int limit = 30000) {
        QElapsedTimer clock;
        clock.start();
        while (!predicate() && clock.elapsed() < limit)
            QTest::qWait(20);
        return predicate();
    };
    auto settle = [&] {
        const bool ready = wait([&] { return engine.ready && !engine.busy() && engine.inputContext().isEmpty(); });
        QTest::qWait(150);
        return ready && engine.ready && !engine.busy();
    };
    const QSize sizes[] = {QSize(1000, 768), QSize(1280, 800), QSize(1600, 960)};
    auto resizeTo = [&](QSize size) {
        shell.showNormal();
        shell.resize(size);
        QTest::qWait(250);
        log << "INFO actual DPR = " << shell.devicePixelRatioF() << '\n';
        log.flush();
    };
    auto capture = [&](const QString &stem) {
        check(Verify::captureWindow(&shell, out, stem), "capture " + stem);
    };
    [[maybe_unused]] auto noFormOverflow = [&](QScrollArea *scroll, const QString &name) {
        check(scroll && Responsive::overflow(scroll) == 0 && !scroll->horizontalScrollBar()->isVisible(), name + " has no form-level horizontal scroll");
    };
    [[maybe_unused]] auto noCollisions = [&](const QString &name) {
        const QList<QWidget *> widgets = {shell.browser, shell.viewport->hud, shell.designSectionPanel,
            shell.sketchPalette, shell.findChild<QWidget *>("sketchHint"), shell.findChild<QWidget *>("sketchStatusChip")};
        QVector<QRect> rects;
        for (auto widget : widgets)
            if (widget && widget->isVisible())
                rects.append(QRect(shell.viewportCentre->mapFromGlobal(widget->mapToGlobal(QPoint())), widget->size()));
        auto history = shell.findChild<QWidget *>("designHistory");
        const QRect historyRect = history && history->isVisible()
            ? QRect(shell.viewportCentre->mapFromGlobal(history->mapToGlobal(QPoint())), history->size()) : QRect();
        bool clear = true;
        for (int i = 0; i < rects.size(); ++i) {
            clear &= !rects[i].intersects(historyRect);
            for (int j = i + 1; j < rects.size(); ++j)
                clear &= !rects[i].intersects(rects[j]);
        }
        check(clear, name + " overlays do not collide with each other or History");
    };
    [[maybe_unused]] auto contrastAtLeast = [&](QColor fg, QColor bg, double limit, const QString &name) {
        check(Theme::contrast(fg, bg) >= limit, name);
    };
    [[maybe_unused]] auto setTheme = [&](int scheme) {
        auto action = shell.findChild<QAction *>("themeScheme" + QString::number(scheme));
        check(action != nullptr, "theme action exists");
        if (action)
            action->trigger();
        QTest::qWait(150);
    };

    check(settle(), "real engine ready");
    check(QGuiApplication::platformName() == "windows" && shell.isVisible() && shell.windowHandle()->isExposed() && shell.frameGeometry().right() < 0 && shell.frameGeometry().bottom() < 0, "real window exposed off desktop");
    check(shell.viewport->isValid(), "real graphics context");
    const QString renderer = shell.viewport->renderer.toLower();
    check(!renderer.isEmpty() && !renderer.contains("software") && !renderer.contains("llvmpipe") && !renderer.contains("gdi generic"), "real hardware OpenGL");
    log << "INFO renderer " << shell.viewport->renderer << " GL " << shell.viewport->version << '\n';
    auto mode = shell.findChild<QComboBox *>("workspaceMode");
    check(mode != nullptr, "workspace switch exists");
    if (!mode)
        return 1;
    mode->setCurrentIndex(2);
    for (const QSize &size : sizes) {
        resizeTo(size);
        capture(QString("VF0-%1x%2").arg(size.width()).arg(size.height()));
    }
    log << "BLOCK VF-9\n";
    QString why;
    check(shell.newDesignFromTemplate(":/fluid/templates/01-sessile-drop.fe", &why), "VF-9 open sessile-drop template: " + why);
    const QString dropId = shell.design.id;
    const QString dropName = shell.design.name;
    check(shell.saveDesign(out.filePath("VF9-drop.fe"), &why), "VF-9 save drop: " + why);
    shell.previewDesignStudy(true);
    check(wait([&] { return shell.studyStatus.startsWith("Applied"); }, 60000) && settle(), "VF-9 Apply drop");
    check(shell.solveDesignStudy() && settle(), "VF-9 Solve drop");
    check(shell.updateFluidReport() && wait([&] { return shell.fluidResultsPending.isEmpty(); }) && shell.fluidResultsStatus == "Explicit report", "VF-9 explicit drop report");
    shell.showDesignPanel("Results");
    QTest::qWait(250);
    shell.showDesignPanel("Results");
    QTest::qWait(250);
    auto heightText = [&] {
        auto table = shell.findChild<QTableWidget *>("fluidResultsTable");
        for (int row = 0; table && row < table->rowCount(); ++row)
            if (table->item(row, 0)->text() == "Drop height up")
                return table->item(row, 1)->text();
        return QString();
    };
    const QString dropHeight = heightText();
    check(!dropHeight.isEmpty(), "VF-9 drop height displayed");
    check(shell.newDesignFromTemplate(":/fluid/templates/15-zero-vane-tank.fe", &why), "VF-9 switch to vane template: " + why);
    shell.showDesignPanel("Results");
    QTest::qWait(250);
    check(!shell.fluidResults, "VF-9 current report cleared on switch");
    check(shell.fluidHistoricalReport && shell.fluidHistoricalReport->source.designId == dropId && shell.fluidHistoricalReport->source.designName == dropName, "VF-9 historical source names drop design");
    auto banner = shell.findChild<QWidget *>("fluidResultsHistorical");
    bool namesDrop = false;
    if (banner)
        for (auto label : banner->findChildren<QLabel *>())
            namesDrop |= label->text().contains(dropName);
    check(banner && banner->isVisible() && namesDrop, "VF-9 visible historical banner names drop");
    check(!dropHeight.isEmpty() && heightText() == dropHeight, "VF-9 historical height keeps report units");
    shell.showDesignPanel("Study");
    QTest::qWait(250);
    shell.showDesignPanel("Study");
    QTest::qWait(250);
    auto studyStatus = shell.findChild<QLabel *>("designStudyStatus");
    check(studyStatus && !studyStatus->text().contains("Solve submitted"), "VF-9 Study status reset on switch");
    shell.showDesignPanel("Results");
    QTest::qWait(250);
    shell.showDesignPanel("Results");
    QTest::qWait(250);
    auto update = shell.findChild<QPushButton *>("fluidResultsUpdate");
    check(update && !update->isEnabled(), "VF-9 historical Update report disabled");
    check(shell.exportFluidResults(out.filePath("VF9-historical.csv")), "VF-9 export historical report");
    QFile historicalCsv(out.filePath("VF9-historical.csv"));
    check(historicalCsv.open(QIODevice::ReadOnly) && historicalCsv.readLine() == ("# design," + dropName + "\n").toUtf8(), "VF-9 historical CSV names drop source");
    capture("VF9-historical");
    auto dismiss = shell.findChild<QPushButton *>("fluidResultsDismiss");
    check(dismiss != nullptr, "VF-9 Dismiss exists");
    if (dismiss)
        dismiss->click();
    auto table = shell.findChild<QTableWidget *>("fluidResultsTable");
    check(table && table->rowCount() == 0 && !shell.fluidHistoricalReport, "VF-9 Dismiss removes historical rows");
    shell.startUntitledDesign();
    check(!shell.findChild<QWidget *>("fluidResultsHistorical"), "VF-9 empty design has no historical banner after Dismiss");
    mode->setCurrentIndex(0);
    return passed ? 0 : 1;
}
