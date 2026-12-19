// 21ah: production controls versus an independent interpreter and plain CLI.
#include "actions.h"
#include "commandhistory.h"
#include "engine.h"
#include "shell.h"
#include "verifyhistory.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QOpenGLContext>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QTextStream>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>

int verifyDisplayEntry(Shell &shell,Engine &active,const QString &executable,const QString &directory)
{
    // Pixel evidence is compared in the phase-17 Legacy picture (viewport design VD-5).
    shell.viewport->setPresentation(ViewPresentation::legacy());
    auto wait=[&](auto condition) {
        QElapsedTimer timer;
        timer.start();
        while(!condition() && timer.elapsed()<30000) QTest::qWait(20);
        return condition();
    };
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) {
        active.stop();
        wait([&] { return active.finished; });
        return 2;
    }
    QTextStream log(&checks); bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto settle=[&](Engine &e) { return wait([&] {
        return e.ready && !e.busy() && e.inputContext().isEmpty(); }) &&
        (QTest::qWait(150),e.ready && !e.busy()); };
    auto typed=[&](Engine &e,const QString &command) { return e.submit(command) && settle(e); };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile f(QDir(directory).filePath(name)); if(f.open(QIODevice::WriteOnly)) f.write(bytes);
    };
    check(settle(active),"real engine ready");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(),
          "real Qt window exposed off desktop");
    check(shell.viewport->isValid() && shell.viewport->context()->isValid(),"real GPU context active");
    log<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';
    Engine second(nullptr);
    second.launch(executable,QDir(active.workingDirectory()).filePath("fe/cube.fe"),active.workingDirectory());
    check(settle(second) && typed(second,"autodisplay on"),"independent typed engine ready with autodisplay");
    shell.displayDock->show(); shell.displayDock->raise(); QTest::qWait(100);
    const QStringList ids={"display.open","display.show","display.show_expr",
                          "display.show_default","display.show_expr_default"};
    for(const auto &id : ids) {
        const auto *spec=Actions::find(id);
        auto button=shell.displayDock->findChild<QPushButton *>("displayControl_"+id);
        auto manual=shell.displayDock->findChild<QLabel *>("displayManual_"+id);
        QUrl url(manual?manual->property("manualUrl").toString():QString()); QFile page(url.toLocalFile());
        check(spec && spec->coverageRow=="display.open" && button && button->isEnabled() &&
              url.isLocalFile() && page.open(QIODevice::ReadOnly) &&
              page.readAll().contains(("name=\""+url.fragment()+"\"").toUtf8()),
              id+": named dock control and reachable manual anchor");
    }
    const auto counts=active.stateValues.value("counts"),energy=active.stateValues.value("total_energy");
    auto equalSnapshot=[&](const QString &name) {
        const auto a=Snapshot::decode(active.geometryBytes,active.geometryManifest);
        const auto b=Snapshot::decode(second.geometryBytes,second.geometryManifest);
        const auto hash=QCryptographicHash::hash(active.geometryBytes,QCryptographicHash::Sha256).toHex();
        check(a.valid && b.valid && a.edges.size()==b.edges.size() && a.facets.size()==b.facets.size() &&
              active.geometryBytes==second.geometryBytes,name+": identical primitive counts and SHA-256");
        log<<name<<" edges "<<a.edges.size()<<" facets "<<a.facets.size()<<" hash "<<hash<<'\n';
        check(shell.viewport->snapshot().valid && shell.viewport->snapshot().primitiveCount()==a.primitiveCount(),
              name+": integrated viewport consumed the complete snapshot");
    };
    auto click=[&](const QString &id) {
        auto button=shell.displayDock->findChild<QPushButton *>("displayControl_"+id);
        if(!button) return;
        if(auto scroll=shell.displayDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(button);
        QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(50);
    };
    auto formRun=[&](const QString &id,const QString &element,const QString &predicate) {
        click(id); ActionForm *form=nullptr;
        for(auto child : shell.children()) if(auto candidate=dynamic_cast<ActionForm *>(child)) form=candidate;
        check(form && form->isVisible(),id+": dock opens production form");
        if(!form) return QString();
        form->setValue("element",element);
        if(!predicate.isEmpty()) form->setValue("predicate",predicate);
        const auto command=form->command();
        check(!command.isEmpty(),id+": exact command preview");
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        return command;
    };
    // Compare normal redraws, hidden facets, hidden edges and restoring the
    // special-edge default. Never reconstruct the engine's geometry here.
    QByteArray cliInput="autodisplay on\n";
    QByteArray firstFacetImage;
    int reportIndex=0;
    for(const auto &entry : QList<QStringList>{
            {"display.show","facets","id <= 2"},
            {"display.show_expr","facets","id > 2"},
            {"display.show","edges","id <= 3"},
            {"display.show_expr","edges","0"},
            {"display.show_default","edges",""},
            {"display.show_expr_default","facets",""}}) {
        const int start=shell.historyRecords.size();
        const auto command=formRun(entry[0],entry[1],entry[2]);
        check(settle(active) && typed(second,command),command+": form and typed command complete");
        equalSnapshot(command);
        const auto rows=Verify::commandsSince(shell.historyRecords,start);
        check(rows.size()==1 && rows.first().command==command && rows.first().outcome=="ok",
              command+": History records exact dispatched text");
        const QString report="{ foreach facet ff where ff.show do printf \"FACET %d\\n\",ff.id; "
            "foreach edge ee where ee.show do printf \"EDGE %d\\n\",ee.id; }";
        const auto activePath=QDir(directory).absoluteFilePath(QString("shown-%1.txt").arg(reportIndex));
        const auto otherPath=QDir(directory).absoluteFilePath(QString("typed-shown-%1.txt").arg(reportIndex));
        const auto cliPath=QDir(directory).absoluteFilePath(QString("cli-shown-%1.txt").arg(reportIndex));
        check(typed(active,report+" >>> "+Actions::quoteString(activePath)) &&
              typed(second,report+" >>> "+Actions::quoteString(otherPath)),"engine shown-element reports complete");
        QFile a(activePath),b(otherPath); a.open(QIODevice::ReadOnly); b.open(QIODevice::ReadOnly);
        const auto shown=a.readAll();
        check(!shown.isEmpty() && shown==b.readAll(),"shown-element lists equal independent typed engine");
        // Rendered facet IDs, excluding UNSHOWN/CLEAR, must be exactly the
        // engine's report. A facet may have more than one triangle primitive.
        QSet<quint64> rendered,reported;
        const int bits=active.stateValues.value("capabilities").toObject().value("element_id_offset_bits").toString().toInt();
        const quint64 mask=(quint64(1)<<bits)-1;
        for(const auto &f : shell.viewport->snapshot().facets)
            if(f.color>=0 || f.backColor>=0) rendered.insert((f.facetId&mask)+1);
        for(const auto &line : shown.split('\n'))
            if(line.startsWith("FACET ")) reported.insert(line.mid(6).trimmed().toULongLong());
        check(rendered==reported,"viewport visible facet identities equal engine list where show");
        int triangles=0;
        for(const auto &f : shell.viewport->snapshot().facets) if(f.color>=0) {
            ++triangles;
            if(f.backColor!=f.color && f.backColor!=EvolverDisplay::clear) ++triangles;
        }
        check(shell.viewport->paintedTriangles()==triangles,
              "viewport GPU triangle buffer omits the engine's hidden facets");
        const auto image=shell.viewport->grabFramebuffer();
        image.save(QDir(directory).filePath(QString("viewport-%1.png").arg(reportIndex)));
        const QByteArray pixels(reinterpret_cast<const char *>(image.constBits()),image.sizeInBytes());
        if(reportIndex==0) firstFacetImage=pixels;
        if(reportIndex==1) check(!pixels.isEmpty() && pixels!=firstFacetImage,
              "different show/show_expr facet predicates change real rendered pixels");
        cliInput+=command.toUtf8()+"\n"+(report+" >>> "+Actions::quoteString(cliPath)).toUtf8()+"\n";
        ++reportIndex;
    }
    QString error;
    check(Actions::preview(*Actions::find("display.show"),{{"element","facets"},{"predicate","1; g"}},&error).isEmpty() &&
          Actions::preview(*Actions::find("display.show"),{{"element","edges"},{"predicate","area > 0"}},&error).isEmpty(),
          "separator and wrong-element predicate refused before dispatch");
    // s is deliberately equivalent to bare show, including the graphics
    // prompt, with autodisplay off. q ends that prompt, not the model.
    check(typed(active,"autodisplay off") && typed(second,"autodisplay off"),"autodisplay disabled in both engines");
    auto mark=active.geometrySnapshot,otherMark=second.geometrySnapshot;
    check(typed(active,"show_expr facets where id == 1") && typed(second,"show_expr facets where id == 1") &&
          active.geometrySnapshot==mark && second.geometrySnapshot==otherMark,
          "show_expr with autodisplay off sets predicate without capture or graphics prompt");
    click("display.open");
    check(wait([&] { return active.inputContext()=="graphics"; }) && second.submit("'s'") &&
          wait([&] { return second.inputContext()=="graphics"; }),"bare show control and built-in s enter graphics prompt");
    check(active.submit("q") && settle(active) && second.submit("q") && settle(second),"q returns both engines to main prompt");
    check(wait([&] { return active.geometrySnapshot>mark && second.geometrySnapshot>otherMark; }),
          "open publishes pending show_expr predicate at main owner boundary in both engines");
    equalSnapshot("open show versus s");
    check(active.stateValues.value("counts")==counts && active.stateValues.value("total_energy")==energy,
          "all display controls leave topology and energy unchanged");
    cliInput+="autodisplay off\nshow_expr facets where id == 1\nshow\nq\nq\nq\n";
    QProcess cli;
    cli.setWorkingDirectory(active.workingDirectory());
    cli.start(QDir(QFileInfo(executable).absolutePath()).filePath("evolver.exe"),{"-x","fe/cube.fe"});
    check(cli.waitForStarted(),"independent plain CLI starts");
    cli.write(cliInput); cli.closeWriteChannel();
    check(cli.waitForFinished(30000) && cli.exitCode()==0,"plain CLI accepts identical predicates and prompt flow");
    save("cli-input.cmd",cliInput); save("cli-stdout.txt",cli.readAllStandardOutput()); save("cli-stderr.txt",cli.readAllStandardError());
    for(int i=0;i<reportIndex;++i) {
        QFile a(QDir(directory).filePath(QString("shown-%1.txt").arg(i)));
        QFile b(QDir(directory).filePath(QString("cli-shown-%1.txt").arg(i)));
        check(a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly) && a.readAll()==b.readAll(),
              QString("CLI list where show matches form snapshot case %1").arg(i));
    }
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    shell.grab().save(QDir(directory).filePath("window.png"));
    check(shell.dispatch("quit","Gate") && wait([&] { return active.stateName=="NO_MODEL"; }),"model closes normally");
    bool disabled=true;
    for(const auto &id : ids) disabled&=!shell.findChild<QPushButton *>("displayControl_"+id)->isEnabled();
    check(disabled,"all entry controls disabled at NO_MODEL");
    active.stop();
    wait([&] { return active.finished; });
    second.stop();
    wait([&] { return second.finished; });
    check(active.finished && !active.failed,"active engine finished before verifier returns");
    check(second.finished && !second.failed,"independent typed engine finished before verifier returns");
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<" ("<<count<<" checks)\n";
    return passed?0:1;
}
