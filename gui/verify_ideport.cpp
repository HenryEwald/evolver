// D-238 Task 34: steps shared by the ide-port-* routes (verify_ideport.h).
#include "verify_workspacecommon.h"
#include "verify_ideport.h"
#include "engine.h"
#include "modelhistory.h"
#include "shell.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"

#include <QComboBox>
#include <QElapsedTimer>
#include <QFile>
#include <QRegularExpression>
#include <QPlainTextEdit>
#include <QtTest/QTest>

namespace IdePort {

Ide::EditorWorkspace *enter(Shell &shell)
{
    if(auto mode=WorkspaceEvidence::selector(shell)) mode->setCurrentIndex(1);
    QTest::qWait(50);
    if(!shell.editorWorkspace) return nullptr;
    // A route answers the Editor's own questions (save before a run).
    shell.editorWorkspace->askYesNo=[](const QString &) { return true; };
    return shell.editorWorkspace;
}

void leave(Shell &shell)
{
    if(auto mode=WorkspaceEvidence::selector(shell)) mode->setCurrentIndex(0);
    QTest::qWait(50);
}

bool idle(Shell &shell,int ms)
{
    // Idle for 100 ms, also after the state dump that History sends behind a command (as Verify::settled).
    QElapsedTimer t,quiet; t.start();
    QTest::qWait(50);
    for(;;) {
        const bool ready=shell.engine && shell.engine->ready && !shell.engine->busy() &&
            !(shell.modelHistory && shell.modelHistory->settling());
        if(!ready) quiet.invalidate();
        else if(!quiet.isValid()) quiet.start();
        else if(quiet.elapsed()>=100) return true;
        if(t.elapsed()>=ms+100) return false;
        QTest::qWait(20);
    }
}

int open(Shell &shell,const QString &path,QString *why)
{
    auto *ws=enter(shell);
    if(!ws) { if(why) *why="no Editor workspace"; return -1; }
    int index=ws->indexOfPath(path);
    if(index<0 && !ws->openFile(path,why)) return -1;
    index=ws->indexOfPath(path);
    ws->setCurrent(index);
    return index;
}

bool apply(Shell &shell,const QString &path,int ms,QString *why)
{
    const int index=open(shell,path,why);
    if(index<0) return false;
    auto *ws=shell.editorWorkspace;
    if(!ws->applyDocument(index,why)) return false;
    QElapsedTimer t; t.start();
    while(!ws->inSync(index) && t.elapsed()<ms) QTest::qWait(20);
    if(!ws->inSync(index)) { if(why) *why="the document did not reach sync"; return false; }
    return idle(shell,ms);
}

namespace {
// The transcript text a command added; the transcript only grows while a
// route runs (no block limit is reached by these routes).
struct Printed {
    Shell &shell; int from;
    explicit Printed(Shell &s) : shell(s), from(s.transcript?int(s.transcript->toPlainText().size()):0) {}
    QString text() const { return shell.transcript?shell.transcript->toPlainText().mid(from):QString(); }
};
}

bool runScript(Shell &shell,const QString &path,int ms,QString *printed,QString *why)
{
    const int index=open(shell,path,why);
    if(index<0) return false;
    if(!idle(shell,ms)) { if(why) *why="the session is busy"; return false; }
    const Printed out(shell);
    if(!shell.editorWorkspace->runScript(index,why)) return false;
    const bool done=idle(shell,ms);
    if(printed) *printed=out.text();
    if(!done && why) *why="the script did not finish";
    return done;
}

QByteArray bytes(Shell &shell,int index)
{
    auto *ws=shell.editorWorkspace;
    Ide::FeEditor *editor=ws?ws->editorAt(index):nullptr;
    return editor?ws->stateAt(index)->toBytes(editor->text()):QByteArray();
}

bool patch(Shell &shell,int index,const QString &from,const QString &to)
{
    auto *ws=shell.editorWorkspace;
    Ide::FeEditor *editor=ws?ws->editorAt(index):nullptr;
    if(!editor) return false;
    const QString text=editor->text();
    const qsizetype at=text.indexOf(from);
    return at>=0 && text.indexOf(from,at+1)<0 && editor->applyTextEdits({Ide::TextEdit{at,at+from.size(),to}});
}

QString typeBack(Shell &shell,const QString &original,const QString &pattern,const QString &path,QString *why)
{
    const QRegularExpression expression(pattern);
    QString without=original; without.replace(expression,QString());
    { QFile file(path); if(!file.open(QIODevice::WriteOnly|QIODevice::Truncate) || file.write(without.toUtf8())<0) return {}; }
    const int index=open(shell,path,why);
    auto *ws=shell.editorWorkspace;
    Ide::FeEditor *editor=ws?ws->editorAt(index):nullptr;
    if(!editor || editor->text()!=without) { if(why && editor) *why="the copy did not open as written"; return {}; }
    QVector<Ide::TextEdit> edits; qsizetype removed=0;
    for(auto it=expression.globalMatch(original);it.hasNext();) {
        const auto m=it.next();
        edits.append({m.capturedStart()-removed,m.capturedStart()-removed,m.captured()});
        removed+=m.capturedLength();
    }
    if(!editor->applyTextEdits(edits) || !ws->save(index,why)) return {};
    QFile file(path);
    return file.open(QIODevice::ReadOnly)?QString::fromUtf8(file.readAll()).replace("\r\n","\n"):QString();
}

bool runText(Shell &shell,const QString &text,int ms,QString *printed,QString *why)
{
    auto *ws=enter(shell);
    if(!ws) { if(why) *why="no Editor workspace"; return false; }
    ws->newDocument(text,true,QStringLiteral("port.cmd"));
    const int index=ws->currentIndex();
    Ide::FeEditor *editor=ws->currentEditor();
    editor->selectAll();
    if(!idle(shell,ms)) { if(why) *why="the session is busy"; return false; }
    const Printed out(shell);
    if(!ws->runSelection(index,why)) return false;
    const bool done=idle(shell,ms);
    if(printed) *printed=out.text();
    if(!done && why) *why="the selection did not finish";
    return done;
}

}
