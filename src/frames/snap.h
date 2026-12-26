// Dragging a window to an edge of the screen: where it would go, and a hint of
// it on the screen.
#pragma once
#include "../core/settings.h"

struct SnapZone {
    enum Kind { None, Maximize, Part } kind = None;
    float left = 0, top = 0, right = 1, bottom = 1;  // Of the free area.

    bool operator==(const SnapZone&) const = default;
};

// `near` is how close to an edge is close enough, `corner` how long corners are.
inline SnapZone SnapAt(POINT p, const RECT& screen, int near_, int corner) {
    const bool left = p.x <= screen.left + near_, right = p.x >= screen.right - 1 - near_;
    const bool top = p.y <= screen.top + near_;
    if (left || right) {
        const float x0 = left ? 0.0f : 0.5f;
        if (p.y < screen.top + corner) {
            return {SnapZone::Part, x0, 0, x0 + 0.5f, 0.5f};
        }
        if (p.y >= screen.bottom - corner) {
            return {SnapZone::Part, x0, 0.5f, x0 + 0.5f, 1};
        }
        return {SnapZone::Part, x0, 0, x0 + 0.5f, 1};
    }
    return top ? SnapZone{SnapZone::Maximize, 0, 0, 1, 1} : SnapZone{};
}

inline RECT SnapRect(const SnapZone& z, const RECT& work) {
    const float w = (float)(work.right - work.left), h = (float)(work.bottom - work.top);
    return {work.left + (LONG)(w * z.left), work.top + (LONG)(h * z.top), work.left + (LONG)(w * z.right),
            work.top + (LONG)(h * z.bottom)};
}

// A light pane where the window would go.
class SnapHint {
   public:
    ~SnapHint() { Hide(); }

    // `below` is the window that's being moved.
    void Show(const SnapZone& zone, const RECT& work, HWND below) {
        if (zone == m_zone && m_window) {
            return;
        }
        m_zone = zone;
        if (zone.kind == SnapZone::None) {
            Hide();
            return;
        }
        if (!m_window) {
            WNDCLASSW wc{};
            wc.lpfnWndProc = [](HWND window, UINT message, WPARAM wParam, LPARAM lParam) -> LRESULT { return message == WM_CLOSE ? 0 : DefWindowProcW(window, message, wParam, lParam); };
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = L"FurtherisSnap";
            wc.hbrBackground = CreateSolidBrush(RGB(110, 165, 235));
            RegisterClassW(&wc);
            m_window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"",
                                       WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
            SetLayeredWindowAttributes(m_window, 0, 96, LWA_ALPHA);
            DWORD round = 2;
            DwmSetWindowAttribute(m_window, 33, &round, sizeof(round));
        }
        RECT r = SnapRect(zone, work);
        InflateRect(&r, -8, -8);
        SetWindowPos(m_window, below, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    void Hide() {
        if (m_window) {
            DestroyWindow(m_window);
            m_window = nullptr;
        }
        m_zone = {};
    }

   private:
    HWND m_window = nullptr;
    SnapZone m_zone;
};
