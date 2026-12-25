#pragma once
// FIX-438: EVOLVER_VERIFY_NO_FOCUS keeps the user's program in the foreground.
// WA_ShowWithoutActivating covers only the first show of a window, and routes
// and docks also activate windows later. Windows asks a CBT hook before it
// activates a window of this thread, so refuse there. Qt's own active window
// (QApplication::setActiveWindow) still works, and focus checks use that.
#include <QtGlobal>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace VerifyInput {

class ForegroundGuard {
public:
    ~ForegroundGuard()
    {
#ifdef Q_OS_WIN
        if (hook) UnhookWindowsHookEx(hook);
#endif
    }
    bool install()
    {
#ifdef Q_OS_WIN
        if (!hook) hook = SetWindowsHookExW(WH_CBT, refuse, nullptr, GetCurrentThreadId());
        return hook != nullptr;
#else
        return true;
#endif
    }
#ifdef Q_OS_WIN
private:
    static LRESULT CALLBACK refuse(int code, WPARAM window, LPARAM data)
    {
        if (code == HCBT_ACTIVATE) return 1;
        return CallNextHookEx(nullptr, code, window, data);
    }
    HHOOK hook = nullptr;
#endif
};

}  // namespace VerifyInput
