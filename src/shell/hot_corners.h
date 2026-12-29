// What happens when the cursor is pushed into a corner of the screen.
#pragma once
#include "../core/settings.h"

namespace hot_corners {

enum Action { kNothing, kOverview, kDesktop, kApps, kNotes, kSearch, kControls, kLock, kScreenOff, kSide, kActions };
inline constexpr PCWSTR kNames[kActions] = {L"Nic", L"Wszystkie okna", L"Pokaż pulpit", L"Wszystkie aplikacje", L"Centrum powiadomień", L"Szukaj", L"Centrum sterowania", L"Zablokuj ekran", L"Wyłącz ekran", L"Okna z boku"};

class Corners {
   public:
    // The action to do now, or nothing. `corners` are of the settings: the left and
    // the right one at the top, then those at the bottom.
    int Look(POINT cursor, const RECT& screen, bool pressed, double now, const int (&corners)[4]) {
        const LONG reach = 1;
        const bool left = cursor.x >= screen.left && cursor.x <= screen.left + reach, right = cursor.x < screen.right && cursor.x >= screen.right - 1 - reach;
        const bool top = cursor.y >= screen.top && cursor.y <= screen.top + reach, bottom = cursor.y < screen.bottom && cursor.y >= screen.bottom - 1 - reach;
        const int at = (left || right) && (top || bottom) ? (bottom ? 2 : 0) + (right ? 1 : 0) : -1;
        if (at != m_at) {
            m_at = at;
            m_since = now;
            // Not while something is dragged there, like a window.
            m_done = pressed;
        }
        m_done |= pressed;
        if (at < 0 || m_done || now - m_since < 0.12) {
            return kNothing;
        }
        m_done = true;
        return corners[at];
    }

   private:
    int m_at = -1;
    double m_since = 0;
    bool m_done = false;
};

}  // namespace hot_corners
