#include "automation.h"
#include "commandhistory.h"
#include "engine.h"
#include "mcp/discovery.h"
#include "mcp/toolregistry.h"
#include "shell.h"
#include "tutorial/player.h"
#include "ide/documentstate.h"
#include "ide/editorworkspace.h"
#include "modelhistory.h"
#include "ide/feeditor.h"
#include "ide/fesearch.h"
#include "research/project.h"
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLocalSocket>
#include <QSettings>
#include <QStatusBar>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>

int verifyTestMode(Shell &shell, const QString &directory, const QVariantMap &nativeBefore)
{
    QFile checks(QDir(directory).filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true;
    auto check=[&](bool condition,const QString &description) {
        log << (condition ? "PASS " : "FAIL ") << description << '\n';
        log.flush();
        passed &= condition;
    };
    auto wait=[](auto condition) {
        QElapsedTimer timer;
        timer.start();
        while (!condition() && timer.elapsed()<4000) QTest::qWait(10);
        return condition();
    };
    const QDir profile(shell.property("testProfile").toString());
    check(shell.windowHandle() && shell.windowHandle()->isExposed() && shell.viewport->isValid(),
          "native window and OpenGL viewport exposed");
    const auto *banner=shell.findChild<QLabel *>("testModeBanner");
    check(shell.windowTitle().endsWith(" [TEST MODE]") && banner && banner->isVisible(),
          "test mode is visible in the title and status bar");
    check(wait([&] { return shell.automation && shell.automation->listening() && shell.engine->ready; }),
          "private automation listener and real engine ready");
    QSettings settings(profile.filePath("settings.ini"),QSettings::IniFormat);
    const auto preferences=readAutomationPreferences(settings);
    check(preferences.allowAttach && preferences.assistConsent=="edit" &&
          !preferences.askSolve && !preferences.askOverwrite &&
          preferences.projectFolders==QStringList{profile.filePath("workspace")} &&
          preferences.fixLedger==profile.filePath("ledger/fix-ledger.md"), "settings.ini holds the isolated automation profile");
    check(shell.tutorial && shell.tutorial->practiceRoot==profile.filePath("tutorials"),
          "tutorials keep their practice copies, library and offers in the profile");
    const auto discovery=Mcp::discoverAgents(shell.property("automationDiscoveryDirectory").toString());
    check(discovery.size()==1 && discovery.first().pid==QCoreApplication::applicationPid(),
          "test GUI advertises only in the profile's discovery directory");
    if (discovery.size()==1) {
        QLocalSocket socket;
        socket.connectToServer(discovery.first().pipe);
        auto send=[&](const QJsonObject &request) {
            socket.write(QJsonDocument(request).toJson(QJsonDocument::Compact)+'\n');
            QJsonObject result;
            wait([&] {
                while (socket.canReadLine()) {
                    const auto message=QJsonDocument::fromJson(socket.readLine()).object();
                    if (message.contains("accepted") || (message.contains("id") && message["id"]==request["id"])) {
                        result=message; return true;
                    }
                }
                return false;
            });
            return result;
        };
        check(wait([&] { return socket.state()==QLocalSocket::ConnectedState; }), "connected to test automation socket");
        check(send({{"evolver_attach",1},{"token",discovery.first().token},{"client","test-mode verification"}})
              .value("accepted").toBool(),"attach succeeds without a consent dialog");
        auto rpc=[&](int id,const QString &method,const QJsonObject &params) {
            return send({{"jsonrpc","2.0"},{"id",id},{"method",method},{"params",params}}).value("result").toObject();
        };
        check(rpc(1,"initialize",{{"protocolVersion","2025-11-25"},{"capabilities",QJsonObject{}},
                                  {"clientInfo",QJsonObject{{"name","test-mode route"},{"version","1"}}}})
              .value("instructions").toString().contains("evolver://guide/testing"), "initialize names the testing guide");
        const auto result=rpc(2,"tools/call",{{"name","ui_act"},{"arguments",QJsonObject{
            {"target","editor"},{"action","go_to_workspace"}}}});
        check(!result.isEmpty() && !result.value("isError").toBool() &&
              shell.workspace()==Shell::Workspace::Editor && !QApplication::activeModalWidget(),
              "ui_act changes workspace without a consent prompt");
        // Sweep finding 1: Editor Save rewrote a datafile outside the profile.
        const QString outside=QDir(directory).filePath("outside/cube.fe");
        QDir().mkpath(QFileInfo(outside).absolutePath());
        QFile::remove(outside);
        QFile::copy(QDir(QCoreApplication::applicationDirPath()).filePath("../fe/cube.fe"),outside);
        if (!QFileInfo(outside).isFile()) {
            QFile fallback(outside);
            if (fallback.open(QIODevice::WriteOnly)) fallback.write("vertices\n1 0 0 0\n");
        }
        QFile original(outside);
        const QByteArray before=original.open(QIODevice::ReadOnly) ? original.readAll() : QByteArray();
        original.close();
        auto *ws=shell.editorWorkspace;
        QString why;
        const bool opened=ws && ws->openChosenFile(outside,&why);
        if (opened && ws->currentEditor()) {
            ws->currentEditor()->setText("// changed by the route\n"+QString::fromUtf8(before));
            ws->currentEditor()->setModified(true);
            ws->formatDocument(ws->currentIndex(),false,&why);
            ws->currentEditor()->setModified(true);
            // As the ribbon's Save does: the refusal goes to the status bar.
            if (!ws->save(ws->currentIndex(),&why) && ws->statusMessage) ws->statusMessage(why);
        }
        QFile reread(outside);
        const QByteArray after=reread.open(QIODevice::ReadOnly) ? reread.readAll() : QByteArray();
        const QString shown=shell.statusBar()->currentMessage();
        log << "outside save message: " << shown << '\n';
        check(opened && !before.isEmpty() && after==before && shown.contains("Test mode writes only inside the test profile"),
              "Editor Save of a file outside the profile is refused visibly and leaves the file unchanged");
        log << "profile " << profile.absolutePath() << " external SHA256 before "
            << QCryptographicHash::hash(before,QCryptographicHash::Sha256).toHex() << " after "
            << QCryptographicHash::hash(after,QCryptographicHash::Sha256).toHex() << '\n';
        if (opened && ws->currentEditor()) {
            const QString refused=QDir(directory).filePath("outside/new.fe");
            check(!ws->saveAs(ws->currentIndex(),refused,&why) && !QFileInfo::exists(refused) &&
                  !ws->saveAll(&why),"Save As and Save All refuse external destinations");
            const auto allowed=profile.filePath("workspace/inside.fe");
            check(ws->saveAs(ws->currentIndex(),allowed,&why) && QFileInfo(allowed).size()>before.size() &&
                  ws->save(ws->currentIndex(),&why),"Save As and Save allow new and existing profile files");
            ws->currentEditor()->setModified(false);
        }
        if(ws && opened && !before.isEmpty()) {
            const QString replacement="X";
            const QString beforeText=Ide::DocumentState::fromBytes(before,outside).text();
            const auto matches=Ide::searchText(beforeText,false,beforeText.left(1),{},&replacement);
            const auto ask=ws->askYesNo;
            ws->askYesNo=[](const QString &){ return true; };
            QString refusalShown;
            const auto status=ws->statusMessage;
            ws->statusMessage=[&](const QString &m) { refusalShown=m; if(status) status(m); };
            const int changed=ws->replaceInProject({{outside,matches,Ide::textDigest(beforeText)}});
            ws->statusMessage=status;
            log << "outside replace message: " << refusalShown << '\n';
            ws->askYesNo=ask;
            reread.close();
            check(!matches.isEmpty() && !changed && refusalShown.contains("Test mode writes only inside the test profile") &&
                  reread.open(QIODevice::ReadOnly) && reread.readAll()==before,
                  "project replacement cannot commit a closed external file");
        }
        const QDir external(QFileInfo(outside).absolutePath());
        const auto submissions=shell.historyRecords.size();
        const auto root=shell.checkpointRoot;
        shell.checkpointRoot=external.path();
        const bool refusedCheckpoint=!shell.beginCheckpoint("Outside",false,&why);
        const bool refusedCleanup=!shell.deleteCheckpoint(outside,&why);
        shell.checkpointRoot=root;
        check(refusedCheckpoint && refusedCleanup && QFileInfo(outside).isFile(),
              "external checkpoint creation and cleanup refused");
        check(!shell.saveSnapshot(external.filePath("snapshot.fe")) &&
              !shell.exportGeometryFile("postscript",external.filePath("export.ps")) &&
              shell.historyRecords.size()==submissions,"external snapshot and export refused before dispatch");
        check(!shell.saveDesign(external.filePath("design.evfd"),&why) &&
              !shell.saveDesign(external.filePath("generated.fe"),&why) &&
              !shell.saveWorkspace(external.filePath("session.json")) &&
              !shell.saveViewportImage(external.filePath("view.png")),"external Design, generation, workspace and image refused");
        Research::Project research;
        research.directory=external.path();
        check(!Research::saveProject(research,&why) && why.contains("test profile") &&
              external.entryList(QDir::Files)==QStringList{"cube.fe"},"research writes refused and no external files created");
        check(shell.saveWorkspace(profile.filePath("workspace/session.json")),"workspace save succeeds inside profile");
        const auto report=rpc(3,"tools/call",{{"name","issue_record"},{"arguments",QJsonObject{
            {"target","test-mode fixture"},{"kind","layout"},{"observed","Fixture observation"},
            {"repro_steps",QJsonArray{"Open the test profile.","Run the verification fixture."}}}}});
        const auto ledger=Mcp::callResultData(report).value("path").toString();
        check(!report.isEmpty() && !report.value("isError").toBool() &&
              ledger.startsWith(profile.filePath("ledger/")) && QFileInfo(ledger).fileName()!="fix-ledger.md" &&
              QFileInfo(ledger).isFile(),"attached test calls write to a per-session ledger");
    }
    // FIX-073: History saves and sweeps only inside the profile.
    check(shell.modelHistory && QDir::cleanPath(shell.modelHistory->storeRoot())==
          QDir::cleanPath(profile.filePath("history-states")),"History store is the profile's history-states folder");
    QSettings native(QSettings::NativeFormat,QSettings::UserScope,"SurfaceEvolver","evolver-gui");
    QVariantMap after;
    for (const auto &key : native.allKeys()) after.insert(key,native.value(key));
    check(after==nativeBefore,"native registry settings are unchanged");
    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}
