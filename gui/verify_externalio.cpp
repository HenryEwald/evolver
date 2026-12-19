// 21ag: real controls, confirmation, independent engine, measured CRT status.
#include "actions.h"
#include "commandhistory.h"
#include "engine.h"
#include "shell.h"
#include <QApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QTextStream>
#include <QTimer>
#include <QUrl>
#include <QtTest/QTest>

int verifyExternalIO(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
        (QTest::qWait(150),e.ready && !e.busy()); };
    check(settle(active),"real engine ready");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(),
          "real Qt window exposed off desktop");
    Engine second(nullptr); second.options=active.options;
    second.launch(executable,QDir(active.workingDirectory()).filePath("fe/cube.fe"),active.workingDirectory());
    check(settle(second),"independent real engine ready for typed comparison");
    shell.filesDock->show(); shell.filesDock->raise(); QTest::qWait(100);
    for(const auto &id : QStringList{"session.system","session.shell","export.geomview_8",
            "export.geomview_9","export.geomview_A","export.geomview_B","export.geomview_C",
            "display.gv_binary"}) {
        const auto *spec=Actions::find(id);
        auto control=shell.filesDock->findChild<QPushButton *>("external_"+id);
        auto manual=shell.filesDock->findChild<QPushButton *>("externalManual_"+id);
        auto note=shell.filesDock->findChild<QLabel *>("externalNote_"+id);
        QUrl url(manual?manual->property("manualUrl").toString():QString());
        QFile page(url.toLocalFile());
        check(spec && control && note && url.isLocalFile() && page.open(QIODevice::ReadOnly) &&
              page.readAll().contains(("name=\""+url.fragment()+"\"").toUtf8()),id+": named control with reachable manual anchor");
        if(!spec || !control || !note) continue;
        if(id=="session.system") continue;
        const auto caps=active.stateValues.value("capabilities").toObject();
        check(caps.value(spec->capability).isBool() && !caps.value(spec->capability).toBool() &&
              !control->isEnabled() && note->text().contains(caps.value(spec->capability+"_reason").toString()) &&
              !caps.value(spec->capability+"_reason").toString().isEmpty(),id+": disabled with engine-published capability reason");
        const auto history=shell.historyRecords.size();
        check(!shell.runAction(id,Actions::defaults(*spec),"Gate") && shell.historyRecords.size()==history,
              id+": direct registry route refuses without dispatch");
    }
    auto control=shell.filesDock->findChild<QPushButton *>("external_session.system");
    check(control && control->isEnabled(),"system form reachable from Files control");
    if(!control) return 1;
    auto scroll=shell.filesDock->findChild<QScrollArea *>();
    if(scroll) scroll->ensureWidgetVisible(control);
    QTest::mouseClick(control,Qt::LeftButton); QTest::qWait(50);
    ActionForm *form=nullptr;
    for(auto child : shell.children())
        if(auto candidate=dynamic_cast<ActionForm *>(child)) form=candidate;
    check(form && form->isVisible(),"Files opens named command-line form");
    if(!form) return 1;
    QString invalid;
    check(Actions::preview(*Actions::find("session.system"),{{"command",""}},&invalid).isEmpty() &&
          Actions::preview(*Actions::find("session.system"),{{"command","echo one\necho two"}},&invalid).isEmpty(),
          "empty and multiline OS commands refused without altering their text");
    const auto originalCounts=active.stateValues.value("counts");
    const auto originalEnergy=active.stateValues.value("total_energy");
#ifdef Q_OS_WIN
    const QStringList lines={"cmd /c \"echo EXTERNAL-OK & exit /b 0\"",
        "cmd /c \"echo EXTERNAL-FAILED & echo EXTERNAL-STDERR 1>&2 & exit /b 7\""};
#else
    const QStringList lines={"sh -c 'echo EXTERNAL-OK; exit 0'",
        "sh -c 'echo EXTERNAL-FAILED; echo EXTERNAL-STDERR >&2; exit 7'"};
#endif
    // Answer the actual modal dialog using its real buttons. No production bypass.
    auto answer=[&](bool yes,const QString &line,const QString &command) {
        QTimer::singleShot(50,&shell,[&,yes,line,command] {
            auto dialog=shell.findChild<QMessageBox *>("externalCommandConfirmation");
            check(dialog && dialog->isVisible() && dialog->text().contains(line) &&
                  dialog->text().contains(command) && dialog->textFormat()==Qt::PlainText &&
                  dialog->defaultButton()==dialog->button(QMessageBox::No),
                  "confirmation shows exact OS line and Evolver command, default No");
            if(dialog) QTest::mouseClick(dialog->button(yes?QMessageBox::Yes:QMessageBox::No),Qt::LeftButton);
        });
    };
    form->setValue("command",lines[0]);
    auto command=Actions::preview(*Actions::find("session.system"),{{"command",lines[0]}},nullptr);
    const auto before=shell.historyRecords.size();
    answer(false,lines[0],command);
    QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
    check(shell.historyRecords.size()==before && !active.stateValues.contains("last_system_status") &&
          form->isVisible(),"No leaves form open and dispatches nothing");
    for(int i=0;i<lines.size();++i) {
        if(i) form=shell.openActionForm("session.system");
        form->setValue("command",lines[i]);
        command=Actions::preview(*Actions::find("session.system"),{{"command",lines[i]}},nullptr);
        const auto start=active.stdoutBytes.size(),errors=active.stderrBytes.size();
        const auto other=second.stdoutBytes.size(),otherErrors=second.stderrBytes.size();
        const auto commandId=shell.historyRecords.size();
        answer(true,lines[i],command);
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        check(settle(active) && second.submit(command) && settle(second),"confirmed form and typed system complete");
        const auto status=active.stateValues.value("last_system_status");
#ifdef Q_OS_WIN
        const int expected=i?7:0;
#else
        const int expected=i?7*256:0;
#endif
        check(status.isDouble() && status.toInt()==expected && status==second.stateValues.value("last_system_status"),
              "actual CRT return status matches typed command, including nonzero exit");
        // The desktop can save a private Undo checkpoint after system.
        // Account for its exact output separately from the typed command.
        auto expectedOutput=second.stdoutBytes.mid(other);
        const auto checkpoint=shell.historyRecords.value(commandId+1);
        const bool saved=checkpoint.kind==CommandHistory::Kind::SavedState;
        if(saved) {
            const auto path=checkpoint.command.section('"',1,1);
            check(checkpoint.outcome=="ok" && !path.isEmpty() &&
                  checkpoint.command=="dump "+Actions::quoteString(path),
                  "the following row is a completed History checkpoint");
            expectedOutput+="Dumping to "+path.toUtf8()+"."+(expectedOutput.endsWith("\r\n")?"\r\n":"\n");
        }
        check(active.stdoutBytes.mid(start)==expectedOutput &&
              active.stdoutBytes.mid(start).contains(i?"EXTERNAL-FAILED":"EXTERNAL-OK") &&
              active.stdoutBytes.mid(start).contains("External process status:"),
              "stdout and process status in transcript equal independent typed engine");
        check(active.stderrBytes.mid(errors)==second.stderrBytes.mid(otherErrors) &&
              (!i || active.stderrBytes.mid(errors).contains("EXTERNAL-STDERR")),
              "stderr transcript equals typed engine");
        check(shell.historyRecords.value(commandId).command==command &&
              shell.historyRecords.size()==commandId+1+int(saved),"History records exact confirmed command");
        check(active.stateValues.value("counts")==originalCounts &&
              active.stateValues.value("total_energy")==originalEnergy,
              "external command leaves numerical state unchanged");
    }
    // Measure the native build's start routes; B/9 are only stop/no-op routes.
    for(const auto &choice : QStringList{"8","A","C"}) {
        auto begin=second.stderrBytes.size();
        check(second.submit("'P'") && wait([&] { return second.promptFor().contains("Choice"); }) &&
              second.submit(choice) && settle(second) && second.stderrBytes.mid(begin).contains("2076"),
              "typed P "+choice+" confirms no-OOGL error 2076");
    }
    check(shell.dispatch("quit","Gate") && wait([&] { return active.stateName=="NO_MODEL"; }),
          "close model reaches NO_MODEL");
    check(active.stateValues.value("last_system_status").toInt()==7 &&
          active.stateValues.value("capabilities").toObject().value("external_shell").isBool() &&
          !control->isEnabled(),"process result and capabilities persist at NO_MODEL, controls disabled");
    check(shell.openModel(QDir(active.workingDirectory()).filePath("fe/cube.fe")) && settle(active),
          "reload leaves the session usable");
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile f(QDir(directory).filePath(name));
        if(f.open(QIODevice::WriteOnly)) f.write(bytes);
    };
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    shell.grab().save(QDir(directory).filePath("window.png"));
    second.stop(); wait([&] { return second.finished; });
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<" ("<<count<<" checks)\n";
    return passed?0:1;
}
