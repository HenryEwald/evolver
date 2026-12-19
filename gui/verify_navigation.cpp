#include "shell.h"
#include "commandhistory.h"
#include "verify_input.h"
#include "engine.h"
#include "viewport.h"
#include "selection.h"
#include "actions.h"
#include <QApplication>
#include <QAction>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QInputDialog>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPushButton>
#include <QStatusBar>
#include <QMenu>
#include <QLineF>
#include <QComboBox>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

int verifyNavigation(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&checks);bool passed=true;int count=0;
    auto check=[&](bool ok,const QString &name){++count;log<<(ok?"PASS ":"FAIL ")<<name<<'\n';log.flush();passed&=ok;};
    auto wait=[&](auto condition,int timeout=30000){QElapsedTimer t;t.start();while(!condition()&&t.elapsed()<timeout)QTest::qWait(20);return condition();};
    auto ready=[&]{return engine.ready&&!engine.busy()&&engine.inputContext().isEmpty();};
    auto settle=[&]{return wait(ready)&&(QTest::qWait(60),ready());};
    auto run=[&](const QString &command){return shell.dispatch(command,"Navigation verification")&&settle();};
    auto &v=*shell.viewport;
    auto transition=[&]{return wait([&]{return !v.navigation.animating()&&!v.previewing&&ready();});};
    auto cameraHistory=[&]{int n=0;for(const auto &r:shell.historyRecords)if(r.command.startsWith("view_matrix["))++n;return n;};
    auto difference=[](const Camera &a,const Camera &b)->double{double worst=0;if(a.dimension!=b.dimension||a.isEmpty()||b.isEmpty())return INFINITY;for(int i=0;i<a.view.size();++i)worst=qMax(worst,std::fabs(a.view[i]-b.view[i]));return worst;};
    auto bytes=[](const QString &path){QFile f(path);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();};
    auto matrix=[](const Engine &e){Camera c;auto d=e.stateValues.value("display").toObject();c.dimension=d.value("view_dimension").toString().toInt();for(auto value:d.value("view_matrix").toArray())c.view.append(value.toString().toDouble());return c;};
    auto drag=[&](Qt::MouseButton button,Qt::KeyboardModifiers mods,QPoint from,QPoint to){
        QTest::mousePress(&v,button,mods,from);
        QMouseEvent move(QEvent::MouseMove,to,v.mapToGlobal(to),Qt::NoButton,button,mods);QApplication::sendEvent(&v,&move);
        QTest::mouseRelease(&v,button,mods,to);
    };
    auto wheel=[&](QPoint pixel){QWheelEvent e(pixel,v.mapToGlobal(pixel),QPoint(),QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(&v,&e);};
    auto reset=[&]{Camera c;c.setIdentity(4);double low[3],high[3];if(v.snapshot().bounds(low,high))c.fit(low,high);v.camera=c;v.previewing=true;v.commitCamera();return settle();};
    auto load=[&](const QString &path){const auto generation=engine.stateGeneration;return run("load "+Actions::quoteString(QFileInfo(path).absoluteFilePath()))&&wait([&]{return engine.stateGeneration!=generation&&v.hasSnapshot()&&engine.geometryGeneration==engine.stateGeneration;});};
    check(settle()&&wait([&]{return v.hasSnapshot();}),"cube engine and snapshot ready");
    if(!v.hasSnapshot())return 1;
    check(QGuiApplication::platformName()=="windows"&&shell.windowHandle()->isExposed()&&shell.pos().x()<0&&shell.pos().y()<0,"real window exposed off desktop");
    const QString renderer=v.renderer.toLower();
    check(v.isValid()&&v.failure.isEmpty()&&!renderer.isEmpty()&&!renderer.contains("software")&&!renderer.contains("llvmpipe")&&!renderer.contains("gdi generic"),"real hardware OpenGL draws navigation");
    log<<"renderer "<<v.renderer<<" GL "<<v.version<<'\n';
    // D-238: the Program dock and its operation palette are gone; programs are
    // written as text in the Editor, so no palette can offer window navigation.
    check(!shell.findChild<QComboBox *>("programAction"),"no Program palette remains to offer window navigation (D-238)");
    auto presentation=ViewPresentation::studio();v.setPresentation(presentation);
    check(reset(),"initial fitted camera committed");

    int targetIndex=0;
    for(const auto &direction:ViewCube::targets()) {
        ++targetIndex;
        // Put each target on visible faces, then perturb the starting orientation
        // so the click must move the camera. No engine command sets its target.
        CameraParts source;ViewCube::rotationFromBasis(ViewCube::basisFrom(direction.data()),source.rotation);
        source.scale=1+targetIndex*0.01;v.camera.compose(source);v.camera.spin(0.19);v.camera.tip(-0.13);
        const auto l=ViewCube::layout(v.rect());auto rotation=v.camera.decompose();
        QPoint pixel;bool found=false;double nearest=-INFINITY;
        // Independently project the centre of the 3x3 face cell naming this
        // target, rather than using a hit-test search to choose the click.
        for(int face=0;face<3;++face) {
            if(direction[face]==0 || direction[face]*rotation.rotation[0][face]<=0)continue;
            double point[3],view[3]={0,0,0};
            for(int k=0;k<3;++k)point[k]=direction[k]==0?0:(direction[k]>0?1:-1)*(k==face?1:2.0/3);
            for(int i=0;i<3;++i)for(int j=0;j<3;++j)view[i]+=rotation.rotation[i][j]*point[j];
            QPoint at=(l.cube.center()+QPointF(view[1],-view[2])*l.pixelsPerUnit).toPoint();
            auto hit=ViewCube::hitTest(rotation.rotation,l,at);bool same=hit.kind==ViewCube::HitKind::Target;
            for(int k=0;k<3;++k)same&=std::fabs(hit.direction[k]-direction[k])<1e-12;
            if(same&&view[0]>nearest){pixel=at;found=true;nearest=view[0];}
        }
        double centre[3];v.sceneCentre(centre);Camera expected=v.camera;
        expected.compose(Navigation::standardTarget(v.camera,centre,direction.data(),nullptr));
        const int history=cameraHistory();
        if(found)QTest::mouseClick(&v,Qt::LeftButton,Qt::NoModifier,pixel);
        bool finished=found&&transition();double error=difference(v.camera,expected);
        log<<"target "<<targetIndex<<" direction "<<direction[0]<<','<<direction[1]<<','<<direction[2]<<" max matrix error "<<QString::number(error,'g',17)<<'\n';
        check(finished&&error<=1e-12,QString("cube target %1 reaches exact standard matrix at 1e-12").arg(targetIndex));
        check(cameraHistory()==history,QString("cube target %1 sends no engine command").arg(targetIndex));
    }
    check(reset(),"reset before key views");
    presentation=v.presentation;presentation.home=NamedView{"Home",v.camera.dimension,v.camera.view};v.setPresentation(presentation);
    const int keys[]={Qt::Key_1,Qt::Key_3,Qt::Key_7,Qt::Key_1,Qt::Key_3,Qt::Key_7,Qt::Key_0,Qt::Key_H};
    const double directions[7][3]={{1,0,0},{0,1,0},{0,0,1},{-1,0,0},{0,-1,0},{0,0,-1},{1,1,1}};
    for(int i=0;i<8;++i) {
        v.camera.zoom(1.01);v.camera.spin(0.15);double centre[3];v.sceneCentre(centre);Camera expected=v.camera;
        if(i<7)expected.compose(Navigation::standardTarget(v.camera,centre,directions[i],nullptr));else expected.view=presentation.home->view;
        int history=cameraHistory();QTest::keyClick(&v,Qt::Key(keys[i]),i>=3&&i<=5?Qt::ControlModifier:Qt::NoModifier);
        check(transition()&&difference(v.camera,expected)<=1e-12,QString("key view %1 exact at 1e-12").arg(i+1));
        check(cameraHistory()==history,QString("key view %1 sends no engine command").arg(i+1));
    }
    for(bool left:{true,false}) {
        double centre[3],q[3];v.sceneCentre(centre);v.camera.viewPoint(centre,q);Camera expected=v.camera;
        Navigation::rollAbout(expected,q,left?-M_PI/2:M_PI/2);const auto l=ViewCube::layout(v.rect());int history=cameraHistory();
        QTest::mouseClick(&v,Qt::LeftButton,Qt::NoModifier,(left?l.rollLeft:l.rollRight).center().toPoint());
        check(transition()&&difference(v.camera,expected)<=1e-12&&cameraHistory()==history,left?"cube roll left exact, no engine command":"cube roll right exact, no engine command");
    }
    v.camera.spin(0.1);int homeHistory=cameraHistory();QTest::mouseClick(&v,Qt::LeftButton,Qt::NoModifier,ViewCube::layout(v.rect()).home.center().toPoint());
    Camera home;home.dimension=presentation.home->dimension;home.view=presentation.home->view;
    check(transition()&&difference(v.camera,home)<=1e-12&&cameraHistory()==homeHistory,"cube Home restores exact camera without an engine command");

    Engine second(nullptr);second.launch(engine.executablePath(),QFileInfo("fe/cube.fe").absoluteFilePath(),engine.workingDirectory());
    check(wait([&]{return second.ready&&!second.busy();}),"independent engine starts");
    QString printActive=QFileInfo(directory+"/active-view.txt").absoluteFilePath(),printSecond=QFileInfo(directory+"/independent-view.txt").absoluteFilePath();
    // Navigation sent nothing; a command that reads view_matrix is preceded by
    // an unechoed sync of the drawn camera, so the active engine prints it.
    const auto command=v.camera.commands();
    bool secondSent=second.submit(command)&&wait([&]{return second.ready&&!second.busy();});
    const auto printHistory=shell.historyRecords.size();
    bool prints=run("print view_matrix >>> "+Actions::quoteString(QDir::fromNativeSeparators(printActive)))&&
        shell.historyRecords.size()==printHistory+1&&shell.historyRecords.last().command.startsWith("print view_matrix")&&
        second.submit("print view_matrix >>> "+Actions::quoteString(QDir::fromNativeSeparators(printSecond)))&&wait([&]{return second.ready&&!second.busy();});
    check(secondSent&&prints&&difference(matrix(engine),matrix(second))<=1e-12&&bytes(printActive)==bytes(printSecond)&&!bytes(printActive).isEmpty(),"independent engine and printed view_matrix agree at 1e-12");
    second.stop();check(wait([&]{return second.finished;}),"independent engine closes");

    check(reset(),"reset before pivot and cursor checks");
    // A slightly oblique view separates the front vertex from its back copy.
    v.camera.spin(0.31);v.camera.tip(-0.24);v.previewing=true;v.commitCamera();settle();
    double vertex[3]={0,0,0};quint64 vertexId=0;QPointF vertexPixel;
    for(const auto &f:v.snapshot().facets)for(int i=0;i<3&&!vertexId;++i) {
        QPointF pixel;if(!v.projectPoint(f.point[i],&pixel))continue;
        auto pick=v.pickAt(pixel.toPoint());if(pick.type==ElementKey::Vertex&&pick.id==f.vertexId[i]) {
            for(int k=0;k<3;++k)vertex[k]=f.point[i][k];
            vertexId=pick.id;vertexPixel=pixel;
        }
    }
    check(vertexId!=0,"visible source vertex found by production picking");
    const QPoint press=vertexPixel.toPoint();drag(Qt::LeftButton,Qt::NoModifier,press,press+QPoint(40,12));
    QPointF after;v.projectPoint(vertex,&after);double pivotPixels=QLineF(vertexPixel,after).length();
    check(settle()&&pivotPixels<=1,"pivot orbit keeps picked vertex within one pixel");log<<"pivot displacement px "<<pivotPixels<<'\n';
    Camera vertical;vertical.setIdentity(4);v.camera=vertical;const double front[3]={1,0,0};QPointF beforeDown;
    v.projectPoint(front,&beforeDown);drag(Qt::LeftButton,Qt::NoModifier,QPoint(20,200),QPoint(20,212));v.projectPoint(front,&after);
    check(settle()&&after.y()>beforeDown.y(),"controller keeps deliberate downward tip direction from 865d289");
    check(reset(),"reset before zoom-to-cursor");
    QPoint facetPixel(v.width()/2+35,v.height()/2-25);auto facetPick=v.pickAt(facetPixel);QPointF beforeWheel;
    v.projectPoint(facetPick.point,&beforeWheel);wheel(facetPixel);v.projectPoint(facetPick.point,&after);
    double cursorPixels=QLineF(beforeWheel,after).length();
    check(facetPick.hit&&facetPick.type==ElementKey::Facet&&settle()&&cursorPixels<=1,"wheel keeps model point under cursor within one pixel");log<<"cursor displacement px "<<cursorPixels<<'\n';

    // Same destination: the exporter embeds the pathname in %%Title. Preserve
    // the complete bytes, then export to that exact path again; no normalization.
    QString ortho=QFileInfo(directory+"/camera.eps").absoluteFilePath(),persp=ortho;
    // psgraph.c writes CreationDate at one-second resolution. Start the pair
    // near a second boundary so the complete-byte comparison includes the same
    // real timestamp; never strip metadata or normalize either export.
    check(wait([&]{return QDateTime::currentMSecsSinceEpoch()%1000<30;},2000),
          "PostScript pair starts at the same-second fixture boundary");
    check(shell.exportGeometryFile("postscript",ortho)&&settle(),"orthographic PostScript export");
    const QByteArray orthoBytes=bytes(ortho);QFile::copy(ortho,directory+"/orthographic.eps");QFile::remove(ortho);
    auto allHistory=shell.historyRecords.size();QTest::keyClick(&v,Qt::Key_P);
    check(v.presentation.perspective&&shell.historyRecords.size()==allHistory,"perspective toggle sends no command");
    check(shell.exportGeometryFile("postscript",persp)&&settle()&&!orthoBytes.isEmpty()&&orthoBytes==bytes(persp),"perspective on/off PostScript bytes identical");
    QFile::copy(persp,directory+"/perspective.eps");
    bool perspectivePick=false;
    for(const auto &f:v.snapshot().facets)for(int i=0;i<3&&!perspectivePick;++i){QPointF p;if(v.projectPoint(f.point[i],&p)){auto hit=v.pickAt(p.toPoint());perspectivePick=hit.type==ElementKey::Vertex&&hit.id==f.vertexId[i];}}
    check(perspectivePick,"perspective picking at projected vertex returns its source identity");
    v.grabFramebuffer().save(directory+"/perspective.png");QTest::keyClick(&v,Qt::Key_P);

    struct PresetRow {int preset;Qt::MouseButton button;Qt::KeyboardModifiers mods;Navigation::Gesture gesture;};
    const PresetRow rows[]={{0,Qt::LeftButton,Qt::NoModifier,Navigation::Gesture::Orbit},{0,Qt::LeftButton,Qt::ShiftModifier,Navigation::Gesture::Pan},{0,Qt::MiddleButton,Qt::NoModifier,Navigation::Gesture::Pan},{1,Qt::MiddleButton,Qt::NoModifier,Navigation::Gesture::Pan},{1,Qt::MiddleButton,Qt::ShiftModifier,Navigation::Gesture::Orbit},{1,Qt::LeftButton,Qt::NoModifier,Navigation::Gesture::None},{2,Qt::MiddleButton,Qt::NoModifier,Navigation::Gesture::Orbit},{2,Qt::MiddleButton,Qt::ControlModifier,Navigation::Gesture::Pan},{2,Qt::MiddleButton,Qt::ShiftModifier,Navigation::Gesture::Zoom},{2,Qt::RightButton,Qt::NoModifier,Navigation::Gesture::BoxZoom}};
    int rowIndex=0;
    for(const auto &row:rows) {
        reset();shell.findChild<QAction *>(QString("navigationPreset%1").arg(row.preset))->trigger();
        Camera before=v.camera;auto a=before.decompose();int history=cameraHistory();
        drag(row.button,row.mods,QPoint(40,180),QPoint(110,230));settle();auto b=v.camera.decompose();
        double rotation=0,translation=0;for(int i=0;i<3;++i){translation=qMax(translation,std::fabs(a.translation[i]-b.translation[i]));for(int j=0;j<3;++j)rotation=qMax(rotation,std::fabs(a.rotation[i][j]-b.rotation[i][j]));}
        bool ok=false;using G=Navigation::Gesture;
        if(row.gesture==G::Orbit)ok=rotation>0.01&&std::fabs(a.scale-b.scale)<1e-12;
        if(row.gesture==G::Pan)ok=translation>0.01&&rotation<1e-12&&std::fabs(a.scale-b.scale)<1e-12;
        if(row.gesture==G::Zoom)ok=std::fabs(a.scale-b.scale)>0.01&&rotation<1e-12&&translation<1e-12;
        if(row.gesture==G::BoxZoom)ok=std::fabs(a.scale-b.scale)>0.01&&translation>0.01&&rotation<1e-12;
        if(row.gesture==G::None)ok=difference(v.camera,before)==0;
        check(ok&&cameraHistory()==history,QString("preset drag row %1 has expected matrix change and sends nothing").arg(++rowIndex));
    }
    for(int preset=0;preset<3;++preset) {
        reset();shell.findChild<QAction *>(QString("navigationPreset%1").arg(preset))->trigger();
        auto before=v.camera.decompose();wheel(QPoint(v.width()/2,v.height()/2));settle();
        check(std::fabs(v.camera.decompose().scale-before.scale*1.2)<=1e-12,QString("preset %1 wheel zooms").arg(preset));
        // Right click is tested through the actual context menu; dismiss it in
        // its nested event loop without choosing an action or changing a camera.
        const Camera cameraBefore=v.camera;bool contextSeen=false;
        QTimer::singleShot(50,&v,[&]{for(auto widget:QApplication::topLevelWidgets())if(auto menu=qobject_cast<QMenu *>(widget))if(menu->isVisible()){contextSeen=true;menu->close();}});
        QTest::mouseClick(&v,Qt::RightButton,Qt::NoModifier,QPoint(40,180));
        check(contextSeen&&difference(cameraBefore,v.camera)==0,QString("preset %1 right click opens context without moving camera").arg(preset));
        bool selected=false;auto original=v.picked;v.picked=[&](const Viewport::Pick &p){selected=true;if(original)original(p);};
        QTest::mouseClick(&v,Qt::LeftButton,Qt::NoModifier,QPoint(v.width()/2,v.height()/2));v.picked=original;
        check(selected,QString("preset %1 left click selects").arg(preset));settle();
    }
    shell.findChild<QAction *>("navigationPreset0")->trigger();reset();
    shell.clearSelection("navigation zoom check");allHistory=shell.historyRecords.size();QTest::keyClick(&v,Qt::Key_Z);
    check(shell.historyRecords.size()==allHistory&&shell.statusBar()->currentMessage().contains("Select"),"zoom to selection without selection refuses visibly");
    QTest::mouseClick(&v,Qt::LeftButton,Qt::NoModifier,QPoint(v.width()/2+35,v.height()/2-25));
    check(wait([&]{return shell.selection.isSet()&&!shell.selectionStale;})&&settle(),"zoom selection confirmed by engine identity");
    const auto beforeSelection=v.camera.decompose();int selectionHistory=cameraHistory();QTest::keyClick(&v,Qt::Key_Z);
    bool selectionFinished=transition();const auto afterSelection=v.camera.decompose();double selectionRotation=0;
    for(int i=0;i<3;++i)for(int j=0;j<3;++j)selectionRotation=qMax(selectionRotation,std::fabs(beforeSelection.rotation[i][j]-afterSelection.rotation[i][j]));
    check(selectionFinished&&selectionRotation<=1e-12&&cameraHistory()==selectionHistory,"zoom to confirmed selection preserves rotation and sends nothing");
    reset();
    // Save through the real dialog, then restore through the .evw pipeline.
    shell.findChild<QAction *>("setHomeViewAction")->trigger();
    QTimer::singleShot(50,&shell,[&]{for(auto widget:QApplication::topLevelWidgets())if(auto dialog=qobject_cast<QInputDialog *>(widget))if(dialog->isVisible()){dialog->setTextValue("VP2 exact view");dialog->accept();}});
    shell.findChild<QAction *>("saveNamedViewAction")->trigger();
    const auto savedPresentation=v.presentation;const QString workspace=directory+"/navigation.evw";
    check(savedPresentation.views.size()==1&&shell.saveWorkspace(workspace),"named view saved through production control and workspace");
    auto empty=v.presentation;empty.views.clear();empty.home.reset();v.setPresentation(empty);
    check(shell.loadWorkspace(workspace)&&settle()&&wait([&]{return shell.pendingWorkspace.isEmpty();})&&v.presentation==savedPresentation,"saved view exact round trip through evw save/load");

    // This deliberately starts an asynchronous solve; no navigation may queue.
    check(load("fe/cube.fe")&&run("'r'; 'r'; 'r'; 'r'"),"busy fixture prepared");
    check(shell.dispatch("go 2000","Navigation busy fixture")&&wait([&]{return engine.busy();}),"go 2000 enters busy state");
    const auto busyHistory=shell.historyRecords.size();const Camera busyBefore=v.camera;
    drag(Qt::LeftButton,Qt::NoModifier,QPoint(30,180),QPoint(70,190));
    check(!v.previewing&&difference(busyBefore,v.camera)>0&&shell.historyRecords.size()==busyHistory,"navigation while busy moves the camera and sends nothing");
    const Camera busyMoved=v.camera;
    shell.findChild<QAction *>("stopAction")->trigger();
    check(settle()&&shell.historyRecords.size()==busyHistory&&difference(busyMoved,v.camera)==0,"Stop keeps the navigated camera and sends no camera command");
    auto benchmark=[&](int facets,double floor) {
        const auto beforeGeometry=engine.geometrySnapshots;
        check(run("showq")&&wait([&]{return engine.geometrySnapshots>beforeGeometry;}),QString("%1 facet fixture displayed before timing").arg(facets));
        auto p=v.presentation;p.style=ViewPresentation::Style::ShadedEdges;p.lighting=ViewPresentation::Lighting::Studio;v.setPresentation(p);
        QTest::qWait(200);int frames=v.frames;QElapsedTimer clock;clock.start();
        while(clock.elapsed()<1500){v.orbit(2,-1);QTest::qWait(1);}
        const double fps=(v.frames-frames)/(clock.nsecsElapsed()/1e9);
        log<<"Studio ShadedEdges expected "<<facets<<" snapshot facets "<<v.snapshot().facets.size()<<" engine facets "<<engine.stateValues.value("counts").toObject().value("facets").toString()<<" orbit fps "<<fps<<'\n';
        if(v.snapshot().truncated)log<<"NOTE existing engine snapshot ceiling: "<<v.snapshot().facets.size()<<" display facets from "<<facets<<" model facets; no engine/protocol change permitted\n";
        check(engine.stateValues.value("counts").toObject().value("facets").toString().toInt()==facets&&fps>=floor,
            QString("Studio ShadedEdges %1 model facets meets %2 fps floor").arg(facets).arg(floor));
        v.commitCamera();settle();
    };
    benchmark(6144,60);
    check(run("'r'; 'r'"),"98304 facet performance fixture");benchmark(98304,30);
    check(load("fe/cube.fe"),"cube reload after busy fixture");reset();
    check(run("view_matrix[1][2] := 0.5"),"typed sheared camera arrives in state");
    const double shearScale=v.camera.decompose().scale;QTest::keyClick(&v,Qt::Key_1);bool finite=true;for(double x:v.camera.view)finite&=std::isfinite(x);
    bool shearFinished=transition();
    log<<"shear scale before "<<shearScale<<" after "<<v.camera.decompose().scale<<" status "<<shell.statusBar()->currentMessage()<<'\n';
    check(shearFinished&&finite&&std::fabs(v.camera.decompose().scale-shearScale)<=1e-12&&shell.statusBar()->currentMessage().contains("scale"),"sheared standard view finite, determinant scale retained, status note");
    reset();int beforeReload=cameraHistory();QTest::keyClick(&v,Qt::Key_7);
    check(v.navigation.animating(),"TOP transition starts before reload");
    check(load("fe/cube.fe"),"reload during transition completes");QTest::qWait(350);
    check(!v.navigation.animating()&&cameraHistory()==beforeReload,"reload cancels transition with no camera command after load");

    check(load("fe/slidestr.fe"),"2D slidestr loads");QTest::qWait(100);v.grabFramebuffer().save(directory+"/planar.png");
    check(v.snapshot().spaceDimension==2&&!v.property("cubePainted").toBool()&&v.property("triadPainted").toBool()&&v.property("planarTriad").toBool(),"2D cube not painted and planar X/Y triad painted");
    Camera before2D=v.camera;allHistory=shell.historyRecords.size();QTest::keyClick(&v,Qt::Key_7);
    check(difference(before2D,v.camera)==0&&shell.historyRecords.size()==allHistory&&shell.statusBar()->currentMessage().contains("three-dimensional"),"2D key 7 inert with standard-view status reason");
    v.restoreView(savedPresentation.views.first());
    check(difference(before2D,v.camera)==0&&shell.statusBar()->currentMessage()=="View saved for a different model dimension","saved view dimension mismatch refused");
    v.pan(5,2);v.zoomBy(1.1);v.orbit(4,-3);v.commitCamera();check(settle()&&difference(before2D,v.camera)>0,"2D legacy orbit pan zoom remain available");
    check(load("fe/simplex3.fe"),"4D simplex3 loads");QTest::qWait(100);v.grabFramebuffer().save(directory+"/projected.png");
    check(v.snapshot().spaceDimension>3&&v.property("cubePainted").toBool(),"4D cube painted disabled");
    Camera before4D=v.camera;allHistory=shell.historyRecords.size();const QPoint cubeCentre=ViewCube::layout(v.rect()).cube.center().toPoint();
    VerifyInput::mouseMove(&v,cubeCentre);QTest::mouseClick(&v,Qt::LeftButton,Qt::NoModifier,cubeCentre);
    check(difference(before4D,v.camera)==0&&shell.historyRecords.size()==allHistory&&v.toolTip()=="The engine projects this model; orientation views are unavailable","4D cube inert with engine projection tooltip");
    QTest::keyClick(&v,Qt::Key_7);
    check(difference(before4D,v.camera)==0&&shell.statusBar()->currentMessage().contains("three-dimensional"),"4D standard-view key inert with status reason");
    v.pan(5,2);v.zoomBy(1.1);v.orbit(4,-3);v.commitCamera();check(settle()&&difference(before4D,v.camera)>0,"4D legacy orbit pan zoom remain available");
    check(v.failure.isEmpty(),"no graphics failure during navigation gate");
    for(const auto &pair:{qMakePair("stdout.txt",engine.stdoutBytes),qMakePair("stderr.txt",engine.stderrBytes)}){QFile f(directory+"/"+pair.first);if(f.open(QIODevice::WriteOnly))f.write(pair.second);}
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}
