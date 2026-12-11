#pragma once
// D-258 Task 21: the agent's ghost pointer (plan section 4.4). A child widget
// of the window the agent works in: an arrow and an "Agent" label in the
// agent accent. It travels to each control before ui_act operates it, 700 ms
// with interface motion Full and at once with Reduced or Off. It never takes
// input or focus and never moves the OS cursor.
#include <QPoint>
#include <QWidget>
#include <functional>

namespace Assist {

class GhostPointer : public QWidget
{
public:
    static constexpr int TravelMs = 700, HideMs = 3000;
    explicit GhostPointer(QWidget *window);

    // Moves the arrow's tip to `tip` (coordinates of `window`, which becomes
    // the parent when it differs) and calls arrived there. A newer move or
    // stop() cancels the older move's arrived.
    void travel(QWidget *window, const QPoint &tip, std::function<void()> arrived);
    void stop();
    QPoint tip() const { return pos(); }
    bool travelling() const { return travelling_; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    std::function<void()> arrived_;
    bool travelling_ = false;
    int serial_ = 0;
};

}  // namespace Assist
