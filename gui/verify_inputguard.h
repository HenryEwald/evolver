#pragma once
// FIX-007: a route window can hold the desktop's focus while someone uses the
// computer. Their keys and clicks then ran commands in the route (F10 is
// Step), which failed a check long after the cause. A route sends its own
// input through QTest, as Qt events, so a verification run drops the key,
// button and wheel messages that come from Windows. Cursor moves still pass:
// QTest::mouseMove causes them.
#include <QAbstractNativeEventFilter>
#include <QByteArray>
#include <QWidget>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace VerifyInput {

class Guard : public QAbstractNativeEventFilter {
public:
    bool nativeEventFilter(const QByteArray &type, void *message, qintptr *result) override
    {
#ifdef Q_OS_WIN
        if (type != "windows_generic_MSG" && type != "windows_dispatcher_MSG") return false;
        const UINT id = static_cast<const MSG *>(message)->message;
        const bool key = id >= WM_KEYFIRST && id <= WM_KEYLAST;
        const bool mouse = id > WM_MOUSEMOVE && id <= WM_MOUSELAST;          // buttons and wheels
        const bool frame = id > WM_NCMOUSEMOVE && id <= WM_NCXBUTTONDBLCLK;  // the title bar and borders
        // WM_POINTERDOWN, UP, WHEEL and HWHEEL: older SDK targets do not define them.
        const bool pointer = id == 0x0246 || id == 0x0247 || id == 0x024E || id == 0x024F;
        const bool other = id == WM_CONTEXTMENU || id == WM_IME_CHAR || id == 0x0240 /* WM_TOUCH */;
        if (!key && !mouse && !frame && !pointer && !other) return false;
        if (result) *result = 0;
        return true;
#else
        Q_UNUSED(type) Q_UNUSED(message) Q_UNUSED(result)
        return false;
#endif
    }
};

// What Windows posts to the window that has the focus when F10 is pressed.
inline void postF10(QWidget &window)
{
#ifdef Q_OS_WIN
    const auto handle = reinterpret_cast<HWND>(window.winId());
    PostMessageW(handle, WM_SYSKEYDOWN, VK_F10, 0x00440001);
    PostMessageW(handle, WM_SYSKEYUP, VK_F10, LPARAM(0xC0440001));
#else
    Q_UNUSED(window)
#endif
}

}  // namespace VerifyInput
