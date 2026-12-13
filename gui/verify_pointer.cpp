// gui/verify_pointer.cpp
// Pointer feedback gate: controls a click acts on show a pointing hand
// (MotionStyle), text fields keep the I-beam, and the viewport shows the
// shape of the surface under the pointer or of the gesture in progress.
#include "shell.h"
#include "engine.h"
#include "viewcube.h"
#include "viewport.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QMouseEvent>
#include <QTextStream>
#include <QToolBar>
#include <QWindow>
#include <QtTest/QTest>

int verifyPointer(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);
    QFile file(QDir(directory).filePath("checks.txt"));
    if(!file.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&file);
    bool passed=true;
    auto check=[&](bool condition,const QString &name) {
        log<<(condition?"PASS ":"FAIL ")<<name<<Qt::endl;
        passed&=condition;
        return condition;
    };
    auto wait=[&] {
        QElapsedTimer timer;
        timer.start();
        do {
            QTest::qWait(30);
            if(engine.ready && !engine.busy()) return true;
        } while(!engine.failed && timer.elapsed()<10000);
        return false;
    };
    shell.selectWorkspace(Shell::Workspace::Evolve);
    auto v=shell.viewport;
    if(!check(wait() && shell.windowHandle()->isExposed() && v->isValid() && v->snapshot().valid,
              "real window and cube.fe scene · "+v->renderer)) return 1;
    auto bar=shell.findChild<QToolBar *>("workflow");
    auto step=shell.findChild<QAction *>("stepAction");
    auto button=bar && step?bar->widgetForAction(step):nullptr;
    if(check(button && button->isEnabled(),"workflow Step button")) {
        check(button->cursor().shape()==Qt::PointingHandCursor,"enabled button shows a pointing hand");
        button->setEnabled(false);
        check(button->cursor().shape()==Qt::ArrowCursor,"disabled button shows the arrow");
        button->setEnabled(true);
        check(button->cursor().shape()==Qt::PointingHandCursor,"re-enabled button shows a pointing hand again");
    }
    QLineEdit *field=nullptr;
    for(auto e:shell.findChildren<QLineEdit *>())if(e->isVisible()){field=e;break;}
    check(field && field->cursor().shape()==Qt::IBeamCursor,"text field keeps the I-beam");

    auto presentation=v->presentation;presentation.preset=ViewPresentation::NavPreset::Evolver;presentation.showCube=true;
    v->setPresentation(presentation);
    auto shape=[&](QPoint at) {
        // Buttonless moves go straight to the viewport, as verify_modeltree's hover does.
        QMouseEvent move(QEvent::MouseMove,at,v->mapToGlobal(at),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(v,&move);QTest::qWait(250);
        return Qt::CursorShape(v->property("pointerShape").toInt());
    };
    const auto cube=ViewCube::layout(v->rect()).cube.center().toPoint();
    check(shape(cube)==Qt::PointingHandCursor,"view cube shows a pointing hand");
    check(shape(QPoint(6,v->height()-6))==Qt::ArrowCursor,"empty viewport shows the arrow");
    const QPoint centre=v->rect().center();
    const auto over=shape(centre);
    log<<"hover tip at centre: "<<v->property("hoverTip").toString()<<Qt::endl;
    check(over==Qt::PointingHandCursor,"model element under the pointer shows a pointing hand");
    QTest::mousePress(v,Qt::LeftButton,Qt::NoModifier,centre);
    for(int i=1;i<=6;++i)QTest::mouseMove(v,centre+QPoint(8*i,0),20);
    QTest::qWait(60);
    check(v->cursor().shape()==Qt::ClosedHandCursor,"orbit drag shows a closed hand");
    QTest::mouseRelease(v,Qt::LeftButton,Qt::NoModifier,centre+QPoint(48,0));
    wait();
    check(v->cursor().shape()!=Qt::ClosedHandCursor,"release ends the closed hand");
    v->grab().save(QDir(directory).filePath("viewport.png"));
    log<<(passed?"PASS":"FAIL")<<" pointer"<<Qt::endl;
    return passed?0:1;
}
