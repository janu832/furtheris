// The glass cursor runs in a process of its own: it follows the mouse at the
// full speed of the screen, and if it breaks, only it ends, and the cursor of
// Windows comes back.
#pragma once
#include "../shell/taskbar.h"
#include "overlay.h"

namespace cursor {

inline constexpr PCWSTR kWindow = L"FurtherisCursor";
// The same cursor as a mod for Windhawk. Two at once would only be in the way.
inline constexpr PCWSTR kModWindow = L"RefractiveGlassCursor_refractive-glass-cursor";

enum Exit : UINT { kDone, kFailed, kStuck };

// After one that was killed could have left it hidden.
inline void ShowSystem() {
    if (!FindWindowW(kModWindow, nullptr)) {
        SystemCursor system;
        system.Init();
        system.Uninit();
    }
}

// The process itself. Ends together with `parent`.
inline int Run(DWORD parent) {
    // The one of an older version may be on its way out.
    for (int i = 0; i < 40 && FindWindowW(kWindow, nullptr); i++) {
        Sleep(100);
    }
    static HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, parent);
    static HANDLE exit = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!process || !exit) {
        return kFailed;
    }
    static Overlay overlay(exit);
    HANDLE guard = CreateThread(nullptr, 0, [](void*) -> DWORD {
        unsigned last = 0;
        for (int stuck = 0; stuck < 10;) {
            HANDLE both[] = {process, exit};
            if (WaitForMultipleObjects(2, both, FALSE, 500) != WAIT_TIMEOUT) {
                SetEvent(exit);
                Sleep(2500);
                break;
            }
            const unsigned beats = overlay.beats;
            stuck = beats == last ? stuck + 1 : 0;
            last = beats;
        }
        SystemCursor::ForceShow();
        ExitProcess(kStuck);
    }, nullptr, 0, nullptr);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    const bool ok = guard && overlay.Run();
    ExitProcess(ok ? kDone : kFailed);
}

// Starts it, watches it, and ends it.
class Host {
   public:
    bool other = false;  // The mod is on, so ours isn't needed.

    ~Host() {
        if (m_process) {
            Post(WM_CLOSE);
            WaitForSingleObject(m_process, 1500);
            CloseHandle(m_process);
        }
    }

    // Called a few times per second. Returns whether it had to give up.
    bool Look(bool wanted) {
        const ULONGLONG now = GetTickCount64();
        bool gaveUp = false;
        if (m_process && WaitForSingleObject(m_process, 0) == WAIT_OBJECT_0) {
            DWORD code = 0;
            GetExitCodeProcess(m_process, &code);
            CloseHandle(m_process);
            m_process = nullptr;
            if (code != kDone) {
                Log(Format(L"Cursor: ended with 0x%08X", code));
                ShowSystem();
                m_failures = now - m_failedAt < 60000 ? m_failures + 1 : 1;
                m_failedAt = now;
                m_retryAt = now + 1500;
                gaveUp = m_failures >= 3;
                if (gaveUp) {
                    m_failures = 0;
                }
            }
        }
        other = wanted && !g_film && FindWindowW(kModWindow, nullptr);
        const bool on = wanted && !other && !gaveUp;
        if (m_process && !on) {
            Post(WM_CLOSE);
        } else if (!m_process && on && now >= m_retryAt) {
            m_retryAt = now + 1500;
            taskbar::Spawn(Format(L"--cursor %u", GetCurrentProcessId()), &m_process);
        }
        return gaveUp;
    }

    bool IsRunning() const { return m_process != nullptr; }

    void SettingsChanged() { Post(WM_APP + 1); }
    void SavePictures() { Post(WM_APP + 2); }

   private:
    static void Post(UINT message) {
        if (HWND window = FindWindowW(kWindow, nullptr)) {
            PostMessageW(window, message, 0, 0);
        }
    }

    HANDLE m_process = nullptr;
    int m_failures = 0;
    ULONGLONG m_failedAt = 0, m_retryAt = 0;
};

}  // namespace cursor
