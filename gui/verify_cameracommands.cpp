#include "shell.h"
#include "engine.h"
#include "actions.h"
#include "viewport.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QTextStream>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

int verifyCameraCommands(Shell &shell,Engine &active,const QString &executable,const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition) {
        QElapsedTimer timer; timer.start();
        while(!condition() && timer.elapsed()<30000) QTest::qWait(20);
        return condition();
    };
    auto settle=[&](Engine &e) { return wait([&] {
        return e.ready && !e.busy() && e.inputContext().isEmpty(); }) &&
        (QTest::qWait(100),e.ready && !e.busy()); };
    auto typed=[&](Engine &e,const QString &command) { return e.submit(command) && settle(e); };
    auto matrix=[&](Engine &e) {
        Camera result;
        const auto d=e.stateValues.value("display").toObject();
        result.dimension=d.value("view_dimension").toString().toInt();
        for(const auto &v : d.value("view_matrix").toArray()) result.view.append(v.toString().toDouble());
        return result;
    };
    check(settle(active),"real engine ready");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(),"real Qt window exposed off desktop");
    check(shell.viewport->isValid(),"real hardware GPU context active");
    log<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';
    Engine second(nullptr);
    second.launch(executable,QFileInfo("fe/cube.fe").absoluteFilePath(),active.workingDirectory());
    check(settle(second) && typed(second,"autodisplay on"),"independent typed engine ready");
    const auto energy=active.stateValues.value("total_energy");
    const auto counts=active.stateValues.value("counts");
    shell.displayDock->show(); shell.displayDock->raise(); QTest::qWait(100);
    auto run=[&](const QString &id,const QMap<QString,QString> &values) {
        auto button=shell.findChild<QPushButton *>("displayControl_"+id);
        auto manual=shell.findChild<QLabel *>("displayManual_"+id);
        QUrl url(manual?manual->property("manualUrl").toString():QString()); QFile page(url.toLocalFile());
        check(button && button->isEnabled() && page.open(QIODevice::ReadOnly) &&
              page.readAll().contains(("name=\""+url.fragment()+"\"").toUtf8()),id+": named usable control with reachable manual");
        if(!button) return QString();
        if(auto scroll=shell.displayDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(button);
        QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(40);
        const auto *spec=Actions::find(id);
        if(spec->parameters.isEmpty()) return Actions::preview(*spec,{},nullptr);
        ActionForm *form=nullptr;
        for(auto child : shell.children()) if(child->objectName()=="actionForm_"+id)
            if(auto candidate=dynamic_cast<ActionForm *>(child)) form=candidate;
        check(form && form->isVisible(),id+": opens production form");
        if(!form) return QString();
        for(auto i=values.begin();i!=values.end();++i) form->setValue(i.key(),i.value());
        const auto command=form->command();
        check(!command.isEmpty(),id+": exact preview");
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        return command;
    };
    auto compare=[&](const QString &name,bool geometry=true) {
        const auto a=matrix(active),b=matrix(second);
        double difference=0;
        if(a.view.size()==b.view.size()) for(int i=0;i<a.view.size();++i)
            difference=qMax(difference,std::abs(a.view[i]-b.view[i]));
        check(!a.isEmpty() && a.dimension==b.dimension && difference<=1e-12,
              name+": published matrices agree within 1e-12");
        check(!shell.viewport->camera.differsFrom(b,1e-12),name+": drawn GUI camera agrees within 1e-12");
        log<<name<<" maximum matrix difference "<<QString::number(difference,'g',17)<<'\n';
        if(geometry) {
            const auto ga=Snapshot::decode(active.geometryBytes,active.geometryManifest);
            const auto gb=Snapshot::decode(second.geometryBytes,second.geometryManifest);
            check(ga.valid && gb.valid && ga.facets.size()==gb.facets.size() && ga.edges.size()==gb.edges.size() &&
                  active.geometryBytes==second.geometryBytes,name+": primitive counts and SHA-256 agree");
            log<<name<<" hash "<<QCryptographicHash::hash(active.geometryBytes,QCryptographicHash::Sha256).toHex()<<'\n';
        }
    };
    // Each GUI control is compared with a real graphics-prompt letter, not
    // just a second show_trans call. Graphics publication follows q.
    const auto start=matrix(active);
    for(const auto &key : QStringList{"u","d","r","l","c","C","z","s","R","m","up","down","right","left"}) {
        check(typed(active,start.commands()) && typed(second,start.commands()),key+": same starting view");
        check(typed(active,"autodisplay on") && typed(second,"autodisplay off"),key+": display modes ready");
        const auto id=QStringList{"u","d","r","l","c","C"}.contains(key)?"display.rotate_"+key:"display.navigate";
        const auto command=run(id,{{"key",key}});
        check(!command.isEmpty() && settle(active),key+": GUI action completes");
        check(second.submit("show") && wait([&] { return second.inputContext()=="graphics"; }),key+": independent engine enters graphics prompt");
        const QMap<QString,QString> arrows={{"up",QString(QChar(30))},{"down",QString(QChar(31))},
            {"right",QString(QChar(28))},{"left",QString(QChar(29))}};
        check(second.submit(arrows.value(key,key)) && wait([&] { return second.inputContext()=="graphics"; }) &&
              second.submit("q") && settle(second),key+": typed graphics spelling returns to main");
        compare(key);
    }
    check(active.stateValues.value("total_energy")==energy && active.stateValues.value("counts")==counts,
          "graphics navigation leaves energy and topology unchanged");
    log<<"graphics energy before "<<energy.toString()<<" after "<<active.stateValues.value("total_energy").toString()<<'\n';
    check(typed(active,"autodisplay off") && typed(second,"autodisplay off"),"autodisplay off in both engines");
    const auto capture=active.geometrySnapshot;
    run("display.rotate_r",{});
    check(settle(active) && typed(second,"show_trans \"r\""),"camera action completes without redisplay");
    compare("autodisplay off",false);
    check(active.geometrySnapshot==capture,"owner view updates without a geometry capture");
    // Local previews keep their camera while unrelated owner state arrives.
    shell.viewport->previewing=true; const auto preview=shell.viewport->camera;
    check(typed(active,"show_trans \"u\"") && !shell.viewport->camera.differsFrom(preview,0),"owner publication preserves an in-progress local camera preview");
    shell.viewport->previewing=false; shell.renderDisplay();
    check(!shell.viewport->camera.differsFrom(matrix(active),0),"released preview reconciles the current owner camera");
    auto zoom=shell.findChild<QPushButton *>("displayControl_display.surface_zoom");
    check(zoom && !zoom->isEnabled() && zoom->toolTip().contains("bodies"),"surface zoom is unavailable for soap films with bodies");
    // Body-free fixture: zoom/Z is a model operation, not camera scaling.
    const auto path=QDir(directory).absoluteFilePath("body-free.fe");
    QFile cube("fe/cube.fe"); cube.open(QIODevice::ReadOnly); auto source=cube.readAll();
    source=source.left(source.indexOf("bodies"));
    QFile fixture(path); fixture.open(QIODevice::WriteOnly); fixture.write(source); fixture.close();
    check(typed(active,"load "+Actions::quoteString(path)) && typed(second,"load "+Actions::quoteString(path)),"body-free fixture loads");
    check(typed(active,"autodisplay on") && typed(second,"autodisplay on"),"body-free fixture displays");
    const auto before=active.stateValues.value("counts").toObject();
    const auto crop=run("display.surface_zoom",{{"vertex","1"},{"radius","1.1"}});
    check(crop=="zoom 1 1.1" && settle(active),"surface isolation form previews and sends noninteractive zoom");
    check(second.submit("'Z'") && wait([&] { return second.promptFor().contains("vertex number"); }) &&
          second.submit("1") && wait([&] { return second.promptFor().contains("cut-off radius"); }) &&
          second.submit("1.1") && settle(second),"independent built-in Z receives matching vertex and radius answers");
    compare("zoom/Z surface isolation");
    check(active.stateValues.value("counts")==second.stateValues.value("counts") &&
          active.stateValues.value("total_energy")==second.stateValues.value("total_energy") &&
          active.stateValues.value("counts").toObject().value("vertices").toString().toInt()<before.value("vertices").toString().toInt(),
          "zoom/Z deletes the same geometry and publishes identical energy");
    log<<"surface isolation energy GUI "<<active.stateValues.value("total_energy").toString()
       <<" typed "<<second.stateValues.value("total_energy").toString()<<'\n';
    for(const auto &invalid : QStringList{"zoom 999999 1","zoom 1 0"}) {
        const auto previous=active.stateValues.value("counts");
        const int first=active.diagnostics.size();
        check(typed(active,invalid) && typed(second,invalid) && active.diagnostics.size()>first &&
              active.stateValues.value("counts")==previous,invalid+": recoverable refusal leaves topology intact");
        compare("zoom recovery");
    }
    check(typed(active,"load \"fe/cube.fe\"") && typed(second,"load \"fe/cube.fe\""),"reload replaces camera and cropped model");
    compare("reload",false);
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }) &&
          !shell.findChild<QPushButton *>("displayControl_display.rotate_r")->isEnabled(),"NO_MODEL disables camera controls");
    check(typed(active,QFileInfo("fe/cube.fe").absoluteFilePath()),"model can reopen after camera session");
    shell.grab().save(QDir(directory).filePath("window.png"));
    for(const auto &pair : QList<QPair<QString,QByteArray>>{{"stdout.txt",active.stdoutBytes},{"stderr.txt",active.stderrBytes},
        {"typed-stdout.txt",second.stdoutBytes},{"typed-stderr.txt",second.stderrBytes}}) {
        QFile evidence(QDir(directory).filePath(pair.first)); evidence.open(QIODevice::WriteOnly); evidence.write(pair.second);
    }
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
