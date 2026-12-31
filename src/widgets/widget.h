// Something on the desktop: above the wallpaper and the icons, and below all
// windows. It can be moved, and made bigger at its corner. What it looks like
// is up to its `Face`, which can be drawn without a window too.
#pragma once
#include <functional>

#include "../core/smooth.h"
#include "../glass/compositor.h"
#include "../shell/apps.h"
#include "../shell/windows.h"

// Where its settings are.
struct WidgetSpot {
    PCWSTR className;
    bool* on;
    float *x, *y, *size;  // Its middle in percent of the screen.
    float least, most;
};

template <class Face>
class DesktopWidget {
   public:
    explicit DesktopWidget(const WidgetSpot& spot) : m_spot(spot) {}
    virtual ~DesktopWidget() = default;

    std::function<void()> onChange;       // Moved, or made bigger.
    std::function<void(POINT)> openMenu;  // With the right mouse button.
    std::function<void(D2D_RECT_F&)> onSnap;  // May move it a little while it's pulled. Of the screen, in pixels.
    std::function<void()> onDropped;

    // Where it is on the screen, without its shadow.
    D2D_RECT_F Where() const {
        const D2D_RECT_F c = m_face.Content();
        return {m_at.x + c.left, m_at.y + c.top, m_at.x + c.right, m_at.y + c.bottom};
    }
    bool IsShown() const { return m_shown.x > 0; }

    HWND Window() const { return m_window; }

    bool Create() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = m_spot.className;
        RegisterClassExW(&wc);
        m_window = CreateWindowExW((g_testDraw ? 0 : WS_EX_NOREDIRECTIONBITMAP) | WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                   wc.lpszClassName, L"Furtheris", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, this);
        if (m_window && !g_testDraw) {
            SetLayeredWindowAttributes(m_window, 0, 255, LWA_ALPHA);
        }
        if (m_window) {
            SetPropW(m_window, L"FurtherisWidget", (HANDLE)TRUE);
        }
        return m_window != nullptr;
    }

    void Destroy() {
        m_surface = nullptr;
        if (m_window) {
            SetWindowLongPtrW(m_window, GWLP_USERDATA, 0);
            DestroyWindow(m_window);
            m_window = nullptr;
        }
    }

    void Place(const RECT& screen, float scale) {
        SetScreen(screen, scale);
        m_moved = true;
    }

    void Lost() {
        m_surface = nullptr;
        m_face.Lost();
        m_dirty = true;
    }
    void Invalidate() { m_dirty = true; }

    // Called for every frame. Returns whether it has to be drawn.
    bool Step(float dt) {
        const bool on = Wanted();
        const float target = on ? 1.0f : 0.0f;
        if (!on && m_shown.x == 0) {
            return false;
        }
        if (!m_shown.IsAt(target, 0.004f)) {
            m_shown.Step(target, 160, 26, dt);
            m_dirty = true;
        } else if (m_shown.x != target) {
            m_shown = {target, 0};
            m_dirty = true;
        }
        if (!on && m_shown.x < 0.01f) {
            // Nothing is kept for what isn't there.
            m_shown = {};
            m_dirty = false;
            ShowWindow(m_window, SW_HIDE);
            m_surface = nullptr;
            m_face = Face();
            return false;
        }

        POINT cursor{};
        GetCursorPos(&cursor);
        m_hot = m_drag != kNone || m_under.Is(cursor, m_window);
        const float hover = m_hot ? 1.0f : 0.0f;
        if (!m_hover.IsAt(hover, 0.01f)) {
            m_hover.Step(hover, 240, 31, dt);
            m_dirty = true;
        } else if (m_hover.x != hover) {
            m_hover = {hover, 0};
            m_dirty = true;
        }
        if (m_drag != kNone) {
            Drag(cursor);
        }

        int part = -1;
        if (m_hot && m_drag == kNone) {
            part = PartAt((float)(cursor.x - m_at.x), (float)(cursor.y - m_at.y));
        }
        const int change = Update(m_scale, part, m_down);
        m_dirty |= change != kSame;
        m_moved |= change == kResized;
        if (m_moved) {
            Move();
            m_againAt = Seconds() + 0.15;
        } else if (m_againAt && Seconds() > m_againAt) {
            // Once more when the window has settled in its new size.
            m_againAt = 0;
            m_dirty = true;
        }
        if (!IsWindowVisible(m_window)) {
            SetWindowPos(m_window, film::Bottom(m_window), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            m_frontAt = 0;
        }
        return m_dirty || m_face.Moves();
    }

    // One of nine places, 0..2 from the left and the top.
    void PutAt(int across, int down) {
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(MonitorFromRect(&m_screen, MONITOR_DEFAULTTOPRIMARY), &mi);
        const D2D_RECT_F c = m_face.Content();
        const float w = (float)(m_screen.right - m_screen.left), h = (float)(m_screen.bottom - m_screen.top), edge = 32 * m_scale;
        const float x[] = {mi.rcWork.left + edge + (c.right - c.left) / 2, m_screen.left + w / 2, mi.rcWork.right - edge - (c.right - c.left) / 2};
        const float y[] = {mi.rcWork.top + edge + (c.bottom - c.top) / 2, (mi.rcWork.top + mi.rcWork.bottom) / 2.0f,
                           mi.rcWork.bottom - edge - (c.bottom - c.top) / 2};
        (*m_spot.x) = std::clamp((x[across] - m_screen.left) * 100 / w, 0.0f, 100.0f);
        (*m_spot.y) = std::clamp((y[down] - m_screen.top) * 100 / h, 0.0f, 100.0f);
        m_moved = true;
    }

    // Whether it needs every frame, and not only one now and then.
    // One that isn't on the desktop needs none at all.
    bool IsBusy() const { return m_drag != kNone || (m_shown.x != 0 && m_shown.x != 1) || (m_hover.x > 0 && m_hover.x < 1); }

    HRESULT Draw(Compositor& c) {
        m_dirty = false;
        const RECT window = WindowRect();
        const SIZE size{window.right - window.left, window.bottom - window.top};
        if (!m_surface || m_surface->size.cx != size.cx || m_surface->size.cy != size.cy) {
            const HRESULT hr = c.Attach(m_window, size, m_surface);
            if (FAILED(hr)) {
                return hr;
            }
        }
        return c.Draw(*m_surface, {window.left, window.top}, [&](ID3D11RenderTargetView* target, const RECT& area, const Backdrops& back) {
            const SIZE face = m_face.Size();
            m_face.Draw(c.painter, c.Device(), c.Context(), target, {area.left, area.top, area.left + face.cx, area.top + face.cy}, back,
                        std::clamp(m_hover.x, 0.0f, 1.0f), std::clamp(m_shown.x, 0.0f, 1.0f));
        }, true);
    }

    // Smaller on a screen where little fits, or they'd lie on each other.
    void SetScreen(const RECT& screen, float scale) {
        m_screen = screen;
        m_scale = scale * std::clamp(std::min((screen.bottom - screen.top) / scale / 720, (screen.right - screen.left) / scale / 960), 0.5f, 1.0f);
    }
    // Pulled from somewhere else, with the button that's already down.
    void Grab() {
        GetCursorPos(&m_from);
        m_startX = (*m_spot.x) = (m_from.x - m_screen.left) * 100.0f / std::max(1L, m_screen.right - m_screen.left);
        m_startY = (*m_spot.y) = (m_from.y - m_screen.top) * 100.0f / std::max(1L, m_screen.bottom - m_screen.top);
        m_down = -1;
        m_drag = kMove;
        m_pulled = m_moved = true;
        m_raise = true;  // Above everything until it's let go.
        SetCapture(m_window);
    }

    // Right above the desktop, also when Win+D brings that to the front.
    void KeepOnDesktop(double now) {
        if (m_drag != kNone) {
            // A new one is only shown a moment after it was pulled.
            if (m_raise && IsWindowVisible(m_window)) {
                m_raise = false;
                SetWindowPos(m_window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
            }
            m_front = nullptr;
            m_frontAt = 0;
            return;
        }
        HWND front = GetForegroundWindow();
        if (m_shown.x == 0 || (front == m_front && now < m_frontAt)) {
            return;
        }
        m_front = front;
        m_frontAt = now + 1;
        const UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING;
        HWND desktop = nullptr;
        for (HWND w = m_window; (w = GetWindow(w, GW_HWNDPREV));) {
            if (IsWindowVisible(w) && windows::IsDesktop(w)) {
                desktop = w;
            }
        }
        if (desktop) {
            HWND above = GetWindow(desktop, GW_HWNDPREV);
            SetWindowPos(m_window, above ? above : HWND_TOP, 0, 0, 0, 0, flags);
            return;
        }
        for (HWND w = m_window; (w = GetWindow(w, GW_HWNDNEXT));) {
            RECT r;
            if (!IsWindowVisible(w) || IsIconic(w) || IsCloaked(w) || !GetWindowRect(w, &r) || r.right <= r.left || r.bottom <= r.top) {
                continue;
            }
            if (GetPropW(w, L"FurtherisWidget")) {
                continue;  // They're all on the same level.
            }
            if (!windows::IsDesktop(w)) {
                SetWindowPos(m_window, film::Bottom(m_window), 0, 0, 0, 0, flags);
            }
            return;
        }
    }

   protected:
    enum Change { kSame, kRepaint, kResized };

    virtual bool Wanted() const { return *m_spot.on; }
    // Works out what to show now. `hot` is the part under the mouse, and `down`
    // the one that's pressed, or -1.
    virtual int Update(float scale, int hot, int down) = 0;
    // Parts that can be clicked, and don't move it.
    virtual int PartAt(float, float) const { return -1; }
    virtual void Click(int, float, float) {}
    virtual void Tap() {}  // Clicked, and not on one of those parts.

    Face m_face;
    WidgetSpot m_spot;

   private:
    enum Dragging { kNone, kMove, kSize };

    RECT WindowRect() const {
        const SIZE size = m_face.Size();
        // While it's being made bigger there's room left, so that it doesn't
        // need a new surface for every step.
        const LONG room = m_drag == kSize ? 256 : 1;
        const SIZE full{(size.cx + room - 1) / room * room, (size.cy + room - 1) / room * room};
        return {m_at.x, m_at.y, m_at.x + full.cx, m_at.y + full.cy};
    }

    // From where its middle is, but all of it on the screen.
    void Move() {
        m_moved = false;
        const SIZE size = m_face.Size();
        const D2D_RECT_F c = m_face.Content();
        const float w = (float)(m_screen.right - m_screen.left), h = (float)(m_screen.bottom - m_screen.top);
        const float halfX = (c.right - c.left) / 2, halfY = (c.bottom - c.top) / 2;
        const float x = std::clamp(w * (*m_spot.x) / 100, std::min(halfX, w / 2), std::max(w - halfX, w / 2));
        const float y = std::clamp(h * (*m_spot.y) / 100, std::min(halfY, h / 2), std::max(h - halfY, h / 2));
        m_at = {m_screen.left + (LONG)std::lround(x - size.cx / 2.0f), m_screen.top + (LONG)std::lround(y - size.cy / 2.0f)};
        const RECT r = WindowRect();
        SetWindowPos(m_window, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                     SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER);
        m_dirty = true;
    }

    void Drag(POINT cursor) {
        const float w = (float)(m_screen.right - m_screen.left), h = (float)(m_screen.bottom - m_screen.top);
        if (m_drag == kMove) {
            float x = m_startX + (cursor.x - m_from.x) * 100 / w, y = m_startY + (cursor.y - m_from.y) * 100 / h;
            if (std::hypot(cursor.x - m_from.x, cursor.y - m_from.y) > 4) {
                m_pulled = true;
            }
            if (!m_pulled) {
                return;
            }
            if (onSnap && GetAsyncKeyState(VK_MENU) >= 0) {
                const D2D_RECT_F c = m_face.Content();
                const float halfX = (c.right - c.left) / 2, halfY = (c.bottom - c.top) / 2, px = m_screen.left + x * w / 100, py = m_screen.top + y * h / 100;
                D2D_RECT_F r{px - halfX, py - halfY, px + halfX, py + halfY};
                onSnap(r);
                x = ((r.left + r.right) / 2 - m_screen.left) * 100 / w, y = ((r.top + r.bottom) / 2 - m_screen.top) * 100 / h;
            }
            x = std::clamp(x, 0.0f, 100.0f), y = std::clamp(y, 0.0f, 100.0f);
            if (x != (*m_spot.x) || y != (*m_spot.y)) {
                (*m_spot.x) = x, (*m_spot.y) = y;
                m_moved = true;
            }
            return;
        }
        // The middle stays where it is, so the corner moves half as much.
        const float cx = m_middle.x, cy = m_middle.y;
        const float before = std::max(20.0f, std::hypot(m_from.x - cx, m_from.y - cy)), after = std::hypot(cursor.x - cx, cursor.y - cy);
        const float size = std::round(std::clamp(m_startSize * after / before, m_spot.least, m_spot.most));
        if (size != (*m_spot.size)) {
            (*m_spot.size) = size;
            m_moved = true;
        }
    }

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
        }
        auto* self = (DesktopWidget*)GetWindowLongPtrW(window, GWLP_USERDATA);
        if (message == WM_CLOSE && self) {
            return 0;
        }
        return self ? self->OnMessage(window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }

    LRESULT OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        switch (message) {
            case WM_MOUSEACTIVATE:
                return MA_NOACTIVATE;
            case WM_SETCURSOR: {
                POINT p;
                GetCursorPos(&p);
                const bool corner = m_drag == kSize || (m_drag == kNone && m_face.OnCorner((float)(p.x - m_at.x), (float)(p.y - m_at.y)));
                SetCursor(LoadCursorW(nullptr, corner ? IDC_SIZENWSE : IDC_ARROW));
                return TRUE;
            }
            case WM_LBUTTONDOWN: {
                GetCursorPos(&m_from);
                m_down = PartAt((float)GET_X_LPARAM(lParam), (float)GET_Y_LPARAM(lParam));
                if (m_down >= 0) {
                    m_dirty = true;
                    SetCapture(window);
                    return 0;
                }
                const SIZE size = m_face.Size();
                m_middle = {m_at.x + size.cx / 2.0f, m_at.y + size.cy / 2.0f};
                m_startX = (m_middle.x - m_screen.left) * 100 / (m_screen.right - m_screen.left);
                m_startY = (m_middle.y - m_screen.top) * 100 / (m_screen.bottom - m_screen.top);
                m_startSize = (*m_spot.size);
                m_pulled = false;
                m_drag = m_face.OnCorner((float)GET_X_LPARAM(lParam), (float)GET_Y_LPARAM(lParam)) ? kSize : kMove;
                m_moved = true;
                SetCapture(window);
                return 0;
            }
            case WM_LBUTTONUP: {
                const float x = (float)GET_X_LPARAM(lParam), y = (float)GET_Y_LPARAM(lParam);
                const int part = m_down;
                const bool tap = m_drag == kMove && !m_pulled;
                ReleaseCapture();
                if (tap) {
                    Tap();
                }
                if (part >= 0 && part == PartAt(x, y)) {
                    Click(part, x, y);
                }
                return 0;
            }
            case WM_CAPTURECHANGED:
                m_dirty |= m_down >= 0;
                m_down = -1;
                if (m_drag != kNone) {
                    m_drag = kNone;
                    m_moved = true;
                    if (onDropped) {
                        onDropped();
                    }
                    if (onChange) {
                        onChange();
                    }
                }
                return 0;
            case WM_RBUTTONUP: {
                POINT p;
                GetCursorPos(&p);
                if (openMenu) {
                    openMenu(p);
                }
                return 0;
            }
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    HWND m_window = nullptr, m_front = nullptr;
    std::unique_ptr<Surface> m_surface;
    RECT m_screen{};
    POINT m_at{}, m_from{};
    V2 m_middle{};
    float m_scale = 1, m_startX = 0, m_startY = 0, m_startSize = 0;
    Dragging m_drag = kNone;
    bool m_raise = false;
    int m_down = -1;
    Spring m_shown, m_hover;
    double m_frontAt = 0, m_againAt = 0;
    bool m_dirty = true, m_moved = true, m_hot = false, m_pulled = false;
    Under m_under;
};
