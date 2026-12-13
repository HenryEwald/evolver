// D-258 Task 19: route --verify-editor-assist (plan section 4.5).
//
// On a real window with the real engine:
//   1. Explain selection and Explain line post a chat message with the text
//      and the editor range as context, and show the Chat tab.
//   2. Find where NAME is used posts the symbol with the uses the Editor's
//      index found.
//   3. An engine error in the Console offers Explain error N on the real
//      transcript menu; the message carries the number, the kb_error call
//      sites in src/ and the manual section. parseEngineError reads the
//      "FILE Line N:" header and the "file F at line N" trailer.
//   4. Keyword hover: every datafile and command keyword of the src/lexyy.c
//      tables that has a manual topic shows its excerpt; a real hover card
//      opens over a keyword in the document.
//   5. editor_propose: an inline diff with Accept and Reject changes no text
//      until Accept; Accept is one undo step and runs Check; Reject, a stale
//      range and a newer proposal are handled.
#include "shell.h"
#include <QTimer>
#include "engine.h"
#include "assist/assisthostimpl.h"
#include "assist/chatqueue.h"
#include "assist/editorassist.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/fehover.h"
#include "ide/feindex.h"
#include "ide/hovercard.h"
#include "ide/manualindex.h"
#include "mcp/assisthost.h"
#include "mcp/tools_assist.h"
#include "verifycapture.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QLabel>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>

int verifyEditorAssist(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    int number = 0;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << ++number << ". " << name << '\n';
        log.flush();
        passed &= ok;
    };
    auto note = [&](const QString &text) {
        log << "     " << text << '\n';
        log.flush();
    };
    auto wait = [&](auto condition, int limit = 30000) {
        QElapsedTimer t;
        t.start();
        while (!condition() && t.elapsed() < limit) QTest::qWait(20);
        return condition();
    };
    auto finish = [&] {
        log << (passed ? "RESULT PASS\n" : "RESULT FAIL\n");
        log.flush();
        return passed ? 0 : 1;
    };
    using SB = QsciScintillaBase;

    check(wait([&] { return engine.ready && !engine.busy() && engine.haveState; }), "real engine ready with the start model");
    shell.resize(1600, 960);
    QTest::qWait(400);
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(), "real Qt window exposed");
    shell.buildEditorWorkspace();
    auto *chat = shell.chat;
    auto *ws = shell.editorWorkspace;
    check(chat && ws && Ide::FeEditor::contextMenuHook,
          QString("Shell has the chat (%1), the Editor (%2) and the editor menu hook (%3)")
              .arg(chat != nullptr).arg(ws != nullptr).arg(bool(Ide::FeEditor::contextMenuHook)));
    if (!chat || !ws) return finish();
    auto lastMessage = [&] { return chat->messages().isEmpty() ? Assist::ChatMessage() : chat->messages().last(); };
    auto chatShown = [&] {
        auto *tabs = shell.findChild<QTabWidget *>("agentTabs");
        return tabs && tabs->currentWidget() && tabs->currentWidget()->objectName() == "agentChat";
    };
    auto menuAction = [](QMenu &menu, const QString &name) -> QAction * {
        for (auto *a : menu.actions())
            if (a->objectName() == name) return a;
        return nullptr;
    };

    // 1. Explain selection on a copy of fe/mound.fe.
    const QString copy = out.filePath("mound.fe");
    QFile::remove(copy);
    QFile::copy(QDir::current().filePath("fe/mound.fe"), copy);
    QFile::setPermissions(copy, QFile::ReadOwner | QFile::WriteOwner);
    QString why;
    check(ws->openFile(copy, &why), "the Editor opens a copy of fe/mound.fe " + why);
    if (!ws->currentEditor()) return finish();
    shell.selectWorkspace(Shell::Workspace::Editor);
    QTest::qWait(400);
    auto *e = ws->currentEditor();
    const int index = ws->currentIndex();
    auto pointOf = [&](int line, int column) {
        const long pos = e->positionFromLineIndex(line, column);
        return QPoint(int(e->SendScintilla(SB::SCI_POINTXFROMPOSITION, 0UL, pos)) + 2,
                      int(e->SendScintilla(SB::SCI_POINTYFROMPOSITION, 0UL, pos)) + 4);
    };
    e->setSelection(10, 0, 13, int(e->text(13).trimmed().size()));
    const QString selected = e->selectedText();
    {
        QMenu menu;
        Assist::addEditorMenuItems(shell, e, &menu, pointOf(11, 2));
        auto *explain = menuAction(menu, "editorExplainSelection");
        check(explain && explain->text() == "Explain selection", "the editor menu offers Explain selection over a selection");
        const int before = chat->messages().size();
        if (explain) explain->trigger();
        const auto m = lastMessage();
        check(chat->messages().size() == before + 1 && m.author == "user" && m.text.startsWith("Explain lines 11-14 of mound.fe")
                  && m.text.contains(selected.trimmed()) && m.context.editorFile == copy && m.context.editorFrom == 11
                  && m.context.editorTo == 14,
              "Explain selection posts the selected lines 11-14 with the editor file and range as context");
        check(wait([&] { return chatShown(); }, 3000), "the Chat tab is shown");
    }
    e->setCursorPosition(6, 0);
    {
        QMenu menu;
        Assist::addEditorMenuItems(shell, e, &menu, pointOf(6, 3));
        auto *explain = menuAction(menu, "editorExplainSelection");
        check(explain && explain->text() == "Explain line 7", "without a selection the item is Explain line 7");
        if (explain) explain->trigger();
        const auto m = lastMessage();
        check(m.text.startsWith("Explain line 7 of mound.fe") && m.text.contains("gravity_constant 0")
                  && m.context.editorFrom == 7 && m.context.editorTo == 7,
              "Explain line posts that line with its range");
    }

    // 2. Find where used: the parameter angle (line 5), used by WALLT.
    ws->reindexNow(index);
    check(wait([&] { return ws->indexAt(index) != nullptr; }, 10000), "the Editor's index is ready");
    const Ide::FeIndex *ix = ws->indexAt(index);
    const int angle = ix ? ix->findSymbol(Ide::SymbolKind::Parameter, "angle") : -1;
    check(angle >= 0, "the index has the parameter angle");
    if (ix && angle >= 0) {
        const auto &sel = ix->symbols[angle].selection;
        const int uses = int(ix->referencesTo(angle).size());
        QMenu menu;
        Assist::addEditorMenuItems(shell, e, &menu, pointOf(sel.line, sel.column + 1));
        auto *used = menuAction(menu, "editorFindWhereUsed");
        check(used && used->text() == "Find where angle is used", "over angle the menu offers Find where angle is used");
        if (used) used->trigger();
        const auto m = lastMessage();
        const QJsonObject symbol = m.context.symbol;
        check(m.text.contains("parameter angle") && symbol.value("name") == "angle" && symbol.value("kind") == "parameter"
                  && symbol.value("defined") == sel.line + 1 && symbol.value("uses").toArray().size() == uses && uses > 0
                  && m.context.toJson().contains("symbol"),
              QString("Find where used posts angle, defined on line %1, with its %2 uses").arg(sel.line + 1).arg(uses));
        note(m.text);
        QMenu blank;
        Assist::addEditorMenuItems(shell, e, &blank, pointOf(1, 1));
        check(!menuAction(blank, "editorFindWhereUsed"), "a comment offers no Find where used");
    }

    // 3. Explain error: the parser, the call sites, then the real transcript menu.
    {
        const QStringList dataLines{"", "C:/tmp/bad.fe Line 7:", "DATAFILE ERROR 1234: Bad thing.", "  Input line so far: ",
                                    "edges 1 1 bogus", "", "Enter command:"};
        const auto d = Assist::parseEngineError(dataLines, 2);
        check(d.number == 1234 && d.kind == "DATAFILE" && d.file == "C:/tmp/bad.fe" && d.line == 7
                  && d.message == "Bad thing.\nInput line so far:\nedges 1 1 bogus",
              "parseEngineError reads the header file and line, the kind and the continuation lines");
        const auto h = Assist::parseEngineError(dataLines, 1);
        const auto c = Assist::parseEngineError(dataLines, 4);
        check(h.number == 1234 && c.number == 1234, "the header line and a continuation line find the same error");
        const QStringList trail{"ERROR 1000: Oops", "file go.cmd at line 3", ""};
        const auto t = Assist::parseEngineError(trail, 0);
        check(t.number == 1000 && t.kind.isEmpty() && t.file == "go.cmd" && t.line == 3 && t.message == "Oops",
              "parseEngineError reads the \"file F at line N\" trailer");
        check(Assist::parseEngineError({"Enter command:", "energy 1.2"}, 1).number < 0, "a line without an error gives none");
        const QStringList sites = Assist::errorCallSites(QDir::current().filePath("src"), 2381);
        check(!sites.isEmpty() && sites.first().startsWith("src/") && sites.first().contains(QRegularExpression(R"(\.c:\d+$)")),
              "errorCallSites finds kb_error(2381, ...): " + sites.join(", "));
    }
    shell.selectWorkspace(Shell::Workspace::Evolve);
    QTest::qWait(200);
    check(shell.dispatch("print nonsense_thing_19", "Console"), "the Console sends a command that fails");
    check(wait([&] { return shell.transcript->toPlainText().contains("ERROR 2381") && !engine.busy(); }, 20000),
          "the transcript shows ERROR 2381");
    {
        QTextBlock block = shell.transcript->document()->lastBlock();
        while (block.isValid() && !block.text().contains("ERROR 2381")) block = block.previous();
        QTextCursor cursor(block);
        shell.transcript->setTextCursor(cursor);
        shell.transcript->ensureCursorVisible();
        QTest::qWait(100);
        const QPoint at = shell.transcript->cursorRect(cursor).center();
        const int before = chat->messages().size();
        emit shell.transcript->customContextMenuRequested(at);
        QAction *explain = nullptr;
        QMenu *menu = nullptr;
        for (auto *m : shell.transcript->findChildren<QMenu *>())
            if (auto *a = m->findChild<QAction *>("consoleExplainError")) { explain = a; menu = m; }
        check(explain && explain->text() == "Explain error 2381", "the real transcript menu offers Explain error 2381");
        if (explain) explain->trigger();
        if (menu) menu->close();
        const auto m = lastMessage();
        const QJsonObject error = m.context.error;
        check(chat->messages().size() == before + 1 && m.text.contains("ERROR 2381") && error.value("number") == 2381
                  && error.value("message").toString().contains("nonsense_thing_19")
                  && error.value("call_sites").toArray().size() >= 1 && error.value("manual") == "debugging.htm#syntax debugging",
              "Explain error posts the number, the message, the kb_error call sites and the manual section");
        note(m.text);
        // The transcript's first line, by its own position: folded command
        // cards change which line a fixed point lands on.
        shell.transcript->verticalScrollBar()->setValue(0);
        QTest::qWait(50);
        const QTextCursor top(shell.transcript->document()->firstBlock());
        emit shell.transcript->customContextMenuRequested(shell.transcript->cursorRect(top).center());
        bool offered = false;
        for (auto *mm : shell.transcript->findChildren<QMenu *>()) {
            offered |= mm->isVisible() && mm->findChild<QAction *>("consoleExplainError");
            mm->close();
        }
        check(!offered, "the first transcript line offers no Explain error");
    }
    shell.selectWorkspace(Shell::Workspace::Editor);
    QTest::qWait(300);

    // 4. Keyword hover over the lexyy.c keyword tables.
    {
        QFile lex(QDir::current().filePath("src/lexyy.c"));
        const QString source = lex.open(QIODevice::ReadOnly) ? QString::fromLatin1(lex.readAll()) : QString();
        auto table = [&](const QString &name) {
            QStringList words;
            const int from = int(source.indexOf(name)), to = int(source.indexOf("};", from));
            if (from < 0 || to < 0) return words;
            static const QRegularExpression entry(R"re(\{\s*"([^"]+)"\s*,)re");
            auto it = entry.globalMatch(QStringView(source).mid(from, to - from));
            while (it.hasNext()) {
                const QString w = it.next().captured(1).toLower();
                if (!words.contains(w)) words << w;
            }
            return words;
        };
        const auto &manual = ws->manualIndex();
        for (const auto &[name, script] : {std::pair<QString, bool>{"datafile_keywords[]", false}, {"command_keywords[]", true}}) {
            const QStringList words = table(name);
            int topics = 0, shown = 0;
            QStringList missed;
            for (const auto &w : words) {
                if (!manual.find(w)) { missed << w; continue; }
                ++topics;
                const QString text = w + '\n';
                const auto index = Ide::FeIndex::build(text, script ? "hover.cmd" : "hover.fe", script, 0);
                const auto h = Ide::hoverAt(index, text, 0, 1, &manual);
                bool excerpt = !h.manualAnchor.isEmpty();
                for (const auto &row : h.rows) excerpt |= !row.value.isEmpty();
                if (h.valid && excerpt) ++shown;
                else missed << w;
            }
            check(words.size() > 100 && shown == words.size(),
                  QString("%1: %2 of the %3 keywords with a manual topic (of %4) show it on hover").arg(name).arg(shown).arg(topics).arg(words.size()));
            if (!missed.isEmpty()) note("no hover: " + missed.join(' '));
        }
        // A real hover card over the keyword "formula" on line 12.
        const QPoint at = pointOf(11, 2);
        ws->showHoverAt(e, at);
        auto *card = ws->hoverCard(index);
        check(wait([&] { return card && card->isVisible(); }, 3000), "a real hover card opens over the keyword formula");
        QString cardText;
        if (card)
            for (auto *l : card->findChildren<QLabel *>()) cardText += l->text() + '\n';
        check(cardText.contains("formula") && cardText.contains("in Help") && cardText.size() > 80,
              "the card shows the manual excerpt and Open in Help");
        note(cardText.simplified().left(200));
        Verify::captureWindow(&shell, out, "hover");
        if (card) card->hide();
    }

    // 5. editor_propose through the tool, with Accept and Reject pressed.
    auto host = Assist::makeAssistHost(shell);
    Mcp::ToolRegistry tools;
    tools.setEnabledToolsets({"assist"});
    Mcp::registerAssistTools(tools, host.get());
    auto propose = [&](const QJsonObject &args) {
        bool done = false;
        Mcp::ToolResult r;
        tools.find("editor_propose")->handler(args, Mcp::ToolContext{}, [&](const Mcp::ToolResult &x) { r = x; done = true; });
        wait([&] { return done; }, 25000);
        return r;
    };
    auto panel = [&] { return e->viewport()->findChild<QFrame *>("editorProposal"); };
    auto button = [&](const char *name) { return panel() ? panel()->findChild<QPushButton *>(name) : nullptr; };
    const QString original = e->text();
    const QString line7 = e->text(6);
    const QJsonObject args{{"from", 7}, {"to", 7}, {"replacement", "gravity_constant 0.5  // the agent turns gravity on\n"},
                           {"reason", "Turn gravity on so the drop sags."}, {"wait_s", 0}};
    auto first = propose(args);
    const QString id1 = first.structured.value("proposal_id").toString();
    check(!first.isError && first.structured.value("choice") == "pending" && !id1.isEmpty() && e->text() == original,
          "editor_propose shows a pending proposal and changes no text: " + first.summary);
    const long start = e->SendScintilla(SB::SCI_POSITIONFROMLINE, 6UL);
    check(wait([&] { return panel() && panel()->isVisible(); }, 3000)
              && e->SendScintilla(SB::SCI_INDICATORVALUEAT, (unsigned long)Assist::ProposalIndicator, start) != 0,
          "the inline diff marks line 7 and shows the replacement panel");
    if (panel()) {
        auto *reason = panel()->findChild<QLabel *>("editorProposalReason");
        auto *text = panel()->findChild<QPlainTextEdit *>("editorProposalText");
        check(reason && reason->text() == "Turn gravity on so the drop sags." && text
                  && text->toPlainText() == "gravity_constant 0.5  // the agent turns gravity on"
                  && e->viewport()->rect().contains(panel()->geometry().topLeft()),
              "the panel shows the reason and the new text inside the editor");
    }
    Verify::captureWindow(&shell, out, "proposal");
    if (auto *b = button("editorProposalReject")) b->click();
    auto polled = propose({{"proposal_id", id1}, {"wait_s", 0}});
    check(polled.structured.value("choice") == "rejected" && e->text() == original && wait([&] { return !panel(); }, 2000)
              && e->SendScintilla(SB::SCI_INDICATORVALUEAT, (unsigned long)Assist::ProposalIndicator, start) == 0,
          "Reject keeps the text, removes the marks and the panel, and the poll says rejected");

    auto second = propose(args);
    const QString id2 = second.structured.value("proposal_id").toString();
    check(wait([&] { return button("editorProposalAccept") != nullptr; }, 3000), "a second proposal shows Accept");
    if (auto *b = button("editorProposalAccept")) b->click();
    check(e->text(6).startsWith("gravity_constant 0.5  // the agent turns gravity on") && e->lines() == original.count('\n') + 1
              && e->isModified(),
          "Accept replaces line 7 only");
    auto accepted = propose({{"proposal_id", id2}, {"wait_s", 20}});
    const QJsonObject checkResult = accepted.structured.value("check").toObject();
    check(accepted.structured.value("choice") == "accepted" && !checkResult.isEmpty() && !checkResult.value("running").toBool()
              && checkResult.value("errors").toInt() == 0,
          "the poll says accepted after Check ran with no errors: " + accepted.summary);
    e->undo();
    check(e->text() == original, "one undo restores the original text exactly");

    // A stale range: Accept refuses when the lines changed after the proposal.
    auto third = propose(args);
    const QString id3 = third.structured.value("proposal_id").toString();
    wait([&] { return button("editorProposalAccept") != nullptr; }, 3000);
    e->setSelection(6, 0, 6, 16);
    e->replaceSelectedText("gravity_constant");   // same text: still accepted
    e->insertAt("x", 6, 0);
    if (auto *b = button("editorProposalAccept")) b->click();
    auto *status = panel() ? panel()->findChild<QLabel *>("editorProposalStatus") : nullptr;
    check(status && status->text().contains("changed") && e->text(6).startsWith("xgravity_constant 0 "),
          "Accept refuses lines changed since the proposal");
    // A newer proposal for the same document withdraws the older one.
    auto fourth = propose({{"from", 5}, {"replacement", "PARAMETER angle = 60"}, {"wait_s", 0}});
    check(propose({{"proposal_id", id3}, {"wait_s", 0}}).structured.value("choice") == "withdrawn"
              && fourth.structured.value("choice") == "pending",
          "a newer proposal withdraws the older one");
    if (auto *b = button("editorProposalReject")) b->click();
    check(propose({{"proposal_id", "proposal-999"}, {"wait_s", 0}}).isError, "an unknown proposal_id is refused");
    check(propose({{"from", 9999}, {"replacement", "x"}, {"wait_s", 0}}).summary.contains("outside"),
          "a range past the end is refused");
    e->undo();
    e->undo();
    e->setText(original);
    e->setModified(false);
    note("line 7 before: " + line7.trimmed());
    const auto pending=propose(args).structured.value("proposal_id").toString();
    QTimer::singleShot(30,ws,[ws,index] { ws->closeDocument(index); });
    const auto closed=propose({{"proposal_id",pending},{"wait_s",3}});
    check(!pending.isEmpty() && closed.structured.value("choice")=="withdrawn",
          "closing the editor withdraws a waiting proposal");
    return finish();
}
