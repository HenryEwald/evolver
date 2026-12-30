#pragma once
// D-297 Task 39: the tutorial maker, docked at the right of the live app. It
// edits one Learn::Draft and never touches the engine, the design or a file
// outside the user's own tutorials.
#include "learn/advice.h"
#include "learn/autosave.h"
#include "learn/library.h"
#include "learn/makerstep.h"

#include <QDockWidget>
#include <QPointer>
#include <functional>

class QLabel;
class QListWidget;
class QMessageBox;
class QPushButton;
class QScrollArea;
class QTabWidget;
class QTimer;
class QToolButton;

namespace Learn {

class MakerAbout;
class Picker;

// How the maker names a step kind and says when to use it, in menu order.
struct KindInfo {
    QString id, name, group, use, icon;
};
const QList<KindInfo> &kindInfos();
const KindInfo &kindInfo(const QString &id);

class MakerDock : public QDockWidget
{
public:
    // `root` is Player::practiceRoot: the library and the kept drafts are under it.
    MakerDock(const QString &root, QWidget *window);
    ~MakerDock() override;

    // Ways in. Each asks first when the open tutorial has unsaved changes, and
    // shows the dock. A file that cannot be read leaves the open one and says why.
    void make();
    void edit(const QString &lessonPath);   // one of the user's own
    void copy(const QString &lessonPath);   // saves a copy in the library, then opens it
    void recover(const QString &keptFile);  // from kept()

    bool save();
    void removed(const QString &id);   // it was deleted from the library
    bool unsaved();
    QString name() const;              // the title, or "Untitled"
    QByteArray revision();             // what Exit's consent covers; empty when saved
    void dropKept();                   // the app closes, and the user agreed to lose the changes
    Draft &draft() { return draft_; }
    const Library &library() const { return library_; }
    int step() const { return step_; } // the selected one, -1 when there is none
    void selectStep(int step);
    StepForm *form() const { return form_; }   // of the selected step; null when there is none
    void showTab(const QString &id);   // "steps", "about" or "check"
    QString shownTab() const;
    void takeFocus();                  // to the first field of what is shown; from the form to the list
    void say(const QString &text, bool problem = false);   // the line under the pages

    std::function<void()> saved;       // the library changed
    Picker *picker = nullptr;          // Pick on screen; its buttons are not there without it
    std::function<QJsonObject()> published;   // the engine's last state; empty without one
    GoalSource goals;                  // Design values and the outcomes seen, for goals
    // Test and Record call this as they start and end. Starting drops the outcomes seen before.
    void watchOutcomes(bool on);
    void commandDone(const QString &command);   // one the author sent, without an error
    ExerciseDesk desk;                 // the Editor and the engine for blanks and repairs
    AdviceApp app;                     // what only the app knows, for Check; `failed` is the desk's
    int errors() const { return errors_; }   // of the last check: they block Share
    // Test from a step on (MakerStage), and Record (RecordStage). Without one its buttons are not there.
    std::function<void(int from)> test;
    std::function<void()> record;
    std::function<void()> share;           // the draft, saved and without errors
    std::function<void()> stopRecord;      // puts the steps in the draft; does nothing when not recording
    // The list of what was recorded takes the place of the pages.
    void setRecording(bool on);
    bool recording() const { return recording_; }
    QListWidget *recordList() const { return recorded_; }
    std::function<QString()> chooseFile;   // replaces the file dialog in checks

    static constexpr int DefaultWidth = 400;

protected:
    void closeEvent(QCloseEvent *) override;
    void changeEvent(QEvent *) override;
    bool event(QEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;

private:
    void build();
    QWidget *buildSteps();
    void whenSafe(const QString &what, std::function<void()> then);
    void opened(const QString &savedId, bool toSteps);
    void refresh();
    void refreshForm();
    void fitWidth();
    void refreshCheck();
    bool shortcut(QEvent *event);
    void choosePractice();
    void addStep(const QString &kind);
    void moveStep(int to);
    void removeStep();

    Draft draft_;
    Library library_;
    Autosave autosave_;
    QString savedId_;                  // the library folder it is saved in; empty for a new one
    int step_ = -1;
    int errors_ = 0;
    bool filling_ = false, closing_ = false, recording_ = false;
    QPointer<QMessageBox> asking_;
    QTimer *keep_ = nullptr, *recheck_ = nullptr;

    QLabel *title_ = nullptr, *message_ = nullptr, *none_ = nullptr;
    QToolButton *undo_ = nullptr, *redo_ = nullptr;
    QToolButton *testHere_ = nullptr, *share_ = nullptr;
    QToolButton *up_ = nullptr, *down_ = nullptr, *duplicate_ = nullptr, *delete_ = nullptr;
    QPushButton *test_ = nullptr, *record_ = nullptr, *save_ = nullptr;
    QTabWidget *tabs_ = nullptr;
    QListWidget *steps_ = nullptr, *checks_ = nullptr, *recorded_ = nullptr;
    MakerAbout *about_ = nullptr;
    QScrollArea *formScroll_ = nullptr;
    StepForm *form_ = nullptr;
};

} // namespace Learn
