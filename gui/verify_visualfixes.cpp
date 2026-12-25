#include "numberdisplay.h"
#include "commandhistory.h"
#include "verify_workspacecommon.h"
#include "shell.h"
#include "verifyclipboard.h"
#include "modelhistory.h"
#include "engine.h"
#include "responsive.h"
#include "theme.h"
#include "verifycapture.h"
#include "viewport.h"
#include "viewporthud.h"
#include "ribbon.h"
#include "fluid/browseroverlay.h"
#include "fluid/sectionpanel.h"
#include "fluid/sketchpalette.h"
#include "fluid/historybar.h"
#include "fluid/templates.h"
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include "fluid/zerovanegen.h"
#include "fluid/vecmath.h"
#include <QComboBox>
#include <QDialog>
#include <QEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QGroupBox>
#include <QHeaderView>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QDockWidget>
#include <QPushButton>
#include <QPointer>
#include <QScrollArea>
#include <QScrollBar>
#include <QTextStream>
#include <QTableWidget>
#include <QTabBar>
#include <QToolButton>
#include <QTimer>
#include <QStyle>
#include <QStyleOptionToolButton>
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
    // History writes a hidden state dump after a step it cannot replay (a
    // solve or a report); the engine is idle only once that dump is done.
    auto idle = [&] {
        return engine.ready && !engine.busy() && engine.inputContext().isEmpty() &&
               (!shell.modelHistory || !shell.modelHistory->settling());
    };
    auto settle = [&] {
        const bool ready = wait(idle);
        QTest::qWait(150);
        return ready && wait(idle);
    };
    const QSize sizes[] = {QSize(1000, 768), QSize(1280, 800), QSize(1600, 960)};
    auto resizeTo = [&](QSize size) {
        shell.showNormal();
        shell.resize(size);
        QTest::qWait(250);
        log << "INFO requested size = " << size.width() << 'x' << size.height()
            << " actual size = " << shell.width() << 'x' << shell.height() << '\n';
        log << "INFO actual DPR = " << shell.devicePixelRatioF() << '\n';
        log.flush();
    };
    auto capture = [&](const QString &stem) {
        log << "INFO capture " << stem << " actual size = " << shell.width() << 'x' << shell.height()
            << " DPR = " << shell.devicePixelRatioF() << '\n';
        check(Verify::captureWindow(&shell, out, stem), "capture " + stem);
    };
    [[maybe_unused]] auto noFormOverflow = [&](QScrollArea *scroll, const QString &name) {
        check(scroll && Responsive::overflow(scroll) == 0 && !scroll->horizontalScrollBar()->isVisible(), name + " has no form-level horizontal scroll");
        if(scroll && Responsive::overflow(scroll)>0) {
            auto page=scroll->widget();
            log << "Overflow: page " << page->width() << ", viewport " << scroll->viewport()->width() << '\n';
            for(auto child:page->findChildren<QWidget *>(QString(),Qt::FindDirectChildrenOnly))
                if(child->minimumSizeHint().width()+page->layout()->contentsMargins().left()+
                   page->layout()->contentsMargins().right()>scroll->viewport()->width()) {
                    auto group=qobject_cast<QGroupBox *>(child);
                    log << "  " << (group?group->title():child->objectName()) << " minimum "
                        << child->minimumSizeHint().width() << '\n';
                }
        }
    };
    // QA-028: a form caption that fits LabelMax stays on one line.
    [[maybe_unused]] auto shortCaptionsOneLine = [&](QWidget *page, const QString &name) {
        QStringList wrapped;
        if (page)
            for (auto form : page->findChildren<QFormLayout *>())
                for (int row = 0; row < form->rowCount(); ++row)
                    if (auto item = form->itemAt(row, QFormLayout::LabelRole))
                        if (auto label = qobject_cast<QLabel *>(item->widget()); label && label->isVisible() && !label->text().contains(QChar(10))
                            && label->fontMetrics().horizontalAdvance(label->text()) + 2 <= Responsive::LabelMax
                            && label->wordWrap()
                            && label->heightForWidth(label->width()) >= 3 * label->fontMetrics().lineSpacing() / 2)
                            wrapped << QString("%1 (%2x%3)").arg(label->text()).arg(label->width()).arg(label->height());
        check(page && wrapped.isEmpty(), name + " short form captions stay on one line" + (wrapped.isEmpty() ? QString() : ": " + wrapped.join(", ")));
    };
    [[maybe_unused]] auto noCollisions = [&](const QString &name) {
        const QList<QWidget *> widgets = {shell.browser, shell.viewport->hud, shell.designSectionPanel,
            shell.sketchPalette, shell.findChild<QWidget *>("sketchHint"), shell.findChild<QWidget *>("sketchStatusChip"),
            shell.findChild<QWidget *>("designStartCard")};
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
    auto mode = WorkspaceEvidence::selector(shell);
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
    log << "BLOCK VF-10\n";
    check(shell.newDesignFromTemplate(":/fluid/templates/01-sessile-drop.fe", &why), "VF-10 open sessile template: " + why);
    shell.viewport->fit();
    check(shell.saveDesign(out.filePath("VF10-drop.fe"), &why), "VF-10 save drop: " + why);
    auto probe = [&](const QString &stage) {
        double low[3] = {}, high[3] = {};
        const bool bounds = shell.viewport->snapshot().bounds(low, high);
        log << "INFO VF-10 " << stage << " bounds " << bounds;
        for (int i = 0; i < 3; ++i)
            log << ' ' << low[i] << ' ' << high[i];
        log << "\nINFO VF-10 " << stage << " camera";
        for (double value : shell.viewport->camera.view)
            log << ' ' << value;
        log << "\nINFO VF-10 " << stage << " datafileSceneKey-base64 " << shell.datafileSceneKey.toBase64() << '\n';
        log.flush();
    };
    probe("before");
    auto framed = [&](const QString &stage, const QMargins &insets = QMargins()) {
        double low[3], high[3];
        bool inside = shell.viewport->snapshot().bounds(low, high);
        QRectF projected;
        double left = 1e100, top = 1e100, right = -1e100, bottom = -1e100;
        const QRect available = shell.viewport->rect().marginsRemoved(insets);
        for (int corner = 0; inside && corner < 8; ++corner) {
            double point[3];
            for (int axis = 0; axis < 3; ++axis)
                point[axis] = (corner & (1 << axis)) ? high[axis] : low[axis];
            QPointF pixel;
            inside &= shell.viewport->projectPoint(point, &pixel);
            left = qMin(left, pixel.x());
            top = qMin(top, pixel.y());
            right = qMax(right, pixel.x());
            bottom = qMax(bottom, pixel.y());
        }
        projected = QRectF(QPointF(left, top), QPointF(right, bottom));
        check(inside && QRectF(available).contains(projected), "VF-10 " + stage + " projected bounds inside available viewport");
        check(inside && projected.width() >= shell.viewport->width() * 0.1, "VF-10 " + stage + " projected bounds cover at least 10 percent width");
    };
    framed("before Apply");
    const Camera beforeApply = shell.viewport->camera;
    const int applyHistory = shell.historyRecords.size();
    capture("VF10-before-apply");
    shell.previewDesignStudy(true);
    check(wait([&] { return shell.studyStatus.startsWith("Applied"); }, 60000) && settle(), "VF-10 Apply drop");
    probe("after");
    framed("after Apply");
    check(!shell.viewport->camera.differsFrom(beforeApply, 0), "VF-10 local camera unchanged after Apply (source fix, no fallback)");
    bool noCameraCommand = true;
    for (int i = applyHistory; i < shell.historyRecords.size(); ++i)
        noCameraCommand &= !shell.historyRecords[i].command.contains("view_matrix");
    check(noCameraCommand, "VF-10 Apply sends no view_matrix command");
    capture("VF10-after-apply");
    const QMargins testInsets(200, 80, 40, 120);
    const int fitHistory = shell.historyRecords.size();
    check(shell.viewport->fit(testInsets), "VF-10 inset Fit succeeds in Local mode");
    framed("inset Fit", testInsets);
    check(shell.historyRecords.size() == fitHistory, "VF-10 inset Fit sends no engine command");
    shell.viewport->fit();
    mode->setCurrentIndex(0);
    check(shell.viewport->cameraMode == CameraMode::Engine && shell.viewport->hasSnapshot() && !shell.viewport->camera.differsFrom(shell.viewport->published, 0), "VF-10 Explore shows engine snapshot and camera");
    const Camera engineView = shell.viewport->camera;
    check(!shell.viewport->fit(testInsets) && !shell.viewport->camera.differsFrom(engineView, 0), "VF-10 inset Fit refuses Engine mode without changing camera");
    log << "BLOCK VF-11\n";
    check(shell.openModel("fe/cube.fe") && settle(), "VF-11 load cube baseline");
    mode->setCurrentIndex(2);
    auto stageCheck = [&](const QString &stage, const QString &appliedFile) {
        const int history = shell.historyRecords.size();
        const int undo = shell.designUndo.index();
        shell.refreshDesignStatus();
        QTest::qWait(150);
        auto chip = shell.findChild<QLabel *>("designLifecycleChip");
        auto applied = shell.findChild<QLabel *>("appliedModelLabel");
        // Critique F7 (2026-12-11): the chips stay hidden; the Design header shows the state.
        check(chip && !chip->isVisible() && chip->text() == stage, "VF-11 stage " + stage);
        check(applied && !applied->isVisible() && applied->text() == "Applied: " + appliedFile, "VF-11 " + stage + " names applied file");
        check(shell.historyRecords.size() == history, "VF-11 " + stage + " chip refresh sends no command");
        shell.showDesignPanel("Study");QTest::qWait(50);
        auto primary=shell.findChild<QPushButton *>("designStudyNext");
        auto studyStage=shell.findChild<QLabel *>("designStudyStage");
        const QMap<QString,QString> labels={{"Not saved","Save"},{"Not applied","Apply"},{"Changed since Apply","Apply"},
            {"Applied","Solve"},{"Running","Stop"},{"Reported","Update report"}};
        check(primary&&(stage=="Empty"?!primary->isVisible():primary->isVisible()&&primary->text()==labels.value(stage)),"VF-25 primary action "+stage);
        check(studyStage&&studyStage->text()==stage,"VF-25 Study card stage "+stage);
        auto stop=shell.findChild<QPushButton *>("designStudy_stop");
        check(stop&&stop->isEnabled()==shell.designFacts().running,"VF-25 Stop enabled only while running "+stage);
        check(shell.historyRecords.size()==history&&shell.designUndo.index()==undo,"VF-25 stage refresh sends no command or Undo "+stage);
        capture("VF25-study-"+QString(stage).replace(' ','-'));
    };
    log << "BLOCK VF-25 lifecycle sequence\n";
    shell.startUntitledDesign();
    stageCheck("Empty", "cube.fe");
    check(shell.newDesignFromTemplate(":/fluid/templates/01-sessile-drop.fe", &why), "VF-11 open unsaved drop: " + why);
    stageCheck("Not saved", "cube.fe");
    check(shell.saveDesign(out.filePath("VF11-drop.fe"), &why), "VF-11 save unapplied drop: " + why);
    stageCheck("Not applied", "cube.fe");
    const QString foreignPrefix = "Applied model, not the open design.";
    check(shell.energyLabel->toolTip().startsWith(foreignPrefix) && shell.residualLabel->toolTip().startsWith(foreignPrefix) && shell.countsLabel->toolTip().startsWith(foreignPrefix), "VF-11 foreign model tooltips name their ownership");
    if(auto primary=shell.findChild<QPushButton *>("designStudyNext"))QTest::mouseClick(primary,Qt::LeftButton);
    check(shell.studyStatus=="Validating before Apply...","VF-25 primary Apply starts explicit validation");
    check(wait([&] { return shell.studyStatus.startsWith("Applied"); }, 60000) && settle(), "VF-11 Apply saved drop");
    stageCheck("Applied", "VF11-drop.fe");
    auto changed = shell.design;
    changed.name += " edited";
    shell.applyDesignEdit(changed, "Rename drop for lifecycle check");
    stageCheck("Changed since Apply", "VF11-drop.fe");
    shell.previewDesignStudy(true);
    check(wait([&] { return shell.studyStatus.startsWith("Applied"); }, 60000) && settle(), "VF-11 Apply edited drop");
    check(shell.updateFluidReport() && wait([&] { return shell.fluidResultsPending.isEmpty(); }) && shell.fluidResultsStatus == "Explicit report" && settle(), "VF-11 request current report");
    stageCheck("Reported", "VF11-drop.fe");
    const QString exactEnergy = engine.stateValues.value("total_energy").toString();
    check(shell.energyLabel->text() == "Energy " + NumberDisplay::format(exactEnergy) && shell.energyLabel->toolTip().contains(exactEnergy), "VF-11 compact Design energy retains exact tooltip");
    check(!shell.energyLabel->toolTip().startsWith(foreignPrefix), "VF-11 current model energy tooltip has no foreign prefix");
    for (const QSize &size : sizes) {
        resizeTo(size);
        capture(QString("VF11-footer-%1x%2").arg(size.width()).arg(size.height()));
    }
    mode->setCurrentIndex(0);
    check(!shell.appliedModelLabel->isVisible() && !shell.designLifecycleChip->isVisible() && shell.energyLabel->text() == "Energy " + NumberDisplay::format(exactEnergy) && shell.energyLabel->toolTip().contains(exactEnergy), "VF-11 Explore hides Design chips; energy at display precision, exact in the tooltip");
    log << "BLOCK VF-12\n";
    mode->setCurrentIndex(2);
    check(shell.newDesignFromTemplate(":/fluid/templates/15-zero-vane-tank.fe", &why), "VF-12 open vane template: " + why);
    const int propertiesHistory=shell.historyRecords.size();
    const int propertiesUndo=shell.designUndo.index();
    for(const QSize &size : {QSize(1280,800),QSize(1000,768)}) {
        resizeTo(size);
        shell.showDesignPanel("Properties");
        shell.resizeDocks({shell.propertiesDock},{330},Qt::Horizontal);
        for(const QString &name : {QString("Gas"),QString("Tank"),QString("Vanes")}) {
            Fluid::Id selected;
            for(const auto &feature:shell.design.features)
                if(feature.name==name)selected=feature.id;
            check(!selected.isEmpty(),"VF-12 feature exists: "+name);
            shell.designSelection=selected;shell.renderDesign();
            QTest::qWait(200);
            const QString tag=QString("VF-12 %1 %2x%3").arg(name).arg(size.width()).arg(size.height());
            noFormOverflow(shell.propertiesScroll,tag);
            shortCaptionsOneLine(shell.propertiesScroll->widget(),tag);
            bool widths=true,inside=true;
            for(auto editor:shell.propertiesScroll->widget()->findChildren<QWidget *>()) {
                const QString object=editor->objectName();
                if(!object.startsWith("designProperty_")||!editor->isVisible()||
                    (!qobject_cast<QLineEdit *>(editor)&&!qobject_cast<QComboBox *>(editor)))continue;
                const bool triple=object.startsWith("designProperty_origin_")||object.startsWith("designProperty_axis_");
                widths &= editor->width()>=(triple?64:Responsive::FieldMin);
                const int x=editor->mapTo(shell.propertiesScroll->viewport(),QPoint()).x();
                inside &= x>=0 && x+editor->width()<=shell.propertiesScroll->viewport()->width();
            }
            check(widths,tag+" editors meet minimum widths");
            check(inside,tag+" editors fit viewport x range");
            bool origin=false;
            for(auto label:shell.propertiesScroll->widget()->findChildren<QLabel *>())
                origin |= label->text()=="Origin X" && label->toolTip()=="Key: origin_x";
            check(origin,tag+" Origin X label retains key tooltip");
            if(name=="Gas")capture(QString("VF12-gas-%1x%2").arg(size.width()).arg(size.height()));
        }
    }
    check(shell.historyRecords.size()==propertiesHistory && shell.designUndo.index()==propertiesUndo,"VF-12 presentation sends no command or Design Undo");
    log << "BLOCK VF-13\n";
    resizeTo(QSize(1280,800));
    shell.showDesignPanel("Properties");
    QTest::qWait(200);
    noFormOverflow(shell.propertiesScroll,"VF-13 Vanes");
    auto window=shell.findChild<QLabel *>("designVaneWindow");
    const auto vaneLayout=Fluid::zeroVaneLayout(shell.design);
    check(window && window->text().contains("Height z: "+Fluid::shortest(vaneLayout.set.window.t0)+" .. "+Fluid::shortest(vaneLayout.set.window.t1)),"VF-13 window shows both height bounds");
    auto constraints=shell.findChild<QWidget *>("designVaneConstraintList");
    auto expression=shell.findChild<QLabel *>("designVaneExpression_0");
    check(constraints && constraints->property("rowCount").toInt()>0 && expression && (expression->wordWrap() || expression->sizeHint().width()<=expression->width()),"VF-13 constraint expression is complete and wraps");
    QStringList details;
    if(window)details.append(window->text());
    const auto labels=constraints?constraints->findChildren<QLabel *>(QString(),Qt::FindDirectChildrenOnly):QList<QLabel *>();
    for(int i=0;i+1<labels.size();i+=2)details.append(labels[i]->text()+": "+labels[i+1]->text());
    const int copyHistory=shell.historyRecords.size(),copyUndo=shell.designUndo.index();
    auto copy=shell.findChild<QPushButton *>("designVaneCopyDerived");
    const auto copiedDetails=copy?Verify::copiedText([&]{copy->click();}):QString();
    check(copy && copiedDetails==details.join('\n'),"VF-13 Copy details matches every displayed expression");
    check(shell.historyRecords.size()==copyHistory && shell.designUndo.index()==copyUndo,"VF-13 Copy details sends no command or Undo");
    if(window)shell.propertiesScroll->verticalScrollBar()->setValue(window->mapTo(shell.propertiesScroll->widget(),QPoint()).y()-40);
    QTest::qWait(200);
    capture("VF13-vanes");
    log << "BLOCK VF-14\n";
    check(shell.newDesignFromTemplate(":/fluid/templates/01-sessile-drop.fe",&why),"VF-14 open drop template: "+why);
    check(shell.saveDesign(out.filePath("VF14-drop.fe"),&why),"VF-14 save drop: "+why);
    shell.previewDesignStudy(true);
    check(wait([&]{return shell.studyStatus.startsWith("Applied");},60000)&&settle(),"VF-14 Apply drop");
    check(shell.solveDesignStudy()&&settle(),"VF-14 solve drop for nonzero pressure");
    check(shell.updateFluidReport()&&wait([&]{return shell.fluidResultsPending.isEmpty();})&&shell.fluidResults.has_value()&&settle(),"VF-14 update explicit drop report");
    shell.fluidResultsTab=0;
    resizeTo(QSize(1280,800));
    shell.showDesignPanel("Results");QTest::qWait(250);
    shell.showDesignPanel("Results");QTest::qWait(250);
    shell.resizeDocks({shell.designResultsDock},{330},Qt::Horizontal);QTest::qWait(200);
    auto resultTable=shell.findChild<QTableWidget *>("fluidResultsTable");
    int pressureRow=-1;
    for(int row=0;resultTable&&row<resultTable->rowCount();++row)
        if(resultTable->item(row,0)->text()=="Drop pressure")pressureRow=row;
    check(pressureRow>=0,"VF-14 Drop pressure row exists");
    if(resultTable&&pressureRow>=0) {
        auto value=resultTable->item(pressureRow,1);
        const QString exact=value->data(Qt::UserRole).toString(),unit=resultTable->item(pressureRow,2)->text();
        const bool stacked=resultTable->isColumnHidden(2);
        check(stacked?value->text()==Fluid::displayValue(exact)+" "+unit:
            resultTable->horizontalHeader()->sectionViewportPosition(2)+resultTable->horizontalHeader()->sectionSize(2)<=resultTable->viewport()->width(),"VF-14 units fully visible in stacked value or Unit column");
        check(value->text()==Fluid::displayValue(exact)+(stacked&&!unit.isEmpty()?" "+unit:QString())&&value->toolTip().contains(exact),"VF-14 compact pressure retains exact tooltip");
        check(!resultTable->horizontalScrollBar()->isVisible(),"VF-14 table has no horizontal scroll");
        resultTable->setCurrentCell(pressureRow,1);
        auto copy=shell.findChild<QAction *>("fluidResultsCopyValue");const auto copiedValue=copy?Verify::copiedText([&]{copy->trigger();}):QString();
        check(copy&&copiedValue==exact,"VF-14 Copy value uses exact text");
    }
    auto resultsScroll=qobject_cast<QScrollArea *>(shell.designResultsDock->widget());
    noFormOverflow(resultsScroll,"VF-14 Results");
    auto provenance=shell.findChild<QLabel *>("fluidResultsStatus");
    check(provenance&&provenance->text().startsWith(QString::fromUtf8("Explicit report \xc2\xb7 "))&&provenance->text().contains(shell.fluidResultsSource->designName),"VF-14 status names report source");
    capture("VF14-results-1280x800");
    shell.resizeDocks({shell.designResultsDock},{440},Qt::Horizontal);QTest::qWait(200);
    check(resultTable&&!resultTable->isColumnHidden(2)&&resultTable->horizontalHeader()->sectionViewportPosition(2)+resultTable->horizontalHeader()->sectionSize(2)<=resultTable->viewport()->width(),"VF-14 wide Unit column fully visible");
    shell.resizeDocks({shell.designResultsDock},{330},Qt::Horizontal);QTest::qWait(100);
    check(shell.newDesignFromTemplate(":/fluid/templates/01-sessile-drop.fe",&why),"VF-14 open unapplied drop: "+why);
    shell.showDesignPanel("Results");QTest::qWait(200);
    if(auto dismiss=shell.findChild<QPushButton *>("fluidResultsDismiss"))dismiss->click();
    QTest::qWait(200);
    auto next=shell.findChild<QLabel *>("fluidResultsNextStep");
    auto walls=shell.findChild<QComboBox *>("fluidResultsWall");
    check(next&&next->isVisible()&&next->text().startsWith("Apply this design"),"VF-14 unapplied template explains Apply");
    check(walls&&!walls->isVisible(),"VF-14 empty wall combo hidden");
    log << "BLOCK VF-15\n";
    check(shell.newDesignFromTemplate(":/fluid/templates/01-sessile-drop.fe",&why),"VF-15 open sessile template: "+why);
    for(const auto &feature:shell.design.features)if(feature.name=="Drop")shell.designSelection=feature.id;
    check(!shell.designSelection.isEmpty(),"VF-15 Drop selected");shell.renderDesign();
    const int setupHistory=shell.historyRecords.size(),setupUndo=shell.designUndo.index();
    for(const QSize &size:sizes) {
        resizeTo(size);shell.showDesignPanel("Fluid setup");QTest::qWait(200);
        shell.showDesignPanel("Fluid setup");QTest::qWait(200);
        shell.resizeDocks({shell.designFluidDock},{330},Qt::Horizontal);QTest::qWait(200);
        auto scroll=qobject_cast<QScrollArea *>(shell.designFluidDock->widget());
        const QString tag=QString("VF-15 Fluid setup %1x%2").arg(size.width()).arg(size.height());
        noFormOverflow(scroll,tag);
        for(const QString &name:{QString("designAddCustomFluid"),QString("designRemoveFluid")}) {
            auto button=shell.findChild<QPushButton *>(name);
            const int x=button?button->mapTo(scroll->viewport(),QPoint()).x():-1;
            check(button&&button->isVisible()&&x>=0&&x+button->width()<=scroll->viewport()->width(),tag+" "+name+" inside viewport x range");
        }
        if(size==QSize(1280,800)) {
            auto hint=shell.findChild<QLabel *>("designUnitsHint");
            check(hint&&hint->wordWrap()&&hint->height()>=2*hint->fontMetrics().lineSpacing(),"VF-15 unit hint wraps to at least two lines");
        }
        if(size==QSize(1280,800)) {
            if(auto materials=shell.findChild<QTableWidget *>("designFluids"))
                scroll->verticalScrollBar()->setValue(materials->mapTo(scroll->widget(),QPoint()).y()-180);
        } else if(size==QSize(1600,960))scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
        QTest::qWait(150);
        capture(QString("VF15-fluid-%1x%2").arg(size.width()).arg(size.height()));
    }
    check(shell.historyRecords.size()==setupHistory&&shell.designUndo.index()==setupUndo,"VF-15 presentation sends no command or Undo");
    log << "BLOCK VF-16\n";
    check(shell.newDesignFromTemplate(":/fluid/templates/15-zero-vane-tank.fe",&why),"VF-16 open vane template: "+why);
    check(!shell.design.sketches.isEmpty(),"VF-16 template has a sketch");
    const auto overlaySketch=shell.design.sketches.value(0).id;
    const int overlayHistory=shell.historyRecords.size(),overlayUndo=shell.designUndo.index();
    auto verifyOverlayState=[&](const QString &state,const QSize &size) {
        shell.layoutDesignOverlays();QTest::qWait(150);
        const QString tag=QString("VF-16 %1 %2x%3").arg(state).arg(size.width()).arg(size.height());
        noCollisions(tag);
        auto history=shell.findChild<QWidget *>("designHistory");
        check(history&&history->isVisible(),tag+" History visible");
        const QList<QWidget *> overlays={shell.browser,shell.viewport->hud,shell.designSectionPanel,shell.sketchPalette,
            shell.findChild<QWidget *>("sketchHint"),shell.findChild<QWidget *>("sketchStatusChip")};
        for(const QString &name:{QString("hud_viewport.home"),QString("hud_fitViewAction"),QString("designSectionDone")}) {
            auto control=shell.findChild<QWidget *>(name);
            bool clear=control&&control->isVisible();
            const QRect rect=control?QRect(control->mapToGlobal(QPoint()),control->size()):QRect();
            clear &= QRect(shell.mapToGlobal(QPoint()),shell.size()).contains(rect);
            for(auto overlay:overlays)
                if(overlay&&overlay->isVisible()&&overlay!=control&&!overlay->isAncestorOf(control))
                    clear &= !QRect(overlay->mapToGlobal(QPoint()),overlay->size()).intersects(rect);
            check(clear,tag+" "+name+" visible and uncovered");
        }
        check(shell.viewport->fit(),tag+" Design Fit succeeds");
        QTest::qWait(50);
        const auto encoded=shell.viewport->property("designFitInsets").toRect();
        const QRect available=shell.viewport->rect().marginsRemoved(QMargins(encoded.x(),encoded.y(),encoded.width(),encoded.height()));
        double low[3],high[3];bool inside=shell.viewport->snapshot().bounds(low,high);
        for(int corner=0;inside&&corner<8;++corner) {
            double point[3];for(int axis=0;axis<3;++axis)point[axis]=(corner&(1<<axis))?high[axis]:low[axis];
            QPointF pixel;inside &= shell.viewport->projectPoint(point,&pixel)&&QRectF(available).contains(pixel);
        }
        check(inside,tag+" projected bounds inside Design Fit insets");
        capture(QString("VF16-%1-%2x%3").arg(state).arg(size.width()).arg(size.height()));
    };
    for(const QSize &size:sizes) {
        if(shell.sketchController)shell.finishSketch();
        resizeTo(size);shell.browser->setCollapsed(true);
        if(!shell.designSectionPanel||!shell.designSectionPanel->isVisible())shell.toggleDesignSection();
        if(auto collapse=shell.findChild<QAction *>("viewport.collapse"))if(collapse->isChecked())collapse->trigger();
        verifyOverlayState("section",size);
        shell.editSketch(overlaySketch);
        check(wait([&]{return !shell.viewport->navigation.animating();}),"VF-16 sketch camera settled");
        if(shell.sketchPalette)shell.sketchPalette->refresh();
        auto hint=shell.findChild<QWidget *>("sketchHint"),status=shell.findChild<QWidget *>("sketchStatusChip");
        check(shell.sketchPalette&&shell.sketchPalette->isVisible()&&hint&&hint->isVisible()&&status&&status->isVisible(),"VF-16 palette hint status shown");
        verifyOverlayState("sketch",size);
        shell.browser->setCollapsed(false);
        verifyOverlayState("browser",size);
    }
    shell.finishSketch();
    check(shell.historyRecords.size()==overlayHistory&&shell.designUndo.index()==overlayUndo,"VF-16 layout and Fit send no command or Undo");
    log << "BLOCK VF-17\n";
    resizeTo(QSize(1280,800));
    Fluid::Id gasSelection;
    for(const auto &feature:shell.design.features)if(feature.role==Fluid::Role::Gas)gasSelection=feature.id;
    check(!gasSelection.isEmpty(),"VF-17 Gas feature exists");
    shell.designSelection=gasSelection;shell.renderDesign();
    shell.propertiesDock->show();shell.propertiesDock->raise();QTest::qWait(100);
    shell.propertiesScroll->verticalScrollBar()->setValue(shell.propertiesScroll->verticalScrollBar()->maximum());
    const auto sketchDocument=shell.design.serialize();
    const int sketchHistory=shell.historyRecords.size(),sketchUndo=shell.designUndo.index();
    shell.editSketch(overlaySketch);QTest::qWait(300);
    check(shell.designSelection==overlaySketch,"VF-17 edited sketch owns selection");
    auto editingHeader=shell.findChild<QLabel *>("designEditingSketch");
    check(editingHeader&&editingHeader->isVisible()&&editingHeader->text()=="Editing Sketch 1"&&
        shell.propertiesScroll->verticalScrollBar()->value()==0&&
        shell.propertiesScroll->viewport()->rect().contains(editingHeader->mapTo(shell.propertiesScroll->viewport(),QPoint())),
        "VF-17 Editing Sketch 1 header visible at Properties top");
    auto originEditor=shell.findChild<QWidget *>("designProperty_origin_x");
    check(!originEditor||!originEditor->isVisible(),"VF-17 unrelated feature origin editor absent");
    auto sketchHint=shell.findChild<QLabel *>("sketchHint");
    check(sketchHint&&sketchHint->isVisible()&&sketchHint->heightForWidth(sketchHint->width())<=sketchHint->height(),
        "VF-17 sketch hint text fits its wrapped rectangle");
    noCollisions("VF-17 sketch context");
    bool translucent=!shell.viewport->designScene().triangles.isEmpty();
    for(const auto &triangle:shell.viewport->designScene().triangles)
        if(shell.design.feature(triangle.feature))translucent&=qAbs(triangle.rgba[3]-0.35f)<1e-6f;
    check(translucent,"VF-17 non-sketch features have local opacity 0.35 inside wall tank");
    capture("VF17-sketch-1280x800");
    shell.finishSketch();QTest::qWait(100);
    check(shell.designSelection==gasSelection&&shell.designSelectionBeforeSketch.isEmpty(),"VF-17 Finish restores Gas selection and clears retained selection");
    bool opacityRestored=false;
    for(const auto &triangle:shell.viewport->designScene().triangles)
        opacityRestored|=qAbs(triangle.rgba[3]-0.35f)>1e-6f;
    check(opacityRestored,"VF-17 Finish restores normal scene opacity");
    check(shell.design.serialize()==sketchDocument&&shell.designUndo.index()==sketchUndo&&shell.historyRecords.size()==sketchHistory,
        "VF-17 sketch presentation leaves document Undo and engine history unchanged");
    log << "BLOCK VF-18\n";
    const int taskHistory=shell.historyRecords.size(),taskUndo=shell.designUndo.index();
    auto taskTabs=shell.ribbon->findChild<QTabBar *>("designRibbonTabs");
    const QList<QPair<QString,QDockWidget *>> taskDocks={{"DESIGN",shell.propertiesDock},{"FLUID",shell.designFluidDock},
        {"MESH",shell.designMeshDock},{"STUDY",shell.designStudyDock},{"RESULTS",shell.designResultsDock}};
    check(taskTabs!=nullptr,"VF-18 Design ribbon tab bar exists");
    for(const auto &task:taskDocks) {
        int index=-1;for(int i=0;taskTabs&&i<taskTabs->count();++i)if(taskTabs->tabText(i)==task.first)index=i;
        if(index>=0)taskTabs->setCurrentIndex(index);
        QTest::qWait(150);
        check(index>=0&&task.second->isVisible()&&!task.second->visibleRegion().isEmpty(),"VF-18 ribbon "+task.first+" raises mapped dock");
    }
    capture("VF18-results-tab");
    shell.finishSketch();
    check(shell.ribbon->currentTab()=="RESULTS"&&!shell.designResultsDock->visibleRegion().isEmpty(),
        "VF-18 finishing without an active sketch preserves the Results task");
    auto clickDockTab=[&](QDockWidget *dock) {
        for(auto tabs:shell.findChildren<QTabBar *>())if(tabs!=taskTabs&&tabs->isVisible())
            for(int i=0;i<tabs->count();++i)if(tabs->tabText(i)==dock->windowTitle()) {
                for(int attempt=0;attempt<12&&!tabs->rect().contains(tabs->tabRect(i).center());++attempt) {
                    auto arrow=tabs->findChild<QToolButton *>(tabs->tabRect(i).center().x()<0?"ScrollLeftButton":"ScrollRightButton");
                    if(!arrow||!arrow->isVisible()||!arrow->isEnabled())break;
                    QTest::mouseClick(arrow,Qt::LeftButton);QTest::qWait(20);
                }
                if(!tabs->rect().contains(tabs->tabRect(i).center()))return false;
                QTest::mouseClick(tabs,Qt::LeftButton,Qt::NoModifier,tabs->tabRect(i).center());QTest::qWait(150);
                return dock->isVisible()&&!dock->visibleRegion().isEmpty();
            }
        return false;
    };
    for(const auto &task:taskDocks)
        check(clickDockTab(task.second)&&shell.ribbon->currentTab()==task.first,"VF-18 dock tab selects ribbon "+task.first);
    shell.editSketch(overlaySketch);QTest::qWait(100);
    check(clickDockTab(shell.designResultsDock)&&shell.ribbon->currentTab()=="SKETCH","VF-18 raising Results while editing keeps SKETCH tab");
    shell.finishSketch();
    QTest::qWait(100);
    check(shell.ribbon->currentTab()=="DESIGN"&&!shell.propertiesDock->visibleRegion().isEmpty(),"VF-18 Finish returns to matching DESIGN and Properties task");
    check(shell.historyRecords.size()==taskHistory&&shell.designUndo.index()==taskUndo,"VF-18 task synchronization sends no engine command or Undo");
    log << "BLOCK VF-19\n";
    check(shell.newDesignFromTemplate(":/fluid/templates/15-zero-vane-tank.fe",&why),"VF-19 open vane template: "+why);
    resizeTo(QSize(1280,800));
    const int themeHistory=shell.historyRecords.size(),themeUndo=shell.designUndo.index();
    for(int scheme:{1,2,1}) {
        setTheme(scheme);
        const auto &tokens=Theme::tokens(Theme::current());
        for(const QString &name:{QString("ribbon_design_sketch_new"),QString("designCreateDomedTank"),QString("ribbon_save"),
                QString("ribbon_undo"),QString("ribbon_redo"),QString("browserCollapse")}) {
            auto control=shell.findChild<QToolButton *>(name);
            QImage pixels=control?control->icon().pixmap(QSize(24,24),shell.devicePixelRatioF(),QIcon::Normal).toImage().convertToFormat(QImage::Format_ARGB32):QImage();
            qint64 red=0,green=0,blue=0,count=0;
            for(int y=0;y<pixels.height();++y)for(int x=0;x<pixels.width();++x) {
                const auto pixel=pixels.pixel(x,y);
                if(qAlpha(pixel)==255){red+=qRed(pixel);green+=qGreen(pixel);blue+=qBlue(pixel);++count;}
            }
            const QColor mean=count?QColor(int(red/count),int(green/count),int(blue/count)):QColor();
            const double contrast=count?Theme::contrast(mean,tokens.window):0;
            log << "VF-19 " << name << " theme " << scheme << " opaque pixels " << count << " mean " << mean.name() << " contrast " << contrast << '\n';
            check(control&&count>0&&contrast>=3,"VF-19 "+name+" icon contrast >=3 theme "+QString::number(scheme));
        }
        capture(scheme==2?"VF19-light":"VF19-dark");
    }
    check(shell.historyRecords.size()==themeHistory&&shell.designUndo.index()==themeUndo,"VF-19 theme switches send no engine command or Design Undo");
    log << "BLOCK VF-20\n";
    const QList<QPair<QString,QString>> historyCases={{":/fluid/templates/15-zero-vane-tank.fe","Gas"},
        {":/fluid/templates/01-sessile-drop.fe","Drop"}};
    for(const auto &entry:historyCases) {
        check(shell.newDesignFromTemplate(entry.first,&why),"VF-20 open "+entry.second+" template: "+why);
        Fluid::Id selectedId;for(const auto &feature:shell.design.features)if(feature.name==entry.second)selectedId=feature.id;
        check(!selectedId.isEmpty(),"VF-20 feature exists "+entry.second);
        const int selectHistory=shell.historyRecords.size(),selectUndo=shell.designUndo.index();
        for(int scheme:{1,2}) {
            setTheme(scheme);shell.designSelection=selectedId;shell.renderDesign();QTest::qWait(100);
            const auto fill=Theme::selectedFill(Theme::current()),text=Theme::readableOn(fill);
            const QString tag=entry.second+" theme "+QString::number(scheme);
            check(Theme::contrast(text,fill)>=4.5,"VF-20 selected tile contrast >=4.5 "+tag);
            int selectedIndex=-1;
            for(int i=0;i<shell.historyBar->count();++i)if(shell.historyBar->idAt(i)==selectedId)selectedIndex=i;
            const QImage pixels=shell.historyBar->grab().toImage();
            const QRect cell=shell.historyBar->itemRect(selectedIndex);
            const qreal ratio=qreal(pixels.width())/shell.historyBar->width();
            const QPoint sample(qRound((cell.left()+2)*ratio),qRound(cell.center().y()*ratio));
            const auto actual=pixels.rect().contains(sample)?pixels.pixelColor(sample):QColor();
            check(selectedIndex>=0&&actual.isValid()&&qAbs(actual.red()-fill.red())<=12&&qAbs(actual.green()-fill.green())<=12&&qAbs(actual.blue()-fill.blue())<=12,
                "VF-20 selected tile interior pixel matches fill "+tag);
            for(const auto &item:Fluid::historyItems(shell.design))
                check(!Theme::icon(item.icon,text).isNull(),"VF-20 history icon exists "+item.name+" "+tag);
            capture(QString("VF20-history-")+(scheme==1?"dark":"light")+(entry.second=="Gas"?"-Gas":""));
        }
        check(shell.historyRecords.size()==selectHistory&&shell.designUndo.index()==selectUndo,"VF-20 selecting "+entry.second+" changes no engine command or Design Undo");
    }
    setTheme(1);
    log << "BLOCK VF-21\n";
    check(shell.newDesignFromTemplate(":/fluid/templates/15-zero-vane-tank.fe",&why),"VF-21 open unsaved vane template: "+why);
    resizeTo(QSize(1000,768));shell.ribbon->setCurrentTab("DESIGN");QTest::qWait(100);
    // D-244: the document strip names the design and its disk state; the
    // workspace selector is the shared bar's Design button.
    check(shell.ribbon->documentName()=="Zero-thickness vane tank"&&shell.ribbon->documentState()=="Unsaved","VF-21 ribbon names unsaved vane design");
    auto workspaceButton=shell.findChild<QToolButton *>("workspaceDesign");
    check(workspaceButton&&workspaceButton->text().remove('&')=="Design"&&workspaceButton->isChecked(),"VF-21 workspace button has explicit name");
    for(const QString &group:{QString("INSPECT"),QString("STUDY")}) {
        auto control=shell.findChild<QToolButton *>("ribbonCollapsed_DESIGN_"+group);
        bool clear=control&&control->isVisible();
        if(control) {
            QStyleOptionToolButton option;option.initFrom(control);option.rect=control->rect();
            option.features=QStyleOptionToolButton::HasMenu;option.text=control->text();
            option.toolButtonStyle=control->toolButtonStyle();
            const QRect menu=control->style()->subControlRect(QStyle::CC_ToolButton,&option,QStyle::SC_ToolButtonMenu,control);
            const int reserve=control->property("menuIndicatorWidth").toInt()+6;
            const QRect content=control->rect().adjusted(4,0,-reserve,0);
            const QRect text=control->style()->itemTextRect(control->fontMetrics(),content,Qt::AlignBottom|Qt::AlignHCenter,true,control->text());
            log << "VF-21 " << group << " text " << text.x() << ',' << text.y() << ',' << text.width() << ',' << text.height()
                << " indicator " << menu.x() << ',' << menu.y() << ',' << menu.width() << ',' << menu.height() << '\n';
            clear&=!menu.isEmpty()&&control->rect().contains(text)&&!text.intersects(menu);
        }
        check(clear,"VF-21 collapsed "+group+" text clears its style menu indicator");
    }
    for(int scheme:{1,2}) {
        setTheme(scheme);
        const auto fluidIcon=shell.designFluidDock->windowIcon().pixmap(24,24).toImage();
        const auto studyIcon=shell.designStudyDock->windowIcon().pixmap(24,24).toImage();
        const auto resultsIcon=shell.designResultsDock->windowIcon().pixmap(24,24).toImage();
        check(!fluidIcon.isNull()&&!studyIcon.isNull()&&!resultsIcon.isNull()&&fluidIcon!=studyIcon&&fluidIcon!=resultsIcon&&studyIcon!=resultsIcon,
            "VF-21 Fluid Study Results dock icons differ theme "+QString::number(scheme));
        mode->setCurrentIndex(0);QTest::qWait(150);
        capture(QString("VF21-chrome-")+(scheme==1?"dark":"light")+"-explore");
        mode->setCurrentIndex(2);QTest::qWait(150);
        capture(QString("VF21-chrome-")+(scheme==1?"dark":"light")+"-design");
    }
    setTheme(1);
    log << "BLOCK VF-22\n";
    // D-262: the header button shows the caption at desktop widths. The
    // shortcut stays in the tooltip and on the original action.
    resizeTo(QSize(1600,900));
    class SearchPlacement : public QObject {
        bool eventFilter(QObject *object,QEvent *event) override {
            if(event->type()==QEvent::Show&&object->objectName()=="actionSearch")
                if(auto window=qobject_cast<QWidget *>(object))window->move(-4200,-4200);
            return false;
        }
    } searchPlacement;
    qApp->installEventFilter(&searchPlacement);
    for(int scheme:{1,2})for(int workspace:{0,2}) {
        mode->setCurrentIndex(workspace);setTheme(scheme);QTest::qWait(100);
        auto search=shell.findChild<QToolButton *>("ribbonSearch");
        auto shortcut=shell.findChild<QAction *>("actionSearchAction");
        const QString tag=QString::number(scheme)+" workspace "+QString::number(workspace);
        check(search&&search->isVisible()&&search->text()=="Search actions"&&
            search->toolTip().contains("Ctrl+Shift+A")&&shortcut&&
            shortcut->shortcut()==QKeySequence("Ctrl+Shift+A"),"VF-22 Search keeps its caption and shortcut theme "+tag);
        check(search&&search->accessibleName()=="Search actions (Ctrl+Shift+A)","VF-22 Search accessible name theme "+tag);
        if(search)QTest::mouseClick(search,Qt::LeftButton);
        QTest::qWait(100);
        QPointer<QDialog> dialog=shell.findChild<QDialog *>("actionSearch");
        check(dialog&&dialog->isVisible()&&dialog->frameGeometry().right()<0&&dialog->frameGeometry().bottom()<0,
            "VF-22 clicking Search opens action search off desktop theme "+tag);
        if(dialog)QTest::keyClick(dialog.data(),Qt::Key_Escape);
        QTest::qWait(100);
        check(!dialog||!dialog->isVisible(),"VF-22 Escape closes action search theme "+tag);
        capture(QString("VF22-search-")+(scheme==1?"dark":"light")+(workspace==0?"-explore":"-design"));
    }
    setTheme(1);
    log << "BLOCK VF-23\n";
    mode->setCurrentIndex(0);shell.resetLayout();QTest::qWait(150);
    // D-244: with the panel rail, Evolve opens one docked panel at a time and
    // shows no dock tab bar; Selection still shares the Inspector's area and
    // its rail row opens it there.
    if(auto row=shell.findChild<QAbstractButton *>("panelSelector_selection")) {
        row->click();   // critique F6: the rail row may be hidden; it is the same actionQTest::qWait(150);
        check(shell.dockWidgetArea(shell.selectionDock)==shell.dockWidgetArea(shell.inspectorDock)&&shell.selectionDock->isVisible()&&!shell.inspectorDock->isVisible(),
              "VF-23 Selection opens in the Inspector's place");
        if(auto inspector=shell.findChild<QAbstractButton *>("panelSelector_inspector"))inspector->click();
        QTest::qWait(150);
    } else
        check(shell.tabifiedDockWidgets(shell.inspectorDock).contains(shell.selectionDock),"VF-23 Selection tabified with Inspector");
    for(const QSize size:{QSize(1280,800),QSize(1600,960)}) {
        resizeTo(size);
        for(const auto &task:QList<QPair<QDockWidget *,QString>>{{shell.evolutionDock,"solver_runAction"},{shell.meshDock,"meshRefineWhole"}}) {
            task.first->show();task.first->raise();QTest::qWait(150);
            auto control=shell.findChild<QWidget *>(task.second);
            auto scroll=qobject_cast<QScrollArea *>(task.first->widget());
            const QRect rect=control?QRect(control->mapTo(scroll?scroll->viewport():task.first,QPoint()),control->size()):QRect();
            check(control&&control->isVisible()&&scroll&&scroll->viewport()->rect().contains(rect)&&scroll->verticalScrollBar()->value()==0,
                "VF-23 entry control visible without scrolling "+task.second+" "+QString::number(size.width()));
            check(shell.input&&shell.input->isVisible()&&!shell.input->visibleRegion().isEmpty(),"VF-23 Console input visible "+task.second+" "+QString::number(size.width()));
            capture(QString("VF23-")+(task.first==shell.evolutionDock?"evolution":"mesh")+QString("-%1x%2").arg(size.width()).arg(size.height()));
        }
    }
    log << "BLOCK VF-24\n";
    const QList<QPair<QDockWidget *,QString>> exploreForms={{shell.evolutionDock,"evolution"},{shell.analysisDock,"analysis"},
        {shell.modelPanelDock,"model"},{shell.displayDock,"display"},{shell.checkpointDock,"checkpoints"},
        {shell.meshDock,"mesh"},{shell.filesDock,"files"},{shell.inspectorDock,"inspector"}};
    for(const QSize size:{QSize(1280,800),QSize(1600,960)}) {
        shell.resetLayout();resizeTo(size);
        for(const auto &entry:exploreForms) {
            entry.first->show();entry.first->raise();QTest::qWait(100);
            auto scroll=qobject_cast<QScrollArea *>(entry.first->widget());
            if(!scroll)scroll=entry.first->findChild<QScrollArea *>();
            if(scroll)log << "VF-24 " << entry.second << " page " << scroll->widget()->width() << " viewport " << scroll->viewport()->width() << '\n';
            noFormOverflow(scroll,"VF-24 "+entry.second+" "+QString::number(size.width()));
            shortCaptionsOneLine(scroll?scroll->widget():nullptr,"VF-24 "+entry.second+" "+QString::number(size.width()));
            if(size.width()==1280)capture("VF24-"+entry.second);
        }
    }
    {
        // QA-030: a dock just wide enough for every value must not get a horizontal
        // scroll bar from a form caption; the caption wraps instead. Measure the
        // width the page needs with captions released, then size the dock to it.
        shell.resetLayout();resizeTo(QSize(1280,800));
        shell.inspectorDock->show();shell.inspectorDock->raise();QTest::qWait(100);
        auto scroll=qobject_cast<QScrollArea *>(shell.inspectorDock->widget());
        if(!scroll)scroll=shell.inspectorDock->findChild<QScrollArea *>();
        int need=0,dockWidth=shell.inspectorDock->width();
        if(scroll) {
            QList<QPair<QLabel *,int>> captions;
            for(auto form:scroll->widget()->findChildren<QFormLayout *>())
                for(int row=0;row<form->rowCount();++row)
                    if(auto item=form->itemAt(row,QFormLayout::LabelRole))
                        if(auto label=qobject_cast<QLabel *>(item->widget())) {captions << qMakePair(label,label->minimumWidth());label->setMinimumWidth(1);}
            if(scroll->widget()->layout())scroll->widget()->layout()->activate();
            need=scroll->widget()->minimumSizeHint().width();
            for(const auto &caption:captions)caption.first->setMinimumWidth(caption.second);
            for(int step=0;step<8&&scroll->viewport()->width()!=need+2;++step) {
                dockWidth+=need+2-scroll->viewport()->width();
                shell.resizeDocks({shell.inspectorDock},{dockWidth},Qt::Horizontal);QTest::qWait(150);
            }
            log << "VF-24 Inspector value width " << need << " viewport " << scroll->viewport()->width()
                << " page " << scroll->widget()->width() << " min " << scroll->widget()->minimumSizeHint().width() << '\n';
        }
        check(scroll&&need>0&&qAbs(scroll->viewport()->width()-need-2)<=2,"VF-24 Inspector dock sized to the width its values need");
        noFormOverflow(scroll,"VF-24 Inspector at its value width");
        capture("VF24-inspector-value-width");
        shell.resetLayout();
    }
    auto inspectorDetailsToggle=shell.inspectorDock->findChild<QToolButton *>("inspectorEngineDetailsToggle");
    auto revision=shell.inspectorDock->findChild<QLabel *>("stateRevision");
    check(inspectorDetailsToggle&&!inspectorDetailsToggle->isChecked()&&revision&&!revision->isVisible(),"VF-24 Inspector engine details collapsed by default");
    shell.filesDock->show();shell.filesDock->raise();QTest::qWait(50);
    auto profile=shell.filesDock->findChild<QLabel *>("filesLaunchProfile");
    check(profile&&profile->property("keepWhole").toBool()&&profile->toolTip()==profile->property("exactText").toString(),"VF-24 exact file text retained in tooltip");
    if(profile) {
        const auto copiedProfile=Verify::copiedText([&]{QTest::keyClick(profile,Qt::Key_C,Qt::ControlModifier);});
        check(copiedProfile==profile->property("exactText").toString(),"VF-24 Copy keeps full exact file text");
    }
    {
        QLabel exactProbe(shell.filesDock);
        const QString raw=QStringLiteral("C:/two  spaces/\u03b1/long exact name with  repeated spaces/file.fe | x < 2 && y > 1");
        exactProbe.setGeometry(0,0,100,24);Responsive::exactText(&exactProbe,raw);exactProbe.show();QTest::qWait(20);
        check(exactProbe.text()!=raw&&exactProbe.toolTip()==raw,"VF-24 narrow exact text retains Unicode repeated spaces and comparison characters");
        const auto copiedExact=Verify::copiedText([&]{QTest::keyClick(&exactProbe,Qt::Key_C,Qt::ControlModifier);});
        check(copiedExact==raw,"VF-24 elided exact text copies original Unicode text");
        exactProbe.resize(1200,24);QTest::qWait(20);
        check(exactProbe.text()==raw,"VF-24 widening restores complete exact text");
    }
    resizeTo(QSize(1280,800));
    for(const auto &entry:exploreForms) {
        entry.first->show();entry.first->raise();shell.resizeDocks({entry.first},{300},Qt::Horizontal);QTest::qWait(100);
        auto scroll=qobject_cast<QScrollArea *>(entry.first->widget());if(!scroll)scroll=entry.first->findChild<QScrollArea *>();
        log << "VF-24 narrow " << entry.second << " dock " << entry.first->width() << '\n';
        check(entry.first->width()>=300&&entry.first->width()<=302,"VF-24 dock reaches 300px "+entry.second);
        noFormOverflow(scroll,"VF-24 narrow "+entry.second);
    }
    log << "BLOCK VF-26\n";
    mode->setCurrentIndex(2);shell.startUntitledDesign();
    const int startHistory=shell.historyRecords.size(),startUndo=shell.designUndo.index();
    auto startCard=shell.findChild<QWidget *>("designStartCard");
    for(const auto &size:sizes) {
        resizeTo(size);shell.layoutDesignOverlays();QTest::qWait(50);
        const auto encoded=shell.viewport->property("designFitInsets").toRect();
        const QMargins insets(encoded.x(),encoded.y(),encoded.width(),encoded.height());
        const QRect clear=shell.viewportCentre->rect().marginsRemoved(insets);
        check(startCard&&startCard->isVisible(),"VF-26 empty start card visible "+QString::number(size.width()));
        check(startCard&&qAbs(startCard->geometry().center().x()-clear.center().x())<=1&&qAbs(startCard->geometry().center().y()-clear.center().y())<=1,
            "VF-26 start card centred in unobscured rectangle "+QString::number(size.width()));
        noCollisions("VF-26 empty "+QString::number(size.width()));
        check(shell.historyBar&&shell.historyBar->height()==36&&shell.historyReserve()==52,"VF-26 empty History uses 36px strip "+QString::number(size.width()));
        capture(QString("VF26-empty-%1x%2").arg(size.width()).arg(size.height()));
    }
    check(shell.historyRecords.size()==startHistory&&shell.designUndo.index()==startUndo,"VF-26 start presentation sends no command or Undo");
    for(const auto &name:{"designStartSketch","designStartSolid","designStartTemplate"}) {
        auto button=shell.findChild<QPushButton *>(name);
        check(button&&!button->icon().isNull(),"VF-26 themed icon "+QString(name));
    }
    bool templateCount=false;
    if(startCard)for(auto label:startCard->findChildren<QLabel *>())
        if(label->property("startDescription").toBool()&&label->text().contains(QString::number(Fluid::templateLibrary().size())+" templates"))templateCount=true;
    check(templateCount,"VF-26 template description uses actual library count");
    class StartModalPlacement : public QObject {
        bool eventFilter(QObject *object,QEvent *event) override {
            if(event->type()==QEvent::Show&&object->objectName()=="designTemplateDialog")
                if(auto widget=qobject_cast<QWidget *>(object))widget->move(-4200,-4200);
            return false;
        }
    } startModalPlacement;
    qApp->installEventFilter(&startModalPlacement);
    bool templateOpened=false;
    QTimer::singleShot(50,&shell,[&] {
        if(auto dialog=shell.findChild<QDialog *>("designTemplateDialog")) {
            templateOpened=dialog->isVisible();dialog->reject();
        }
    });
    if(auto button=shell.findChild<QPushButton *>("designStartTemplate"))QTest::mouseClick(button,Qt::LeftButton);
    check(templateOpened&&!shell.designFacts().hasContent,"VF-26 template action opens and cancels library");
    if(auto button=shell.findChild<QPushButton *>("designStartSolid"))QTest::mouseClick(button,Qt::LeftButton);
    check(shell.commandDialog&&shell.commandDialog->isVisible(),"VF-26 solid action opens domed tank command");
    if(shell.commandDialog)shell.commandDialog->reject();
    QTest::qWait(100);shell.layoutDesignOverlays();
    check(!shell.designFacts().hasContent&&startCard&&startCard->isVisible(),"VF-26 cancelling solid restores empty start card");
    if(auto button=shell.findChild<QPushButton *>("designStartSketch"))QTest::mouseClick(button,Qt::LeftButton);
    auto chooser=shell.viewportCentre->findChild<QWidget *>("sketchPlaneChooser");
    check(chooser&&chooser->isVisible(),"VF-26 sketch action shows plane chooser");
    if(auto button=shell.findChild<QPushButton *>("sketchPlaneXY"))QTest::mouseClick(button,Qt::LeftButton);
    check(!shell.design.sketches.isEmpty()&&startCard&&!startCard->isVisible(),"VF-26 sketch content hides start card");
    shell.finishSketch();shell.startUntitledDesign();shell.layoutDesignOverlays();
    if(auto button=shell.findChild<QPushButton *>("designStartDismiss"))QTest::mouseClick(button,Qt::LeftButton);
    check(startCard&&!startCard->isVisible(),"VF-26 Dismiss hides start card");
    mode->setCurrentIndex(0);mode->setCurrentIndex(2);QTest::qWait(50);
    check(startCard&&!startCard->isVisible(),"VF-26 Dismiss persists for this session across workspace reentry");
    qApp->removeEventFilter(&startModalPlacement);
    log << "BLOCK VF-25 live activity\n";
    const bool liveDesign=shell.newDesignFromTemplate(":/fluid/templates/01-sessile-drop.fe",&why)&&
        shell.saveDesign(out.filePath("VF25-live.fe"),&why);
    shell.showDesignPanel("Study");
    if(liveDesign)shell.previewDesignStudy(true);
    check(liveDesign&&wait([&]{return shell.studyStatus.startsWith("Applied");},60000)&&settle(),"VF-25 Apply live activity fixture");
    const bool submitted=shell.runAction("evolve.go",{{"count","1000000"}},"VF-25 explicit live activity");
    auto pendingPrimary=shell.findChild<QPushButton *>("designStudyNext");
    auto pendingStop=shell.findChild<QPushButton *>("designStudy_stop");
    check(submitted&&pendingPrimary&&pendingPrimary->text()=="Stop"&&pendingStop&&pendingStop->isEnabled(),"VF-25 submitted command immediately offers Stop");
    check(submitted&&wait([&]{return engine.busy();}),"VF-25 explicit run becomes busy");
    check(wait([&] {
        auto primary=shell.findChild<QPushButton *>("designStudyNext");
        auto stop=shell.findChild<QPushButton *>("designStudy_stop");
        auto stage=shell.findChild<QLabel *>("designStudyStage");
        return primary&&primary->isVisible()&&primary->isEnabled()&&primary->text()=="Stop"&&stop&&stop->isEnabled()&&stage&&stage->text()=="Running";
    }),"VF-25 live Running updates primary and secondary Stop without reopening Study");
    check(wait([&] {
        auto primary=shell.findChild<QPushButton *>("designStudyNext");
        return primary&&primary->height()>=primary->sizeHint().height();
    }),"VF-25 primary Stop retains usable height in short Study dock");
    check(wait([&] {
        auto status=shell.findChild<QLabel *>("designStudyStatus");
        return status&&status->height()>=status->heightForWidth(status->width());
    }),"VF-25 short Study card retains wrapped status height");
    capture("VF25-study-Running");
    if(auto primary=shell.findChild<QPushButton *>("designStudyNext"))QTest::mouseClick(primary,Qt::LeftButton);
    const bool stopped=wait([&]{return engine.ready&&!engine.busy();},10000);
    check(stopped,"VF-25 primary Stop returns to Ready");
    if(!stopped){shell.runDesignAction("design.study_stop");settle();}
    check(wait([&] {
        auto primary=shell.findChild<QPushButton *>("designStudyNext");
        auto stop=shell.findChild<QPushButton *>("designStudy_stop");
        return primary&&primary->text()=="Solve"&&stop&&!stop->isEnabled();
    }),"VF-25 idle restores Solve and disables Stop without reopening Study");
    mode->setCurrentIndex(0);
    const bool hiddenSubmitted=shell.runAction("evolve.go",{{"count","1000000"}},"VF-25 activity across workspace switch");
    auto hiddenStop=shell.findChild<QPushButton *>("designStudy_stop");
    check(hiddenSubmitted&&hiddenStop&&hiddenStop->isEnabled(),"VF-25 retained Study Stop updates while dock is hidden");
    if(hiddenStop&&hiddenStop->isEnabled())hiddenStop->click();
    else shell.runDesignAction("design.study_stop");
    check(settle(),"VF-25 retained Study Stop returns to Ready across workspace switch");
    mode->setCurrentIndex(2);
    return passed ? 0 : 1;
}
