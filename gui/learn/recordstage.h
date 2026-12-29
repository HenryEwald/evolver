#pragma once
// D-297 Task 47: Record in the tutorial maker. It watches what the author does
// in the app, feeds Learn::Recorder and puts the steps in the draft when it
// stops. An application event filter tells one press, key or commit from the
// next; only the control's id and its committed value are kept, never a key or
// a position of the pointer. It changes nothing and sends nothing.
#include "learn/recorder.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <memory>

class QAction;
class QLabel;
class QMenu;
class QToolBar;
class QToolButton;
class Shell;

namespace Learn {

class MakerDock;

class RecordStage : public QObject
{
public:
    // A child of the maker; it sets the maker's `record` and `stopRecord`.
    RecordStage(Shell &shell, MakerDock &maker);

    void start();
    void stop();   // the steps go into the draft, as one change
    void pause(bool on);
    bool recording() const { return recording_; }
    const Recorder &recorder() const { return recorder_; }

    // From Shell. actionStarts gives the turn for actionRefused, 0 when it is not recorded.
    int actionStarts(const QString &id, const QString &title, const QString &origin);
    void actionRefused(int turn, const QString &title);
    void commandSent(const QString &origin, const QString &command);
    void commandFinished(const QString &outcome);
    void designEdited(const QString &what);
    void workspaceShown(const QString &from, const QString &to);

protected:
    bool eventFilter(QObject *, QEvent *) override;

private:
    // A control the author has used, and its last press, key or commit.
    struct Seen {
        int turn = 0;
        bool fresh = false;
        QString target, workspace;
        QPointer<QObject> watch;
    };
    using SeenPtr = std::shared_ptr<Seen>;

    bool own(QWidget *) const;     // the maker, the Record bar or Learn
    bool live() const;             // the author's last press is still being carried out
    QString workspaceName() const;
    QString targetFor(QWidget *) const;
    void nextTurn(QWidget *control, bool own);
    void gesture(QWidget *widget, bool locate);
    void mark(QWidget *control, bool locate);   // the press of this turn was on it
    SeenPtr attach(QWidget *control);
    void watchField(QWidget *control, const SeenPtr &seen);
    void attachMenu(QMenu *);
    void use(const SeenPtr &seen, const QString &value);
    void add(const RecordEvent &);
    void show();

    Shell &shell_;
    MakerDock &maker_;
    Recorder recorder_;
    bool recording_ = false, paused_ = false, own_ = false, handling_ = false;
    int turn_ = 0;
    QElapsedTimer quiet_;           // since the last press was carried out
    int lastType_ = 0;
    quint64 lastTime_ = 0;
    QPointer<QWidget> control_;     // of the last press; null when it has none
    QHash<QObject *, SeenPtr> seen_;
    QObject *connections_ = nullptr;   // owns the watches and what they are connected to
    void colourBar();   // the text stays readable on the accent of each theme
    QToolBar *bar_ = nullptr;
    QLabel *label_ = nullptr;
    QToolButton *pause_ = nullptr;
};

} // namespace Learn
