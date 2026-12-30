// Whether a game, a film or a presentation fills the screen.
#pragma once
#include <atomic>
#include <thread>

#include "base.h"

namespace fullscreen {

// Windows that only look like it: what other programs put over the whole screen for
// a while (a recorder's frame, an overlay of a chat) isn't what someone looks at.
inline bool IsOverlay(HWND window) {
    DWORD cloaked = 0;
    return !IsWindowVisible(window) || IsIconic(window) || (GetWindowLongW(window, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT)) ||
           (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked);
}

inline bool Covers(HWND window, const RECT& screen) {
    RECT r;
    // Some keep a border to be resized by. But a maximized one with that is just a window.
    return window && !((GetWindowLongW(window, GWL_STYLE) & WS_THICKFRAME) && IsZoomed(window)) && GetWindowRect(window, &r) && r.left <= screen.left && r.top <= screen.top &&
           r.right >= screen.right && r.bottom >= screen.bottom && !IsOverlay(window);
}

// What browsers and apps like them are made of. They fill the screen with a film or a page,
// and everything else that does is taken for a game.
inline bool IsBrowser(const std::wstring& windowClass) {
    return windowClass == L"MozillaWindowClass" || windowClass.starts_with(L"Chrome_WidgetWin_");
}

// A game that has the graphics card for itself. Explorer knows, and it can be busy, so
// it's asked by a thread that nobody waits for.
inline bool IsExclusive() {
    static std::atomic<bool> is = false;
    static const bool started = [] {
        std::thread([] {
            for (;; Sleep(250)) {
                QUERY_USER_NOTIFICATION_STATE state;
                is = SUCCEEDED(SHQueryUserNotificationState(&state)) && state == QUNS_RUNNING_D3D_FULL_SCREEN;
            }
        }).detach();
        return true;
    }();
    return started && is;
}

}  // namespace fullscreen
