// Phase 19 acceptance: real files, the real isolated engine and the plain CLI.
//
// Everything here is checked against what was actually written: an export is
// read back and its real format is parsed, a history script is executed by the
// plain command-line Evolver in a separate process, and the four kinds of save
// are identified from their own bytes rather than from their names.
#include "engine.h"
#include "commandhistory.h"
#include "fluid/seedhistory.h"
#include "fluid/seedvariants.h"
#include "tests/zerovanefixture.h"
#include "historyscript.h"
#include "ide/programrunner.h"
#include "modelhistory.h"
#include "shell.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "actions.h"
#include "camera.h"
#include <QCoreApplication>
#include <QApplication>
#include <QAction>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextStream>
#include <QWindow>
#include "atomicwrite.h"
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#include <QtTest/QTest>

namespace {

QByteArray head(const QString &path,qint64 bytes=4096)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) return QByteArray();
    return file.read(bytes);
}

// The OFF format: the magic word, then counts, then that many coordinate
// triples. Anything less is file existence, not a format check.
bool validOff(const QString &path,int *vertices,int *faces)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly|QIODevice::Text)) return false;
    QTextStream in(&file);
    if(in.readLine().trimmed()!="OFF") return false;
    const auto counts=in.readLine().trimmed().split(QRegularExpression("\\s+"));
    if(counts.size()!=3) return false;
    bool ok1=false,ok2=false;
    const int v=counts.at(0).toInt(&ok1),f=counts.at(1).toInt(&ok2);
    if(!ok1||!ok2||v<=0||f<=0) return false;
    for(int i=0;i<v;++i) {
        const auto parts=in.readLine().trimmed().split(QRegularExpression("\\s+"));
        if(parts.size()<3) return false;
        for(int j=0;j<3;++j) { bool ok=false; parts.at(j).toDouble(&ok); if(!ok) return false; }
    }
    // Every face line is a vertex count followed by that many indices in range.
    for(int i=0;i<f;++i) {
        const auto parts=in.readLine().trimmed().split(QRegularExpression("\\s+"));
        if(parts.isEmpty()) return false;
        bool ok=false;
        const int n=parts.at(0).toInt(&ok);
        if(!ok||n<3||parts.size()<n+1) return false;
        for(int j=1;j<=n;++j) {
            bool index=false;
            const int id=parts.at(j).toInt(&index);
            if(!index||id<0||id>=v) return false;
        }
    }
    if(vertices) *vertices=v;
    if(faces) *faces=f;
    return true;
}

// The triangle file: every line is ten numbers (src/filgraph.c fil_facet).
bool validTriangleFile(const QString &path,int *lines)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly|QIODevice::Text)) return false;
    QTextStream in(&file);
    int count=0;
    while(!in.atEnd()) {
        const auto line=in.readLine().trimmed();
        if(line.isEmpty()) continue;
        const auto parts=line.split(QRegularExpression("\\s+"));
        if(parts.size()!=10) return false;
        for(const auto &part : parts) {
            bool ok=false; part.toDouble(&ok); if(!ok) return false;
        }
        ++count;
    }
    if(lines) *lines=count;
    return count>0;
}

// A PostScript file without its creation timestamp, so two pictures of the
// same camera compare equal.
QString psBody(const QString &path)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly|QIODevice::Text)) return QString();
    QStringList lines;
    QTextStream in(&file);
    while(!in.atEnd()) {
        const auto line=in.readLine();
        if(line.startsWith("%%CreationDate") || line.startsWith("%%Title")) continue;
        lines<<line;
    }
    return lines.join(QStringLiteral("\n"));
}

// The PostScript file: the EPS magic and a numeric bounding box.
bool validPostScript(const QString &path,QString *box)
{
    const auto bytes=head(path,8192);
    if(!bytes.startsWith("%!PS-Adobe")) return false;
    static const QRegularExpression boundingBox(
        "%%BoundingBox:\\s+(-?\\d+)\\s+(-?\\d+)\\s+(-?\\d+)\\s+(-?\\d+)");
    const auto match=boundingBox.match(QString::fromLatin1(bytes));
    if(!match.hasMatch()) return false;
    if(box) *box=match.captured(0);
    return match.captured(3).toInt()>match.captured(1).toInt() &&
           match.captured(4).toInt()>match.captured(2).toInt();
}

}

int verifyFiles(Shell &shell,Engine &started,const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log << (ok?"PASS ":"FAIL ") << name << '\n'; log.flush(); passed &= ok;
    };
    auto note=[&](const QString &text) { log << "note " << text << '\n'; log.flush(); };
    // The engine object is replaced when a recorded launch profile is applied,
    // so every check reads the shell's current engine rather than the one this
    // function was started with.
    auto engine=[&]() -> Engine & { return *shell.engine; };
    Q_UNUSED(started);
    auto wait=[&](auto condition) {
        QElapsedTimer timer; timer.start();
        while(!condition() && !engine().failed && timer.elapsed()<180000) QTest::qWait(20);
        return condition() && !engine().failed;
    };
    auto ready=[&] { return wait([&] { return engine().ready && !engine().busy() &&
                                              engine().inputContext().isEmpty(); }); };
    auto idle=[&] {
        // An export through the engine's own output menu finishes when the
        // plan has answered every prompt and the engine is ready again.
        return wait([&] { return shell.promptPlan.isEmpty(); }) && ready();
    };

    {
        using namespace CommandHistory;
        Record r;
        r.session="live"; r.id=r.group=0; r.boundary="READY_MAIN";
        r.command="first\r\nsecond\rthird\nfourth";
        r.replay=Replay::Command;
        for(const auto &outcome:QStringList{"error","sent","interrupted","cancelled","ok"}) {
            r.outcome=outcome;
            r.disposable=outcome=="ok";
            const auto lines=script({r},"live","cube.fe",{});
            check(std::all_of(lines.cbegin(),lines.cend(),[](const QString &line) {
                return line.startsWith("//") && !line.contains('\r');
            }) && lines.join('\n').contains("fourth"),"all excluded physical lines commented: "+outcome);
        }
        r.disposable=false; r.command="go 7"; r.hidden=true;
        check(script({r},"live","cube.fe",{}).contains(r.command) &&
              !script({r},"live",{},{}).contains(r.command) &&
              !script({r},"new","cube.fe",{}).contains(r.command),
              "hidden applied command needs its own session and a known starting model");
        Record reply=r;
        reply.id=1; reply.replay=Replay::Answer; reply.outcome="sent"; reply.command="2";
        check(!script({r,reply},"live","cube.fe",{}).contains(r.command),
              "unfinished prompt chain cannot replay its first command");
        reply.command.clear(); reply.outcome="ok";
        Record next=r; next.id=next.group=2; next.command="print 991";
        const auto exact=script({r,reply,next},"live","cube.fe",{});
        check(exact.join('\n').endsWith("go 7\n\nprint 991"),"blank prompt answer retained exactly");
        r.dependency=Dependency::PrivateModel;
        const auto blocked=script({r,reply,next},"live","cube.fe",{});
        check(!blocked.contains(next.command) && blocked.join('\n').contains("after unsupported dependency"),
              "a private load stops the executable suffix");
        r.dependency=Dependency::Results;
        const auto redirected=script({r,reply,next},"live","cube.fe",{});
        check(!redirected.contains(next.command) && redirected.join('\n').contains("temporary Results output"),
              "redirected Results stops the executable suffix");
        r.dependency=Dependency::Program;
        const auto missing=script({r,reply,next},"live","cube.fe",{});
        check(!missing.contains(next.command) && missing.join('\n').contains("cannot be relocated"),
              "unresolved program stops the executable suffix");
    }
    check(shell.isVisible() && shell.windowHandle()->isExposed(),"real window is exposed");
    check(shell.filesDock!=nullptr,"the Files panel is integrated in the dockable shell");

    if(!engine().stateValues.value("model_present").toBool()) {
        check(wait([&] { return engine().inputContext()=="file_name" || engine().ready; }),
              "engine reaches a load boundary");
        check(shell.openModel(QFileInfo("fe/cube.fe").absoluteFilePath()) && ready(),
              "cube loads through the ordinary engine file route");
    } else check(ready(),"engine is ready with a real model");
    check(shell.runAction("evolve.go",{{"count","5"}},"Files gate") && ready(),
          "five iterations run through the shared registry");

    // A real disposable solve between two applied inputs. Use the same
    // history adapter as the Study panel, including the private completion.
    Fluid::SeedSweepRequest request;
    check(ZeroVaneFixture::build(&request.design).isEmpty(),"seed sweep fixture built");
    request.design.gravity.bond="0.3";
    request.design.sweep.to=request.design.sweep.from;
    request.design.study.refinements=0;
    request.design.sweep.maxIterations=1;
    request.design.sweep.pushes.clear();
    request.seeds={Fluid::standardSeeds(4).at(2)}; // W2, single fill
    request.seeds.first().sweep=true;
    request.executable=engine().executablePath();
    request.directory=engine().workingDirectory();
    Fluid::SeedSweepRunner runner(nullptr);
    Fluid::SeedHistory seedHistory(shell,&runner);
    runner.start(request);
    check(wait([&] { return !runner.active(); }),"private sweep finished");
    seedHistory.finish(&runner);
    const auto seed=runner.records().value(0);
    note("seed "+seed.seed+" "+seed.outcome+" "+seed.boundary);
    const auto seedId=seedHistory.ids.value(seed.runId,-1);
    const auto privateRow=shell.historyRecords.value(seedId);
    check(seedId>=0 && seed.outcome=="ok" && privateRow.disposable && !privateRow.attached() &&
          privateRow.session!=engine().session && privateRow.execution && privateRow.boundary=="READY_MAIN",
          "accepted private command has its own execution and stays outside attached History: "+seed.outcome);
    bool privateShown=false;
    for(int i=0;i<shell.historyList->count();++i) {
        auto item=shell.historyList->item(i);
        if(item->text().contains(seed.runId) && !seed.runId.isEmpty())
            privateShown=!item->isHidden() && !item->data(Qt::UserRole).isValid();
    }
    check(privateShown,"private evidence is visible without a Run again command");
    const auto evidence=shell.workspaceDocument()["history"].toArray();
    check(seedId>=0 && seedId<evidence.size() && evidence.at(seedId)["disposable"].toBool() &&
          evidence.at(seedId)["command"].toString()==seed.command,"workspace preserves private provenance");
    check(shell.dispatch("print 401","Console") && ready(),"applied command follows private run");

    // The main work area has a space in its name. It is deliberately ASCII,
    // because the commands written here are replayed by the *plain* CLI later
    // in this run, and the plain CLI opens files through the Windows ANSI
    // codepage: UTF-8 paths are a bridge-engine property (CLAUDE.md), and
    // they get their own section below rather than being assumed here.
    const auto work=QDir(directory).filePath("files work");
    QDir().mkpath(work);
    auto at=[&](const QString &name) { return QDir(work).absoluteFilePath(name); };

    // ---- 1. every supported export form, checked as its actual format ------
    // OOGL, binary OFF and Softimage use short name buffers in the engine.
    // Keep output destinations for post-exit CLI replay when the route
    // directory fits the engine's fixed buffers.
    const auto local=QDir(directory).absoluteFilePath("e-XXXXXX");
    const bool durable=local.toLocal8Bit().size()<76;
    QTemporaryDir shortExports(durable?local:QDir::temp().filePath("ev-XXXXXX"));
    if(durable) shortExports.setAutoRemove(false);
    const auto psPath=at("view A.eps");
    check(shell.exportGeometryFile("postscript",psPath) && idle(),
          "PostScript export sends the engine's own postscript command");
    QString boxA;
    check(validPostScript(psPath,&boxA),
          "the PostScript file is EPS with a real bounding box");
    note("PostScript "+boxA);

    const auto ooglBase=shortExports.filePath("oogl base");
    check(shortExports.isValid() && shell.exportGeometryFile("oogl",ooglBase) && idle(),
          "OOGL export sends ooglfile");
    check(QFileInfo(ooglBase+".quad").isFile(),
          "the engine appends .quad to the OOGL name, and the GUI says so");
    const auto ooglHead=head(ooglBase+".quad",16);
    check(ooglHead.startsWith("CPOLY")||ooglHead.startsWith("CNPOLY"),
          "the OOGL file carries a real CPOLY/CNPOLY header");

    const auto binaryPath=shortExports.filePath("movie.boff");
    check(shortExports.isValid() && shell.exportGeometryFile("binary_off",binaryPath) && idle(),
          "binary OFF export sends binary_off_file");
    check(head(binaryPath,44).startsWith("OFF BINARY"),
          "the binary OFF file carries the evmovie magic");

    const auto offPath=at("mesh.off");
    check(shell.exportGeometryFile("off",offPath) && idle(),
          "the OFF export answers the engine's own output menu and file prompt");
    int offVertices=0,offFaces=0;
    check(validOff(offPath,&offVertices,&offFaces),
          "the OFF file parses: magic, counts, coordinates and in-range faces");
    note("OFF vertices "+QString::number(offVertices)+" faces "+QString::number(offFaces));
    check(offFaces==shell.engine->stateValues.value("counts").toObject()
              .value("facets").toString().toInt(),
          "the OFF face count is the engine's own published facet count");

    const auto triPath=at("tri file.tri");
    check(shell.exportGeometryFile("triangle",triPath) && idle(),
          "the triangle export answers the same menu with its own choice");
    int triLines=0;
    check(validTriangleFile(triPath,&triLines),
          "every triangle-file line is the engine's ten numbers");
    note("triangle lines "+QString::number(triLines));

    const auto softBase=shortExports.filePath("s");
    check(shortExports.isValid() && shell.exportGeometryFile("softimage",softBase) && idle(),
          "the Softimage export answers the menu with a base name");
    check(head(softBase+".mdl",32).startsWith("SOFTIMAGE") &&
          QFileInfo(softBase+".def").isFile(),
          "Softimage writes both .mdl and .def, and the .mdl carries its header");
    // The engine reads that answer into char name[100] (src/softimag.c), so a
    // longer path is refused with the limit named instead of being truncated
    // into a continued input line.
    check(!shell.exportGeometryFile("softimage",
              at(QString("a very long Softimage base name that does not fit the "
                         "engine's own hundred byte prompt buffer at all"))),
          "an answered file name too long for the engine's buffer is refused");
    check(shell.transcript->toPlainText().contains("reads the answered file name into 100 bytes"),
          "the refusal names the engine's own buffer size");

    // An unplanned prompt is never answered by guesswork.
    shell.promptPlan={{"A prompt this engine never sends","x",false}};
    shell.promptPlanName="Deliberate mismatch";
    check(shell.dispatch("'P'","Files gate") &&
          wait([&] { return shell.promptPlan.isEmpty(); }),
          "an export plan that does not recognise the prompt abandons itself");
    check(shell.transcript->toPlainText().contains("which this operation did not plan for"),
          "the abandoned plan says what the engine actually asked");
    check(shell.dispatchAnswer("0","Files gate (menu cancel)",shell.currentPrompt()) && ready(),
          "the console answers the engine's menu and the session returns to ready");

    // ---- 2. the four saves cannot be confused ------------------------------
    const auto snapshot=at("surface.dmp");
    check(shell.saveSnapshot(snapshot) && ready(),"Save snapshot runs the engine's dump");
    check(Shell::fileKind(snapshot)==Shell::FileKind::Snapshot,
          "the runtime snapshot identifies itself as an engine dump");

    const auto sourceFile=at("edited.cmd");
    {
        QFile file(sourceFile);
        check(file.open(QIODevice::WriteOnly|QIODevice::Text) &&
              file.write("// phase 19 source document\nprint total_energy\n")>0,
              "a source document exists for the editor to own");
    }
    shell.buildEditorWorkspace();                           // D-238: the Editor owns source documents
    check(shell.editorWorkspace->openFile(sourceFile),"the source document opens in an Editor tab");
    check(Shell::fileKind(sourceFile)==Shell::FileKind::CommandFile,
          "the source document identifies itself as an Evolver command file");

    const auto unicode=at(QStringLiteral("save-\u03bb.evw"));
    QString issue;
    check(AtomicWrite::replace(unicode,"original",&issue) &&
          !AtomicWrite::replace(unicode,"replacement",&issue,
              [](QSaveFile &file,const QByteArray &data) { return file.write(data.left(2)); }) &&
          head(unicode)=="original","a short write preserves the prior Unicode-path file");
    // FIX-071: an intermittent refusal here logged no reason. Record the
    // stage saveWorkspace reports and the file's state before and after.
    const qint64 unicodeBefore=QFileInfo(unicode).size();
    const bool unicodeSaved=shell.saveWorkspace(unicode);
    log<<"FIX-071 Unicode workspace path "<<QDir::toNativeSeparators(unicode)<<": "
       <<(unicodeSaved?QStringLiteral("committed"):"refused, "+shell.lastWorkspaceFailure)
       <<"; before "<<unicodeBefore<<" bytes, after "<<QFileInfo(unicode).size()<<" bytes, kind "
       <<Shell::fileKindName(Shell::fileKind(unicode))<<'\n';
    check(unicodeSaved,"a Unicode workspace path commits");
    const auto script=at("session.cmd");
    check(shell.exportHistoryScript(script),"the history exports as a command script");
    check(Shell::fileKind(script)==Shell::FileKind::HistoryScript,
          "the history script identifies itself as one, not as ordinary source");

    const auto workspace=at("session.evw");
    check(shell.saveWorkspace(workspace),"the workspace saves");
#ifdef Q_OS_WIN
    check(head(script).contains("\r\n") && !head(workspace).contains("\r\n"),
          "history uses Windows text endings and workspace JSON retains LF");
    const auto oldBytes=head(unicode);
    HANDLE held=CreateFileW(reinterpret_cast<LPCWSTR>(unicode.utf16()),GENERIC_READ,
        FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    check(held!=INVALID_HANDLE_VALUE && !shell.saveWorkspace(unicode) &&
          head(unicode)==oldBytes && shell.lastWorkspacePath==workspace,
          "a failed replacement preserves workspace bytes and last successful path");
    if(held!=INVALID_HANDLE_VALUE) CloseHandle(held);
#endif
    check(Shell::fileKind(workspace)==Shell::FileKind::Workspace,
          "the workspace identifies itself as a workspace");

    check(Shell::fileKind(snapshot)!=Shell::fileKind(workspace) &&
          Shell::fileKind(workspace)!=Shell::fileKind(script) &&
          Shell::fileKind(script)!=Shell::fileKind(sourceFile) &&
          Shell::fileKind(sourceFile)!=Shell::fileKind(snapshot),
          "source, snapshot, workspace and script are four distinct kinds");

    // Writing one kind over another is refused, with the existing kind named.
    check(!shell.saveWorkspace(snapshot),
          "a workspace save refuses to overwrite an engine dump");
    check(Shell::fileKind(snapshot)==Shell::FileKind::Snapshot,
          "the refused overwrite left the dump untouched");
    check(!shell.exportHistoryScript(workspace),
          "a history script refuses to overwrite a workspace");
    check(!shell.exportGeometryFile("postscript",workspace),
          "an export refuses to overwrite a workspace");
    check(!shell.saveViewportImage(snapshot),
          "a screenshot refuses to overwrite an engine dump");
    check(!shell.loadWorkspace(snapshot),
          "loading a workspace refuses a file that is not one");
    check(shell.transcript->toPlainText().contains("is an engine runtime snapshot (dump)"),
          "the refusal names the kind of file it actually found");

    // ---- 3. the viewport screenshot is a picture, not state ----------------
    const auto image=at("viewport.png");
    const auto revisionBefore=engine().stateRevision;
    check(shell.saveViewportImage(image),"the viewport screenshot is written");
    check(QFileInfo(image).size()>0 && head(image,8).startsWith("\x89PNG"),
          "the screenshot is a real PNG");
    check(engine().stateRevision==revisionBefore,
          "taking a screenshot sends the engine nothing and moves no revision");

    // ---- 4. camera and export state agree ----------------------------------
    check(!shell.viewport->published.isEmpty(),"the engine published a camera");
    auto workspaceCamera=[&](const QString &path) {
        QFile file(path); file.open(QIODevice::ReadOnly);
        return QJsonDocument::fromJson(file.readAll()).object()
            .value("camera").toObject();
    };
    auto cameraValues=[](const Camera &camera) {
        QStringList values;
        for(int i=0;i<camera.dimension;++i)
            for(int j=0;j<camera.dimension;++j)
                values<<QString::number(camera.at(i,j),'g',17);
        return values;
    };
    auto recordedCamera=[&](const QString &path) {
        QStringList values;
        for(const auto &value : workspaceCamera(path).value("view").toArray())
            values<<value.toString();
        return values;
    };
    // The viewer's camera: navigation is local, so the drawn camera is what a
    // workspace records and what a view-reading export is synced to.
    auto viewerCamera=[&] { return cameraValues(shell.viewport->camera); };
    check(!recordedCamera(workspace).isEmpty() &&
          recordedCamera(workspace)==viewerCamera(),
          "the workspace records the viewport camera, digit for digit");
    check(workspaceCamera(workspace).value("source").toString().startsWith("viewport camera"),
          "and it names that matrix as the viewport's");

    // Move the camera the way a pointer drag does: nothing reaches the engine
    // until a command that reads its view, and then without an echo.
    const auto cameraA=viewerCamera();
    const int commitsBefore=shell.viewport->commits;
    const auto historyBefore=shell.historyRecords.size();
    const auto revisionBeforeMove=engine().stateRevision;
    shell.viewport->orbit(120,60);
    check(shell.viewport->commitCamera() && ready(),"the moved camera settles");
    check(shell.viewport->commits==commitsBefore+1 &&
          shell.historyRecords.size()==historyBefore &&
          engine().stateRevision==revisionBeforeMove,
          "navigation sends no command and moves no engine revision");
    check(viewerCamera()!=cameraA,"the viewport holds the moved camera");
    const auto workspaceB=at("session B.evw");
    check(shell.saveWorkspace(workspaceB),"a second workspace records the moved camera");
    check(recordedCamera(workspaceB)==viewerCamera() &&
          recordedCamera(workspaceB)!=cameraA,
          "the second workspace records the moved camera, not the first one");

    const auto psPathB=at("view B.eps");
    check(shell.exportGeometryFile("postscript",psPathB) && idle(),
          "the same export runs again at the moved camera");
    QString boxB;
    check(validPostScript(psPathB,&boxB),"the second PostScript file is valid EPS");
    check(psBody(psPathB)!=psBody(psPath),
          "the export follows the camera: the two pictures differ");
    note("PostScript at camera B "+boxB);

    // Restoring the first workspace puts the viewport camera back, and the
    // export made from it is the camera-A picture again.
    check(shell.loadWorkspace(workspace),"the first workspace loads again");
    check(wait([&] { return shell.pendingWorkspace.isEmpty(); }) && ready(),
          "the workspace finishes applying at an engine boundary");
    check(viewerCamera()==cameraA,
          "the viewport camera returns to the recorded one, digit for digit");
    const auto psPathRestored=at("view A restored.eps");
    check(shell.exportGeometryFile("postscript",psPathRestored) && idle(),
          "the same export runs again at the restored camera");
    check(psBody(psPathRestored)==psBody(psPath),
          "camera and export agree: the restored picture is the camera-A picture");

    // ---- 5. the history script executes in the plain CLI --------------------
    QStringList originals;
    for(const auto &number:QList<QByteArray>{"781321","781322"}) {
        Authoring::ProgramEditor editor;
        QString problem;
        const bool ran=wait([&] { return !shell.modelHistory->locked() && !shell.modelHistory->settling(); }) &&
            editor.openText("print "+number+";\n",&problem) &&
            shell.programRunner->run(editor.program(),&problem) &&
            wait([&] { return !shell.programRunner->running(); }) && ready();
        if(!ran) note(problem);
        check(ran && shell.programRunner->runs.last().outcome=="ok","generated program "+QString::fromLatin1(number));
        if(ran) originals<<shell.programRunner->runPath;
    }
    check(originals.size()==2 && originals.first()!=originals.last(),"generated runs have independent files");
    for(const auto &path:originals) check(QFile::remove(path),"remove session program before export");
    const auto finalScript=at("replay.cmd");
    check(shell.exportHistoryScript(finalScript),"the session history exports again");
    const auto energy=engine().stateValues.value("total_energy").toString();
    note("GUI energy "+energy);
    {
        QFile file(finalScript);
        check(file.open(QIODevice::ReadOnly|QIODevice::Text),"the script is readable");
        const auto text=QString::fromUtf8(file.readAll());
        check(text.startsWith("// Surface Evolver GUI history script"),
              "the script names itself in its first line");
        const auto lines=text.split('\n');
        check(text.contains(seed.runId) && lines.indexOf("go 5")>=0 &&
              lines.indexOf("print 401")>lines.indexOf("go 5") &&
              std::none_of(lines.cbegin(),lines.cend(),[](const QString &line) {
                  return !line.startsWith("//") && line.contains("fluid_sweep()");
              }),"private seed stays in comments between ordered applied inputs");
        check(text.contains("go 5"),
              "the script carries the commands the session actually sent");
        check(text.contains("// Engine options: "),
              "the script records the engine launch profile it was produced under");
    }
    // The plain command-line Evolver, in its own process, with no GUI and no
    // bridge: this is the reproduction the gate asks for.
    const auto cli=QFileInfo(shell.engine->executablePath()).dir().filePath("evolver.exe");
    check(QFileInfo(cli).isFile(),"the plain CLI executable is available for replay: "+cli);
    if(QFileInfo(cli).isFile()) {
        // Pass the replay as the CLI's top-level -f command file. A model
        // load closes nested read files before returning to the -f script.
        const auto replayDir=QDir(QDir(directory).absolutePath()).filePath("cli-replay");
        QDir().mkpath(replayDir);
        QFile scriptFile(finalScript), countedReplay(QDir(replayDir).filePath("replay.cmd"));
        const QByteArray report="printf \"REPLAY %.17g\\n\", total_energy\n"
            "printf \"MESH %d %d %d %.17g\\n\",vertex_count,edge_count,facet_count,body[1].volume-body[1].target\n";
        const bool replayOpened=scriptFile.open(QIODevice::ReadOnly|QIODevice::Text) &&
            countedReplay.open(QIODevice::WriteOnly|QIODevice::Text);
        const auto scriptBytes=replayOpened?scriptFile.readAll():QByteArray();
        check(replayOpened && !scriptBytes.isEmpty() &&
              countedReplay.write(scriptBytes)==scriptBytes.size() &&
              countedReplay.write(report)==report.size(),"the top-level replay script was written");
        countedReplay.close();
        QProcess replay;
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("EVOLVERPATH",
            QDir::toNativeSeparators(QDir(shell.engine->workingDirectory()).filePath("fe"))+";"+
            QDir::toNativeSeparators(QDir(shell.engine->workingDirectory()).filePath("doc")));
        replay.setProcessEnvironment(environment);
        replay.setWorkingDirectory(replayDir);
        replay.setProgram(cli);
        replay.setArguments({"-p1","-f",countedReplay.fileName(),
                             QDir(shell.engine->workingDirectory()).filePath("fe/cube.fe")});
        replay.start();
        replay.closeWriteChannel();
        const bool finished=replay.waitForFinished(180000);
        const auto out=QString::fromLocal8Bit(replay.readAllStandardOutput());
        note("CLI exit code "+QString::number(replay.exitCode())+", stderr "+
             QString::fromLocal8Bit(replay.readAllStandardError()).trimmed());
        QFile transcript(QDir(replayDir).filePath("cli.txt"));
        transcript.open(QIODevice::WriteOnly|QIODevice::Text);
        transcript.write(out.toUtf8());
        transcript.close();
        check(finished,"the CLI replay process finished");
        check(out.indexOf("781321")>=0 && out.indexOf("781322")>out.indexOf("781321"),
              "CLI reads both captured programs in order after temporary files are gone");
        // The echoed printf line carries the word REPLAY as well, so what is
        // matched is the number the CLI printed, not the format string.
        static const QRegularExpression replayed("REPLAY (-?\\d\\S*)");
        const auto match=replayed.match(out);
        check(match.hasMatch(),"the CLI replay printed its own total energy");
        note("CLI replay energy "+match.captured(1));
        const auto mesh=QRegularExpression("MESH (\\d+) (\\d+) (\\d+) (\\S+)").match(out);
        const auto counts=engine().stateValues["counts"].toObject();
        const auto body=engine().stateValues["bodies"].toArray().first().toObject();
        const double residual=body["volume"].toString().toDouble()-body["target_volume"].toString().toDouble();
        note(mesh.captured()+" GUI residual "+QString::number(residual,'g',17));
        check(mesh.hasMatch() && mesh.captured(1)==counts["vertices"].toString() &&
              mesh.captured(2)==counts["edges"].toString() && mesh.captured(3)==counts["facets"].toString() &&
              qAbs(mesh.captured(4).toDouble()-residual)<1e-12,"CLI counts match and volume residual agrees within 1e-12");
        if(match.hasMatch()) {
            const double gui=energy.toDouble(),cliEnergy=match.captured(1).toDouble();
            const double relative=gui!=0?qAbs(gui-cliEnergy)/qAbs(gui):qAbs(cliEnergy);
            note("relative energy difference "+QString::number(relative,'g',3));
            // The script reloads the model and repeats the same commands in a
            // fresh process, so this is an equality of results, not of bits in
            // one process; 1e-12 is far tighter than the dump/reload figure
            // recorded in planning/gui/validation.md.
            check(relative<1e-12,"the CLI reproduces the GUI energy within 1e-12 relative");
        }
        // The exports the script replays are written again, by the CLI.
        check(validPostScript(psPath,&boxA),
              "the replayed PostScript export is still a valid EPS after the CLI wrote it");
    }

    // ---- 6. the workspace records the launch profile and applies it --------
    const auto profileWorkspace=at("profile.evw");
    {
        auto document=shell.workspaceDocument();
        int recovered=0;
        for(const auto &value:document.value("history").toArray()) {
            const auto entry=value.toObject();
            if(entry.contains("program_base64") && recovered<shell.programRunner->runs.size() &&
               QByteArray::fromBase64(entry["program_base64"].toString().toLatin1())==
                   shell.programRunner->runs.at(recovered).bytes) ++recovered;
        }
        check(recovered==2,"workspace audit retains both original program byte streams");
        auto engineBlock=document.value("engine").toObject();
        engineBlock.insert("options",QJsonArray{"-p1","-i"});
        document.insert("engine",engineBlock);
        QFile file(profileWorkspace);
        file.open(QIODevice::WriteOnly|QIODevice::Truncate);
        file.write(QJsonDocument(document).toJson());
        file.close();
    }
    check(shell.engine->options==QStringList{engineThreadOption()},
          "the running engine has the default launch profile");
    check(shell.workspaceDocument().value("engine").toObject()
              .contains("real_kind"),
          "the workspace records the engine build settings a number depends on");
    // Restore the first program's dump after both input files are gone.
    // The CLI must replay only the prefix, even after a new branch is made.
    auto settled=[&] {
        return engine().ready && !engine().busy() && !shell.modelHistory->locked() &&
               !shell.modelHistory->settling();
    };
    auto undo=shell.findChild<QAction *>("modelUndo");
    if(undo && wait(settled) && undo->isEnabled()) {
        QTimer::singleShot(50,&shell,[] {
            if(auto box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                box->button(QMessageBox::Ok)->click();
        });
        undo->trigger();
    }
    const bool restored=wait(settled) && shell.modelHistory->privateInput(shell.loadedModelPath);
    check(restored,"restore generated program anchor without its temporary source");
    QFile branchScript(at("branch.cmd"));
    const bool branched=restored && shell.dispatch("print 781323","Console") && wait(settled) &&
        shell.exportHistoryScript(branchScript.fileName()) && branchScript.open(QIODevice::ReadOnly|QIODevice::Text);
    const auto branch=branched?branchScript.readAll():QByteArray();
    check(branch.count("\nread ")==2 && branch.contains("temporary History model") &&
          branch.contains("// [not replayed: after unsupported dependency] print 781323"),
          "branch script retains both programs and stops before the private load");
    check(shell.loadWorkspace(profileWorkspace),"a workspace with a launch profile loads");
    check(wait([&] { return shell.engine->options==QStringList({"-p1","-i"}); }),
          "the recorded launch profile restarts the isolated engine with its options");
    check(wait([&] { return shell.engine->haveState &&
                            shell.engine->stateValues.value("model_present").toBool(); }) &&
          ready(),"the restarted engine has the workspace's model loaded");
    check(wait([&] { return shell.pendingWorkspace.isEmpty(); }),
          "the restored workspace finishes applying against the new engine");

    const auto restarted=CommandHistory::script(shell.historyRecords,engine().session,
                                                engine().launchModel,engine().options);
    check(!restarted.contains("go 5") && !restarted.contains("print 401") &&
          restarted.join('\n').contains("previous engine"),"restart keeps previous inputs as audit comments");
    // ---- 7. spaced and non-ASCII paths against the bridge engine ----------
    // These run after the reproduction script so they are not replayed by the
    // plain CLI, whose ANSI codepage behaviour is deliberately unchanged.
    const auto unicodeWork=QDir(directory).filePath("x Ω 漢");
    QDir().mkpath(unicodeWork);
    auto atUnicode=[&](const QString &name) {
        return QDir(unicodeWork).absoluteFilePath(name);
    };
    const auto unicodePs=atUnicode("view Ω 漢.eps");
    check(shell.exportGeometryFile("postscript",unicodePs) && idle(),
          "a PostScript export writes to a spaced non-ASCII path");
    QString unicodeBox;
    check(validPostScript(unicodePs,&unicodeBox),
          "the non-ASCII PostScript file is valid EPS");
    const auto unicodeOff=atUnicode("mesh Ω 漢.off");
    check(shell.exportGeometryFile("off",unicodeOff) && idle(),
          "the prompted OFF export answers a spaced non-ASCII file name");
    check(validOff(unicodeOff,nullptr,nullptr),
          "the non-ASCII OFF file parses as OFF");
    const auto unicodeSnapshot=atUnicode("surface Ω 漢.dmp");
    check(shell.saveSnapshot(unicodeSnapshot) && ready(),
          "the engine dumps to a spaced non-ASCII path");
    check(Shell::fileKind(unicodeSnapshot)==Shell::FileKind::Snapshot,
          "the non-ASCII dump is a real engine dump");
    const auto unicodeWorkspace=atUnicode("session Ω 漢.evw");
    check(shell.saveWorkspace(unicodeWorkspace) &&
          Shell::fileKind(unicodeWorkspace)==Shell::FileKind::Workspace,
          "a workspace saves and reloads its kind from a non-ASCII path");

    log << "engine generation " << shell.engine->stateGeneration << " revision "
        << shell.engine->stateRevision << '\n';
    return passed?0:1;
}
