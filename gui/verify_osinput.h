#pragma once
// FIX-029 (review R2): agent actions deliver Qt events and never move the
// OS cursor (D-263). The routes compared two desktop-wide cursor samples,
// which also caught the user's own mouse, so they failed whenever someone
// used the desktop during the run. A low-level mouse hook sees every mouse
// event on the desktop: synthesized ones (SendInput, mouse_event) carry
// LLMHF_INJECTED, hardware ones do not. SetCursorPos produces no event, so
// a moved cursor with no hardware event still counts against the route.
// The hook runs on the GUI thread, which the routes keep pumping.
#include <QCursor>
#include <QPoint>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace VerifyOsInput {

struct Counts { int injected=0; int hardware=0; };

inline Counts &counts()
{
    static Counts value;
    return value;
}

#ifdef Q_OS_WIN
inline LRESULT CALLBACK mouseHook(int code, WPARAM message, LPARAM data)
{
    if (code == HC_ACTION) {
        const auto *event = reinterpret_cast<const MSLLHOOKSTRUCT *>(data);
        if (event->flags & (LLMHF_INJECTED | LLMHF_LOWER_IL_INJECTED)) ++counts().injected;
        else ++counts().hardware;
    }
    return CallNextHookEx(nullptr, code, message, data);
}
#endif

// Watches the desktop's mouse from construction to destruction.
class Watch {
public:
    Watch() : start(QCursor::pos())
    {
        counts() = {};
#ifdef Q_OS_WIN
        hook = SetWindowsHookExW(WH_MOUSE_LL, mouseHook, GetModuleHandleW(nullptr), 0);
#endif
    }
    ~Watch()
    {
#ifdef Q_OS_WIN
        if (hook) UnhookWindowsHookEx(hook);
#endif
    }
    bool hooked() const
    {
#ifdef Q_OS_WIN
        return hook != nullptr;
#else
        return false;
#endif
    }
    // True when nothing but the user's own hardware moved the cursor: no
    // synthesized mouse input, and the cursor is where it started unless a
    // hardware event explains the difference.
    bool untouched(QString *detail) const
    {
        const auto now = QCursor::pos();
        const auto c = counts();
        if (detail)
            *detail = QString("hook %1, injected %2, hardware %3, cursor (%4,%5) -> (%6,%7)")
                          .arg(hooked() ? "on" : "off").arg(c.injected).arg(c.hardware)
                          .arg(start.x()).arg(start.y()).arg(now.x()).arg(now.y());
        if (!hooked()) return now == start;
        return c.injected == 0 && (now == start || c.hardware > 0);
    }

private:
    QPoint start;
#ifdef Q_OS_WIN
    HHOOK hook = nullptr;
#endif
};

}  // namespace VerifyOsInput
