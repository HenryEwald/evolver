#include "automation.h"
#include "engine.h"
#include "mcp/discovery.h"
#include "shell.h"
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLocalSocket>
#include <QSettings>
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
        const auto report=rpc(3,"tools/call",{{"name","issue_record"},{"arguments",QJsonObject{
            {"target","test-mode fixture"},{"kind","layout"},{"observed","Fixture observation"},
            {"repro_steps",QJsonArray{"Open the test profile.","Run the verification fixture."}}}}});
        const auto ledger=report.value("structuredContent").toObject().value("path").toString();
        check(!report.isEmpty() && !report.value("isError").toBool() &&
              ledger.startsWith(profile.filePath("ledger/")) && QFileInfo(ledger).fileName()!="fix-ledger.md" &&
              QFileInfo(ledger).isFile(),"attached test calls write to a per-session ledger");
    }
    QSettings native(QSettings::NativeFormat,QSettings::UserScope,"SurfaceEvolver","evolver-gui");
    QVariantMap after;
    for (const auto &key : native.allKeys()) after.insert(key,native.value(key));
    check(after==nativeBefore,"native registry settings are unchanged");
    log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return passed ? 0 : 1;
}
