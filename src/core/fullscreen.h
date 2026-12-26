// Whether a game, a film or a presentation fills the screen.
#pragma once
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
    return window && !(GetWindowLongW(window, GWL_STYLE) & WS_THICKFRAME) && GetWindowRect(window, &r) && r.left <= screen.left && r.top <= screen.top &&
           r.right >= screen.right && r.bottom >= screen.bottom && !IsOverlay(window);
}

// A game that has the graphics card for itself.
inline bool IsExclusive() {
    QUERY_USER_NOTIFICATION_STATE state;
    return SUCCEEDED(SHQueryUserNotificationState(&state)) && state == QUNS_RUNNING_D3D_FULL_SCREEN;
}

}  // namespace fullscreen
