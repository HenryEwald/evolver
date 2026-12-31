// D-300: a finely refined mesh arrives whole and stays readable. The engine
// sends snapshots over the protocol v1 ceiling to this client, and Studio
// fades edges that would lie closer than a few pixels.
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QHash>
#include <QTextStream>
#include <QTimer>
#include <QtTest/QTest>
#include <functional>

int verifyDenseMesh(Shell &shell,Engine &engine,const QString &directory)
{
    QDir out(directory);out.mkpath(".");
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&checks);bool passed=true;
    auto check=[&](bool ok,const QString &name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';log.flush();passed&=ok;};
    auto settle=[&]{
        QElapsedTimer timer;timer.start();
        do {
            // A real event loop, as the application runs. QTest::qWait sleeps
            // 10 ms between passes, which holds the socket to about 6 MB/s and
            // runs a 94 MB frame past the 10 s transaction deadline.
            QEventLoop loop;QTimer::singleShot(20,&loop,&QEventLoop::quit);loop.exec();
            if(engine.failed||engine.finished)return false;
        }while((!engine.ready||engine.busy())&&timer.elapsed()<120000);
        QTest::qWait(300);
        log<<"settled in "<<timer.elapsed()<<" ms\n";
        return engine.ready&&!engine.busy()&&!engine.failed;
    };
    // The reason a session ends is the first thing to read when a check fails.
    const auto shownStatus=engine.status;
    engine.status=[&,shownStatus](const QString &text){
        if(text.startsWith("FAILED"))log<<text<<'\n';
        if(shownStatus)shownStatus(text);
    };
    const auto shownGeometry=engine.geometryChanged;
    engine.geometryChanged=[&,shownGeometry]{
        QElapsedTimer timer;timer.start();
        if(shownGeometry)shownGeometry();
        if(engine.geometryBytes.size()>16*1024*1024)
            log<<"frame of "<<engine.geometryBytes.size()<<" bytes shown in "<<timer.elapsed()<<" ms\n";
    };
    struct Restore{std::function<void()> run;~Restore(){run();}} restore{[&]{
        engine.status=shownStatus;engine.geometryChanged=shownGeometry;}};
    auto *view=shell.viewport;
    // Share of dark pixels in the middle of the model: edges are near black,
    // lit facets are not.
    auto dark=[&](const QString &name){
        view->update();QTest::qWait(200);
        const auto image=view->grabFramebuffer();image.save(out.filePath(name));
        const int w=image.width(),h=image.height();int count=0,all=0;
        for(int y=h*9/20;y<h*11/20;++y)for(int x=w*9/20;x<w*11/20;++x){++all;count+=qGray(image.pixel(x,y))<90;}
        const double share=all?double(count)/all:0;
        log<<name<<" dark share "<<share<<'\n';return share;
    };
    auto facets=[&]{return engine.stateValues.value("counts").toObject().value("facets").toString().toInt();};
    auto style=[&](ViewPresentation p){p.showCube=false;view->setPresentation(p);};
    check(settle(),"cube.fe is ready");
    auto studio=ViewPresentation::studio();
    style(studio);
    check(shell.dispatch("r; g 5; r","Dense mesh gate")&&settle(),"refine twice");
    check(dark("coarse-studio.png")>0.01,"a coarse mesh keeps its edges");

    for(int level=3;level<=6;++level)
        if(!shell.dispatch(level==3?"r; g 5":"r","Dense mesh gate")||!settle())break;
    log<<"facets "<<facets()<<", snapshot bytes "<<engine.geometryBytes.size()<<'\n';
    check(facets()==98304,"six refinements give 98,304 facets");
    check(engine.geometryBytes.size()>16*1024*1024,"the snapshot is over the 16 MiB default ceiling");
    check(!engine.geometryManifest.value("truncated").toBool(),"the snapshot is not truncated");
    check(view->snapshot().facets.size()==facets(),"the viewport holds every facet");
    const double faded=dark("dense-studio.png");
    check(faded<0.02,"a dense mesh reads as a lit surface");
    auto wire=studio;wire.style=ViewPresentation::Style::Wireframe;style(wire);
    dark("dense-wireframe.png");
    style(ViewPresentation::legacy());
    check(dark("dense-legacy.png")>0.3,"Legacy lighting still draws every edge");
    style(studio);
    QElapsedTimer frame;frame.start();
    for(int i=0;i<10;++i){view->orbit(3,0);view->grabFramebuffer();}
    log<<"orbit frame with readback, ms "<<frame.elapsed()/10.<<'\n';
    view->zoomBy(5);
    const double close=dark("dense-zoomed.png");
    check(close>0.02&&close<0.6,"zooming in brings the edges back");
    view->zoomBy(1/5.);

    check(shell.dispatch("r","Dense mesh gate")&&settle(),"a seventh refinement completes");
    log<<"facets "<<facets()<<", snapshot bytes "<<engine.geometryBytes.size()<<'\n';
    check(facets()==393216&&view->snapshot().facets.size()==facets(),"393,216 facets arrive whole");
    check(dark("denser-studio.png")<0.02,"it still reads as a lit surface");

    // D-301: past the ceiling the whole surface stays in view, simplified,
    // and the real facets arrive where the camera looks.
    int arrivals=0;
    const auto counted=engine.geometryChanged;
    engine.geometryChanged=[&,counted]{++arrivals;counted();};
    struct Uncount{std::function<void()> run;~Uncount(){run();}} uncount{[&]{engine.geometryChanged=counted;}};
    // Waits for the pictures a camera move asks for, until none follows.
    auto rest=[&]{
        QElapsedTimer timer,quiet;timer.start();quiet.start();int seen=arrivals;
        while(timer.elapsed()<30000&&(quiet.elapsed()<1500||engine.readPending()||engine.busy())) {
            QEventLoop loop;QTimer::singleShot(20,&loop,&QEventLoop::quit);loop.exec();
            if(arrivals!=seen||engine.readPending()){seen=arrivals;quiet.restart();}
        }
        log<<"camera at rest after "<<timer.elapsed()-1500<<" ms\n";
    };
    // Edges used an odd number of times are the rim of a hole.
    auto holes=[&]{
        QHash<QPair<quint64,quint64>,int> uses;
        for(const auto &f:view->snapshot().facets)for(int i=0;i<3;++i)
            ++uses[qMakePair(qMin(f.vertexId[i],f.vertexId[(i+1)%3]),qMax(f.vertexId[i],f.vertexId[(i+1)%3]))];
        int odd=0;for(int n:uses)odd+=n&1;return odd;
    };
    check(shell.dispatch("r","Dense mesh gate")&&settle(),"an eighth refinement completes");
    rest();
    const auto &scene=view->snapshot();
    log<<"facets "<<facets()<<", drawn "<<scene.facets.size()<<", snapshot bytes "<<engine.geometryBytes.size()<<'\n';
    check(facets()==1572864&&scene.simplified&&!scene.truncated,"1,572,864 facets arrive simplified, not cut short");
    check(scene.sourceFacets==1572864&&scene.facets.size()>200000,"the picture says how many facets it stands for");
    check(holes()==0,"the simplified surface has no holes");
    check(scene.detailRegion.isEmpty(),"the whole model in view has even detail");
    check(view->notice.contains("Simplified picture"),"the notice names a simplified picture");
    check(dark("simplified-studio.png")<0.02,"the simplified surface reads as a lit surface");
    style(ViewPresentation::legacy());dark("simplified-legacy.png");style(studio);
    const auto energy=engine.stateValues.value("total_energy").toString();
    view->zoomBy(12);view->commitCamera();
    const auto held=view->camera.modelView();
    const int before=arrivals;rest();
    check(arrivals>before&&scene.regionExact&&scene.detailRegion.size()==4,"zooming in brings every facet in view");
    check(view->camera.modelView()==held,"the new picture leaves the camera alone");
    check(holes()==0,"detail joins the simplified rest without holes");
    check(view->notice.contains("Every facet is drawn where you are looking"),"the notice says the view is complete");
    check(engine.stateValues.value("total_energy").toString()==energy,"asking for detail computes nothing");
    dark("simplified-zoomed.png");
    const int resting=arrivals;rest();
    check(arrivals==resting,"a camera at rest asks for nothing");
    view->zoomBy(1/12.);view->commitCamera();rest();
    check(scene.detailRegion.isEmpty()&&!scene.regionExact&&holes()==0,"zooming out brings the whole model back");
    dark("simplified-again.png");
    // Zooming out before the detail arrives used to leave a rectangle of real
    // facets in the wider view, for good.
    view->zoomBy(12);view->commitCamera();
    QElapsedTimer sent;sent.start();
    while(!engine.readPending()&&sent.elapsed()<5000){QEventLoop loop;QTimer::singleShot(5,&loop,&QEventLoop::quit);loop.exec();}
    check(engine.readPending(),"the zoom asked for detail");
    view->zoomBy(1/12.);view->commitCamera();
    const int late=arrivals;rest();
    check(arrivals>=late+2&&scene.detailRegion.isEmpty(),"detail that arrives late is replaced by the whole model");
    // A wider view on the old detail: no edges in part of the picture.
    view->zoomBy(12);view->commitCamera();rest();
    check(scene.regionExact&&dark("detail-zoomed.png")>0.02,"the mesh shows where detail covers the view");
    view->zoomBy(1/3.);
    check(dark("detail-outgrown.png")<0.005,"a view wider than the detail shows no patch of mesh");
    view->commitCamera();rest();
    dark("detail-wider.png");
    // FIX-643, FIX-644: a checkpoint of this surface. The dump took two minutes
    // when every number was flushed to the disk, and the hash held the window.
    const auto large=[&](const QString &name) {
        qint64 longest=0,held=0;
        QElapsedTimer beat,whole;
        QTimer pulse;
        QObject::connect(&pulse,&QTimer::timeout,[&]{longest=std::max(longest,beat.restart());});
        QString why;
        beat.start();whole.start();pulse.start(5);
        const bool began=shell.beginCheckpoint(name,false,&why);
        while(began&&shell.checkpointPending&&whole.elapsed()<120000) {
            QEventLoop loop;QTimer::singleShot(5,&loop,&QEventLoop::quit);loop.exec();
            if(shell.checkpointPending&&shell.pendingCheckpoint.cost)held=shell.pendingCheckpoint.cost;
        }
        pulse.stop();
        const auto total=whole.elapsed();
        const auto saved=shell.lastCheckpointManifest;
        QElapsedTimer reading;reading.start();
        const auto entry=Shell::readCheckpoint(saved);
        log<<QString("%1: %2 bytes, engine held %3 ms, complete after %4 ms, longest window pause %5 ms, checked again in %6 ms")
             .arg(name).arg(entry.dumpBytes).arg(held).arg(total).arg(longest).arg(reading.elapsed())<<'\n';
        check(began&&entry.valid&&entry.label==name,name+" validates "+why+entry.problem);
        check(total<20000,name+" is complete within 20 s");
        check(longest<1500,name+" leaves the window responsive");
        check(shell.deleteCheckpoint(saved,&why),name+" is deleted again "+why);
    };
    large("Large checkpoint");
    return passed?0:1;
}
