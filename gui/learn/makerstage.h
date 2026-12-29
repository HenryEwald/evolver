#pragma once
// D-297 Task 45: what the maker shows on the app itself. The selected step's
// coach card beside its control, with title and text typed in place, and the
// bar of a test run. It sends nothing to the engine; Player plays the test.
#include <QObject>
#include <QRect>
#include <QString>

class QTimer;
class QToolBar;
class Shell;
namespace Tutorial { class Card; class Coach; }

namespace Learn {

class MakerDock;

class MakerStage : public QObject
{
public:
    // A child of the maker; it sets the maker's `test`.
    MakerStage(Shell &shell, MakerDock &maker);
    void test(int from);

private:
    void follow();   // shows, fills and places the card, or hides it
    void ended(int step);

    Shell &shell_;
    MakerDock &maker_;
    Tutorial::Card *card_ = nullptr;
    Tutorial::Coach *ring_ = nullptr;
    QTimer *timer_ = nullptr;
    QToolBar *bar_ = nullptr;
    QString placed_;          // what the card was placed for
    QRect placedTarget_;
    int shownStep_ = -1;
};

} // namespace Learn
