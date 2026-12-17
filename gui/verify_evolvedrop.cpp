#include "shell.h"
#include "commandhistory.h"
#include "engine.h"
#include "install.h"
#include "verifycapture.h"
#include "viewport.h"

#include <QApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMimeData>
#include <QStatusBar>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

namespace {
struct DropResult { bool entered=false,moved=false,copied=false; };

DropResult sendDrop(Shell &shell,QWidget *target,const QMimeData &mime)
{
    // Let the real window hit-test the target and route events to its widgets.
    const auto pos=target->mapTo(&shell,target->rect().center());
    constexpr auto actions=Qt::CopyAction|Qt::MoveAction;
    auto window=shell.windowHandle();
    QDragEnterEvent enter(pos,actions,&mime,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(window,&enter);
    if(!enter.isAccepted()) return {};
    QDragMoveEvent move(pos,actions,&mime,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(window,&move);
    QDropEvent drop(pos,actions,&mime,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(window,&drop);
    return {true,move.isAccepted(),drop.isAccepted() && drop.dropAction()==Qt::CopyAction};
}

DropResult dropFile(Shell &shell,QWidget *target,const QString &path)
{
    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(path)});
    return sendDrop(shell,target,mime);
}

// A refused drop never takes a move or lands. A local file may still be
// entered, so the drop overlay can explain why and hear the leave.
bool refused(const DropResult &r) { return !r.moved && !r.copied; }

// Holds a file over the target (enter and move, no drop) so the overlay shows.
void hoverFile(Shell &shell,QWidget *target,const QString &path)
{
    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(path)});
    const auto pos=target->mapTo(&shell,target->rect().center());
    constexpr auto actions=Qt::CopyAction|Qt::MoveAction;
    QDragEnterEvent enter(pos,actions,&mime,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(shell.windowHandle(),&enter);
    QDragMoveEvent move(pos,actions,&mime,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(shell.windowHandle(),&move);
}

void leaveWindow(Shell &shell)
{
    QDragLeaveEvent leave;
    QApplication::sendEvent(shell.windowHandle(),&leave);
}
}

int verifyEvolveDrop(Shell &shell,Engine &engine,const QString &directory,const QString &model)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log<<(ok?"PASS ":"FAIL ")<<name<<'\n';
        log.flush();
        passed&=ok;
    };
    auto wait=[&](auto ready) {
        QElapsedTimer clock;
        clock.start();
        while(!ready() && !shell.engine->failed && clock.elapsed()<10000) QTest::qWait(20);
        return ready();
    };
    auto loaded=[&](const QString &path,Shell::ModelOrigin origin,quint64 previousGeneration) {
        auto current=shell.engine;
        return current->ready && current->stateGeneration>previousGeneration &&
               current->stateValues.value("model_present").toBool() &&
               shell.loadedModelPath==path && shell.modelOrigin==origin &&
               !shell.viewport->snapshot().facets.isEmpty();
    };
    if(!model.isEmpty()) {
        const bool snapshot=QFileInfo(model).suffix().compare("dmp",Qt::CaseInsensitive)==0;
        const auto origin=snapshot?Shell::ModelOrigin::Snapshot:Shell::ModelOrigin::Datafile;
        check(wait([&] { return loaded(model,origin,0); }),
              "an Explorer-style filename argument opens the model in Evolve");
        log<<"energy "<<engine.stateValues.value("total_energy").toString()<<'\n';
        log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
        return passed?0:1;
    }
    auto dropRecord=[&](int row,const QString &command,const QString &origin) {
        const auto &history=shell.historyRecords;
        if(row>=history.size()) return false;
        const auto &load=history.at(row);
        if(load.command!=command || load.origin!=origin || load.outcome!="ok") return false;
        // Initial load can also enable display through the system dispatcher.
        if(history.size()==row+1) return true;
        const auto &setup=history.last();
        return history.size()==row+2 && setup.kind==CommandHistory::Kind::Display &&
            setup.command=="autodisplay on" && setup.hidden && setup.outcome=="ok";
    };
    auto panel=shell.findChild<QWidget *>("evolveStartPanel");
    auto open=shell.findChild<QWidget *>("evolveStartOpen");
    check(panel && open && wait([&] {
        return panel->isVisible() && engine.inputContext()=="file_name" && shell.historyRecords.isEmpty();
    }),"real engine starts at the empty Evolve file-name prompt");
    const auto renderer=shell.viewport->renderer.toLower();
    check(shell.windowHandle()->isExposed() && shell.frameGeometry().right()<0 &&
          shell.viewport->isValid() && !renderer.isEmpty() && !renderer.contains("software") &&
          !renderer.contains("llvmpipe") && !renderer.contains("gdi generic"),
          "off-desktop real window with hardware OpenGL: "+shell.viewport->renderer);
    const auto packaged=Install::samplesDirectory();
    const QDir samples(packaged.isEmpty()?QDir(engine.workingDirectory()).filePath("fe"):packaged);
    const auto cube=out.filePath("drop cube.FE");
    const auto mound=samples.filePath("mound.fe");
    const auto snapshot=out.filePath("evolved cube.DMP");
    const auto unsupported=out.filePath("not a datafile.txt");
    const auto folder=out.filePath("folder.fe");
    check(QFile::copy(samples.filePath("cube.fe"),cube) && QFile::copy(cube,unsupported) &&
          QFileInfo(mound).isFile() && QDir().mkpath(folder),"prepared local file and directory drop fixtures");
    if(!passed) return 1;

    // The drop overlay: accepting and refusing, captured while held.
    auto overlay=[&] { return shell.findChild<QWidget *>("evolveDropOverlay"); };
    auto overlayShown=[&](bool shown) {
        return wait([&] { return overlay() && overlay()->isVisible()==shown; });
    };
    hoverFile(shell,open,cube);
    check(overlayShown(true),"holding a datafile over the first-run panel shows the drop overlay");
    QTest::qWait(250);
    check(Verify::captureWindow(&shell,out,"drop-accept-start"),"captured the accepting overlay over the panel");
    leaveWindow(shell);
    check(overlayShown(false) && shell.historyRecords.isEmpty(),"leaving hides the overlay and sends nothing");
    hoverFile(shell,open,unsupported);
    check(overlayShown(true),"holding an unsupported file shows why it cannot open");
    QTest::qWait(250);
    check(Verify::captureWindow(&shell,out,"drop-reject"),"captured the refusing overlay");
    leaveWindow(shell);
    check(overlayShown(false),"leaving hides the refusing overlay");

    check(refused(dropFile(shell,open,unsupported)) && panel->isVisible() &&
          engine.inputContext()=="file_name" && shell.historyRecords.isEmpty() && overlayShown(false),
          "unsupported file over the first-run panel leaves the startup prompt intact");
    const auto initialGeneration=engine.stateGeneration;
    const auto startup=dropFile(shell,open,cube);
    check(startup.entered && startup.moved && startup.copied &&
          wait([&] { return loaded(cube,Shell::ModelOrigin::Datafile,initialGeneration); }) &&
          dropRecord(0,cube,"Drop model (startup prompt)") && !panel->isVisible(),
          "dropping .FE over a first-run button opens and renders it via the startup prompt");
    if(!passed) return 1;

    const auto cubeEnergy=engine.stateValues.value("total_energy");
    check(shell.dispatch("go 1","Verify drop") && wait([&] {
        return engine.ready && engine.stateValues.value("total_energy")!=cubeEnergy;
    }),"evolved the cube before saving a real snapshot");
    const auto evolvedEnergy=engine.stateValues.value("total_energy").toString();
    check(!evolvedEnergy.isEmpty() && shell.saveSnapshot(snapshot) &&
          wait([&] { return engine.ready && QFileInfo(snapshot).size()>0; }),"saved the evolved cube to .DMP");
    auto restoredEnergy=[&] {
        bool parsed=false;
        const auto actual=shell.engine->stateValues.value("total_energy").toString().toDouble(&parsed);
        const auto expected=evolvedEnergy.toDouble();
        return parsed && std::abs(actual-expected)<=1e-12*std::abs(expected);
    };

    const auto generation=engine.stateGeneration;
    const auto row=shell.historyRecords.size();
    const auto replacement=dropFile(shell,shell.viewport,mound);
    check(replacement.entered && replacement.moved && replacement.copied &&
          wait([&] { return loaded(mound,Shell::ModelOrigin::Datafile,generation); }) &&
          dropRecord(row,"load \""+mound+"\"","Drop model"),"dropping .fe over a loaded viewport uses the ordinary load command");
    if(!passed) return 1;

    const auto modelGeneration=engine.stateGeneration;
    const auto modelRevision=engine.stateRevision;
    const auto historySize=shell.historyRecords.size();
    QMimeData remote,multiple,text;
    remote.setUrls({QUrl("https://example.invalid/model.fe")});
    multiple.setUrls({QUrl::fromLocalFile(cube),QUrl::fromLocalFile(snapshot)});
    text.setText(cube);
    hoverFile(shell,shell.viewport,snapshot);
    check(overlayShown(true),"holding a snapshot over the loaded viewport shows the drop overlay");
    QTest::qWait(250);
    check(Verify::captureWindow(&shell,out,"drop-accept"),"captured the accepting overlay over the model");
    leaveWindow(shell);
    check(overlayShown(false),"leaving the loaded viewport hides the overlay");
    check(refused(dropFile(shell,shell.viewport,unsupported)) &&
          refused(dropFile(shell,shell.viewport,folder)) &&
          refused(dropFile(shell,shell.viewport,out.filePath("missing.fe"))) &&
          !sendDrop(shell,shell.viewport,remote).entered &&
          refused(sendDrop(shell,shell.viewport,multiple)) &&
          !sendDrop(shell,shell.viewport,text).entered && overlayShown(false),
          "rejected an unsupported extension, directory, missing file, remote URL, multiple files and plain text");
    QTest::qWait(100);
    check(engine.ready && engine.stateGeneration==modelGeneration && engine.stateRevision==modelRevision &&
          shell.loadedModelPath==mound && shell.historyRecords.size()==historySize,
          "rejected drops preserve the loaded model, state revision and History");
    shell.selectWorkspace(Shell::Workspace::Design);
    check(!dropFile(shell,shell.viewport,cube).entered && shell.historyRecords.size()==historySize,
          "Design does not treat a datafile drop as Evolve Open");
    shell.selectWorkspace(Shell::Workspace::Evolve);

    check(shell.dispatch("s","Verify drop") && wait([&] { return engine.inputContext()=="graphics"; }),
          "real engine pauses at a graphics prompt during execution");
    const auto busyDrop=dropFile(shell,shell.viewport,snapshot);
    check(busyDrop.entered && busyDrop.moved && !busyDrop.copied && engine.inputContext()=="graphics" &&
          shell.loadedModelPath==mound && shell.historyRecords.size()==historySize+1 &&
          shell.statusBar()->currentMessage().contains("Open model needs a ready engine"),
          "busy drop uses the shared Open refusal and does not answer the prompt or add a History row");
    check(shell.dispatchAnswer("q","Verify drop",shell.currentPrompt()) && wait([&] { return engine.ready; }),"returned to a ready engine");
    const auto snapshotRow=shell.historyRecords.size();
    const auto reopened=dropFile(shell,shell.viewport,snapshot);
    check(reopened.entered && reopened.moved && reopened.copied &&
          wait([&] { return loaded(snapshot,Shell::ModelOrigin::Snapshot,modelGeneration); }) &&
          restoredEnergy() &&
          dropRecord(snapshotRow,"load \""+snapshot+"\"","Drop model"),
          "dropping .DMP over a loaded model restores the saved energy through normal Open");
    if(!passed) return 1;

    shell.relaunchRequested({},{});
    check(wait([&] { return panel->isVisible() && shell.engine->inputContext()=="file_name"; }),
          "fresh engine returns to the empty Evolve panel");
    const auto freshRow=shell.historyRecords.size();
    const auto freshGeneration=shell.engine->stateGeneration;
    const auto fresh=dropFile(shell,open,snapshot);
    check(fresh.entered && fresh.moved && fresh.copied &&
          wait([&] { return loaded(snapshot,Shell::ModelOrigin::Snapshot,freshGeneration); }) &&
          restoredEnergy() &&
          dropRecord(freshRow,snapshot,"Drop model (startup prompt)"),
          "dropping .DMP on empty Evolve restores the same snapshot via the startup prompt");

    // Explorer passes a quoted path with no --model flag. Restart the GUI so
    // this exercises its argument handling and a fresh engine for each type.
    auto launchFile=[&](const QString &source,const QString &name,double expected) {
        const auto file=out.filePath(name);
        if(!QFile::copy(source,file)) return false;
        const auto child=out.filePath(QFileInfo(file).suffix().toLower()+"-launch");
        QProcess gui;
        gui.start(QCoreApplication::applicationFilePath(),{
            "--engine",shell.engine->executablePath(),"--directory",shell.engine->workingDirectory(),
            "--verify-evolve-drop",child,file});
        if(!wait([&] { return gui.state()==QProcess::NotRunning; })) {
            gui.kill();
            gui.waitForFinished();
            return false;
        }
        QFile result(QDir(child).filePath("checks.txt"));
        if(gui.exitStatus()!=QProcess::NormalExit || gui.exitCode()!=0 ||
           !result.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
        const auto evidence=result.readAll();
        const auto energyLine=evidence.split('\n').value(1);
        bool ok=false;
        const auto energy=energyLine.mid(7).toDouble(&ok);
        return evidence.contains("RESULT PASS") && energyLine.startsWith("energy ") &&
               ok && std::abs(energy-expected)<=1e-12*std::abs(expected);
    };
    check(launchFile(cube,QStringLiteral("Explorer \u6d4b model.FE"),cubeEnergy.toString().toDouble()),
          "Explorer-style launch opens a .FE path with spaces and Unicode and renders the cube");
    check(launchFile(snapshot,QStringLiteral("Explorer \u6d4b snapshot.DMP"),evolvedEnergy.toDouble()),
          "Explorer-style launch opens a .DMP path with spaces and Unicode and restores saved energy");
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}
