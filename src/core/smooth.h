// Keeps animations even, and notes in the log what held one up.
#pragma once
#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

#include "base.h"

// Ahead of ordinary work, for a thread that draws what moves. Only for that: such a
// thread has to wait most of the time.
inline void DrawsWhatMoves() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    static HMODULE lib = LoadLibraryExW(L"avrt.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (auto set = lib ? (HANDLE(WINAPI*)(LPCWSTR, DWORD*))(void*)GetProcAddress(lib, "AvSetMmThreadCharacteristicsW") : nullptr) {
        DWORD index = 0;
        set(L"Games", &index);
    }
}

// How long one picture of a monitor stays, in seconds.
inline double PeriodOf(HMONITOR monitor) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (monitor && GetMonitorInfoW(monitor, &info) && EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 20) {
        return 1.0 / mode.dmDisplayFrequency;
    }
    return 1.0 / 60;
}

// The time between two pictures. A thread wakes up a bit early or late, but what it draws
// is shown in even steps, so that's how things have to move.
inline double EvenStep(double interval, double period) {
    const double pictures = interval / period;
    return pictures < 8 ? std::max(1.0, std::round(pictures)) * period : interval;
}

// What's under the cursor. Asking Windows takes long whenever it's busy with windows, so
// that isn't done for every picture.
class Under {
   public:
    HWND At(POINT cursor) {
        const double now = Seconds();
        if ((cursor.x != m_cursor.x || cursor.y != m_cursor.y || now > m_at + 0.2) && now > m_at + 0.03) {
            m_at = now, m_cursor = cursor;
            m_window = WindowFromPoint(cursor);
        }
        return m_window;
    }
    // Without asking when it can't be.
    bool Is(POINT cursor, HWND window) {
        RECT r;
        return GetWindowRect(window, &r) && PtInRect(&r, cursor) && At(cursor) == window;
    }

   private:
    double m_at = 0;
    POINT m_cursor{-99999, -99999};
    HWND m_window = nullptr;
};

class Evenness {
   public:
    enum Part { kMessages, kKeep, kTarget, kDock, kPlace, kMinis, kWidgets, kStep, kLook, kDraw, kCommit, kRest, kWait, kParts };
    double period = 1.0 / 60;
    int step = 0;  // Which part of the upkeep it was.

    explicit Evenness(PCWSTR name) : m_name(name) {}

    void Mark(Part part) {
        const double now = Seconds();
        m_took[part] += now - m_at;
        m_at = now;
    }
    // After each picture. `more` is added to what's written.
    template <class F>
    void Done(bool moving, F&& more) {
        double all = 0;
        for (double t : m_took) {
            all += t;
        }
        if (moving && m_moved && all < 0.5) {
            m_pictures++;
            m_time += all;
            if (all > period * 1.6) {
                // Waiting for the screen is only wrong for what's more than a picture.
                double took[kParts];
                std::copy(std::begin(m_took), std::end(m_took), took);
                took[kWait] = std::max(0.0, took[kWait] - period);
                const auto worst = std::max_element(std::begin(took), std::end(took)) - std::begin(took);
                m_late++;
                m_worst = std::max(m_worst, all);
                m_by[worst]++;
                m_step = worst == kKeep && m_took[worst] > m_most[worst] ? step : m_step;
                m_most[worst] = std::max(m_most[worst], m_took[worst]);
            }
        }
        m_moved = moving;
        std::fill(std::begin(m_took), std::end(m_took), 0.0);
        if (m_at - m_wroteAt > 20) {
            m_wroteAt = m_at;
            if (m_pictures > 60 && m_lines < 400) {
                m_lines++;
                static constexpr PCWSTR kNames[] = {L"messages", L"upkeep", L"target", L"dock", L"place", L"small windows", L"widgets", L"steps", L"look", L"draw", L"commit", L"rest", L"wait"};
                std::wstring line = Format(L"%s: %d pictures at %.0f of %.0f Hz, %d late, worst %.1f ms", m_name, m_pictures, m_pictures / m_time, 1 / period, m_late, m_worst * 1000);
                for (int i = 0; i < kParts; i++) {
                    if (m_by[i]) {
                        line += Format(L", %s %d (%.1f)", kNames[i], m_by[i], m_most[i] * 1000);
                        line += i == kKeep ? Format(L" [%d]", m_step) : L"";
                    }
                }
                Log(line + more());
            }
            m_pictures = m_late = 0;
            m_time = m_worst = 0;
            std::fill(std::begin(m_by), std::end(m_by), 0);
            std::fill(std::begin(m_most), std::end(m_most), 0.0);
        }
    }

   private:
    PCWSTR m_name;
    double m_at = Seconds(), m_wroteAt = Seconds(), m_time = 0, m_worst = 0;
    double m_took[kParts]{}, m_most[kParts]{};
    int m_by[kParts]{}, m_pictures = 0, m_late = 0, m_lines = 0, m_step = 0;
    bool m_moved = false;
};
