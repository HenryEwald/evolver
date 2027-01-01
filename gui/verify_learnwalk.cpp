// Learn (D-297 Task 10): plays lessons from Start to Finish in the real window
// against the real engine, doing on each step what its walk file lists.
//
// gui/tests/data/learn-walks/<lesson id>.json:
//   {"lesson": ID, "steps": {"<step id>": {"before": [...], "do": [...], "expect": {...}}}}
// `before` runs ahead of the check that the step is still open, `do` is the
// learner's work, and `expect` maps a published value or expression to a try
// criterion (equals and tolerance, below, above or text), or a label, field or
// file to the text it must hold. The operations, and
// how to write the file, are in gui/tutorials/AUTHORING.md.
//
// On every step: the target is on screen after Show target; the card is in the
// window and off the target; Check fails before the work is done; the step
// completes through its own event; no live value is missing; Back and Return
// come back to the step. A picture of each step is saved in the route's folder.
#include "cad/planarcavitypanel.h"
#include "help/controllocator.h"
#include "verify_learnwalk.h"
#include "appsettings.h"
#include "commandhistory.h"
#include "assist/agentdrive.h"
#include "assist/chatqueue.h"
#include "automation.h"
#include "automationpreferences.h"
#include "engine.h"
#include "export/sequencepanel.h"
#include "export/stlexportpanel.h"
#include "feedback.h"
#include "help/controlhelp.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "learn/index.h"
#include "mcp/discovery.h"
#include "mcp/toolregistry.h"
#include "modelhistory.h"
#include "researchpanel.h"
#include "shell.h"
#include "tutorial/card.h"
#include "tutorial/coach.h"
#include "tutorial/exerciseview.h"
#include "tutorial/player.h"
#include "verifycapture.h"
#include <Qsci/qsciscintillabase.h>
#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include "cad/importjob.h"
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocalSocket>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QStyle>
#include <QTableWidget>
#include <QStyleOptionViewItem>
#include <QToolButton>
#include <QTreeView>
#include <QTreeWidget>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QTextStream>
#include <QTimer>
#include <QWindow>
#include <QtTest/QTest>
#include <memory>
#include <optional>

namespace {

using Tutorial::Step;
constexpr int EngineLimit = 120000;   // ms; a longer run needs its own wait operation

const QString walkFolder = QStringLiteral("gui/tests/data/learn-walks/");

QString area(const QRect &r) { return QString("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()); }

// Scrolls every panel around it, as a learner does.
void showInPanel(QWidget *w)
{
    for (auto *up = w->parentWidget(); up; up = up->parentWidget())
        if (auto *scroll = qobject_cast<QScrollArea *>(up); scroll && scroll->widget() && scroll->widget()->isAncestorOf(w)) {
            scroll->ensureWidgetVisible(w);
            QTest::qWait(20);
        }
}

// The last one with the name: a form on screen, not one that is closing.
QWidget *visibleObject(Shell &shell, const QString &name)
{
    QWidget *found = nullptr;
    for (auto *each : shell.findChildren<QWidget *>(name)) if (each->isVisible()) found = each;
    return found;
}

// Types into the dialog that the next operation opens, and accepts it.
void answerDialog(QTimer &answering, const QString &typed, bool &asked)
{
    QObject::connect(&answering, &QTimer::timeout, &answering, [&answering, typed, &asked] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        answering.stop();
        if (auto *picker = qobject_cast<QFileDialog *>(dialog)) {
            auto *name = picker->findChild<QLineEdit *>("fileNameEdit");
            if (!name) return dialog->reject();
            name->setText(QDir::toNativeSeparators(typed));
            asked = true;
            return dialog->accept();
        }
        auto *line = dialog->findChild<QLineEdit *>();
        if (!line) return dialog->reject();
        asked = true;
        line->selectAll();
        QTest::keyClicks(line, typed);
        dialog->accept();
    });
}

// The kinds a learner does something on; the others only need Next.
bool needsWork(const QString &kind) { return kind != "read" && kind != "tour" && kind != "recap"; }

class Walk
{
public:
    Walk(Shell &shell, Engine &engine, const QDir &out, QTextStream &log)
        : shell(shell), engine(engine), out(out), log(log), player(shell.tutorial), card(player->card())
    {
        player->eventSeen = [this](const QString &event) { events << event; };
        player->stepCompleted = [this](int step, const QString &event) { completions << qMakePair(step, event); };
    }
    ~Walk() { player->eventSeen = nullptr; player->stepCompleted = nullptr; }

    bool passed = true;

    bool check(bool ok, const QString &name)
    {
        log << (ok ? "PASS " : "FAIL ") << ++number << ". " << name << '\n';
        log.flush();
        passed &= ok;
        return ok;
    }
    void note(const QString &text)
    {
        log << "     " << text << '\n';
        log.flush();
    }
    template<class Condition> static bool wait(Condition condition, int limit)
    {
        QElapsedTimer t;
        t.start();
        while (!condition() && t.elapsed() < limit) QTest::qWait(20);
        return condition();
    }
    // FIX-501, FIX-511: the engine is also ready between two commands that
    // History sends (the load and the replay of a Redo, the dump after a
    // command), so History has to be at rest too, and for a while.
    bool settled() const
    {
        const auto *history = shell.modelHistory;
        return engine.ready && !engine.busy() && engine.inputContext().isEmpty() && engine.haveState
               && !(history && (history->settling() || history->locked()));
    }
    // Settled for 150 ms, with an end for every command sent from `first` on.
    bool finished(int first, int limit)
    {
        QElapsedTimer quiet;
        return wait([&] {
            bool still = settled();
            for (int i = first; still && i < shell.historyRecords.size(); ++i) still = shell.historyRecords[i].outcome != "sent";
            if (!still) quiet.invalidate();
            else if (!quiet.isValid()) quiet.start();
            return still && quiet.elapsed() >= 150;
        }, limit);
    }

    void play(const QString &id);
    void playTest(const QString &name, const QList<QJsonObject> &steps);

private:
    Shell &shell;
    Engine &engine;
    const QDir out;
    QTextStream &log;
    Tutorial::Player *player;
    Tutorial::Card *card;
    int number = 0;
    QString lessonId;
    QStringList events;                        // seen during this step
    int eventMark = 0;                         // where the last operation began
    QList<QPair<int, QString>> completions;    // during this step
    std::unique_ptr<QLocalSocket> agent;       // the scripted client of "agent" operations
    int agentRequest = 0;
    QString agentPlan;
    QJsonArray agentSteps;
    int missingValues = 0, valueTexts = 0, returns = 0, returnFailures = 0;

    const Tutorial::Session &session() const { return player->session(); }
    bool on(int step) const { return session().state() == Tutorial::Session::State::Active && session().current() == step; }
    bool rest()
    {
        return wait([&] {
            return !player->settling() && !player->overlay()->animating() && card->isVisible()
                   && card->geometry().topLeft() == player->cardPlacement().rect.topLeft();
        }, 3000);
    }
    bool press()   // the card's main action
    {
        auto *b = card->primaryButton();
        if (!wait([&] { return b->isVisible() && b->isEnabled(); }, 3000)) return false;
        QTest::mouseClick(b, Qt::LeftButton);
        QTest::qWait(60);
        return true;
    }
    void present(const QString &name, const QString &target);
    void readValues(const QStringList &sources);
    void backAndReturn(int step);
    bool checkAnswer(const QString &kind);     // Check, then whether the step may go on
    void logTry();
    void expect(const QString &name, QJsonObject values);
    bool readPlace(const QString &place, QString *text) const;
    bool operate(int step, const QJsonObject &op, QString *why);
    bool answer(const Step &, const QJsonValue &, QString *why);
    bool edit(const QJsonObject &, QString *why);
    bool actAsAgent(const QJsonObject &, QString *why);
    QJsonObject agentReceive();
    bool agentCall(const QString &tool, const QJsonObject &args, QJsonObject *data, QString *why);
    bool step(int index, const QJsonObject &entry);
};

// FIX-482: every button of the card's footer is as wide as its label.
static QString cutLabels(QWidget *card)
{
    QStringList cut;
    for (auto *b : card->findChildren<QPushButton *>())
        if (b->isVisible() && b->parentWidget()->objectName() == "tutorialCardFooter" && b->width() < b->sizeHint().width()) cut << b->text();
    return cut.join(", ");
}

// The target is on screen, and the card beside it.
void Walk::present(const QString &name, const QString &target)
{
    if (!target.isEmpty()) {
        const bool shown = wait([&] { return player->targetShown(target); }, 500);
        if (!shown) player->revealTarget();
        check(wait([&] { return player->targetShown(target); }, 5000),
              name + ": " + target + (shown ? " is on screen" : " is on screen after Show target"));
        // The ring follows once the target holds still; one in another window has its own.
        check(wait([&] {
                  const QRect at = player->targetRect(target);
                  return at.isNull() ? bool(player->floatingCoach()) : player->ringTarget() == at;
              }, 3000), name + ": the ring is on it");
    }
    const bool still = rest();
    const QRect ring = player->ringTarget(), at = card->geometry();
    const QRect covered = ring.intersected(at);
    // A target that fills the window leaves no free place; the card then sits
    // in its corner and says so. It may hide a small part of it at most.
    const double share = ring.isEmpty() ? 0 : double(covered.width()) * covered.height() / (double(ring.width()) * ring.height());
    const bool clear = covered.isEmpty() || (player->cardPlacement().overlaps && share <= 0.35);
    if (const QString cut = cutLabels(card); !cut.isEmpty()) check(false, name + ": the card cuts off " + cut);
    check(still && shell.rect().contains(at) && clear,
          QString("%1: the card is in the window and off its target (card %2, target %3)").arg(name, area(at), area(ring))
              + (covered.isEmpty() ? QString() : QString(", over %1% of a target too large to avoid").arg(100 * share, 0, 'f', 0)));
}

void Walk::readValues(const QStringList &sources)
{
    int markers = 0;
    for (const auto &s : sources) markers += Tutorial::hasValues(s);
    if (!markers) return;
    valueTexts += markers;
    auto missing = [&] {
        QStringList bad;
        for (auto *l : card->findChildren<QLabel *>())
            if (l->isVisible() && l->text().contains("not available")) bad << l->text();
        return bad;
    };
    wait([&] { return missing().isEmpty(); }, 3000);   // the first state may still be on its way
    for (const auto &text : missing()) {
        ++missingValues;
        note("missing value in: " + text);
    }
}

void Walk::backAndReturn(int step)
{
    if (step == 0) return;
    ++returns;
    QTest::mouseClick(card->backButton(), Qt::LeftButton);
    const bool back = wait([&] { return session().reviewing() && session().viewed() == step - 1; }, 2000);
    const bool here = back && press() && wait([&] { return !session().reviewing() && session().viewed() == step && on(step); }, 2000);
    if (here) return;
    ++returnFailures;
    note(QString("step %1: Back then Return ended on step %2").arg(step + 1).arg(session().viewed() + 1));
    if (session().reviewing()) player->returnToCurrent();
}

void Walk::logTry()
{
    const auto *s = session().currentStep();
    const auto results = player->tryResults();
    for (int i = 0; s && i < results.size() && i < s->tryIt.criteria.size(); ++i) {
        static const char *states[] = {"pass", "fail", "could not check"};
        const auto &c = s->tryIt.criteria[i];
        const QString wanted = !c.event.isEmpty() ? c.event : c.hasText ? c.text
                               : c.below || c.above ? QString(c.above ? QString("above %1 ").arg(*c.above, 0, 'g', 10) : QString())
                                                          + (c.below ? QString("below %1").arg(*c.below, 0, 'g', 10) : QString())
                                                    : QString("%1 within %2").arg(c.equals, 0, 'g', 10).arg(c.tolerance, 0, 'g', 4);
        note(QString("%1: measured %2, wanted %3, %4%5").arg(c.label, results[i].measured.isEmpty() ? QString("nothing") : results[i].measured,
                                                              wanted.trimmed(), states[results[i].state],
                                                              c.source.isEmpty() ? QString() : " (" + c.source + ")"));
    }
}

bool Walk::checkAnswer(const QString &kind)
{
    if (kind == "try") {
        // After a failed check of a step with a checkpoint the main action is Retry.
        if (card->primaryButton()->text().startsWith("Check")) press();
        else player->checkTry();
        QTest::qWait(60);
        logTry();
        return player->tryPassed();
    }
    if (kind == "quiz") {
        if (!player->quizPassed() && card->primaryButton()->isEnabled()) press();
        return player->quizPassed();
    }
    if (kind == "predict") return player->predictionPassed();
    if (kind == "blank" || kind == "repair") {
        if (player->exercisePassed()) return true;
        if (!press()) return false;
        wait([&] { return !player->checkRunning() && !player->checkResult().startsWith("Checking"); }, EngineLimit);
        note("check: " + player->checkResult());
        return player->exercisePassed();
    }
    return false;   // an action or a challenge moves on by itself
}

// What the engine does not publish: label:OBJECT, field:OBJECT, file:NAME,
// drawn:PROPERTY of the viewport, shown:OBJECT for a widget on screen,
// clear:OBJECT for one the card does not cover, or notice: for the newest notice.
bool Walk::readPlace(const QString &place, QString *text) const
{
    const QString what = place.section(':', 0, 0), id = place.section(':', 1);
    if (what == "checked") {
        auto *action = shell.findChild<QAction *>(id);
        if (!action || !action->isCheckable()) return false;
        *text = action->isChecked() ? "on" : "off";
        return true;
    }
    if (what == "file") {
        QFile file(QDir(player->practiceRoot + "/" + lessonId).filePath(id));
        if (!file.open(QIODevice::ReadOnly)) return false;
        *text = QString::fromUtf8(file.readAll());
        return true;
    }
    if (what == "notice") {
        const bool any = shell.notices && !shell.notices->history().isEmpty();
        if (any) *text = shell.notices->history().first().text;
        return any;
    }
    if (what == "drawn") {
        shell.viewport->update();
        QTest::qWait(60);
        *text = shell.viewport->property(id.toUtf8().constData()).toBool() ? "yes" : "no";
        return true;
    }
    if (what == "shown") {
        auto *w = shell.findChild<QWidget *>(id);
        *text = !w || !w->isVisible() ? "no" : w->isEnabled() ? "yes, enabled" : "yes, disabled";
        return true;
    }
    if (what == "enabled") {
        auto *a = shell.findChild<QAction *>(id);
        if (a) *text = a->isEnabled() ? "yes" : "no";
        return a;
    }
    if (what == "clear") {
        auto *w = shell.findChild<QWidget *>(id);
        const auto *card = player->card();
        *text = w && w->isVisible() && !card->geometry().intersects(QRect(w->mapTo(&shell, QPoint()), w->size())) ? "yes" : "no";
        return true;
    }
    if (what == "label") {
        auto *l = shell.findChild<QLabel *>(id);
        if (l) *text = l->text();
        return l;
    }
    auto *w = shell.findChild<QWidget *>(id);
    if (auto *line = qobject_cast<QLineEdit *>(w)) *text = line->text();
    else if (auto *list = qobject_cast<QComboBox *>(w)) *text = list->currentText();
    else if (auto *b = qobject_cast<QAbstractButton *>(w); b && b->isCheckable()) *text = b->isChecked() ? "on" : "off";
    else return false;
    return true;
}

void Walk::expect(const QString &name, QJsonObject values)
{
    static const QRegularExpression places("^(label|field|checked|file|drawn|notice|shown|enabled|clear):");
    for (const auto &place : values.keys()) {
        if (!places.match(place).hasMatch()) continue;
        const QString wanted = values.take(place).toString();
        QString text;
        // A panel is written after the state it shows, and the STL panel waits
        // for an idle engine before it reads: seconds, so the time is logged.
        QElapsedTimer t;
        t.start();
        const bool ok = !wanted.isEmpty() && wait([&] {
            text.clear();
            return readPlace(place, &text) && (place.startsWith("field:") ? text == wanted : text.contains(wanted));
        }, 20000);
        if (t.elapsed() > 1000) note(QString("%1 took %2 s").arg(place).arg(t.elapsed() / 1000.0, 0, 'f', 1));
        if (place.startsWith("field:stlExport_selection"))
            if (auto *c = StlExportController::of(&shell)) note(QString("Export STL read %1 pages in %2 ms").arg(c->pagesRead()).arg(c->readMilliseconds()));
        if (ok && place.startsWith("label:")) note(place + " measured " + text.left(300));
        check(ok, QString("%1: %2 holds \"%3\"").arg(name, place, wanted) + (ok ? QString() : ", but reads \"" + text.left(200) + "\""));
    }
    if (values.isEmpty()) return;
    QJsonArray criteria;
    for (auto it = values.begin(); it != values.end(); ++it) {
        QJsonObject c = it->isObject() ? it->toObject()
                        : it->isString() ? QJsonObject{{"text", *it}} : QJsonObject{{"equals", *it}, {"tolerance", 0}};
        c["label"] = it.key();
        c["value"] = it.key();
        criteria << c;
    }
    QStringList faults;
    const auto wanted = Tutorial::parseTry({{"goal", "expect"}, {"criteria", criteria}},
                                           [&](const QString &field, const QString &message) { faults << field + " " + message; });
    check(faults.isEmpty(), name + ": the walk's expect is valid " + faults.join("; "));
    Tutorial::MissingReason why;
    const auto source = player->publishedValues(&why);
    for (const auto &c : wanted.criteria) {
        const auto r = Tutorial::evaluate(c, source, {}, why);
        check(r.state == Tutorial::CriterionResult::Pass,
              QString("%1: %2 is %3 %4").arg(name, c.label, r.measured.isEmpty() ? QString("not read") : r.measured, r.message).trimmed());
    }
}

bool Walk::answer(const Step &s, const QJsonValue &value, QString *why)
{
    auto button = [&](const QString &name) -> QAbstractButton * {
        for (auto *b : card->findChildren<QAbstractButton *>(name))
            if (b->isVisible() && b->isEnabled()) return b;
        *why = "no " + name + " to choose on the card";
        return nullptr;
    };
    if (s.predict.present()) {
        auto *b = button("tutorialCardPredict_" + value.toString());
        if (!b) return false;
        // On the button's own mark: the space to the right of its text is not part of it.
        QTest::mouseClick(b, Qt::LeftButton, {}, QPoint(10, b->height() / 2));
        if (press() && player->prediction() == value.toString()) return true;
        *why = "the prediction was not recorded: " + player->predictionResult();
        return false;
    }
    if (s.exercise.present()) {
        auto *view = player->exercise();
        const auto blanks = value.toObject();
        if (!view || !view->alive() || blanks.isEmpty()) { *why = "an exercise takes {\"<blank>\": \"text\"}"; return false; }
        for (auto it = blanks.begin(); it != blanks.end(); ++it) {
            const int i = view->exercise().indexOf(it.key());
            if (i < 0) { *why = "no blank " + it.key(); return false; }
            view->select(i);
            QTest::qWait(50);
            if (view->choiceBox(i)) view->choose(i, it->toString());
            else QTest::keyClicks(view->editor(), it->toString());
            QTest::qWait(80);
            if (view->answer(i) != it->toString()) { *why = it.key() + " reads \"" + view->answer(i) + "\""; return false; }
        }
        return true;   // Check answer follows, as for every exercise
    }
    if (!s.quiz.present()) { *why = "this step has nothing to answer"; return false; }
    if (s.quiz.type == "hotspot") {
        // Click over the target, coarse first, until the view names the region.
        const QRect r = player->targetRect(s.quiz.hotspotTarget);
        for (int pitch : {48, 16, 6})
            for (int y = r.top() + pitch / 2; y < r.bottom(); y += pitch)
                for (int x = r.left() + pitch / 2; x < r.right(); x += pitch) {
                    player->hotspotClick({x, y});
                    if (player->lastRegion() == value.toString()) return true;
                }
        *why = "no point of the target shows " + value.toString();
        return false;
    }
    if (s.quiz.type == "numeric" || s.quiz.type == "blank") {
        const auto fields = s.quiz.type == "numeric" ? QJsonObject{{"tutorialQuizNumber", value}} : value.toObject();
        for (auto it = fields.begin(); it != fields.end(); ++it) {
            const QString name = s.quiz.type == "numeric" ? it.key() : "tutorialCardBlank_" + it.key();
            auto *field = card->findChild<QLineEdit *>(name);
            if (!field) { *why = "no field " + name; return false; }
            field->setFocus();
            field->clear();
            QTest::keyClicks(field, it->toVariant().toString());
            if (s.quiz.type == "numeric")
                note(QString("Numeric answer: measured %1, wanted %2 within %3")
                     .arg(field->text()).arg(s.quiz.answer, 0, 'g', 16).arg(s.quiz.tolerance));
        }
    } else {
        // The choices by their text, so reordering them cannot change the answer.
        const auto chosen = value.isArray() ? value.toArray() : QJsonArray{value};
        for (const auto &text : chosen) {
            int i = 0;
            while (i < s.quiz.choices.size() && s.quiz.choices[i].text != text.toString()) ++i;
            if (i == s.quiz.choices.size()) { *why = "no choice \"" + text.toString() + "\""; return false; }
            auto *b = button(QString("tutorialQuizChoice_%1").arg(i));
            if (!b) return false;
            if (!b->isChecked()) QTest::mouseClick(b, Qt::LeftButton);
        }
    }
    return press();
}

bool Walk::edit(const QJsonObject &o, QString *why)
{
    auto *editor = player->exercise() && player->exercise()->alive() ? player->exercise()->editor() : nullptr;
    if (!editor) {
        auto *ws = shell.editorWorkspace;
        const QString root = QDir(player->practiceRoot).absolutePath() + "/";
        if (ws && ws->currentIndex() >= 0 && QFileInfo(ws->pathAt(ws->currentIndex())).absoluteFilePath().startsWith(root))
            editor = ws->editorAt(ws->currentIndex());
    }
    if (!editor) { *why = "no practice document is open"; return false; }
    using SB = QsciScintillaBase;
    const QByteArray text = editor->text().toUtf8(), find = o.value("find").toString().toUtf8();
    const auto at = find.isEmpty() ? -1 : text.indexOf(find);
    if (at < 0 || text.indexOf(find, at + 1) >= 0) {
        *why = QString::fromUtf8("\"" + find + "\" is not in the practice document exactly once");
        return false;
    }
    editor->setFocus();
    editor->SendScintilla(SB::SCI_SETSEL, (unsigned long)at, long(at + find.size()));
    editor->SendScintilla(SB::SCI_REPLACESEL, o.value("replace").toString().toUtf8().constData());
    QTest::qWait(100);
    return true;
}

QJsonObject Walk::agentReceive()
{
    wait([&] { return agent->canReadLine() || agent->state() == QLocalSocket::UnconnectedState; }, 30000);
    return QJsonDocument::fromJson(agent->readLine()).object();
}

bool Walk::agentCall(const QString &tool, const QJsonObject &args, QJsonObject *data, QString *why)
{
    const int request = ++agentRequest;
    const QJsonObject message{{"jsonrpc", "2.0"}, {"id", request}, {"method", tool.isEmpty() ? "initialize" : "tools/call"},
        {"params", tool.isEmpty() ? QJsonObject{{"protocolVersion", "2025-11-25"}, {"capabilities", QJsonObject()}, {"clientInfo", QJsonObject{{"name", "walk-agent"}, {"version", "1"}}}}
                                  : QJsonObject{{"name", tool}, {"arguments", args}}}};
    agent->write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
    agent->flush();
    for (;;) {
        const auto reply = agentReceive();
        if (reply.isEmpty()) { *why = tool + ": no reply"; return false; }
        if (reply.value("id") != request) continue;   // a notification
        const auto result = reply.value("result").toObject();
        if (data) *data = Mcp::callResultData(result);
        if (!reply.contains("error") && !result.value("isError").toBool()) return true;
        *why = tool + ": " + QString::fromUtf8(QJsonDocument(reply).toJson(QJsonDocument::Compact)).left(400);
        return false;
    }
}

// A scripted agent attached through the real relay pipe and consent dialog.
bool Walk::actAsAgent(const QJsonObject &op, QString *why)
{
    const QString what = op.value("agent").toString();
    if (what == "attach") {
        const QString folder = QDir(player->practiceRoot + "/" + lessonId).absoluteFilePath(op.value("project").toString());
        AutomationPreferences p;
        p.allowAttach = true;
        p.projectFolders = {QDir::cleanPath(folder)};
        p.fixLedger = out.absoluteFilePath("fix-ledger.md");
        auto settings = appSettings();
        if (!settings.fileName().startsWith(out.absolutePath())) { *why = "the settings are not the route's own"; return false; }
        if (!writeAutomationPreferences(settings, p, why)) return false;
        const QString records = out.absoluteFilePath("agents");
        shell.setProperty("automationDiscoveryDirectory", records);
        shell.configureAutomation();
        shell.chat->transcriptFolder = out.filePath("chat");
        const auto found = Mcp::discoverAgents(records);
        if (found.size() != 1) { *why = "no discovery record"; return false; }
        QTimer consent;
        QObject::connect(&consent, &QTimer::timeout, &shell, [this] {
            auto *dialog = shell.findChild<QDialog *>("agentConsent");
            if (dialog && dialog->isVisible()) dialog->findChild<QPushButton *>("agentConsentSession")->click();
        });
        consent.start(20);
        agent = std::make_unique<QLocalSocket>();
        agent->connectToServer(found[0].pipe);
        wait([&] { return agent->state() == QLocalSocket::ConnectedState; }, 5000);
        agent->write(QJsonDocument(QJsonObject{{"evolver_attach", 1}, {"token", found[0].token}, {"client", "walk-agent"}}).toJson(QJsonDocument::Compact) + '\n');
        agent->flush();
        if (!agentReceive().value("accepted").toBool()) { *why = "the window refused the client"; return false; }
        return agentCall({}, {}, nullptr, why);
    }
    if (!agent) { *why = "no agent is attached"; return false; }
    QJsonObject data;
    if (what == "read") {   // the learner's next message
        if (!agentCall("chat_wait", {{"wait_s", 5}}, &data, why)) return false;
        note("the agent reads: " + data.value("text").toString());
        if (data.value("text").toString().contains(op.value("text").toString())) return true;
        *why = "the message is \"" + data.value("text").toString() + "\"";
        return false;
    }
    if (what == "plan") {
        agentSteps = op.value("steps").toArray();
        if (!agentCall("ui_plan_propose", {{"title", op.value("title")}, {"steps", agentSteps}, {"wait_s", 0}}, &data, why)) return false;
        agentPlan = data.value("plan_id").toString();
        return !agentPlan.isEmpty();
    }
    if (what == "run") {    // the approved plan, one call for each step
        for (const auto &value : std::as_const(agentSteps)) {
            auto args = value.toObject().value("args").toObject();
            args["plan_id"] = agentPlan;
            if (!agentCall(value.toObject().value("tool").toString(), args, &data, why)) return false;
            note("the agent ran " + QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)).left(200));
        }
        return true;
    }
    if (what == "reply") {
        QString text = op.value("text").toString();
        text.replace("{energy}", player->publishedValues()("total_energy").value_or(QString()));
        return agentCall("chat_reply", {{"text", text}}, nullptr, why);
    }
    *why = "unknown agent operation";
    return false;
}

bool Walk::operate(int index, const QJsonObject &op, QString *why)
{
    const Step &s = session().lesson().steps[index];
    if (op.contains("expect")) {
        expect(s.instanceId, op.value("expect").toObject());
        return true;
    }
    if (op.contains("wait")) {
        const QString event = op.value("wait").toString();
        const int limit = int(1000 * op.value("seconds").toDouble(30));
        const bool seen = wait([&] { return events.indexOf(event, eventMark) >= 0; }, limit);
        if (!seen) *why = QString("no %1 within %2 s").arg(event).arg(limit / 1000);
        return seen;
    }
    if (op.contains("until")) {
        // A job in a private engine fires no lesson event: read its result.
        const QString path = op.value("until").toString(), wanted = op.value("text").toString();
        QElapsedTimer t;
        t.start();
        QString now;
        const bool seen = wait([&] {
            now = player->publishedValues()(path).value_or(QString());
            return op.contains("above") ? now.toDouble() > op.value("above").toDouble() : now == wanted;
        }, int(1000 * op.value("seconds").toDouble(30)));
        note(QString("%1 took %2 s").arg(path).arg(t.elapsed() / 1000.0, 0, 'f', 1));
        if (!seen) *why = path + " reads \"" + now + "\"";
        return seen;
    }
    const auto practicePath = [&](QString text) {
        return text.replace("{practice}", QDir(player->practiceRoot + "/" + lessonId).absolutePath());
    };
    if (op.contains("folder")) {   // the folder the next folder dialog returns
        const QString folder = QDir(player->practiceRoot + "/" + lessonId).filePath(op.value("folder").toString());
        const bool there = QFileInfo(folder).isDir();
        if (there) {
            SequenceController::of(&shell)->chooseFolder = [folder] { return folder; };
            if (auto *panel = static_cast<ResearchPanel *>(shell.findChild<QWidget *>("researchPanel")))
                panel->chooseFolder = [folder] { return folder; };
        }
        else *why = folder + " is not in the practice folder";
        return there;
    }
    if (op.contains("file")) {   // the file the next Import planar cavity dialog returns
        const QString file = QDir(player->practiceRoot + "/" + lessonId).filePath(op.value("file").toString());
        const bool there = QFileInfo(file).isFile();
        if (there) Cad::setPlanarCavityChooser(shell, [file] { return file; });
        else *why = file + " is not in the practice folder";
        return there;
    }
    eventMark = events.size();
    const int records = shell.historyRecords.size();   // what this operation sends
    bool ok = false;
    if (op.contains("agent")) {
        ok = actAsAgent(op, why);
    } else if (op.contains("cell")) {
        // A row of a table, by the text of its first column.
        const QString text = op.value("cell").toString();
        auto *table = qobject_cast<QTableWidget *>(visibleObject(shell, op.value("table").toString()));
        for (int r = 0; table && !ok && r < table->rowCount(); ++r)
            if (auto *item = table->item(r, 0); item && item->text() == text) {
                showInPanel(table);
                table->scrollToItem(item);
                QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, table->visualItemRect(item).center());
                ok = table->currentRow() == r;
            }
        if (!ok) *why = "no visible table row reads \"" + text + "\"";
    } else if (op.contains("act")) {
        const QString id = op.value("act").toString();
        const auto *entry = Help::find(id);
        // A learner scrolls to a field that is further down in its panel, and
        // waits for a button that a panel turns on just after the last value.
        // The panel makes a new button when it refreshes, so look it up each time.
        const auto button = [&]() -> QWidget * {
            auto *w = entry && !entry->object.isEmpty() ? shell.findChild<QWidget *>(entry->object) : nullptr;
            return w && w->isVisible() ? w : nullptr;
        };
        if (button()) {
            wait([&] { return button() && button()->isEnabled(); }, int(1000 * op.value("seconds").toDouble(2)));
            if (auto *w = button()) showInPanel(w);
        }
        QJsonObject args{{"target", id}, {"action", op.value("action").toString(entry ? entry->act : QString())}};
        if (op.contains("value")) args["value"] = op.value("value");
        // Shared: a reply that comes after the limit must not touch this frame.
        auto reply = std::make_shared<std::optional<QJsonObject>>();
        // A question that the control asks runs its event loop inside uiAct.
        const QString answer = op.value("confirm").toString();
        bool asked = answer.isEmpty();
        QTimer answering;
        QObject::connect(&answering, &QTimer::timeout, &answering, [&] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!box) return;
            for (auto *b : box->buttons())
                if (b->text().remove('&') == answer) { asked = true; answering.stop(); b->click(); return; }
            answering.stop();
            box->reject();
        });
        if (!asked) answering.start(100);
        Assist::uiAct(shell, args, [reply](QJsonObject r) { *reply = r; }, [] { return true; });
        wait([&] { return reply->has_value(); }, 15000);
        answering.stop();
        *why = !asked ? "no question offered " + answer : !reply->has_value() ? QString("no reply")
                       : (*reply)->value("error").toString();
        ok = why->isEmpty();
    } else if (op.contains("in")) {
        // An action by its object name, in a menu that fills itself as it opens.
        // "dialog" is what the learner types in the dialog it opens, before OK.
        const QString in = op.value("in").toString(), name = op.value("menu").toString(), typed = practicePath(op.value("dialog").toString());
        auto *menu = shell.findChild<QMenu *>(in);
        for (auto *a : shell.menuBar()->actions()) if (!menu && a->menu() && QString(a->text()).remove('&') == in) menu = a->menu();
        bool asked = typed.isEmpty();
        QTimer answering;
        answerDialog(answering, typed, asked);
        if (!asked) answering.start(100);
        if (menu) menu->popup(shell.mapToGlobal(QPoint(40, 60)));
        for (auto *a : menu ? menu->actions() : QList<QAction *>())
            if (!ok && a->objectName() == name && a->isEnabled()) {
                menu->setActiveAction(a);
                ok = menu->isVisible() && menu->activeAction() == a;
                break;
            }
        if (ok) QTest::keyClick(menu, Qt::Key_Return);
        if (menu) menu->close();
        if (!ok) *why = name + " cannot be chosen in that menu now";
        else if (!asked) { ok = false; *why = name + " opened no dialog with a field"; }
    } else if (op.contains("list")) {
        // A row of a list, by a part of its text.
        const QString text = op.value("text").toString();
        auto *list = shell.findChild<QListWidget *>(op.value("list").toString());
        const auto rows = list && list->isVisible() ? list->findItems(text, Qt::MatchContains) : QList<QListWidgetItem *>();
        ok = !rows.isEmpty();
        if (ok) {
            showInPanel(list);
            list->scrollToItem(rows.first());
            QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(rows.first()).center());
        } else *why = "no visible row reads \"" + text + "\"";
    } else if (op.contains("outline")) {
        // A row of the Editor's outline, by a part of its text.
        const QString text = op.value("outline").toString();
        auto *tree = qobject_cast<QTreeView *>(visibleObject(shell, "ideOutline"));
        QModelIndex row;
        if (tree) {
            const auto found = tree->model()->match(tree->model()->index(0, 0), Qt::DisplayRole, text, 1, Qt::MatchContains | Qt::MatchRecursive);
            if (!found.isEmpty()) row = found.first();
        }
        ok = row.isValid();
        if (ok) {
            tree->scrollTo(row);   // opens the rows above it
            QTest::qWait(50);
            note("outline row " + row.data().toString());
            QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualRect(row).center());
        } else *why = "no outline row reads \"" + text + "\"";
    } else if (op.contains("sketchPoint")) {
        auto *view = shell.viewport;
        const auto offset = op.value("sketchPoint").toArray();
        const QPoint at = view->rect().center() + QPoint(offset.at(0).toInt(), offset.at(1).toInt());
        const QPoint windowPoint = view->mapTo(&shell, at);
        ok = offset.size() == 2 && view->rect().contains(at) && shell.childAt(windowPoint) == view;
        if (ok) QTest::mouseClick(shell.windowHandle(), Qt::LeftButton, {}, windowPoint);
        else *why = "sketch point outside the visible canvas";
    } else if (op.contains("pick")) {
        // Clicks in the viewport until one picks an element of that type.
        const QString type = op.value("pick").toString();
        auto *view = shell.viewport;
        const QPoint middle = view->rect().center();
        auto picked = [&] {
            auto *l = shell.findChild<QLabel *>("selectionType");
            return l && l->text() == type && view->property("selectionCurrent").toBool();
        };
        for (int r = 20; r <= 260 && !ok; r += 40)
            for (const QPoint &d : {QPoint(1, 0), QPoint(1, 1), QPoint(-1, 1), QPoint(-1, 0), QPoint(1, -1), QPoint(-1, -1)}) {
                const QPoint at = middle + QPoint(d.x() * r, d.y() * r * 2 / 3);
                QTest::mouseClick(view, Qt::LeftButton, {}, at);
                ok = wait(picked, 700);
                if (ok) { note(QString("picked a %1 at %2,%3").arg(type).arg(at.x()).arg(at.y())); break; }
            }
        if (!ok) *why = "no click in the viewport picks a " + type;
    } else if (op.contains("menu")) {
        const QString id = op.value("menu").toString();
        ok = chooseInMenu(shell, id);
        if (!ok) *why = id + " cannot be chosen in the menu bar now";
    } else if (op.contains("click")) {
        // A lesson target the agent may not operate, with a learner's click.
        const QString target = op.value("click").toString();
        auto *b = qobject_cast<QAbstractButton *>(player->resolve(target));
        ok = b && b->isVisible() && b->isEnabled();
        QMenu *menu = nullptr;
        if (auto *t = qobject_cast<QToolButton *>(b); ok && t && t->objectName().startsWith("ribbonCollapsed_")) menu = t->menu();
        if (menu) {
            // The ribbon group is folded: choose the command in its menu, whose
            // event loop runs inside the click.
            auto *own = qobject_cast<QToolButton *>(Help::locate(&shell, QString(), Tutorial::controlTarget(target)).widget);
            QAction *item = own ? own->defaultAction() : nullptr;
            ok = false;
            QTimer::singleShot(300, menu, [menu, item, &ok] {
                ok = item && menu->isVisible() && menu->actionGeometry(item).isValid();
                if (ok) QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(item).center());
                menu->close();
            });
            QTest::mouseClick(b, Qt::LeftButton);
            if (!ok) *why = target + " is not in the menu of its folded group";
        } else if (ok) QTest::mouseClick(b, Qt::LeftButton);
        else *why = target + " is not a button that can be clicked now";
    } else if (op.contains("press")) {
        // A button that depends on the model, such as a check's fix, has no catalog entry.
        const QString object = op.value("press").toString();
        // The last one with the name: a form on screen, not one that is closing.
        // A panel turns its buttons on, or makes them again, after a new selection.
        QAbstractButton *b = nullptr;
        wait([&] {
            b = nullptr;
            for (auto *each : shell.findChildren<QAbstractButton *>(object)) if (!b || each->isVisible()) b = each;
            return b && b->isVisible() && b->isEnabled();
        }, 3000);
        if (b) showInPanel(b);
        ok = b && b->isVisible() && b->isEnabled() && !b->visibleRegion().isEmpty();
        // "dialog" is what the learner types in the dialog the button opens.
        const QString typed = practicePath(op.value("dialog").toString());
        bool asked = typed.isEmpty();
        QTimer answering;
        answerDialog(answering, typed, asked);
        if (ok && !asked) answering.start(100);
        // On a check box's own mark: the space beside its text is not part of it.
        if (ok) QTest::mouseClick(b, Qt::LeftButton, {}, qobject_cast<QCheckBox *>(b) ? QPoint(10, b->height() / 2) : QPoint());
        else *why = object + " is not a button that can be clicked now";
        if (ok && !asked) { ok = false; *why = object + " opened no dialog with a field"; }
    } else if (op.contains("choose")) {
        // A list box by its object name; the keys a learner may use to choose.
        const QString object = op.value("choose").toString(), text = op.value("text").toString();
        QComboBox *box = nullptr;
        wait([&] { box = qobject_cast<QComboBox *>(visibleObject(shell, object)); return box && box->isEnabled(); }, 3000);
        const int at = box ? box->findText(text) : -1;
        ok = at >= 0 && box->isEnabled();
        if (ok) {
            showInPanel(box);
            box->setFocus();
            const QPointer<QComboBox> kept = box;   // the choice may rebuild its panel
            while (kept && ok && kept->currentIndex() != at) {
                const int before = kept->currentIndex();
                QTest::keyClick(box, before < at ? Qt::Key_Down : Qt::Key_Up);
                ok = !kept || kept->currentIndex() != before;
            }
            if (!ok) *why = object + " does not move to \"" + text + "\"";
        } else *why = object + " offers no \"" + text + "\" now";
    } else if (op.contains("tab")) {
        // A tab of a panel, by its text.
        const QString text = op.value("tab").toString();
        for (auto *bar : shell.findChildren<QTabBar *>())
            for (int i = 0; !ok && bar->isVisible() && i < bar->count(); ++i)
                if (bar->tabText(i).remove('&') == text) {
                    QTest::mouseClick(bar, Qt::LeftButton, {}, bar->tabRect(i).center());
                    ok = bar->currentIndex() == i;
                }
        if (!ok) *why = "no tab \"" + text + "\" came to the front";
    } else if (op.contains("row")) {
        // A row of the Design browser by its text; "tick" clicks its check box.
        const QString text = op.value("row").toString();
        auto *tree = shell.findChild<QTreeWidget *>("designTree");
        const auto rows = tree && tree->isVisible() ? tree->findItems(text, Qt::MatchExactly | Qt::MatchRecursive) : QList<QTreeWidgetItem *>();
        ok = rows.size() == 1;
        if (ok) {
            tree->scrollToItem(rows.first());
            const QRect at = tree->visualItemRect(rows.first());
            QStyleOptionViewItem o;
            o.initFrom(tree);
            o.rect = at;
            o.features = QStyleOptionViewItem::HasCheckIndicator;
            const QRect box = tree->style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &o, tree);
            QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, op.value("tick").toBool() ? box.center() : QPoint(at.center().x(), at.center().y()));
        } else *why = QString("%1 browser rows read \"%2\"").arg(rows.size()).arg(text);
    } else if (op.value("type").toString() == "object:agentChatInput") {
        // The message box has several lines; Enter sends the message.
        auto *box = qobject_cast<QPlainTextEdit *>(visibleObject(shell, "agentChatInput"));
        ok = box && box->isEnabled();
        if (ok) {
            box->setFocus();
            QTest::keyClicks(box, op.value("text").toString());
            QTest::keyClick(box, Qt::Key_Return);
        } else *why = "the message box of the Chat tab is not on screen";
    } else if (op.contains("type")) {
        // The keys a learner presses: a value set by code commits nothing.
        const QString target = op.value("type").toString();
        // Properties shows the field of a row a moment after the row is clicked.
        QLineEdit *line = nullptr;
        QElapsedTimer shown;
        shown.start();
        ok = wait([&] {
            // A form's own field without a catalog entry goes by its object name.
            auto *field = target.startsWith("object:") ? visibleObject(shell, target.mid(7)) : player->resolve(target);
            line = qobject_cast<QLineEdit *>(field);
            if (!line && qobject_cast<QAbstractSpinBox *>(field)) line = field->findChild<QLineEdit *>();
            return line && line->isVisible() && line->isEnabled() && !line->isReadOnly();
        }, 5000);
        if (shown.elapsed() > 20) note(QString("%1 waited %2 ms").arg(target).arg(shown.elapsed()));
        if (ok) {
            line->setFocus();
            line->selectAll();
            QTest::keyClicks(line, op.value("text").toString());
            // Enter accepts a dialog, so only its last field takes it.
            QTest::keyClick(line, op.value("enter").toBool(true) ? Qt::Key_Return : Qt::Key_Tab);
        } else {
            auto *tree = shell.findChild<QTreeWidget *>("designTree");
            *why = target + " is not a field that can be typed in now"
                + (tree && tree->currentItem() ? ", the selected row is " + tree->currentItem()->text(0) : QString());
        }
    } else if (op.contains("console")) {
        auto *input = shell.findChild<QLineEdit *>("consoleInput");
        if (input && !input->isVisible() && shell.consoleDock) {   // behind another tab
            shell.consoleDock->show();
            shell.consoleDock->raise();
            wait([&] { return input->isVisible(); }, 2000);
        }
        ok = input && input->isVisible() && input->isEnabled();
        if (ok) {
            input->setFocus();
            input->clear();
            QTest::keyClicks(input, practicePath(op.value("console").toString()));
            QTest::keyClick(input, Qt::Key_Return);
            // A line that is not sent stays in the input (FIX-511).
            ok = input->text().isEmpty();
            if (!ok) *why = "the console did not send the command";
        } else {
            *why = "the console input is not on screen";
        }
    } else if (op.value("open").toString() == "practice") {
        // File > Open recent, the way back to a fresh practice model.
        const QString path = QDir::toNativeSeparators(player->practiceCopy());
        if (auto *menu = shell.findChild<QMenu *>("recentModelsMenu"))
            for (auto *a : menu->actions())
                if (!ok && !path.isEmpty() && QFileInfo(a->toolTip()) == QFileInfo(path)) {
                    ok = true;
                    a->trigger();
                    break;   // the menu is rebuilt; the action is gone
                }
        if (!ok) *why = "File > Open recent does not list the practice model";
    } else if (op.contains("edit")) {
        ok = edit(op.value("edit").toObject(), why);
    } else if (op.contains("answer")) {
        ok = answer(s, op.value("answer"), why);
    } else {
        *why = "unknown operation";
    }
    QTest::qWait(60);
    QElapsedTimer ran;
    ran.start();
    if (ok && !finished(records, EngineLimit)) {
        *why = "the engine did not finish";
        ok = false;
    }
    // FIX-511: one line in the console is one command to the lesson. History's
    // own dump after it must not count as another one.
    if (const int told = int(events.mid(eventMark).count("engine.commandSucceeded")); ok && op.contains("console") && told > 1) {
        *why = QString("the lesson counted %1 commands for one line").arg(told);
        ok = false;
    }
    if (ran.elapsed() > 200) note(QString("the engine ran for %1 s after it").arg(ran.elapsed() / 1000.0, 0, 'f', 1));
    return ok;
}

bool Walk::step(int index, const QJsonObject &entry)
{
    const Step s = session().lesson().steps[index];
    const QString kind = Tutorial::Player::kindOf(s);
    const QString name = QString("%1 step %2 (%3, %4)").arg(lessonId).arg(index + 1).arg(s.instanceId, kind);
    wait([&] { return settled(); }, EngineLimit);
    if (player->hopping()) {
        rest();
        const QString offered = card->primaryButton()->text();
        check(offered == "Go to " + s.workspace && !player->ringTarget().isNull() && press()
                  && wait([&] { return !player->hopping(); }, 5000),
              name + ": the card goes to " + s.workspace);
    }
    present(name, player->viewedTarget());
    QString file = s.instanceId;
    file.replace(QRegularExpression("[^A-Za-z0-9_-]"), "-");
    check(Verify::captureWindow(&shell, out, QString("%1-%2-%3").arg(lessonId).arg(index + 1, 2, 10, QChar('0')).arg(file)),
          name + ": picture saved");
    QStringList texts{s.text};
    if (index > 0) texts << session().lesson().steps[index - 1].success;
    for (const auto &stop : s.stops) texts << stop.text;
    readValues(texts);
    backAndReturn(index);
    rest();

    auto run = [&](const char *part) {
        for (const auto &item : entry.value(QLatin1String(part)).toArray()) {
            QString why;
            const QString op = QString::fromUtf8(QJsonDocument(item.toObject()).toJson(QJsonDocument::Compact));
            if (!operate(index, item.toObject(), &why)) return check(false, name + ": " + part + " " + op + ": " + why);
            note(QString("%1 %2").arg(part, op));
        }
        return true;
    };
    eventMark = 0;
    if (needsWork(kind)) {
        if (!check(!entry.value("do").toArray().isEmpty(), name + ": the walk says what to do")) return false;
        if (!run("before")) return false;
        const bool early = checkAnswer(kind);
        check(!early && on(index) && completions.isEmpty(), name + ": it is still open before the work is done");
        if (!run("do")) return false;
        if (kind == "action" || kind == "challenge") {
            wait([&] { return !on(index); }, 10000);
        } else if (!check(checkAnswer(kind), name + ": the work passes its check")) {
            note("card: " + card->feedbackText());
            return false;
        }
    }
    const QString pressed = card->primaryButton()->text();
    if (on(index)) {
        for (int stop = 1; stop < s.stops.size(); ++stop) {
            press();
            if (!check(on(index) && session().stop() == stop, QString("%1: Next goes to stop %2").arg(name).arg(stop + 1))) return false;
            present(QString("%1 stop %2").arg(name).arg(stop + 1), player->viewedTarget());
            readValues({s.stops[stop].text});
        }
        if (kind != "action" && kind != "challenge") press();
        wait([&] { return !on(index); }, 3000);
    }
    // Exactly one completion, by the event the lesson names, one step on.
    QStringList by;
    for (const auto &c : std::as_const(completions)) by << QString("step %1 by %2").arg(c.first + 1).arg(c.second);
    const bool last = index + 1 == session().lesson().steps.size();
    const bool moved = last ? session().state() == Tutorial::Session::State::Finished : on(index + 1);
    const bool own = completions.size() == 1 && completions.first() == qMakePair(index, s.complete);
    if (!check(own && moved, name + ": it completes through " + s.complete + (own ? QString() : " (completed: " + by.join(", ") + ")"))) {
        note(QString("card button: %1 when pressed, %2 now").arg(pressed, card->primaryButton()->text()));
        note("feedback: " + player->feedback());
        return false;
    }
    expect(name, entry.value("expect").toObject());
    return true;
}

// "own:ID" plays the lesson on the model that is open, after its checkpoint.
void Walk::play(const QString &name)
{
    const bool own = name.startsWith("own:");
    const QString id = own ? name.mid(4) : name;
    QElapsedTimer clock;
    clock.start();
    lessonId = id;
    missingValues = valueTexts = returns = returnFailures = 0;
    log << "\n" << id << "\n";
    QFile file(walkFolder + id + ".json");
    QJsonParseError fault;
    const QJsonObject walk = file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll(), &fault).object() : QJsonObject();
    if (!check(walk.value("lesson").toString() == id, id + ": the walk file " + file.fileName() + " is readable")) return;
    // The STEP helper is an optional component (FIX-742).
    if (walk.value("needs").toString() == "evolver-cadimport" && Cad::cadHelperPath().isEmpty()) {
        log << "SKIP " << id << ": evolver-cadimport is not beside evolver-gui; EVOLVER_CADIMPORT can name it\n";
        return;
    }
    const auto *entry = Learn::bundled().find(id);
    // A lesson only the harness uses lies beside its walk file.
    const QString path = entry ? entry->path : QDir::current().absoluteFilePath(walkFolder + id + ".lesson.json");

    shell.selectWorkspace(Shell::Workspace::Evolve, Shell::WorkspaceReason::User);
    wait([&] { return settled(); }, EngineLimit);
    QString why;
    if (!check(shell.openTutorial(path, &why) && card->isVisible(), id + ": the lesson opens " + why)) return;
    const auto lesson = session().lesson();
    QStringList unknown;
    const auto steps = walk.value("steps").toObject();
    for (const auto &key : steps.keys())
        if (lesson.indexOf(key) < 0) unknown << key;
    check(unknown.isEmpty(), id + ": every step the walk names is in the lesson " + unknown.join(", "));
    rest();
    const QString start = card->primaryButton()->text();
    if (own) check(player->start(false, {}, Tutorial::RunOn::Own), id + ": it takes the open model");
    if (!check(start.startsWith("Start") && (own || press()) && wait([&] { return on(0); }, 30000), id + ": Start enters step 1")) {
        note(player->feedback());
        player->close();
        return;
    }
    bool finished = true;
    for (int i = 0; i < lesson.steps.size() && finished; ++i) {
        events.clear();
        completions.clear();
        finished = step(i, steps.value(lesson.steps[i].instanceId).toObject());
    }
    if (finished) readValues({lesson.steps.last().success});
    check(missingValues == 0, QString("%1: no live value is missing (%2 texts with values)").arg(id).arg(valueTexts));
    check(returnFailures == 0, QString("%1: Back then Return came back to the same step %2 times of %3").arg(id).arg(returns - returnFailures).arg(returns));
    if (finished) {
        check(session().completedCount() == lesson.steps.size() && card->primaryButton()->text() == (own ? "Keep the changes" : "Finish") && press() && !card->isVisible(),
              id + ": the closing card shows every step done and Finish closes it");
    } else {
        player->close();
    }
    note(QString("%1 took %2 s").arg(name).arg(clock.elapsed() / 1000.0, 0, 'f', 1));
}

void Walk::playTest(const QString &name, const QList<QJsonObject> &steps)
{
    lessonId = name;
    const int count = int(session().lesson().steps.size());
    if (!check(player->testing() && count == steps.size() && wait([&] { return on(0); }, 30000), QString("%1: the test is at step 1 of %2").arg(name).arg(count))) return;
    bool finished = true;
    for (int i = 0; i < count && finished; ++i) {
        events.clear();
        completions.clear();
        finished = step(i, steps[i]);
    }
    check(missingValues == 0 && returnFailures == 0, name + ": values and Return are right");
    if (finished) check(card->primaryButton()->text() == "Finish" && press() && !card->isVisible(), name + ": Finish closes it");
    else player->leave(false);
}

} // namespace

bool chooseInMenu(Shell &shell, const QString &actionId)
{
    auto *item = shell.findChild<QAction *>("action_" + actionId);
    QMenu *menu = nullptr;
    for (auto *o : item ? item->associatedObjects() : QList<QObject *>()) if (!menu) menu = qobject_cast<QMenu *>(o);
    if (!menu || !item->isEnabled()) return false;
    menu->popup(shell.mapToGlobal(QPoint(40, 60)));
    menu->setActiveAction(item);
    const bool ok = menu->isVisible() && menu->activeAction() == item;
    if (ok) QTest::keyClick(menu, Qt::Key_Return);
    menu->close();
    return ok;
}

bool walkTest(Shell &shell, Engine &engine, const QDir &out, const QString &name, const QList<QJsonObject> &steps)
{
    QFile file(out.filePath(name + "-walk.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    QTextStream log(&file);
    Walk walk(shell, engine, out, log);
    walk.playTest(name, steps);
    return walk.passed;
}

int walkLessons(Shell &shell, Engine &engine, const QString &directory, const QStringList &ids)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    shell.buildEditorWorkspace();
    if (!shell.tutorial || !shell.tutorial->card() || !shell.editorWorkspace) { log << "FAIL no tutorial player\nRESULT FAIL\n"; return 1; }
    const Tutorial::PresentationScope presentation("coach");
    shell.setProperty("historyStepDelay", 500);   // FIX-501, FIX-511: slow History
    Walk walk(shell, engine, out, log);
    walk.check(Walk::wait([&] { return walk.settled(); }, EngineLimit), "real engine ready with the start model");
    shell.resize(1600, 960);
    QTest::qWait(400);
    walk.check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(), "real Qt window exposed");
    shell.tutorial->practiceRoot = out.filePath("practice");
    QDir(shell.tutorial->practiceRoot).removeRecursively();
    appSettings().remove("tutorials/progress");
    // The learner agrees to replace a design and to save before Apply.
    shell.editorWorkspace->askYesNo = [](const QString &) { return true; };
    shell.confirmDiscard = [](const QString &) { return true; };
    // Save STL takes the name it suggests, when that is in the practice folder.
    StlExportController::of(&shell)->choosePath = [root = QDir(shell.tutorial->practiceRoot).absolutePath() + "/"](const QString &suggested) {
        return QFileInfo(suggested).absoluteFilePath().startsWith(root) ? suggested : QString();
    };
    // EVOLVER_WALK_ONLY: some of the route's lessons, for work on one of them.
    const QStringList only = qEnvironmentVariable("EVOLVER_WALK_ONLY").split(',', Qt::SkipEmptyParts);
    int played = 0;
    for (const auto &id : ids)
        if (only.isEmpty() || only.contains(id)) {
            walk.play(id);
            ++played;
            // FIX-746: without an engine every later lesson would wait for it in vain.
            if (!walk.check(!engine.failed, id + ": the engine still runs")) break;
        }
    walk.check(played > 0, QString("%1 of %2 lessons played").arg(played).arg(ids.size()));
    log << (walk.passed ? "RESULT PASS\n" : "RESULT FAIL\n");
    return walk.passed ? 0 : 1;
}

// The bundled lessons without a long solve, after the harness's own lesson,
// which holds the kinds they do not use: a tour, quizzes and a try step.
int verifyLearnWalkCurrent(Shell &shell, Engine &engine, const QString &directory)
{
    return walkLessons(shell, engine, directory,
                       {"walk-harness", "design-tour", "evolve-first-run", "evolve-predict", "evolve-transfer",
                        "editor-first-datafile", "editor-repair", "tube-first-step"});
}

// The lessons from the combined tour. The two with long private searches are
// last, so the rest of the route does not wait for them.
int verifyLearnWalkSplit(Shell &shell, Engine &engine, const QString &directory)
{
    return walkLessons(shell, engine, directory, {"tank-form", "cavity", "mesh-target", "spin", "export-solid", "sequences", "limit", "study-family"});
}

// The tutorials and fix guides of the first content batch (Tasks 29 to 36).
int verifyLearnWalkFirst(Shell &shell, Engine &engine, const QString &directory)
{
    return walkLessons(shell, engine, directory, {"converge", "refine", "stability", "hessian-step", "eigenmodes", "fix-up", "fix-vol", "fix-spike", "fix-hess", "fix-refine", "fix-load", "sessile", "catenoid", "bridge", "pendant", "tank", "fix-gen", "fix-wall"});
}

// The other tutorials on Evolve's own tools (Tasks 55 to 57).
int verifyLearnWalkEvolve(Shell &shell, Engine &engine, const QString &directory)
{
    return walkLessons(shell, engine, directory, {"own:undo-check", "own:select", "own:view", "undo-check", "select", "view", "export", "settings", "console", "hessian-opts", "topology"});
}

int verifyLearnWalkDesign(Shell &shell, Engine &engine, const QString &directory)
{
    return walkLessons(shell, engine, directory, {"sketch", "solid", "params", "fluid", "loads", "cad"});
}

// The studies: each runs a real sweep, solve or map, so the route is long.
int verifyLearnWalkStudy(Shell &shell, Engine &engine, const QString &directory)
{
    return walkLessons(shell, engine, directory, {"sweep", "results", "regime"});
}

// Datafiles by hand. The walk of `constraints` also compares the gradient of
// the learner's integrands with a finite difference of the energy.
int verifyLearnWalkEditor(Shell &shell, Engine &engine, const QString &directory)
{
    return walkLessons(shell, engine, directory, {"editor-nav", "constraints", "quantities"});
}

// Drops, joints, channels, tanks and foams. Each solved shape is checked against a balance of
// forces, an exact shape or a reference solution.
int verifyLearnWalkProblems(Shell &shell, Engine &engine, const QString &directory)
{
    return walkLessons(shell, engine, directory, {"inclined", "layers", "solder", "channel", "corner", "bubble", "vanes", "double", "foam", "spinning"});
}

// The agent and a research project. A scripted client attaches through the relay
// pipe, reads the learner's message, proposes a plan and carries it out.
int verifyLearnWalkAgent(Shell &shell, Engine &engine, const QString &directory)
{
    return walkLessons(shell, engine, directory, {"agent", "research"});
}
