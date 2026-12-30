// D-297 Task 42: the maker's forms for quizzes and predictions, as part of the
// route learn-maker. Each question is typed into its form, saved and played:
// first a wrong answer, then the right one.
#include "verify_learnforms.h"

#include "engine.h"
#include "learn/maker.h"
#include "learn/makerstep.h"
#include "learn/stepchoices.h"
#include "shell.h"
#include "tutorial/card.h"
#include "tutorial/player.h"
#include "verifycapture.h"
#include "viewport.h"

#include <QAbstractButton>
#include <QAction>
#include <QComboBox>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QtTest/QTest>

// The page fits, Tab goes down it, and there are pictures of both schemes.
void lookAtForm(Shell &shell, const QDir &out, const std::function<bool(bool, const QString &)> &check, const QString &name, const QString &focus)
{
    QTest::qWait(60);
    auto maker = shell.maker();
    auto form = maker->form();
    QString wrong;
    QWidget *last = nullptr, *first = form->findChild<QWidget *>("makerStepTitle");
    int fields = 0;
    for (auto w = first; w; w = w->nextInFocusChain()) {
        if (w == first && last) break;
        if (!form->isAncestorOf(w) || !w->isVisible() || !(w->focusPolicy() & Qt::TabFocus) || w->focusProxy()) continue;
        const auto top = [form](QWidget *x) { return x->mapTo(form, QPoint()).y(); };
        if (last && top(w) + w->height() <= top(last)) wrong += " " + last->objectName() + ">" + w->objectName();
        last = w;
        ++fields;
    }
    check(wrong.isEmpty() && fields > 10, QString("%1: Tab goes down its %2 fields%3").arg(name).arg(fields).arg(wrong));
    check(maker->findChild<QScrollArea *>("makerFormScroll")->horizontalScrollBar()->maximum() == 0, name + ": the form does not scroll sideways");
    form->focusField(focus);
    for (int theme : {1, 2}) {
        if (auto scheme = shell.findChild<QAction *>("themeScheme" + QString::number(theme))) scheme->trigger();
        QTest::qWait(120);
        form->grab().save(out.filePath("form-" + name + (theme == 1 ? "-dark.png" : "-light.png")));   // all of it, also below the fold
    }
}

void verifyLearnForms(Shell &shell, Engine &engine, const QDir &out, const std::function<bool(bool, const QString &)> &check)
{
    const auto wait = [](auto done, int limit = 5000) {
        QElapsedTimer clock;
        clock.start();
        while (!done() && clock.elapsed() < limit) QTest::qWait(20);
        return bool(done());
    };
    auto maker = shell.maker();
    maker->make();
    auto &draft = maker->draft();
    draft.setLessonField("title", "Ask me");
    maker->chooseFile = [] { return QFileInfo("fe/mound.fe").absoluteFilePath(); };
    maker->findChild<QPushButton *>("makerPracticeChoose")->click();
    maker->showTab("steps");

    // The nth shown widget of a name in the form.
    const auto find = [&](const QString &name, int n = 0) -> QWidget * {
        QWidget *found = nullptr;
        // A field made just now is shown in the next turn.
        wait([&] {
            int k = n;
            for (auto w : maker->form()->findChildren<QWidget *>(name))
                if (!found && w->isVisible() && !k--) found = w;
            return found != nullptr;
        }, 500);
        if (!found) check(false, name + " is in the form");
        return found;
    };
    const auto type = [&](const QString &name, const QString &text, int n = 0) {
        auto w = find(name, n);
        if (!w) return;
        w->setFocus();
        QTest::keyClicks(w, text);
    };
    const auto click = [&](const QString &name, int n = 0) {
        if (auto b = qobject_cast<QAbstractButton *>(find(name, n))) { b->setFocus(); b->click(); QTest::qWait(30); }
    };
    const auto choose = [&](const QString &name, const QString &id) {
        auto box = qobject_cast<QComboBox *>(find(name));
        const int i = box ? box->findData(id) : -1;
        if (!check(i >= 0, name + " offers " + id)) return;
        box->setCurrentIndex(i);
        emit box->activated(i);
        QTest::qWait(30);
    };
    const auto now = [&] { return draft.step(maker->step()); };
    const auto quiz = [&] { return now().value("quiz").toObject(); };
    const auto text = [](const QJsonValue &v) { return QString::fromUtf8(QJsonDocument(QJsonObject{{"is", v}}).toJson(QJsonDocument::Compact)); };
    const auto add = [&](const QString &kind, const QString &title) {
        maker->findChild<QAction *>("makerAdd_" + kind)->trigger();
        type("makerStepTitle", title);
        type("makerStepText", "Think first.");
    };
    const auto look = [&](const QString &name) { lookAtForm(shell, out, check, name, name == "predict" ? "predict.value" : "quiz.type"); };
    const auto field = [&](const QString &path, const QString &object) {
        maker->form()->focusField(path);
        return shell.focusWidget() && shell.focusWidget()->objectName() == object;
    };

    // One right answer.
    add("quiz", "Shape");
    check(quiz().value("type") == "single" && maker->form()->findChildren<QLineEdit *>("makerChoiceText").size() == 2, "a new quiz has one right answer and two choices");
    type("makerQuizQuestion", "Which shape has the least area?");
    type("makerChoiceText", "A cube", 0);
    type("makerChoiceText", "A sphere", 1);
    click("makerChoiceAdd");
    check(shell.focusWidget() == find("makerChoiceText", 2), "Add choice leads to the new one");
    type("makerChoiceText", "A cone", 2);
    click("makerChoiceRight", 0);
    click("makerChoiceRight", 1);
    check(maker->form()->findChildren<QPlainTextEdit *>("makerChoiceWhy").size() == 3 && find("makerChoiceWhy", 1)->accessibleName().contains("3"),
          "each wrong choice has a Why not, the right one has none");
    type("makerChoiceWhy", "Its corners cost area.", 0);
    type("makerQuizExplanation", "Every other shape has more.");
    const auto why = [](const char *t, const QString &w) { return QJsonObject{{"text", t}, {"feedback", w}}; };
    const QJsonObject single{{"type", "single"}, {"question", "Which shape has the least area?"}, {"explanation", "Every other shape has more."},
        {"choices", QJsonArray{why("A cube", "Its corners cost area."), QJsonObject{{"text", "A sphere"}, {"correct", true}}, QJsonObject{{"text", "A cone"}}}}};
    check(quiz() == single, "the question holds what was typed: " + text(quiz()));
    click("makerChoiceRemove", 2);
    check(quiz().value("choices").toArray().size() == 2, "a choice is removed");
    draft.undoStack()->undo();
    check(quiz() == single && qobject_cast<QAbstractButton *>(find("makerChoiceRight", 1))->isChecked(), "and Undo brings it back, with the right one marked");
    check(field("quiz.choices[0].feedback", "makerChoiceWhy") && field("quiz.question", "makerQuizQuestion") && field("quiz.choices[2].text", "makerChoiceText"),
          "a problem in Check leads to its field");
    look("single");

    // Several.
    add("quiz", "Forces");
    choose("makerQuizType", "multi");
    type("makerQuizQuestion", "Which are energies?");
    type("makerChoiceText", "Surface tension", 0);
    type("makerChoiceText", "Volume", 1);
    click("makerChoiceAdd");
    type("makerChoiceText", "Gravity", 2);
    click("makerChoiceRight", 0);
    click("makerChoiceRight", 2);
    type("makerChoiceWhy", "Volume is a constraint.");
    check(quiz().value("choices").toArray() == QJsonArray({QJsonObject{{"text", "Surface tension"}, {"correct", true}}, why("Volume", "Volume is a constraint."),
                                                           QJsonObject{{"text", "Gravity"}, {"correct", true}}}), "two choices are right: " + text(quiz().value("choices")));
    look("multi");

    // A number.
    add("quiz", "Radius");
    choose("makerQuizType", "numeric");
    check(!quiz().contains("choices"), "a number has no choices");
    draft.undoStack()->undo();
    check(quiz().value("type") == "single" && quiz().contains("choices") && find("makerChoiceText"), "one Undo brings the choices back");
    draft.undoStack()->redo();
    type("makerQuizQuestion", "How far is it across?");
    type("makerQuizAnswer", "-");
    check(!quiz().contains("answer") && static_cast<QLineEdit *>(find("makerQuizAnswer"))->text() == "-", "a sign alone is not a number yet and stays");
    static_cast<QLineEdit *>(find("makerQuizAnswer"))->clear();
    type("makerQuizAnswer", "2.50e0x");
    check(static_cast<QLineEdit *>(find("makerQuizAnswer"))->text() == "2.50e0" && quiz().value("answer") == 2.5, "a number stays as it is typed, and letters are refused");
    type("makerQuizTolerance", "0.05");
    type("makerQuizUnits", "mm");
    click("makerWrongAdd");
    type("makerWrongAnswer", "1.25");
    type("makerWrongWhy", "That is the radius.");
    check(quiz() == QJsonObject{{"type", "numeric"}, {"question", "How far is it across?"}, {"answer", 2.5}, {"tolerance", 0.05}, {"units", "mm"},
                                {"feedback", QJsonArray{QJsonObject{{"value", 1.25}, {"text", "That is the radius."}}}}}, "a number with its tolerance, units and a wrong answer: " + text(quiz()));
    look("numeric");

    // A place.
    add("quiz", "Place");
    draft.setField(maker->step(), "target", "evolve.viewport");
    choose("makerQuizType", "hotspot");
    check(now().value("workspace") == "Evolve" && now().value("requires") == "model" && !now().contains("target")
              && !maker->form()->findChild<QWidget *>("makerStepControl")->isVisible(), "a place is in the Evolve view, and the step has no control of its own");
    type("makerQuizQuestion", "Click the free surface.");
    choose("makerPlaceRight", "free-surface");
    check(maker->form()->findChildren<QPlainTextEdit *>("makerPlaceWhy").size() == 3 && !maker->form()->findChildren<QPlainTextEdit *>("makerPlaceWhy")[1]->isVisible(),
          "the other places have a Why not");
    type("makerPlaceWhy", "That is its edge.", 0);
    look("place");

    // Gaps.
    add("quiz", "Formula");
    choose("makerQuizType", "blank");
    type("makerQuizQuestion", "Complete it.");
    type("makerGapText", "Area = ");
    click("makerGapAdd");
    check(shell.focusWidget() && shell.focusWidget()->objectName() == "makerGapAnswer", "Add gap leads to its answer");
    type("makerGapAnswer", "4");
    auto sentence = static_cast<QPlainTextEdit *>(find("makerGapText"));
    check(sentence->toPlainText() == "Area = {gap1}" && quiz().value("text") == "Area = {{blank:gap1}}", "the gap is in the sentence: " + sentence->toPlainText());
    sentence->moveCursor(QTextCursor::End);
    type("makerGapText", " pi R^2 is the ");
    click("makerGapAdd");
    type("makerGapAnswer", "surface", 2);   // the first gap shows a second line
    type("makerGapAnswer", "Area", 3);
    click("makerWrongAdd", 1);
    type("makerWrongAnswer", "volume");
    type("makerWrongWhy", "A volume goes with R^3.");
    const auto blanks = quiz().value("blanks").toArray();
    check(quiz().value("text") == "Area = {{blank:gap1}} pi R^2 is the {{blank:gap2}}"
              && blanks == QJsonArray({QJsonObject{{"id", "gap1"}, {"label", "Gap 1"}, {"check", QJsonObject{{"type", "integer"}, {"accept", QJsonArray{"4"}}, {"case", "insensitive"}}}},
                                       QJsonObject{{"id", "gap2"}, {"label", "Gap 2"}, {"check", QJsonObject{{"type", "token"}, {"accept", QJsonArray{"surface", "Area"}}, {"case", "insensitive"}}},
                                                   {"feedback", QJsonArray{QJsonObject{{"answer", "volume"}, {"text", "A volume goes with R^3."}}}}}}),
          "two gaps, one a whole number: " + text(blanks));
    click("makerGapAdd");
    click("makerGapRemove", 2);
    check(quiz().value("blanks").toArray() == blanks && !sentence->toPlainText().contains("gap3"), "a gap is removed with its place in the sentence");
    look("gaps");

    // A prediction, on the model that is open now.
    add("predict", "Energy");
    const QString energy = engine.stateValues.value("total_energy").toString();
    auto value = qobject_cast<QComboBox *>(find("makerPredictValue"));
    value->setFocus();
    check(value->count() >= 2 && value->currentText() == "Total energy: " + QString::number(energy.toDouble(), 'g', 6), "a value is listed with what it is now: " + value->currentText());
    choose("makerPredictValue", "total_area");
    check(now().value("predict").toObject().value("label") == "Total area", "its name comes with it");
    choose("makerPredictValue", "total_energy");
    type("makerPredictQuestion", "Twenty iterations make the energy...");
    type("makerPredictWhy", "Each iteration goes downhill.", 0);
    type("makerPredictWhy", "The step was too large.", 1);
    type("makerPredictWhy", "It had settled.", 2);
    type("makerPredictDiscussion", "Which way does an iteration move?");
    click("makerPredictChoice", 2);
    auto digits = qobject_cast<QSpinBox *>(find("makerPredictDigits"));
    check(digits->text() == "All", "every digit is compared at first");
    digits->setValue(5);
    check(now().value("predict").toObject() == QJsonObject{{"value", "total_energy"}, {"label", "Total energy"}, {"question", "Twenty iterations make the energy..."},
              {"choices", QJsonArray({"decrease", "increase"})}, {"digits", 5}, {"discussion", "Which way does an iteration move?"},
              {"explain", QJsonObject{{"decrease", "Each iteration goes downhill."}, {"increase", "The step was too large."}, {"unchanged", "It had settled."}}}},
          "a prediction holds what was typed: " + text(now().value("predict")));
    check(field("predict.explain.increase", "makerPredictWhy") && field("predict.discussion", "makerPredictDiscussion"), "its problems lead to their fields");
    look("predict");

    QStringList faults;
    for (const auto &d : draft.check()) faults << d.text();
    check(draft.stepCount() == 6 && faults.isEmpty(), "the six steps have no problem: " + faults.join("; "));
    shell.resizeDocks({maker}, {maker->minimumWidth()}, Qt::Horizontal);
    for (int i = 0; i < draft.stepCount(); ++i) {
        maker->selectStep(i);
        QTest::qWait(60);
        check(maker->findChild<QScrollArea *>("makerFormScroll")->horizontalScrollBar()->maximum() == 0, QString("form %1 fits at %2 px").arg(i + 1).arg(maker->width()));
    }

    // Play them.
    check(maker->save(), "it is saved");
    maker->close();
    auto player = shell.tutorial;
    QString problem;
    if (!check(shell.openTutorial(player->practiceRoot + "/library/ask-me/lesson.json", &problem), "it can be played " + problem)) return;
    auto card = player->card();
    const auto settled = [&] { return engine.ready && !engine.busy() && engine.inputContext().isEmpty() && engine.haveState; };
    const auto press = [&] {
        QTest::qWait(80);
        auto b = card->primaryButton();
        if (!check(b && b->isVisible() && b->isEnabled(), "the card's main button can be pressed")) return;
        QTest::mouseClick(b, Qt::LeftButton);
        QTest::qWait(80);
    };
    const auto at = [&](int step) { return player->session().current() == step; };
    const auto answer = [&](const QString &object) {
        auto b = card->findChild<QAbstractButton *>(object);
        if (check(b && b->isVisible(), object + " is on the card")) QTest::mouseClick(b, Qt::LeftButton, {}, QPoint(10, b->height() / 2));
    };
    const auto enter = [&](const QString &object, const QString &t) {
        auto e = card->findChild<QLineEdit *>(object);
        if (!check(e && e->isVisible(), object + " is on the card")) return;
        e->setFocus();
        e->clear();
        QTest::keyClicks(e, t);
    };
    const auto says = [&](bool right, const QString &t, const QString &what) {
        check(player->quizPassed() == right && card->feedbackText().contains(t), what + ": " + card->feedbackText());
        if (!right) Verify::captureWindow(&shell, out, "play-" + QString::number(player->session().current() + 1));
    };
    press();
    check(wait([&] { return settled() && at(0); }, 20000) && wait([&] { return shell.viewport->hasSnapshot(); }, 8000), "Start opens the practice model");

    answer("tutorialQuizChoice_0");
    press();
    says(false, "Its corners cost area.", "the wrong choice says why not");
    answer("tutorialQuizChoice_1");
    press();
    says(true, "Every other shape has more.", "the right one explains itself");
    press();

    check(at(1), "the second question comes");
    answer("tutorialQuizChoice_0");
    answer("tutorialQuizChoice_1");
    press();
    says(false, "Volume is a constraint.", "one wrong choice of two says why not");
    answer("tutorialQuizChoice_1");
    answer("tutorialQuizChoice_2");
    press();
    says(true, "Correct", "both right ones pass");
    press();

    check(at(2) && card->findChild<QLabel *>("tutorialQuizUnits") && card->findChild<QLabel *>("tutorialQuizUnits")->text().startsWith("mm"), "the number shows its units");
    enter("tutorialQuizNumber", "1.26");
    press();
    says(false, "That is the radius.", "an expected wrong number says why not");
    enter("tutorialQuizNumber", "2.46 mm");
    press();
    says(true, "Correct", "a number within the tolerance passes, with its units");
    press();

    check(at(3), "the place comes");
    wait([&] { return settled() && shell.workspace() == Shell::Workspace::Evolve && !player->targetRect("evolve.viewport").isEmpty(); }, 5000);
    QTest::qWait(400);
    const QRect view = player->targetRect("evolve.viewport");
    const auto place = [&](const QString &id) {
        for (int pitch : {48, 16, 6})
            for (int y = view.top() + pitch / 2; y < view.bottom(); y += pitch)
                for (int x = view.left() + pitch / 2; x < view.right(); x += pitch)
                    if (shell.tutorialRegionAt("evolve.viewport", {x, y}) == id) return player->hotspotClick({x, y});
        return false;
    };
    check(place("contact-line"), "the view has a contact line");
    says(false, "That is its edge.", "the wrong place says why not");
    check(place("free-surface"), "the view has a free surface");
    says(true, "Correct", "the right place passes");
    press();

    check(at(4), "the gaps come");
    enter("tutorialCardBlank_gap1", "04");
    enter("tutorialCardBlank_gap2", "Volume");
    press();
    says(false, "A volume goes with R^3.", "a wrong word says why not");
    enter("tutorialCardBlank_gap2", "AREA");
    press();
    says(true, "Correct", "04 is 4 and capitals do not count");
    press();

    check(at(5), "the prediction comes");
    const auto run = [&] {
        wait(settled, 10000);
        shell.findChild<QAction *>("runAction")->trigger();
        wait([&] { return settled() && !player->predictionAfter().isEmpty(); }, 20000);
        QTest::qWait(100);
        auto label = card->findChild<QLabel *>("tutorialCardPredictResult");
        return label ? label->text() : QString();
    };
    check(!card->findChild<QWidget *>("tutorialCardPredict_unchanged"), "only the offered choices are on the card");
    answer("tutorialCardPredict_increase");
    press();
    QString result = run();
    check(!player->predictionPassed() && result.contains("Which way does an iteration move?"), "a wrong prediction gives something to think about: " + result);
    Verify::captureWindow(&shell, out, "play-6");
    check(player->retryPrediction() && wait([&] { return settled() && player->prediction().isEmpty(); }, 20000), "another try starts on a fresh copy");
    QTest::qWait(300);
    answer("tutorialCardPredict_decrease");
    press();
    result = run();
    check(player->predictionPassed() && result.contains("Each iteration goes downhill."), "the right one says why: " + result);
    press();
    check(player->session().state() == Tutorial::Session::State::Finished, "the tutorial is done");
    player->close();
}
