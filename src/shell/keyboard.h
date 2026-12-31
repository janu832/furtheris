// Panels and menus are open for as long as they have the keyboard. But right after a click
// others still get it, also when nobody has chosen them: the app from before, a window that
// only watches, or Windows doesn't give it to us at once. That mustn't close what was just opened.
#pragma once
#include "windows.h"

class KeyboardKeeper {
   public:
    enum Loss { kWait, kTakeBack, kLeave };
    struct Now {
        double since = 0;        // It was opened.
        bool elsewhere = false;  // Something of another program was clicked meanwhile.
        bool pressed = false;    // Or something of ours.
        bool unseen = false;     // Nobody that can be seen has the keyboard.
        bool ours = false;       // Another window of ours has it.
        bool same = false;       // It's who took it before, without being chosen.
        bool had = false;        // It was here at least once.
        int claims = 0;
    };
    static Loss WhenLost(const Now& now) {
        if (now.elsewhere) {
            return kLeave;
        }
        if (now.unseen || (now.since < kFresh && !now.pressed && !now.ours)) {
            return now.claims < 12 ? kTakeBack : kWait;
        }
        if (now.since < 0.3) {
            return kWait;
        }
        // Without the keyboard it still works with the mouse, until something else is clicked.
        return now.pressed || now.ours || (now.had && !now.same) ? kLeave : kWait;
    }

    void Opened() {
        m_now = {};
        m_at = Seconds();
        m_claimAt = m_pressedAt = 0;
        m_thief = nullptr;
        NewPress();  // The one that has opened it doesn't count.
    }
    // For every frame while it's open. Returns whether it has to close.
    bool Look(HWND own) {
        if (NewPress()) {
            m_pressedAt = Seconds();
            POINT at{};
            GetCursorPos(&at);
            DWORD pid = 0;
            GetWindowThreadProcessId(WindowFromPoint(at), &pid);
            (pid == GetCurrentProcessId() ? m_now.pressed : m_now.elsewhere) = true;
        }
        const HWND front = GetForegroundWindow();
        if (front == own) {
            m_now.had = true;
            if (m_now.elsewhere && Seconds() - m_pressedAt > 0.5) {
                m_now.elsewhere = false;  // What was clicked doesn't take the keyboard.
            }
            return false;
        }
        const double time = Seconds();
        DWORD pid = 0;
        GetWindowThreadProcessId(front, &pid);
        m_now.since = time - m_at;
        m_now.unseen = !front || windows::IsUnseen(front);
        m_now.ours = pid == GetCurrentProcessId();
        m_now.same = front == m_thief;
        const Loss loss = WhenLost(m_now);
        if (loss == kTakeBack && time >= m_claimAt) {
            m_claimAt = time + 0.1;
            m_thief = front;
            if (!m_now.claims++) {
                Tell(L"the keyboard went to", own, front);
            }
            SetForegroundWindow(own);
            if (GetForegroundWindow() != own) {
                windows::MayComeToFront();
                SetForegroundWindow(own);
            }
            SetFocus(own);
        } else if (loss == kLeave && m_now.since < 2) {
            Tell(m_now.elsewhere ? L"closed by a click on" : L"closed for", own, front);
        }
        return loss == kLeave;
    }

   private:
    static constexpr double kFresh = 1.2;

    bool NewPress() {
        bool fresh = false, held = false;
        for (int key : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON}) {
            const SHORT state = GetAsyncKeyState(key);
            held |= (state & 0x8000) != 0;
            fresh |= (state & 1) != 0;
        }
        fresh |= held && !m_held;
        m_held = held;
        return fresh;
    }
    void Tell(PCWSTR what, HWND own, HWND front) const {
        Log(windows::ClassOf(own) + Format(L", %.2f s after opening: %s \"%s\"", m_now.since, what, front ? windows::ClassOf(front).c_str() : L""));
    }

    Now m_now;
    double m_at = 0, m_claimAt = 0, m_pressedAt = 0;
    HWND m_thief = nullptr;
    bool m_held = false;
};
