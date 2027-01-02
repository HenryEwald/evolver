// The loading screen's window and its render thread (D-309).
#include "bootsplash.h"
#include "bootscene.h"
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOperatingSystemVersion>
#include <QPainter>
#include <QTimer>
#include <QScreen>
#include <QThread>
#include <QWidget>
#include <thread>
#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

namespace Boot {

static Splash *latest = nullptr;
Splash *Splash::newest() { return latest; }

void Splash::warmUp()
{
#ifdef Q_OS_WIN
    std::thread([] {
        const HWND window = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!window) return;
        const HDC dc = GetDC(window);
        PIXELFORMATDESCRIPTOR format{};
        format.nSize = sizeof format;
        format.nVersion = 1;
        format.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        format.cColorBits = 32;
        if (SetPixelFormat(dc, ChoosePixelFormat(dc, &format), &format))
            if (const HGLRC context = wglCreateContext(dc)) wglDeleteContext(context);
        ReleaseDC(window, dc);
        DestroyWindow(window);
    }).detach();
#endif
}

static double processAgeMs()
{
#ifdef Q_OS_WIN
    FILETIME created, exited, kernel, user, now;
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) return 0;
    GetSystemTimePreciseAsFileTime(&now);
    const auto ticks = [](const FILETIME &t) { return qint64(quint64(t.dwHighDateTime) << 32 | t.dwLowDateTime); };
    return double(ticks(now) - ticks(created)) / 1e4;
#else
    return 0;
#endif
}

std::unique_ptr<Splash> Splash::open(const Options &options)
{
    std::unique_ptr<Splash> splash(new Splash);
    Splash &s = *splash;
    s.trace.processMs = processAgeMs();
    s.clock.start();
    latest = &s;
    s.options = options;
    QSurfaceFormat format;
    format.setVersion(2, 1);
    format.setAlphaBufferSize(8);
    format.setDepthBufferSize(0);
    format.setSamples(0);
    format.setSwapInterval(1);
    s.setSurfaceType(QSurface::OpenGLSurface);
    s.setFormat(format);
    // A tool window has no second taskbar button.
    s.setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    s.setTitle(QStringLiteral("Surface Evolver"));
    s.setObjectName(QStringLiteral("bootSplash"));
    if (!options.activate) s.setProperty("_q_showWithoutActivating", true);
    s.setGeometry(options.frame);
    s.create();
    if (!s.handle()) return nullptr;
    s.show();
    for (QElapsedTimer wait; !s.isExposed();) {
        if (!wait.isValid()) wait.start();
        if (wait.elapsed() > 300) return nullptr;
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 10);
    }
    s.measure();
    // The first OpenGL context of a process takes a quarter of a second.
    // The mockup's empty background is there from the start.
    s.paintBackdrop();
    s.trace.backdropMs = s.clock.nsecsElapsed() / 1e6;
    s.context = std::make_unique<QOpenGLContext>();
    s.context->setFormat(format);
    if (!s.context->create()) return nullptr;
    s.trace.windowMs = s.clock.nsecsElapsed() / 1e6;
    s.painter.reset(QThread::create([&s] { s.paint(); }));
    s.painter->setObjectName(QStringLiteral("boot splash"));
    s.context->moveToThread(s.painter.get());
    s.painter->start(QThread::HighPriority);
    return splash;
}

Splash::~Splash()
{
    end();
    if (latest == this) latest = nullptr;
}

void Splash::paintBackdrop()
{
#ifdef Q_OS_WIN
    // A quarter of the size is enough for a gradient this gentle.
    QImage image(std::max(1, pixelWidth / 4), std::max(1, pixelHeight / 4), QImage::Format_RGB32);
    const double scale = std::min(image.width() / CanvasWidth, image.height() / CanvasHeight);
    QRadialGradient gradient(image.width() / 2.0, image.height() / 2.0 + (314 - CanvasHeight / 2) * scale, 434 * scale);
    gradient.setColorAt(0, QColor(44, 52, 69));
    gradient.setColorAt(1, QColor(20, 23, 30));
    QPainter(&image).fillRect(image.rect(), gradient);
    const HWND window = reinterpret_cast<HWND>(winId());
    const int corner = int(2 * radius);
    SetWindowRgn(window, corner ? CreateRoundRectRgn(0, 0, pixelWidth + 1, pixelHeight + 1, corner, corner) : nullptr, FALSE);
    const HDC dc = GetDC(window);
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), image.width(), -image.height(), 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, 0, 0, pixelWidth, pixelHeight, 0, 0, image.width(), image.height(), image.constBits(), &info, DIB_RGB_COLORS, SRCCOPY);
    ReleaseDC(window, dc);
    GdiFlush();
#endif
}

void Splash::takeTransparency()
{
#ifdef Q_OS_WIN
    // Per-pixel transparency for an OpenGL window: blur-behind with an empty
    // region. Only once OpenGL has drawn, because GDI writes no alpha.
    const HWND window = reinterpret_cast<HWND>(winId());
    DWM_BLURBEHIND blur{};
    blur.dwFlags = DWM_BB_ENABLE | DWM_BB_BLURREGION;
    blur.fEnable = TRUE;
    blur.hRgnBlur = CreateRectRgn(0, 0, -1, -1);
    DwmEnableBlurBehindWindow(window, &blur);
    DeleteObject(blur.hRgnBlur);
    SetWindowRgn(window, nullptr, FALSE);
#endif
}

void Splash::measure()
{
    const double ratio = devicePixelRatio();
    int w = int(std::lround(width() * ratio)), h = int(std::lround(height() * ratio));
#ifdef Q_OS_WIN
    RECT client;
    if (handle() && GetClientRect(reinterpret_cast<HWND>(winId()), &client) && client.right > 0) {
        w = client.right;
        h = client.bottom;
    }
#endif
    pixelWidth = w;
    pixelHeight = h;
    // Windows 11 rounds the main window's corners; earlier versions do not.
    const bool rounded = QOperatingSystemVersion::current() >= QOperatingSystemVersion::Windows11 &&
                         !(owner && (owner->isMaximized() || owner->isFullScreen()));
    radius = rounded ? 8 * ratio : 0;
}

// ---- the render thread ----

// An ordinary sleep can last a whole 15.6 ms clock tick, four frames of a fast
// display.
static void pause(double ms)
{
#ifdef Q_OS_WIN
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 2
#endif
    static thread_local const std::unique_ptr<void, decltype(&CloseHandle)> timer(
        CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS), &CloseHandle);
    LARGE_INTEGER due;
    due.QuadPart = -qint64(ms * 1e4);
    if (timer && SetWaitableTimer(timer.get(), &due, 0, nullptr, nullptr, FALSE)) {
        WaitForSingleObject(timer.get(), 100);
        return;
    }
#endif
    QThread::usleep(unsigned(ms * 1000));
}

void Splash::paint()
{
    const auto handBack = [this] {
        context->doneCurrent();
        context->moveToThread(QCoreApplication::instance()->thread());
        QMetaObject::invokeMethod(this, [this] { end(); }, Qt::QueuedConnection);
    };
    if (!context->makeCurrent(this)) return handBack();
    {
        auto *gl = context->functions();
        trace.renderer = QString::fromLatin1(reinterpret_cast<const char *>(gl->glGetString(GL_RENDERER)));
        Scene scene;
        if (!scene.initialize()) {
            qWarning("loading screen: %s", qPrintable(scene.error));
            return handBack();
        }
        Timeline timeline;
        // Reduced motion: both halves full, as in the program icon.
        Frame still;
        still.pose.f1 = 1;
        int shownStep = -1;
        QElapsedTimer frameClock, fade;
        double opacity = 1;
        while (!stop) {
            const double ms = frameClock.isValid() ? frameClock.nsecsElapsed() / 1e6 : 0;
            frameClock.start();
            const Frame *frame = &still;
            if (options.animated) {
                if (skipped) timeline.leave();
                timeline.advance(ms / 1000, reached, loaded, outcome);
                frame = &timeline.current();
                if (timeline.isLeaving() && !left) {
                    left = true;
                    trace.leaveMs = clock.nsecsElapsed() / 1e6;
                    trace.barAtLeave = frame->bar;
                }
            } else {
                still.outcome = outcome;
                still.step = loaded ? int(Ready) : std::min(reached.load(), int(LoadingWorkspace));
                still.bar = (still.step + 1.0) / StepCount;
                if ((loaded || skipped) && !left) {
                    left = true;
                    trace.leaveMs = clock.nsecsElapsed() / 1e6;
                    fade.start();
                }
                if (fade.isValid()) opacity = options.fadeMs > 0 ? 1 - ease(double(fade.elapsed()) / options.fadeMs) : 0;
            }
            if (frame->step != shownStep) {
                shownStep = frame->step;
                trace.captions.emplace_back(clock.nsecsElapsed() / 1e6, caption(shownStep, outcome));
            }
            scene.cornerRadius = radius;
            scene.draw(*frame, {std::max(1, pixelWidth.load()), std::max(1, pixelHeight.load())}, context->defaultFramebufferObject(), opacity);
            const double drawn = frameClock.nsecsElapsed() / 1e6;
            context->swapBuffers(this);
            if (const double whole = frameClock.nsecsElapsed() / 1e6; whole > 25) trace.stalls.push_back({clock.nsecsElapsed() / 1e6, drawn, whole - drawn});
            if (trace.firstFrameMs == 0) {
                gl->glFinish();
                trace.firstFrameMs = clock.nsecsElapsed() / 1e6;
                QMetaObject::invokeMethod(this, [this] { if (!ended) takeTransparency(); }, Qt::QueuedConnection);
            } else trace.frameMs.push_back(float(ms));
            if (options.animated ? timeline.finished() : opacity <= 0) break;
            // A driver that ignores the swap interval must not spin.
            const double least = options.animated ? 3.5 : 15;
            if (const double spent = frameClock.nsecsElapsed() / 1e6; spent < least) pause(least - spent);
        }
        trace.endMs = clock.nsecsElapsed() / 1e6;
    }
    handBack();
}

// ---- the GUI thread ----

void Splash::reach(int step) { if (step > reached) reached = step; }
void Splash::setLoaded(int result) { outcome = result; loaded = true; }

void Splash::skip()
{
    // Before the main window exists there is nothing to reveal.
    if (!owner || !owner->isVisible()) return;
    cloakOwner(false);
    skipped = true;
}

void Splash::end()
{
    if (ended) return;
    ended = true;
    left = true;
    stop = true;
    cloakOwner(false);
    if (painter) painter->wait();
    painter.reset();
    context.reset();
    qApp->removeEventFilter(this);
#ifdef Q_OS_WIN
    // Destroying an owner destroys the windows it owns; part them first.
    if (handle()) {
        hide();
        SetWindowLongPtrW(reinterpret_cast<HWND>(winId()), GWLP_HWNDPARENT, 0);
    }
#endif
    destroy();
}

// The main window is a little larger than the first loading window and white
// until its first paint. DWM keeps it off the screen until it is covered. That
// would hide the windows it owns too, so ownership starts when it is revealed.
void Splash::cloakOwner(bool on)
{
    if (!owner || cloaked == on) return;
    cloaked = on;
#ifdef Q_OS_WIN
    constexpr DWORD CloakAttribute = 13;   // DWMWA_CLOAK
    const BOOL value = on;
    const HWND window = reinterpret_cast<HWND>(owner->winId()), mine = handle() ? reinterpret_cast<HWND>(winId()) : nullptr;
    if (!on && mine) SetWindowPos(window, mine, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    DwmSetWindowAttribute(window, CloakAttribute, &value, sizeof value);
    if (!on && mine) SetWindowLongPtrW(mine, GWLP_HWNDPARENT, LONG_PTR(window));
#endif
}

void Splash::attach(QWidget *window)
{
    if (ended) return;
    owner = window;
    if (!window->isVisible()) cloakOwner(true);
#ifdef Q_OS_WIN
    else SetWindowLongPtrW(reinterpret_cast<HWND>(winId()), GWLP_HWNDPARENT, LONG_PTR(window->winId()));
#endif
    qApp->installEventFilter(this);
}

void Splash::follow()
{
    if (ended || !owner || !owner->isVisible() || owner->isMinimized()) return;
#ifdef Q_OS_WIN
    const HWND mine = reinterpret_cast<HWND>(winId()), theirs = reinterpret_cast<HWND>(owner->winId());
    RECT wanted, now;
    if (FAILED(DwmGetWindowAttribute(theirs, DWMWA_EXTENDED_FRAME_BOUNDS, &wanted, sizeof wanted)) || !GetWindowRect(mine, &now)) return;
    if (!EqualRect(&wanted, &now))
        SetWindowPos(mine, nullptr, wanted.left, wanted.top, wanted.right - wanted.left, wanted.bottom - wanted.top,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
#else
    setGeometry(owner->frameGeometry());
#endif
    measure();
    // Covered exactly from here; leave time for the first paint and our resize.
    if (cloaked) QTimer::singleShot(60, this, [this] { cloakOwner(false); });
}

bool Splash::event(QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress:
        // The click that started the program is not a request to skip.
        if (clock.elapsed() > 600) skip();
        return true;
    case QEvent::Close:
        event->ignore();
        if (owner) owner->close();
        return true;
    default:
        return QWindow::event(event);
    }
}

bool Splash::eventFilter(QObject *object, QEvent *event)
{
    if (ended) return false;
    if (event->type() == QEvent::Show && !left && object != owner && object->isWidgetType()) {
        const auto *widget = static_cast<QWidget *>(object);
        if (widget->isWindow())
            trace.strays << QStringLiteral("%1 '%2' %3x%4").arg(widget->metaObject()->className(), widget->objectName()).arg(widget->width()).arg(widget->height());
    }
    if (object == owner) {
        switch (event->type()) {
        case QEvent::Show: case QEvent::Move: case QEvent::Resize: case QEvent::WindowStateChange:
            QMetaObject::invokeMethod(this, [this] { follow(); }, Qt::QueuedConnection);
            break;
        case QEvent::Hide:
            if (!owner->isMinimized()) hide();   // closed while loading
            break;
        default: break;
        }
        return false;
    }
    // Keys typed while the picture covers the window must not act on it.
    if (!left && (object == this || (owner && object == owner->windowHandle()))) {
        switch (event->type()) {
        case QEvent::ShortcutOverride:
            event->accept();
            return true;
        case QEvent::KeyPress: {
            const auto *key = static_cast<QKeyEvent *>(event);
            if (!key->isAutoRepeat() && (key->key() == Qt::Key_Escape || key->key() == Qt::Key_Space ||
                                         key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter)) skip();
            return true;
        }
        case QEvent::KeyRelease: return true;
        default: break;
        }
    }
    return false;
}

bool Splash::nativeEvent(const QByteArray &type, void *message, qintptr *result)
{
#ifdef Q_OS_WIN
    // While the droplets grow, the mouse already reaches the window below.
    if (static_cast<MSG *>(message)->message == WM_NCHITTEST && left) {
        *result = HTTRANSPARENT;
        return true;
    }
#endif
    return QWindow::nativeEvent(type, message, result);
}

} // namespace Boot
