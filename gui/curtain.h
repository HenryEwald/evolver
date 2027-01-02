#pragma once
// D-313: one picture change for the whole window. The window's layout changes
// at once, out of sight; what the user sees is a picture of the old window
// turning into a picture of the new one, with new panels gliding in from their
// edges. Live widgets are laid out once, never once per frame.
#include "entrance.h"
#include <QElapsedTimer>
#include <QObject>
#include <QPixmap>
#include <QPointer>
#include <QSet>
#include <QVector>
#include <functional>

class QDockWidget;
class QMainWindow;
class QTimer;

class Curtain : public QObject {
public:
    // Opening: covers the window until the model and its panels are ready, then
    // plays beside the model's entrance. Panel: one panel opened; the view
    // stays live.
    enum class Style { Opening, Panel };
    // Takes the picture of the window as it is now. `stage` is the live view.
    Curtain(QMainWindow *window, QWidget *stage, Style style);
    ~Curtain() override;
    // The curtain over this window, or null. Instant when Motion is Off: none
    // is ever created by the call sites then.
    static Curtain *over(const QWidget *window);
    bool covering() const { return waiting; }
    // Keeps the old picture up until ready() holds (or for LongestWait), then
    // rises. `risen` runs once, when the movement starts or is cancelled.
    void riseWhen(std::function<bool()> ready, std::function<void()> risen);
    void rise();
    // Ends at once on the real window.
    void lift();
    static constexpr int LongestWait = 700;   // ms; a slower load shows the window as it is
    // For verification.
    int pieceCount() const { return int(pieces.size()); }
    double progress() const { return clock.progress(); }
    bool onTop() const;   // no widget of the window is in front of the picture
protected:
    bool eventFilter(QObject *, QEvent *) override;
private:
    struct Piece { QRect area; QPoint travel; double from = 0, to = 1; };
    void tick();
    void release();
    void keepOnTop();
    void paintFrame(class QPainter &);
    void paintShade(class QPainter &);
    QRect inWindow(const QWidget *) const;
    QMainWindow *window;
    QPointer<QWidget> stage;
    Style style;
    bool waiting = false, reduced = false;
    int readyTicks = 0;
    std::function<bool()> ready;
    std::function<void()> risen;
    QElapsedTimer time;
    FrameClock clock;
    QTimer *timer;
    QPixmap before, after;
    QRect stageArea;
    QSet<QWidget *> shownBefore;
    QVector<Piece> pieces;
    QPointer<QWidget> frame, shade;
};
