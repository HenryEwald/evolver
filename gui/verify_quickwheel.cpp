#include "verify_workspacecommon.h"
#include "quickwheel.h"
#include "commandhistory.h"
#include "ribbon.h"
#include "workspacechrome.h"
#include "fluid/sketchcontroller.h"
#include <QDir>
#include <QFile>
#include <QMouseEvent>
#include <QTextStream>
#include <QTimer>
#include <cmath>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

int verifyQuickWheel(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);
    QFile file(directory+"/checks.txt");
    if(!file.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&file);
    bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log<<(ok?"PASS ":"FAIL ")<<name<<Qt::endl;
        passed &= ok;
    };
    for(int n=0;n<500 && (!engine.ready || engine.busy());++n) QTest::qWait(20);
    auto &v=*shell.viewport;
    check(engine.ready && v.hasSnapshot(),"live model loaded");
    auto open=[&](QString name,QString expected,int choice=-1,bool element=false) {
        QTest::qWait(120);
        bool seen=false,hovered=false;
        QTimer::singleShot(100,&shell,[&] {
            auto popup=QApplication::activePopupWidget();
            auto wheel=dynamic_cast<QuickWheel *>(popup);
            if(!wheel) {
                if(popup) popup->close();
                return;
            }
            seen=true;
            const auto labels=wheel->shortcuts();
            log<<name<<" "<<labels.join(" | ")<<Qt::endl;
            check(labels.size()==8 && !labels.contains(QString()) && labels.contains(expected),
                  name+" has eight bound shortcuts including "+expected);
            check(wheel->width()==wheel->height(),name+" square wheel");
#ifdef Q_OS_WIN
            // The route sets an opacity, which alone makes any window layered. Windows reports
            // that opacity only for windows without per-pixel alpha.
            const HWND native=HWND(wheel->winId());
            check((GetWindowLongPtrW(native,GWL_EXSTYLE)&WS_EX_LAYERED) &&
                  !GetLayeredWindowAttributes(native,nullptr,nullptr,nullptr),
                  name+" window has transparent corners");
#endif
            if(element) check(!wheel->property("elementType").toString().isEmpty(),name+" acts on the picked element");
            const QPoint centre(wheel->width()/2,wheel->height()/2);
            const QPoint east=centre+QPoint(wheel->width()/3,0);
            // Sent to the widget: QTest::mouseMove would move the desktop cursor.
            const auto before=wheel->grab().toImage();
            QMouseEvent move(QEvent::MouseMove,QPointF(east),QPointF(wheel->mapToGlobal(east)),
                             Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(wheel,&move);
            const auto after=wheel->grab().toImage();
            after.save(directory+"/"+name+".png");
            hovered=after!=before;
            if(choice==8) {
                const auto original=wheel->actions();
                QTimer::singleShot(60,&shell,[&,original] {
                    auto menu=qobject_cast<QMenu *>(QApplication::activePopupWidget());
                    check(menu && menu->objectName()=="quickFullMenu" && menu->actions()==original,
                          "centre opens all original actions in order");
                    if(menu) {
                        menu->grab().save(directory+"/full.png");
                        QTest::keyClick(menu,Qt::Key_Escape);
                    }
                });
                QTest::mouseClick(wheel,Qt::LeftButton,Qt::NoModifier,centre);
            } else if(choice>=10) {
                // Sector choice-10 by mouse, clockwise from the top.
                const double angle=(choice-10)*3.141592653589793/4;
                QTest::mouseClick(wheel,Qt::LeftButton,Qt::NoModifier,
                    centre+QPoint(qRound(std::sin(angle)*wheel->width()/3),qRound(-std::cos(angle)*wheel->width()/3)));
                if(wheel->isVisible()) wheel->close();
            } else if(choice>=0) {
                QTest::keyClick(wheel,Qt::Key(Qt::Key_1+choice));
                if(wheel->isVisible()) wheel->close();
            } else QTest::keyClick(wheel,Qt::Key_Escape);
        });
        QTest::mouseClick(&v,Qt::RightButton,Qt::NoModifier,
                          shell.designMode || element ? v.rect().center() : QPoint(8,8));
        check(seen && !QApplication::activePopupWidget(),name+" right-click and dismiss");
        return hovered;
    };
    const auto history=shell.historyRecords.size();
    for(const auto &pair:QList<QPair<QString,QString>>{
            {"inspector","Step"},{"evolution","Scale"},{"mesh","Average all"},
            {"selection","Elements"},{"modelPanel","Volumes"},{"displayPanel","Grid"},
            {"advancedAnalysis","Ritz"},{"files","Open"},{"checkpoints","Undo"}}) {
        auto dock=shell.findChild<QDockWidget *>(pair.first);
        if(!dock) { check(false,pair.first); continue; }
        shell.workspaceChrome->openPanel(dock);
        open(pair.first,pair.second,pair.first=="inspector"?8:-1);
    }
    check(shell.historyRecords.size()==history,"dismissal sends no engine command");
    open("element","Inspect",-1,true);
    auto mode=WorkspaceEvidence::selector(shell);
    if(!mode) return 1;
    mode->setCurrentIndex(2);
    QTest::qWait(200);
    if(!shell.designMode || !shell.ribbon) return 1;
    for(const auto &pair:QList<QPair<QString,QString>>{
            {"FLUID","Gravity"},{"MESH","Sizing"},{"STUDY","Solve"},
            {"RESULTS","Modes"},{"RESEARCH","Figures"},{"DESIGN","Sketch"}}) {
        shell.ribbon->setCurrentTab(pair.first);
        open(pair.first,pair.second,pair.first=="DESIGN"?1:-1);
    }
    open("plane","XY",1);
    check(bool(shell.sketchController),"Sketch then XY starts the sketch controller");
    if(shell.sketchController) {
        using Fluid::SketchTool;
        const QList<QPair<QString,SketchTool>> tools={{"Select",SketchTool::Select},{"Line",SketchTool::Line},
            {"Rectangle",SketchTool::Rectangle},{"Circle",SketchTool::Circle},{"Arc",SketchTool::Arc},
            {"Dimension",SketchTool::Dimension},{"Trim",SketchTool::Trim}};
        // Let the turn into the sketch plane finish first.
        auto camera=v.camera.view;
        for(int still=0,n=0;still<15 && n<250;++n) {
            QTest::qWait(20);
            still=v.camera.view==camera?still+1:0;
            camera=v.camera.view;
        }
        // Keys 1, 3 and 7 are also viewport shortcuts; the open wheel must win.
        for(int base : {0,10}) for(int i=0;i<tools.size();++i) {
            const auto way=base?QString("click"):QString("key");
            shell.sketchController->setTool(i?SketchTool::Select:SketchTool::Line);
            const bool lit=open("sketch-"+way+"-"+tools[i].first,"Dimension",base+i);
            check(shell.sketchController->tool()==tools[i].second,tools[i].first+" by "+way);
            if(!base && !i) check(lit,"hover highlights the sector");
        }
        check(v.camera.view==camera,"wheel keys leave the camera alone");
        shell.finishSketch();
    }
    return passed?0:1;
}
