#include "verifycapture.h"
#include <QPixmap>
#include <QWidget>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
namespace Verify {
bool captureWindow(QWidget *window, const QDir &directory, const QString &stem)
{
    const QPixmap picture = window->grab();
    return !picture.isNull() && picture.save(directory.filePath(stem + ".png"));
}

Share viewportShare(const QWidget *window, const QWidget *viewport)
{
    Share share;
    const QSize w = window->size();
    const QSize v = viewport->size();
    if (w.width() <= 0 || w.height() <= 0)
        return share;
    share.height = double(v.height()) / w.height();
    share.area = double(v.width()) * v.height() / (double(w.width()) * w.height());
    return share;
}

double systemScale(QWidget *window)
{
#ifdef Q_OS_WIN
    using DpiForWindow = UINT(WINAPI *)(HWND);
    const HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (!user32)
        return 1;
    const auto dpiForWindow = reinterpret_cast<DpiForWindow>(reinterpret_cast<void *>(GetProcAddress(user32, "GetDpiForWindow")));
    if (!dpiForWindow)
        return 1;
    const UINT dpi = dpiForWindow(reinterpret_cast<HWND>(window->winId()));
    if (dpi == 0)
        return 1;
    return dpi / 96.0;
#else
    Q_UNUSED(window);
    return 1;
#endif
}

void useUnitPixelRatio()
{
#ifdef Q_OS_WIN
    if (qEnvironmentVariableIsSet("QT_SCALE_FACTOR"))
        return;
    const HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (!user32)
        return;
    using SetContext = HANDLE(WINAPI *)(HANDLE);
    using DpiForSystem = UINT(WINAPI *)();
    const auto setContext = reinterpret_cast<SetContext>(reinterpret_cast<void *>(GetProcAddress(user32, "SetThreadDpiAwarenessContext")));
    const auto dpiForSystem = reinterpret_cast<DpiForSystem>(reinterpret_cast<void *>(GetProcAddress(user32, "GetDpiForSystem")));
    if (!setContext || !dpiForSystem)
        return;
    // Before Qt starts the process is not DPI aware and would read 96. The
    // thread is per-monitor aware (-4 is version 2) for this one call.
    const HANDLE before = setContext(reinterpret_cast<HANDLE>(static_cast<LONG_PTR>(-4)));
    const UINT dpi = dpiForSystem();
    if (before)
        setContext(before);
    if (dpi > 96)
        qputenv("QT_SCALE_FACTOR", QByteArray::number(96.0 / dpi, 'g', 17));
#endif
}
}
