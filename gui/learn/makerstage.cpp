#include "learn/makerstage.h"

#include "learn/library.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "learn/maker.h"
#include "learn/package.h"
#include "learn/learnwindow.h"
#include "learn/picker.h"
#include "shell.h"
#include "tutorial/card.h"
#include "tutorial/coach.h"
#include "tutorial/coachplace.h"
#include "tutorial/player.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

namespace Learn {

MakerStage::MakerStage(Shell &shell, MakerDock &maker) : QObject(&maker), shell_(shell), maker_(maker)
{
    maker_.test = [this](int from) { test(from); };
    if (maker_.picker) maker_.picker->starting = [this] {
        if (card_) card_->hide();
        if (ring_) ring_->hide();
    };
    // The card follows the draft, the workspace and the control it points at.
    timer_ = new QTimer(this);
    timer_->setInterval(150);
    connect(timer_, &QTimer::timeout, this, [this] { follow(); });
    timer_->start();
    shell_.tutorial->testEnded = [this](int step) {
        // In a later turn: the run is still closing.
        QTimer::singleShot(0, this, [this, step] { ended(step); });
    };
}

void MakerStage::follow()
{
    auto *player = shell_.tutorial;
    const int step = maker_.step();
    const bool show = maker_.isVisible() && !maker_.recording() && step >= 0 && maker_.shownTab() == "steps" && !player->active() && !player->cardOpen()
                      && !QApplication::activeModalWidget() && !(maker_.picker && maker_.picker->active())
                      && !(shell_.learnWindow && shell_.learnWindow->isVisible());
    if (!show) {
        if (card_) card_->hide();
        if (ring_) ring_->hide();
        return;
    }
    if (!card_) {
        ring_ = new Tutorial::Coach(&shell_);
        ring_->setObjectName("makerOverlay");
        card_ = new Tutorial::Card(&shell_, [this](const QString &field, const QString &text) {
            maker_.draft().setField(shownStep_, field, text);
        });
        for (QWidget *w : {static_cast<QWidget *>(card_->titleEdit()), static_cast<QWidget *>(card_->textEdit())})
            w->installEventFilter(&maker_);   // Ctrl+Z, Ctrl+Y and Ctrl+S are the maker's
    }
    const QJsonObject s = maker_.draft().step(step);
    shownStep_ = step;
    card_->setStep(step + 1, maker_.draft().stepCount(), s.value("kind").toString(), double(step) / maker_.draft().stepCount());
    card_->setTitle(s.value("title").toString());
    card_->setText(s.value("text").toString());

    QString target = s.value("target").toString();
    if (target.isEmpty()) target = s.value("stops").toArray().first().toObject().value("target").toString();
    const QString workspace = shell_.workspace() == Shell::Workspace::Editor ? "Editor"
                              : shell_.workspace() == Shell::Workspace::Design ? "Design" : "Evolve";
    const QString wanted = s.value("workspace").toString();
    const QRect at = target.isEmpty() || (!wanted.isEmpty() && wanted != workspace) ? QRect() : player->targetRect(target);

    // Clear of the maker's own column.
    QRect bounds = shell_.rect().adjusted(12, 12, -12, -12);
    if (!maker_.isFloating()) {
        const QRect dock(maker_.mapTo(&shell_, QPoint(0, 0)), maker_.size());
        if (dock.center().x() > bounds.center().x()) bounds.setRight(dock.left() - 12);
        else bounds.setLeft(dock.right() + 12);
    }
    const bool first = !card_->isVisible();
    if (first) card_->show();
    card_->fitHeight(shell_.height() - 24);
    card_->adjustSize();
    const QString key = QString("%1|%2|%3x%4|%5|%6").arg(step).arg(workspace).arg(card_->width()).arg(card_->height())
                            .arg(bounds.left()).arg(bounds.right());
    // A card the author dragged stays put until the workspace changes.
    if (!card_->draggedFor().isEmpty() && card_->draggedFor() != workspace) card_->clearDrag();
    if (card_->draggedFor().isEmpty() && (first || key != placed_ || at != placedTarget_)) {
        Tutorial::CardRequest q;
        q.bounds = bounds;
        q.target = at;
        q.card = card_->size();
        // Without a control it waits in a corner, clear of the work.
        card_->move(at.isNull() ? QPoint(bounds.left(), bounds.bottom() - card_->height()) : Tutorial::placeCard(q).rect.topLeft());
        placed_ = key;
        placedTarget_ = at;
    }
    card_->setDragKey(workspace);
    QList<Tutorial::Coach::Ring> rings;
    if (!at.isNull()) rings << Tutorial::Coach::Ring{at, 0, true};
    ring_->setScene(rings, {}, Tutorial::Coach::ScrimPolicy::None);
    ring_->show();
    ring_->raise();
    card_->raise();
}

// ---- Test --------------------------------------------------------------------

void MakerStage::test(int from)
{
    auto *player = shell_.tutorial;
    if (player->active()) return maker_.say("Close the tutorial that is running, then test.", true);
    if (maker_.stopRecord) maker_.stopRecord();
    auto &draft = maker_.draft();
    if (!draft.stepCount()) return maker_.say("Add a step, then test.", true);
    // The test plays a copy of the draft as it is now, saved or not.
    const QString folder = player->practiceRoot + "/testing-source";
    QDir(folder).removeRecursively();
    QJsonObject lesson = draft.lesson();
    QByteArray json = draft.toJson();
    if (lesson.value("id").toString().isEmpty()) {
        auto object = QJsonDocument::fromJson(json).object();
        object.insert("id", "maker-test");
        json = QJsonDocument(object).toJson();
    }
    auto files = usedFiles(draft);
    files.insert("lesson.json", json);
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        const QString path = folder + "/" + it.key();
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(*it) != it->size())
            return maker_.say("The test copy could not be written: " + file.errorString(), true);
    }
    QString why;
    if (!player->test(folder + "/lesson.json", from, &why)) {
        maker_.say("It cannot be tested yet: " + why, true);
        return;
    }
    maker_.say({});
    maker_.watchOutcomes(true);
    maker_.hide();
    follow();
    bar_ = new QToolBar("Testing", &shell_);
    bar_->setObjectName("makerTestBar");
    bar_->setMovable(false);
    bar_->toggleViewAction()->setEnabled(false);
    auto *label = new QLabel("Testing");
    label->setObjectName("makerTestLabel");
    label->setStyleSheet("padding: 0 10px;");
    bar_->addWidget(label);
    auto *stop = new QToolButton;
    stop->setObjectName("makerTestStop");
    stop->setText("Stop");
    stop->setToolTip("Stop the test and go back to the maker");
    stop->setAccessibleName("Stop testing");
    stop->setProperty("onAccent", true);
    connect(stop, &QToolButton::clicked, this, [this] { shell_.tutorial->leave(false); });
    bar_->addWidget(stop);
    bar_->setStyleSheet("QToolBar { background: palette(highlight); } QLabel, QToolButton { color: palette(highlighted-text); font-weight: bold; }");
    shell_.addToolBar(Qt::TopToolBarArea, bar_);
    player->testBar = bar_;
    bar_->raise();
}

void MakerStage::ended(int step)
{
    if (bar_) {
        shell_.removeToolBar(bar_);
        bar_->setObjectName({});
        bar_->deleteLater();
        bar_ = nullptr;
    }
    // The learner's copies are of the test only: the next one makes them again.
    if (auto *ide = shell_.editorWorkspace) {
        const QString folder = QDir::cleanPath(QFileInfo(shell_.tutorial->practiceRoot + "/testing").absoluteFilePath()) + "/";
        for (int i = ide->documentCount() - 1; i >= 0; --i) {
            const QString path = ide->pathAt(i);
            if (path.isEmpty() || !QDir::cleanPath(QFileInfo(path).absoluteFilePath()).startsWith(folder, Qt::CaseInsensitive)) continue;
            ide->editorAt(i)->setModified(false);   // so that closing does not ask
            ide->closeDocument(i);
        }
    }
    maker_.watchOutcomes(false);
    maker_.show();
    maker_.raise();
    shell_.keepMakerColumn();
    maker_.showTab("steps");
    maker_.selectStep(step);
}

} // namespace Learn
