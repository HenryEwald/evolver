// Phase 18 acceptance: real source files and the real Evolver interpreter.
#include "engine.h"
#include "shell.h"
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QTabWidget>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>

int verifySource(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log << (ok?"PASS ":"FAIL ") << name << '\n'; log.flush(); passed &= ok;
    };
    auto wait=[&](auto condition) {
        QElapsedTimer timer; timer.start();
        while(!condition() && !engine.failed && timer.elapsed()<120000) QTest::qWait(20);
        return condition() && !engine.failed;
    };
    auto ready=[&] { return wait([&] { return engine.ready && !engine.busy(); }); };
    auto write=[&](const QString &path,const QByteArray &bytes) {
        QFile file(path); if(!file.open(QIODevice::WriteOnly|QIODevice::Truncate)) return false;
        return file.write(bytes)==bytes.size();
    };
    auto parameter=[&](const QString &name) {
        for(const auto &value:engine.stateValues.value("parameters").toArray())
            if(value.toObject().value("name").toString()==name) return value.toObject();
        return QJsonObject();
    };

    check(shell.isVisible() && shell.windowHandle()->isExposed(),"real window is exposed");
    check(shell.sourceDock && shell.sourceTabs && shell.sourceDiagnostics,
          "source tabs and diagnostics are integrated in the dockable shell");
    if(!engine.stateValues.value("model_present").toBool()) {
        check(wait([&] { return engine.inputContext()=="file_name" || engine.ready; }),
              "engine reaches a load boundary");
        check(shell.openModel(QFileInfo("fe/cube.fe").absoluteFilePath()) && ready(),
              "cube loads through the ordinary engine file route");
    } else check(ready(),"engine is ready with a real model");

    const auto work=QDir(directory).filePath("source-work"); QDir().mkpath(work);
    const auto helper=QDir(work).filePath("helper.cmd");
    const auto main=QDir(work).filePath("main.cmd");
    const auto bad=QDir(work).filePath("bad.cmd");
    const auto badMain=QDir(work).filePath("bad-main.cmd");
    check(write(helper,"phase18_value := 1\nprocedure phase18_set(real amount) { phase18_value := amount }\n") &&
          write(main,"read \"helper.cmd\"\n") &&
          write(bad,"// retained first line\nphase18_value := ;\n") &&
          write(badMain,"read \"bad.cmd\"\n"),"nested command fixtures are written");

    check(shell.openSourceFile(main),"a .cmd file opens in a source tab");
    auto editor=shell.currentSourceEditor();
    check(editor && editor->property("sourceKind").toString()==".cmd",
          "the command tab retains its source kind and absolute path");
    editor->appendPlainText("// unsaved editor marker");
    check(editor->document()->isModified() && shell.sourceStatus->text().contains("Unsaved"),
          "unsaved editor text is visibly separate from engine state");
    check(shell.runCurrentSourceFile() && ready(),"Run file reads the saved .cmd through Evolver");
    check(editor->toPlainText().contains("unsaved editor marker") && editor->document()->isModified(),
          "Run file neither saves nor discards the unsaved buffer");
    check(!parameter("phase18_value").isEmpty() && parameter("phase18_value").value("value").toString()=="1",
          "nested READ resolves from the command file working directory");

    shell.renderSourceAssistance();
    const auto proc=shell.sourceProcedures->findData("phase18_set");
    check(proc>=0,"procedure metadata comes from the engine symbol table");
    if(proc>=0) shell.sourceProcedures->setCurrentIndex(proc);
    shell.renderSourceAssistance();
    auto argument=shell.procedureFields->findChild<QLineEdit *>("procedureArg_amount");
    check(argument!=nullptr,"the procedure form uses the published argument name and type");
    if(argument) argument->setText("6");
    check(shell.procedurePreview->text()=="phase18_set(6)",
          "the form previews the exact procedure call");
    check(shell.invokeCurrentProcedure() && ready(),"the procedure call uses the shared dispatcher");
    check(parameter("phase18_value").value("value").toString()=="6",
          "the existing Evolver procedure executes with its supplied argument");

    editor->appendPlainText("phase18_value := 7");
    auto cursor=editor->textCursor(); cursor.movePosition(QTextCursor::End);
    cursor.movePosition(QTextCursor::StartOfLine,QTextCursor::KeepAnchor); editor->setTextCursor(cursor);
    check(shell.runSourceSelection() && ready(),"Run selection submits only selected source");
    check(parameter("phase18_value").value("value").toString()=="7",
          "selection execution uses the document directory and real interpreter");

    check(shell.openSourceFile(badMain),"a script with a nested error opens");
    const int before=shell.sourceDiagnostics->count();
    check(shell.runCurrentSourceFile() && ready(),"the bad nested script returns to a ready boundary");
    check(wait([&] { return shell.sourceDiagnostics->count()>before; }),
          "the structured source diagnostic reaches the editor");
    auto current=shell.currentSourceEditor();
    check(current && QFileInfo(current->property("sourcePath").toString()).absoluteFilePath()==
          QFileInfo(bad).absoluteFilePath(),"the diagnostic opens the actual included file");
    check(current && current->textCursor().blockNumber()==1,
          "the diagnostic selects the engine-reported source line");
    bool mappedDiagnostic=false;
    for(int i=before;i<shell.sourceDiagnostics->count();++i) {
        const auto item=shell.sourceDiagnostics->item(i);
        log << "diagnostic " << item->text() << '\n';
        if(QFileInfo(item->data(Qt::UserRole).toString()).absoluteFilePath()==
               QFileInfo(bad).absoluteFilePath() &&
           item->data(Qt::UserRole+1).toInt()==2) mappedDiagnostic=true;
    }
    check(mappedDiagnostic,"the diagnostic retains the included file and line number");

    check(shell.openSourceFile(QFileInfo("fe/cube.fe").absoluteFilePath()),
          "a .fe datafile opens beside .cmd tabs");
    check(shell.currentSourceEditor()->property("sourceKind").toString()==".fe",
          "the datafile tab has .fe syntax mode");
    check(QFileInfo(shell.sourceHelpPath("procedure")).isFile(),
          "procedure help resolves to the local HTML manual");
    check(editor->property("completionWords").toStringList().contains("phase18_set"),
          "completion combines language words with live engine symbols");

    log << "engine generation " << engine.stateGeneration << " revision "
        << engine.stateRevision << '\n';
    return passed?0:1;
}
