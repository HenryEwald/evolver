#include "shell.h"
#include "help/controllocator.h"
#include "verifyhistory.h"
#include "verifysettle.h"
#include "engine.h"
#include "commandhistory.h"
#include <QAction>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QMouseEvent>
#include <QPushButton>
#include <QSlider>
#include <QMenu>
#include <QMenuBar>
#include <QOpenGLContext>
#include <QStatusBar>
#include <QTextStream>
#include <QToolButton>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

int verifySection(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);QFile file(directory+"/checks.txt");
    if(!file.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&file);bool passed=true;
    auto check=[&](bool ok,const QString &name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';log.flush();passed&=ok;};
    auto wait=[&](auto condition){QElapsedTimer t;t.start();while(!condition()&&t.elapsed()<30000)QTest::qWait(20);return condition();};
    // FIX-408: one sample 100 ms after a command can land in History's own dump.
    auto ready=[&](Engine &e){return Verify::settled(shell,e);};
    auto typed=[&](Engine &e,const QString &text){return e.submit(text)&&ready(e);};
    auto &v=*shell.viewport;
    check(ready(engine)&&wait([&]{return v.hasSnapshot();}),"cube snapshot arrives at READY_MAIN");
    check(shell.windowHandle()&&shell.windowHandle()->isExposed()&&v.context()&&v.context()->isValid(),"real exposed off-desktop GPU window");
    log<<"renderer "<<v.renderer<<" GL "<<v.version<<'\n';
    auto action=shell.findChild<QAction *>("actionSectionPlane");
    auto hud=v.findChild<QToolButton *>("sectionHudButton");
    check(action&&action->isCheckable()&&hud&&!hud->accessibleName().isEmpty(),"View and HUD production controls exist");
    if(!action||!hud)return 1;
    bool menuPath=false;
    for(auto entry:shell.menuBar()->actions())if(entry->menu() && QString(entry->text()).remove('&')=="View")menuPath=Help::menuPathOf(action).startsWith("View menu >");
    check(menuPath,"checkable Section action remains reachable in View after menu construction");
    // lexinit.c initializes plane 1 to {1,0,0,0}, even with clip_view off.
    // Establish the all-zero fixture required to exercise choosing plane 1.
    check(shell.dispatch("clip_coeff[1][1] := 0; clip_coeff[1][2] := 0; clip_coeff[1][3] := 0; clip_coeff[1][4] := 0; clip_view off","section verification")&&ready(engine),"clear engine default plane 1 for unused-plane fixture");
    Camera front;front.setIdentity(4);
    check(shell.dispatch(front.commands(),"section verification")&&ready(engine),"fixed FRONT camera");
    v.fit();v.commitCamera();check(ready(engine),"fitted camera committed");
    auto preset=ViewPresentation::legacy();preset.showCube=false;preset.showTriad=false;v.setPresentation(preset);
    const auto fullBytes=engine.geometryBytes;
    const QImage full=v.grabFramebuffer();full.save(directory+"/full.png");
    double low[3],high[3];v.snapshot().bounds(low,high);
    const double outside[]={(low[0]+high[0])/2,low[1]+.3*(high[1]-low[1]),low[2]+.85*(high[2]-low[2])};QPointF probe;
    check(v.projectPoint(outside,&probe),"outside probe projects into viewport");
    auto commands=[&](int start){return Verify::commandsSince(shell.historyRecords,start);};
    const int history=shell.historyRecords.size();
    action->trigger();QTest::qWait(100);
    check(v.sectionEnabled&&v.presentation.sectionPlane==1,"enable chooses plane 1");
    check(shell.historyRecords.size()==history,"enabling sends no model command");
    const QPoint handle=v.sectionHandlePixel().toPoint(),end=handle+QPoint(0,60);
    QTest::mousePress(&v,Qt::LeftButton,Qt::NoModifier,handle);
    QMouseEvent move(QEvent::MouseMove,end,v.mapToGlobal(end),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
    QCoreApplication::sendEvent(&v,&move);QTest::qWait(100);
    const QImage preview=v.grabFramebuffer();preview.save(directory+"/preview.png");
    check(v.sectionDragging&&v.sectionClipping&&v.renderEvidence().previewClipping(),"60px drag sets real clipping uniform");
    check(shell.historyRecords.size()==history,"drag preview leaves History unchanged");
    auto studio=preset;studio.lighting=ViewPresentation::Lighting::Studio;studio.gradientBackground=true;v.setPresentation(studio);
    const QImage studioPreview=v.grabFramebuffer();studioPreview.save(directory+"/studio-preview.png");
    const QPoint studioPixel=(probe*v.devicePixelRatioF()).toPoint();
    check(v.renderEvidence().previewClipping() && studioPreview.pixelColor(studioPixel)==studioPreview.pixelColor(3,studioPixel.y()),"Studio preview also discards outside probe with real uniform");
    v.setPresentation(preset);
    check(v.presentation.sectionPlane==1,"lighting changes preserve owned engine plane");
    const auto plane=v.sectionCurrent;
    check(!Section::kept(plane,outside),"probe outside kept side");
    check(plane.offset<(low[2]+high[2])/2,"downward Z handle drag decreases offset in model units");
    double centre[]={(low[0]+high[0])/2,(low[1]+high[1])/2,(low[2]+high[2])/2};
    QPointF centrePixel,unitPixel;v.projectPoint(centre,&centrePixel);centre[2]+=1;v.projectPoint(centre,&unitPixel);
    const double expectedOffset=(low[2]+high[2])/2+60/(unitPixel.y()-centrePixel.y());
    check(std::abs(plane.offset-expectedOffset)<1e-6,"60px offset agrees with independent projected model-unit calculation");
    const auto expected=Section::commitCommands(1,plane);
    const auto snapshot=engine.geometrySnapshot;
    QTest::mouseRelease(&v,Qt::LeftButton,Qt::NoModifier,end);
    check(ready(engine)&&wait([&]{return engine.geometrySnapshot>snapshot&&!v.sectionClipping;}),"release replaced by engine snapshot and clears local clipping");
    check(commands(history).size()==1&&commands(history).first().command==expected&&commands(history).first().origin=="section plane","release dispatches exactly one expected command in History");
    Engine independent(nullptr);independent.launch(engine.executablePath(),QDir(engine.workingDirectory()).filePath("fe/cube.fe"),engine.workingDirectory());
    check(ready(independent)&&typed(independent,"autodisplay on")&&typed(independent,expected),"independent engine types same section commands");
    check(independent.submit("show")&&wait([&]{return independent.inputContext()=="graphics";})&&typed(independent,"q"),"independent show snapshot published");
    const auto hash=[](const QByteArray &b){return QCryptographicHash::hash(b,QCryptographicHash::Sha256).toHex();};
    check(!engine.geometryBytes.isEmpty()&&hash(engine.geometryBytes)==hash(independent.geometryBytes)&&engine.geometryBytes==independent.geometryBytes,"section snapshot SHA-256 equals independent engine");
    log<<"active hash "<<hash(engine.geometryBytes)<<" independent hash "<<hash(independent.geometryBytes)<<'\n';
    const auto clipped=Snapshot::decode(engine.geometryBytes,engine.geometryManifest);bool allKept=clipped.valid;
    for(const auto &f:clipped.facets)for(const auto &p:f.point)allKept&=p[2]<=plane.offset+1e-6;
    check(allKept&&engine.geometryBytes!=fullBytes,"engine removes outside probe half-space");
    const QImage committed=v.grabFramebuffer();committed.save(directory+"/committed.png");
    const QPoint pixel=(probe*v.devicePixelRatioF()).toPoint();
    const QColor background=full.pixelColor(3,full.height()/2);
    auto backgroundAt=[&](const QImage &frame){const QColor c=frame.pixelColor(pixel);return std::abs(c.red()-background.red())<=1&&std::abs(c.green()-background.green())<=1&&std::abs(c.blue()-background.blue())<=1;};
    check(!backgroundAt(full)&&backgroundAt(preview)&&backgroundAt(committed),"outside probe shows background in preview and engine frame");
    const int offHistory=shell.historyRecords.size();action->trigger();
    check(ready(engine)&&!v.sectionEnabled&&commands(offHistory).size()==1&&commands(offHistory).first().command=="clip_view off","Off dispatches clip_view off once");
    check(engine.geometryBytes==fullBytes,"Off restores full cube snapshot");
    // Occupied plane and popup changes use the same production path.
    // A typed edit makes plane 1 foreign, so the tool must not reuse it (an unedited own plane is reused).
    check(shell.dispatch("clip_coeff[1][4] := 99","section verification")&&ready(engine),"typed edit makes plane 1 foreign");
    action->trigger();check(v.sectionEnabled&&v.presentation.sectionPlane==2,"Off keeps coefficients; re-enable chooses next unused plane");
    auto flip=hud->findChild<QAction *>("sectionChoice4");
    const int flipHistory=shell.historyRecords.size();const auto flipped=Section::flipped(v.sectionCurrent);
    if(flip)flip->trigger();
    check(flip&&ready(engine)&&commands(flipHistory).size()==1&&commands(flipHistory).first().command==Section::commitCommands(2,flipped),"popup Flip commits exact plane without touching plane 1");
    const QJsonValue firstPlane=engine.stateValues.value("display").toObject().value("clip_coeff").toArray()[0];
    for(int choice=0;choice<4;++choice) {
        auto control=hud->findChild<QAction *>(QString("sectionChoice%1").arg(choice));
        SectionPlane target;
        if(choice<3)target=Section::axisPlane(choice,low,high);
        else {const double direction[]={1,0,0},centre[]={(low[0]+high[0])/2,(low[1]+high[1])/2,(low[2]+high[2])/2};target=Section::alignedToView(direction,centre);}
        const int before=shell.historyRecords.size();if(control)control->trigger();
        check(control && ready(engine) && commands(before).size()==1 && commands(before).first().command==Section::commitCommands(2,target),QString("popup choice %1 dispatches exact plane once").arg(choice));
        check(engine.stateValues.value("display").toObject().value("clip_coeff").toArray()[0]==firstPlane,"other occupied plane left unchanged");
    }
    check(shell.dispatch("clip_coeff[2][4] := .125","section verification")&&ready(engine)&&v.sectionCurrent.offset==.125&&!v.sectionClipping,"typed engine coefficient synchronizes gizmo without local clipping");
    action->trigger();check(ready(engine),"second section turned off");
    // Seeded engine plane 1 {1,0,0,0} must not keep cutting the YZ plane (the reported defect).
    {
        QStringList zero;for(int k=1;k<=10;++k)for(int j=1;j<=4;++j)zero<<QString("clip_coeff[%1][%2] := %3").arg(k).arg(j).arg(k==1&&j==1?1:0);
        check(shell.dispatch(zero.join("; ")+"; clip_view off","section verification")&&ready(engine),"engine seeded default plane 1 restored");
        action->trigger();QTest::qWait(100);
        auto panel=v.findChild<QFrame *>("sectionPanel");
        check(v.sectionEnabled&&panel&&panel->isVisible(),"section panel pops up when the section is enabled");
        if(panel) {
            check(v.presentation.sectionPlane==2,"seeded plane 1 is not reused as the section plane");
            auto yButton=panel->findChild<QPushButton *>("sectionPanelAxis1");
            const int before=shell.historyRecords.size();
            if(yButton)yButton->click();
            check(yButton&&ready(engine)&&commands(before).size()==1,"panel Y preset commits one command");
            const auto clip=engine.stateValues.value("display").toObject().value("clip_coeff").toArray();
            bool seeded=true;for(int j=0;j<4;++j)seeded&=clip[0].toArray()[j].toString().toDouble()==0&&clip[0].toArray()[j].toDouble()==0;
            check(seeded,"first section commit zeroes the seeded plane 1");
            check(std::abs(v.sectionCurrent.normal[1]-1)<1e-12&&v.sectionCurrent.normal[0]==0,"plane now cuts perpendicular to Y");
            auto offsetBox=panel->findChild<QDoubleSpinBox *>("sectionOffset");
            const int before2=shell.historyRecords.size();
            if(offsetBox)offsetBox->setValue(0.125);
            check(offsetBox&&ready(engine)&&commands(before2).size()==1&&std::abs(v.sectionCurrent.offset-0.125)<1e-9,"exact position entry commits that offset");
            auto azBox=panel->findChild<QDoubleSpinBox *>("sectionAzimuth");
            const int before3=shell.historyRecords.size();
            if(azBox)azBox->setValue(0);
            check(azBox&&ready(engine)&&commands(before3).size()==1&&std::abs(v.sectionCurrent.normal[0]-1)<1e-9,"azimuth 0 tilts the plane normal to X");
            // Engine geometry must follow every committed orientation, not only the panel numbers.
            auto engineCut=[&](const SectionPlane &want){
                const auto cut=Snapshot::decode(engine.geometryBytes,engine.geometryManifest);bool ok=cut.valid&&!cut.facets.isEmpty();
                for(const auto &f:cut.facets)for(const auto &p:f.point){const double q[3]={p[0],p[1],p[2]};double d=0;for(int k=0;k<3;++k)d+=want.normal[k]*q[k];ok&=d<=want.offset+1e-6;}
                return ok;
            };
            auto rotate=panel->findChild<QPushButton *>("sectionRotateZPlus");
            auto snapBefore=engine.geometrySnapshot;
            if(rotate)rotate->click();
            check(rotate&&ready(engine)&&std::abs(v.sectionCurrent.normal[0]-std::cos(3.14159265358979323846/12))<1e-9,"rotate +Z steps the normal by 15 degrees");
            check(wait([&]{return engine.geometrySnapshot>snapBefore&&!v.sectionClipping;})&&engineCut(v.sectionCurrent),"rotate +Z re-cuts the engine geometry on the new plane");
            auto azSlider=panel->findChild<QSlider *>("sectionAzimuthSlider");
            snapBefore=engine.geometrySnapshot;
            const int dragStart=shell.historyRecords.size();
            if(azSlider){azSlider->setSliderDown(true);azSlider->setSliderPosition(600);QTest::qWait(50);
                check(v.sectionClipping && std::abs(v.sectionCurrent.normal[0]-0.5)<1e-6 &&
                      shell.historyRecords.size()==dragStart,"60 degree preview follows the thumb without dispatch");
                log<<"during drag down="<<azSlider->isSliderDown()<<" value="<<azSlider->value()<<" clipping="<<v.sectionClipping<<" n0="<<v.sectionCurrent.normal[0]<<'\n';azSlider->setSliderDown(false);}
            const double sixty=3.14159265358979323846/3;
            check(azSlider&&ready(engine)&&commands(dragStart).size()==1&&wait([&]{return engine.geometrySnapshot>snapBefore&&!v.sectionClipping;})&&std::abs(v.sectionCurrent.normal[0]-std::cos(sixty))<1e-6&&std::abs(v.sectionCurrent.normal[1]-std::sin(sixty))<1e-6,"azimuth slider drag to 60 degrees commits that normal");
            log<<"slider normal "<<v.sectionCurrent.normal[0]<<" "<<v.sectionCurrent.normal[1]<<" "<<v.sectionCurrent.normal[2]<<" history "<<commands(dragStart).value(0).command<<'\n';
            check(engineCut(v.sectionCurrent),"azimuth slider re-cuts the engine geometry on the new plane");
        }
        action->trigger();check(ready(engine)&&!v.sectionEnabled,"panel section turned off");
        check(!v.findChild<QFrame *>("sectionPanel")->isVisible(),"panel hides when the section is off");
    }
    check(shell.dispatch("go 2000","section verification"),"start go 2000");
    const int busyHistory=shell.historyRecords.size();const bool enabled=v.setSection(true);
    check(!enabled&&!action->isEnabled()&&!v.sectionEnabled&&shell.historyRecords.size()==busyHistory&&shell.statusBar()->currentMessage().contains("READY_MAIN"),"busy enabling refused with reason and nothing sent");
    engine.cancel();check(ready(engine),"busy run cancelled at boundary");
    action->trigger();check(v.sectionEnabled,"section enabled for refused-release check");
    const QPoint retryHandle=v.sectionHandlePixel().toPoint(),retryEnd=retryHandle+QPoint(0,20);
    QTest::mousePress(&v,Qt::LeftButton,Qt::NoModifier,retryHandle);
    QMouseEvent retryMove(QEvent::MouseMove,retryEnd,v.mapToGlobal(retryEnd),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);QCoreApplication::sendEvent(&v,&retryMove);
    check(v.sectionDragging&&shell.dispatch("go 2000","section verification"),"engine becomes busy during section drag");
    const int releaseHistory=shell.historyRecords.size();
    QTest::mouseRelease(&v,Qt::LeftButton,Qt::NoModifier,retryEnd);
    check(v.sectionEnabled&&v.sectionClipping&&!v.sectionDragging&&shell.historyRecords.size()==releaseHistory,"busy release retains fragment preview and queues no section command");
    engine.cancel();check(ready(engine),"refused-release run cancelled");
    action->trigger();check(ready(engine)&&!v.sectionEnabled&&!v.sectionClipping,"Off discards refused preview through engine command");
    // All ten occupied planes are refused without modifying their coefficients.
    QStringList occupied;
    for(int k=1;k<=10;++k)occupied<<Section::commitCommands(k,SectionPlane{}).section("; clip_view",0,0);
    check(shell.dispatch(occupied.join("; "),"section verification")&&ready(engine),"ten occupied planes published");
    const int occupiedHistory=shell.historyRecords.size();
    check(!v.setSection(true) && shell.historyRecords.size()==occupiedHistory && shell.statusBar()->currentMessage()=="All 10 engine clip planes are in use","all ten occupied refused with exact reason");
    independent.stop();
    QFile activeLog(directory+"/engine.txt"),typedLog(directory+"/independent.txt");
    if(activeLog.open(QIODevice::WriteOnly))activeLog.write(engine.stdoutBytes+engine.stderrBytes);
    if(typedLog.open(QIODevice::WriteOnly))typedLog.write(independent.stdoutBytes+independent.stderrBytes);
    log.flush();return passed?0:1;
}
