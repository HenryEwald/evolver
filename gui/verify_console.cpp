// D-221: console aids in the real window against the real engine.  Typed
// keys drive the production command line: a keyword ghost and Tab, history
// with Up and the history ghost, the spelling hint for an unknown command (which
// is still sent, so the engine's own error shows red in the transcript),
// help <topic> with its local manual note, a misspelt topic's suggestion, and
// help <question> answered by a local stand-in for the Gemini endpoint whose
// suggested command Tab inserts and Enter runs in the engine.  The user's
// saved console history is restored at the end.
#include "engine.h"
#include "commandhistory.h"
#include "appsettings.h"
#include "shell.h"
#include "verifyclipboard.h"
#include "theme.h"
#include "console/aihelp.h"
#include "console/consoleinput.h"
#include "console/transcriptview.h"
#include "ide/completionpopup.h"
#include "viewport.h"
#include "workspacechrome.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QListWidget>
#include <QDockWidget>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QLabel>
#include <QMenu>
#include <QScrollBar>
#include <QPlainTextEdit>
#include <QSettings>
#include <QStatusBar>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTextBlock>
#include <QTextLayout>
#include <QTextStream>
#include <QtTest/QTest>

namespace {

// One HTTP exchange at a time: records the request, answers with a canned body.
struct FakeEndpoint {
    QTcpServer server;
    QByteArray request, reply;
    int status=200;
    bool listen() {
        if(!server.listen(QHostAddress::LocalHost,0)) return false;
        QObject::connect(&server,&QTcpServer::newConnection,&server,[this] {
            auto socket=server.nextPendingConnection();
            auto buffer=std::make_shared<QByteArray>();
            QObject::connect(socket,&QTcpSocket::readyRead,socket,[this,socket,buffer] {
                *buffer+=socket->readAll();
                const int end=buffer->indexOf("\r\n\r\n");
                if(end<0) return;
                int length=0;
                for(const auto &line:buffer->left(end).split('\n'))
                    if(line.toLower().startsWith("content-length:")) length=line.mid(15).trimmed().toInt();
                if(buffer->size()<end+4+length) return;
                request=*buffer;
                const QByteArray head="HTTP/1.1 "+QByteArray::number(status)+(status==200?" OK":" Bad Request")+
                    "\r\nContent-Type: application/json\r\nContent-Length: "+QByteArray::number(reply.size())+
                    "\r\nConnection: close\r\n\r\n";
                socket->write(head+reply);
                socket->disconnectFromHost();
            });
            QObject::connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
        });
        return true;
    }
};

} // namespace

int verifyConsole(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition,int timeout=60000) {
        QElapsedTimer elapsed; elapsed.start();
        while(!condition() && elapsed.elapsed()<timeout) QTest::qWait(20);
        return condition();
    };
    auto idle=[&] { return engine.ready && !engine.busy() && engine.inputContext().isEmpty(); };
    auto settled=[&] {
        return wait([&] { return idle() && engine.haveState &&
            (!engine.stateValues.value("model_present").toBool() || engine.haveGeometry); }) &&
            wait([&] { QTest::qWait(150); return idle(); });
    };
    auto edges=[&] { return engine.stateValues.value("counts").toObject().value("edges").toString().toLongLong(); };
    auto input=shell.consoleInput;
    auto hint=shell.findChild<QLabel *>("consoleHint");
    auto transcript=[&] { return shell.transcript->toPlainText(); };
    auto type=[&](const QString &text) {
        input->setFocus(); input->clear(); QTest::keyClicks(input,text);
    };
    auto enter=[&] { QTest::keyClick(input,Qt::Key_Return); };

    check(wait([&] { return engine.ready && engine.haveState; }),"the real engine reaches a ready boundary");
    check(settled() && engine.stateValues.value("model_present").toBool(),"fe/cube.fe is loaded and idle");
    check(input && hint && input==shell.input,"the console line is the ConsoleInput with its hint label");
    if(!input || !hint) { log<<"RESULT FAIL "<<count<<" checks\n"; log.flush(); return 1; }
    auto settings=appSettings();
    const auto savedHistory=settings.value("console/history");
    input->setHistory({});
    shell.consoleDock->show(); shell.consoleDock->raise();
    shell.activateWindow();
    wait([&] { QTest::qWait(50); input->setFocus(); return input->hasFocus(); },5000);

    check(hint->isHidden() && !input->accessibleDescription().isEmpty(),"idle hint has no row and the input exposes Console tips");

    // ---- ghost completion -----------------------------------------------------
    type("equi");
    check(input->ghost()=="angulate","typing equi shows the gray ghost 'angulate'");
    check(hint->isVisible() && hint->text().contains("Tab"),"the hint says Tab accepts ("+hint->text()+")");
    input->grab().save(QDir(directory).filePath("ghost.png"));
    QTest::keyClick(input,Qt::Key_Tab);
    check(input->text()=="equiangulate" && input->hasFocus(),"Tab accepts the ghost and keeps focus");
    check(hint->text().startsWith("equiangulate - "),"the hint describes the command ("+hint->text()+")");
    input->clear();
    check(hint->isHidden(),"clearing the draft removes the contextual row");
    QTest::keyClick(input,Qt::Key_Tab);
    check(!input->hasFocus(),"Tab on an empty line still moves focus");

    type("print 1; repl");
    const auto historyBefore=shell.historyRecords.size();
    QTest::keyClick(input,Qt::Key_Space,Qt::ControlModifier);
    Ide::CompletionPopup *choices=nullptr;
    for(auto frame:shell.findChildren<QFrame *>("ideCompletion"))
        if(frame->isVisible()) choices=dynamic_cast<Ide::CompletionPopup *>(frame);
    check(choices && choices->isVisible() && !choices->items().isEmpty() &&
          choices->items().first().label=="replace_load","Ctrl+Space offers replace_load inside a command line");
    QTest::keyClick(input,Qt::Key_Tab);
    check(input->text()=="print 1; replace_load" && shell.historyRecords.size()==historyBefore &&
          input->issues().isEmpty(),"accepting a 2.70a command preserves the preceding statement and sends nothing");
    type("print 1; detXXXX; print 2");
    input->setCursorPosition(12);
    QTest::keyClick(input,Qt::Key_Space,Qt::ControlModifier);
    QTest::keyClick(input,Qt::Key_Return);
    check(input->text()=="print 1; detorus; print 2" && shell.historyRecords.size()==historyBefore,
          "Enter on a completion replaces the whole identifier and preserves the rest of the line");
    type("console_review_proc := { print 12345 }"); enter();
    check(settled() && input->vocabulary.known("console_review_proc"),
          "a procedure defined at the prompt enters the live vocabulary");
    type("console_review_");
    QTest::keyClick(input,Qt::Key_Space,Qt::ControlModifier);
    QTest::keyClick(input,Qt::Key_Return);
    check(input->text()=="console_review_proc" && input->issues().isEmpty(),
          "the list completes the live procedure without a spelling warning");
    // ---- history ----------------------------------------------------------------
    type("g 2"); enter();
    check(input->text().isEmpty() && settled(),"g 2 is sent and finishes");
    check(input->history().value(input->history().size()-1)=="g 2","g 2 is in the console history");
    type("g");
    check(input->ghost()==" 2","the history ghost completes g to g 2");
    input->clear();
    QTest::keyClick(input,Qt::Key_Up);
    check(input->text()=="g 2","Up recalls the last command");
    QTest::keyClick(input,Qt::Key_Down);
    check(input->text().isEmpty(),"Down returns to the empty draft");

    // ---- check of the typed line -----------------------------------------------
    type("refien edges");
    const auto issues=input->issues();
    check(issues.size()==1 && issues[0].severity==Console::Issue::Warning && issues[0].length==6,
          "an unrecognized command word gets a warning");
    check(hint->property("severity").toInt()==0 && hint->text().contains("did you mean refine"),
          "the warning suggests refine ("+hint->text()+")");
    input->grab().save(QDir(directory).filePath("lint.png"));
    type("print (1+2]");
    check(Console::hasError(input->issues()),"a mismatched bracket is flagged");
    type("this_is_not_a_command"); enter();
    check(settled() && wait([&] { return transcript().contains("ERROR"); },10000),
          "a flagged line is still sent and the engine reports its error");
    // The engine's error line carries the error colour in the transcript.
    bool red=false;
    for(auto block=shell.transcript->document()->begin();block.isValid();block=block.next())
        if(Console::classifyLine(block.text())==Console::LineKind::Error && block.layout())
            for(const auto &range:block.layout()->formats())
                red|=range.format.foreground().color()==Theme::tokens(Theme::current()).error;
    check(red,"the engine's ERROR line is highlighted in the error colour");

    // ---- transcript scrolling, selection and the camera echo ---------------------
    // Output follows the end only while the reader is there; a reader who
    // scrolled back or is selecting text keeps their place.
    auto *bar=shell.transcript->verticalScrollBar();
    for(int i=0;i<40 && bar->maximum()<5;++i) { type("print "+QString::number(9000+i)); enter(); settled(); }
    check(bar->maximum()>=5,"the transcript is long enough to scroll ("+QString::number(bar->maximum())+")");
    bar->setValue(0);
    type("print 424241+1"); enter();
    check(settled() && wait([&] { return transcript().contains("424242\n"); },10000) && bar->value()==0,
          "output does not move a reader who scrolled back (value "+QString::number(bar->value())+")");
    bar->setValue(bar->maximum());
    type("print 434342+1"); enter();
    check(settled() && wait([&] { return transcript().contains("434343\n"); },10000) &&
          bar->value()==bar->maximum(),"output keeps a reader at the end at the end");
    // S1: printed text shaped like an echo or a completion line is output of
    // the command that printed it; the card belongs to that command's group.
    if(auto *view=dynamic_cast<Console::TranscriptView *>(shell.transcript)) {
        const int before=view->cards().size();
        const QString fake="printf \"> fake head\\n[execution 99 completed: error at READY_MAIN]\\nafter\\n\"";
        type(fake); enter();
        check(settled() && wait([&] { return transcript().contains("after\n"); },10000),"marker-like output is printed");
        const auto card=view->lastCard();
        const int group=shell.historyRecords.isEmpty()?-2:shell.historyRecords.last().group;
        log<<"marker card: cards "<<before<<" -> "<<view->cards().size()<<", group "<<card.group<<" vs "<<group
           <<", finished "<<card.finished<<", outcome "<<card.outcome<<", lines "<<card.lines<<'\n';
        check(view->cards().size()==before+1 && card.group==group && card.head.text()=="> "+fake &&
                  card.finished && card.outcome=="ok" && card.lines>=3,
              "printed echo and completion lines neither open nor close a card");
    } else check(false,"the console transcript is a card view");
    {
        auto cursor=shell.transcript->textCursor();
        // An interior block: a selection that ends at the very end grows with
        // text inserted there, as every QTextCursor at an insertion point does.
        cursor.movePosition(QTextCursor::End);
        cursor.movePosition(QTextCursor::PreviousBlock,QTextCursor::MoveAnchor,8);
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::NextBlock,QTextCursor::KeepAnchor,5);
        cursor.movePosition(QTextCursor::EndOfBlock,QTextCursor::KeepAnchor);
        shell.transcript->setTextCursor(cursor);
        const auto selected=shell.transcript->textCursor().selectedText();
        type("print 444443+1"); enter();
        check(settled() && wait([&] { return transcript().contains("444444\n"); },10000) &&
              !selected.isEmpty() && shell.transcript->textCursor().selectedText()==selected,
              "output keeps the reader's transcript selection (\""+selected+"\" -> \""+
              shell.transcript->textCursor().selectedText()+"\")");
    }
    {
        const auto records=shell.historyRecords.size();
        const auto before=transcript();
        shell.viewport->orbit(30,10);
        check(shell.viewport->commitCamera() && settled(),"camera navigation settles");
        check(transcript()==before,"camera navigation adds nothing to the console");
        check(shell.historyRecords.size()==records,"camera navigation sends no command");
    }

    {
        // A control's note shown as it sends a command outlives that command.
        shell.statusBar()->showMessage("console review note");
        type("print 535350+1"); enter();
        check(settled() && wait([&] { return transcript().contains("535351\n"); },10000) &&
              shell.statusBar()->currentMessage()=="console review note",
              "a control's status note survives the command it sent finishing ("+shell.statusBar()->currentMessage()+")");
        shell.statusBar()->clearMessage();
    }

    {
        auto *chrome=shell.workspaceChrome;
        chrome->openDrawer(shell.consoleDock);
        type("print 556677");
        const auto draft=input->text();
        auto *bar=shell.transcript->verticalScrollBar();
        bar->setValue(0);
        const auto records=shell.historyRecords.size();
        QTest::mouseClick(chrome->selector("history"),Qt::LeftButton);
        QTest::qWait(100);
        const bool showedHistory=shell.historyDock->isVisible();
        QTest::mouseClick(chrome->selector("console"),Qt::LeftButton);
        QTest::qWait(100);
        check(showedHistory && input->isVisible() && input->text()==draft && bar->value()==0 &&
              shell.historyRecords.size()==records,
              "drawer selectors keep the Console draft, transcript scroll and history");
        input->clear();
    }

    // ---- History: scroll-back and the row menu ------------------------------------
    {
        shell.historyDock->show(); shell.historyDock->raise();
        auto *list=shell.historyList;
        auto *hbar=list->verticalScrollBar();
        QTest::qWait(100);
        for(int i=0;i<30 && hbar->maximum()<3;++i) { type("print "+QString::number(7000+i)); enter(); settled(); QTest::qWait(20); }
        check(hbar->maximum()>=3,"History is long enough to scroll ("+QString::number(hbar->maximum())+")");
        hbar->setValue(0);
        type("print 515150+1"); enter();
        check(settled() && hbar->value()==0,"a new History row does not move a reader who scrolled back");
        hbar->setValue(hbar->maximum());
        type("print 525250+1"); enter();
        check(settled() && hbar->value()==hbar->maximum(),"a new History row is followed at the end");
        int row=list->count()-1;
        while(row>0 && list->item(row)->data(Qt::UserRole).toString()!="print 525250+1") --row;
        check(list->item(row)->data(Qt::UserRole).toString()=="print 525250+1","located the Console command");
        if(shell.historyRecords.last().kind==CommandHistory::Kind::SavedState) {
            const auto before=shell.historyRecords.size();
            emit list->itemDoubleClicked(list->item(list->count()-1));
            check(shell.historyRecords.size()==before,"an internal checkpoint cannot be repeated");
        }
        list->clearSelection(); list->item(row)->setSelected(true);
        const auto command=list->item(row)->data(Qt::UserRole).toString();
        emit list->customContextMenuRequested(list->visualItemRect(list->item(row)).center());
        QMenu *menu=nullptr;
        for(auto *m:list->findChildren<QMenu *>("historyContextMenu")) if(m->isVisible()) menu=m;
        auto *copy=menu?menu->findChild<QAction *>("historyCopy"):nullptr;
        auto *again=menu?menu->findChild<QAction *>("historyRunAgain"):nullptr;
        check(copy && again && copy->isEnabled() && again->isEnabled(),"the History row menu offers Run again and Copy");
        const auto copied=copy?Verify::copiedText([&] { copy->trigger(); }):QString();
        check(copied==command,"Copy puts the exact command on the clipboard ("+command+")");
        const auto records=shell.historyRecords.size();
        if(again) again->trigger();
        if(menu) menu->close();
        check(settled() && shell.lastAppliedRow==records &&
              shell.historyRecords.value(records).command==command && shell.historyRecords.value(records).origin=="History",
              "Run again sends the same command from History");
        shell.consoleDock->raise();
    }

    // ---- help -------------------------------------------------------------------
    const auto before=engine.stdoutBytes.size();
    type("help refine"); enter();
    check(settled() && wait([&] { return transcript().contains("[help] Manual: doc/commands.htm#"); },10000),
          "help refine adds the local manual anchor after the engine's text");
    check(QString::fromUtf8(engine.stdoutBytes.mid(before)).contains("subdivid"),
          "the engine printed its own refine entry");
    type("help refin"); enter();
    check(wait([&] { return transcript().contains("[help] Did you mean: refine"); },5000),
          "a misspelt topic lists suggestions locally");
    check(input->suggestionLine()=="help refine","the best suggestion is offered on the empty line");
    QTest::keyClick(input,Qt::Key_Tab);
    check(input->text()=="help refine","Tab inserts the offered line");
    input->clear();
    type("help console"); enter();
    check(transcript().contains("[Console]   Tab or Right"),"help console prints the console tips");
    check(shell.findChild<QAction *>("consoleTipsAction") && shell.findChild<QAction *>("aiKeyAction"),
          "Help > Console tips and Help > AI help key exist");

    // ---- AI help through a local stand-in endpoint --------------------------------
    FakeEndpoint fake;
    check(fake.listen(),"a local stand-in endpoint listens");
    qputenv("EVOLVER_AI_ENDPOINT",QString("http://127.0.0.1:%1/v1beta/models/test:generateContent")
            .arg(fake.server.serverPort()).toUtf8());
    qputenv("GEMINI_API_KEY","verify-key");
    fake.reply=R"({"candidates":[{"content":{"parts":[{"text":"Split long edges with `refine edges where length > 0.3`, then evolve with `g 5`."}]},"finishReason":"STOP"}]})";
    const auto edgesBefore=edges();
    type("help how do I subdivide the long edges?"); enter();
    check(wait([&] { return transcript().contains("[end AI help]"); },15000),"the AI answer is printed and closed");
    const auto request=QString::fromUtf8(fake.request);
    { QFile saved(QDir(directory).filePath("ai-request.txt")); if(saved.open(QIODevice::WriteOnly)) saved.write(fake.request); }
    check(request.contains("x-goog-api-key: verify-key",Qt::CaseInsensitive) && !request.contains("key=verify-key"),
          "the key travels in a header, not the URL");
    check(request.contains("=== refine ===") && request.contains("total_energy") &&
          request.contains("how do I subdivide the long edges?") && request.contains("[Console]   Tab or Right"),
          "the request carries help entries, published state, the transcript tail and the question");
    check(input->suggestionLine()=="refine edges where length > 0.3","the answer's first command is offered");
    QTest::keyClick(input,Qt::Key_Tab); enter();
    const bool refined=settled() && wait([&] { return edges()>edgesBefore; },10000);
    check(refined,QString("Tab then Enter runs the suggested refine in the engine (edges %1 -> %2)").arg(edgesBefore).arg(edges()));
    fake.status=400;
    fake.reply=R"({"error":{"code":400,"message":"API key not valid."}})";
    type("help why is my energy increasing after refinement?"); enter();
    check(wait([&] { return transcript().contains("[AI help failed: API key not valid.]"); },15000),
          "a service error is reported in the console");
    qunsetenv("EVOLVER_AI_ENDPOINT"); qunsetenv("GEMINI_API_KEY");

    // Optional: the real service, with the user's own key, over TLS.  Off by
    // default so the regression matrix never depends on the network.
    if(qEnvironmentVariableIsSet("EVOLVER_VERIFY_LIVE_AI")) {
        if(AiHelp::apiKey().isEmpty()) log<<"SKIP live AI help: no key in GEMINI_API_KEY or the user settings\n";
        else {
            const int answers=transcript().count("[end AI help]");
            input->clear();
            type("help how do I run 10 iterations and then refine the surface?"); enter();
            const bool answered=wait([&] {
                const auto all=transcript();
                return all.count("[end AI help]")>answers ||
                       all.lastIndexOf("[AI help failed")>all.lastIndexOf("10 iterations"); },60000);
            if(transcript().lastIndexOf("[AI help failed")>transcript().lastIndexOf("10 iterations"))
                log<<"NOTE "<<transcript().mid(transcript().lastIndexOf("[AI help failed"))<<'\n';
            check(answered && transcript().count("[end AI help]")>answers,
                  "live: "+AiHelp::model()+" answers through TLS with the stored key");
            check(!input->suggestionLine().isEmpty(),"live: the answer offers a command ("+input->suggestionLine()+")");
        }
    } else log<<"SKIP live AI help: set EVOLVER_VERIFY_LIVE_AI=1 to ask the real service\n";
    const auto beforeSweep=engine.stateGeneration;
    check(shell.openModel(QFileInfo("fe/vanetank.fe").absoluteFilePath()) &&
          wait([&] { return engine.stateGeneration>beforeSweep && idle(); }),
          "loaded the vane tank with its predefined sweep");
    type("swee");
    QTest::keyClick(input,Qt::Key_Space,Qt::ControlModifier);
    bool offeredSweep=false;
    if(choices && choices->isVisible())
        for(const auto &item:choices->items()) offeredSweep|=item.label=="sweep";
    check(offeredSweep && input->vocabulary.known("sweep"),"Ctrl+Space offers the vane tank's sweep procedure");
    QTest::keyClick(input,Qt::Key_Escape);
    type("sweep(0.8,0.6,0.1)");
    check(input->issues().isEmpty(),"a call to the loaded file's sweep has no spelling warning");
    const auto tankGeneration=engine.stateGeneration;
    check(shell.openModel(QFileInfo("fe/cube.fe").absoluteFilePath()) &&
          wait([&] { return engine.stateGeneration>tankGeneration && idle(); }) &&
          !input->vocabulary.userNames().contains("sweep") && input->vocabulary.known("gogo"),
          "reloading cube replaces the vane tank's names with the cube commands");
    shell.consoleDock->grab().save(QDir(directory).filePath("console.png"));
    QFile out(QDir(directory).filePath("transcript.txt"));
    if(out.open(QIODevice::WriteOnly|QIODevice::Text)) out.write(transcript().toUtf8());

    // ---- transcript context menu ------------------------------------------------
    {
        const auto records=shell.historyRecords.size();
        emit shell.transcript->customContextMenuRequested(QPoint(10,10));
        QAction *clear=nullptr, *end=nullptr; QMenu *menu=nullptr;
        for(auto *m:shell.transcript->findChildren<QMenu *>()) {
            if(auto *a=m->findChild<QAction *>("consoleClear")) { clear=a; menu=m; }
            if(auto *a=m->findChild<QAction *>("consoleScrollEnd")) end=a;
        }
        check(clear && end && clear->isEnabled(),"the transcript menu offers Scroll to end and Clear console");
        if(clear) clear->trigger();
        if(menu) menu->close();
        check(shell.transcript->document()->isEmpty() && shell.historyRecords.size()==records,
              "Clear console empties the view and sends nothing");
    }

    if(savedHistory.isValid()) settings.setValue("console/history",savedHistory);
    else settings.remove("console/history");
    log<<"RESULT "<<(passed?"PASS ":"FAIL ")<<count<<" checks\n";
    log.flush();
    return passed?0:1;
}
