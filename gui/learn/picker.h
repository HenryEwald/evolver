#pragma once
// D-297 Task 41: pick a control on screen. While it is active an application
// event filter outlines what is under the pointer and says its name. Clicks,
// keys and hover go nowhere else, so picking changes neither the app nor its
// documents.
//   - Click picks. A button that only opens a menu opens it, as do the arrow of
//     a split button and Ctrl+click on any button with a menu.
//   - Wheel up or Up takes what is around the control, wheel down or Down goes back.
//   - With Ctrl held, scrolling, tabs and the workspace bar work as usual.
//   - Esc or a right click cancels.
#include <QList>
#include <QObject>
#include <QPointer>
#include <QRect>
#include <QString>
#include <QTimer>
#include <functional>

class QAction;
class QMenu;
class QWheelEvent;
class QWidget;
namespace Help { class HelpFilter; }
namespace Ide { class FeEditor; }

namespace Learn {

struct Picked {
    QString target;   // what a step can name; empty when cancelled
    QString name;     // as the maker shows it
};

class Picker : public QObject
{
public:
    struct Host {
        QWidget *window = nullptr;
        Help::HelpFilter *help = nullptr;
        // Public reports pick only catalog entries. Leave their floating
        // controls interactive and allow tab and scroll navigation directly.
        QWidget *reportBar = nullptr;
        std::function<Ide::FeEditor *()> editor;   // the document the Editor shows
        // The Design shape at a screen position: its name and its outline on screen.
        std::function<bool(const QPoint &global, QString *name, QRect *outline)> shapeAt;
    };
    Picker(const Host &host, QObject *parent);
    ~Picker() override;

    void start(std::function<void(Picked)> done);
    void cancel();   // calls `done` with an empty target
    bool active() const { return active_; }
    std::function<void()> starting;   // takes off the screen what is in the way
    QPointer<QWidget> leaveOut;   // cannot be picked: the maker

    // What is outlined now, and what the label beside the pointer says.
    Picked current() const;
    QString labelText() const;
    QWidget *outline() const { return outline_; }

    // The target by which a tutorial finds this control; empty when it has none.
    QString targetOf(QWidget *) const;
    QString targetOf(QAction *) const;
    QString rowOf(QWidget *hit, QWidget **row) const;   // of the Inspector, by its key

protected:
    bool eventFilter(QObject *, QEvent *) override;

private:
    struct Spot {
        Picked what;
        QPointer<QWidget> window;   // the top-level window it is in
        QRect rect;                 // on screen
    };
    bool tail(QEvent *);
    void hover(QWidget *receiver, const QPoint &global, bool again = false);
    void refreshSoon();
    void step(int by);
    void show();
    void finish(const Picked &);
    void collect(QWidget *hit, const QPoint &global);
    void collectMenu(QMenu *menu, QAction *action);
    void add(const QString &target, const QString &name, QWidget *window, const QRect &global);
    bool addOwnPlace(QWidget *hit, const QPoint &global);
    bool passes(QWidget *receiver, const QPoint &global, bool ctrl) const;
    QMenu *menuToOpen(const QPoint &global, bool ctrl) const;
    void scroll(QWheelEvent *);

    Host host_;
    std::function<void(Picked)> done_;
    bool active_ = false, passing_ = false, pressed_ = false, rightDown_ = false, forwarding_ = false;
    bool ctrlPress_ = false, tailRelease_ = false;
    QTimer tail_;               // after the end: a second click of a double click goes nowhere either
    QPoint at_;
    QPointer<QWidget> receiver_, hit_, opener_;
    QList<Spot> chain_;         // from the control outwards
    int level_ = 0, wheel_ = 0;
    bool unnamed_ = false, leftOut_ = false;
    QPointer<QWidget> outline_, label_;
};

} // namespace Learn
