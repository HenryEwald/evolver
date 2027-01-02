#pragma once
// The loading screen (D-309). A borderless window drawn by its own thread, so
// the animation keeps moving while the GUI thread builds the main window. It
// lies exactly over the main window, which is complete behind it, and ends as
// droplets open onto that window. It reads the start-up's progress and never delays a command.
#include "boottiming.h"
#include <QElapsedTimer>
#include <QPointer>
#include <QWindow>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

class QOpenGLContext;
class QThread;
class QWidget;
class Shell;

namespace Boot {

class Splash final : public QWindow {
public:
    struct Options {
        QRect frame;                 // logical pixels, the main window's visible frame
        bool animated = true;        // false under Reduced and Off motion
        int fadeMs = 0;              // how long a plain picture takes to fade out
        bool activate = true;
    };
    // Null when this computer cannot draw it; the program then starts plainly.
    static std::unique_ptr<Splash> open(const Options &options);
    // Loads the OpenGL driver on its own thread, which takes longer than all
    // the rest of the first frame. Call it before QApplication.
    static void warmUp();
    static Splash *newest();                       // for the verification route
    ~Splash() override;

    void reach(int step);                          // captions follow, in order
    void setLoaded(int outcome = EngineReady);     // the main window is ready for use
    // Ties the splash to the main window before that window is first shown:
    // always above it, moving with it, and gone when it closes.
    void attach(QWidget *window);
    void skip();                                   // leave at once, when there is something to show
    void end();                                    // remove without an animation
    bool over() const { return ended; }
    bool leaving() const { return left.load(); }

    // Measurements for the verification route.
    struct Trace {
        double processMs = 0;                      // from process creation to open()
        double backdropMs = 0, windowMs = 0, firstFrameMs = 0;     // since open()
        std::vector<float> frameMs;
        std::vector<std::array<double, 3>> stalls;   // over 25 ms: when, drawing, swapping                // between presented frames
        std::vector<std::pair<double, QString>> captions;
        QStringList strays;                        // other windows that showed meanwhile
        double leaveMs = 0, endMs = 0, barAtLeave = 0;
        QString renderer;
    };
    Trace trace;                                   // complete once over()

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;
    bool nativeEvent(const QByteArray &type, void *message, qintptr *result) override;

private:
    Splash() = default;
    Options options;
    QElapsedTimer clock;
    std::unique_ptr<QOpenGLContext> context;
    std::unique_ptr<QThread> painter;
    QPointer<QWidget> owner;
    bool cloaked = false;        // the main window is held off the screen
    std::atomic<bool> stop{false}, loaded{false}, skipped{false}, left{false};
    std::atomic<int> reached{StartingEngine}, outcome{EngineReady}, pixelWidth{0}, pixelHeight{0};
    std::atomic<double> radius{0};
    bool ended = false;
    void paint();
    void follow();
    void cloakOwner(bool on);
    void measure();
    void paintBackdrop();
    void takeTransparency();
};

// Watches the main window's start-up and reports it to the splash; builds the
// Design and Editor workspaces while the splash covers the window.
void followStartup(Splash &splash, Shell &shell);

} // namespace Boot
