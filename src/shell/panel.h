// A glass panel above everything, like the search or the control center.
#pragma once
#include "../apps/app_window.h"
#include "../glass/compositor.h"
#include "popup.h"

class Panel {
   public:
    virtual ~Panel() = default;

    HWND Window() const { return m_window; }
    bool IsOpen() const { return m_open; }
    bool IsVisible() const { return m_open || m_shown.x > 0.01f; }
    RECT Area() const { return {m_origin.x, m_origin.y, m_origin.x + m_size.cx, m_origin.y + m_size.cy}; }

    bool Create(PCWSTR className) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = className;
        RegisterClassExW(&wc);
        m_window = CreateWindowExW((g_testDraw ? 0 : WS_EX_NOREDIRECTIONBITMAP) | WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                                   className, L"Furtheris", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, this);
        if (m_window && !g_testDraw) {
            SetLayeredWindowAttributes(m_window, 0, 255, LWA_ALPHA);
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

    void Close(bool giveBack = true) {
        if (!m_open) {
            return;
        }
        m_open = false;
        if (giveBack && m_back && IsWindow(m_back) && GetForegroundWindow() == m_window) {
            SetForegroundWindow(m_back);
        }
        Closed();
    }

    // For every frame. Returns whether it has to be drawn.
    bool Step(float dt) {
        if (!IsVisible()) {
            return false;
        }
        if (m_open && !KeepsOpen() && m_keeper.Look(m_window)) {
            Close(false);
        }
        const float target = m_open ? 1.0f : 0.0f;
        if (!m_shown.IsAt(target, 0.004f)) {
            m_shown.Step(target, m_open ? 800 : 760, m_open ? 46 : 55, dt);
            m_dirty = true;
        } else if (m_shown.x != target) {
            m_shown = {target, 0};
            m_dirty = true;
        }
        if (m_grown.x != m_height) {
            if (m_grown.IsAt(m_height, 0.4f)) {
                m_grown = {m_height, 0};
            } else {
                m_grown.Step(m_height, 700, 48, dt);
            }
            m_dirty = true;
        }
        Tick();
        if (!m_open && m_shown.x < 0.02f) {
            m_shown = {};
            ShowWindow(m_window, SW_HIDE);
            // Nothing of it stays in memory while it isn't needed.
            m_surface = nullptr;
            m_canvas.Reset();
            m_paint = true;
            Hidden();
            return false;
        }
        return m_dirty;
    }

    void Invalidate() { m_dirty = true; }
    void Repaint() { m_paint = m_dirty = true; }
    void Lost() {
        m_surface = nullptr;
        m_canvas.Reset();
        m_paint = m_dirty = true;
        PicturesLost();
    }

    HRESULT Draw(Compositor& c) {
        m_dirty = false;
        const bool dark = IsDark();
        if (!m_surface || m_surface->size.cx != m_size.cx || m_surface->size.cy != m_size.cy) {
            HRESULT hr = c.Attach(m_window, m_size, m_surface);
            if (FAILED(hr)) {
                return hr;
            }
        }
        if (m_paint || m_paintedDark != dark || !m_canvas.view) {
            m_paint = false;
            m_paintedDark = dark;
            const Color ink = dark ? Color{1, 1, 1, 0.95f} : Color{0.05f, 0.055f, 0.07f, 0.95f};
            m_device = c.Device();
            m_canvas.Paint(m_device, (float)m_size.cx, (float)m_size.cy, [&](Pen& pen) {
                const D2D_RECT_F in = Inside();
                D2D_RECT_F clip{in.left, in.top, in.right, in.top + std::max({m_grown.x, m_height, 1.0f})};
                pen.t->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_ALIASED);
                Paint(pen, ink, dark);
                pen.t->PopAxisAlignedClip();
            });
        }
        const float shown = std::clamp(m_shown.x, 0.0f, 1.0f), slide = (1 - m_shown.x) * -10 * m_scale;
        Prepare(c);
        return c.Draw(*m_surface, m_origin, [&](ID3D11RenderTargetView* target, const RECT& area, const Backdrops& back) {
            D2D_RECT_F panel = Inside();
            panel.top += slide;
            panel.bottom = panel.top + m_grown.x;
            c.painter.Begin(c.Context(), target, area, dark);
            Behind(back);
            Glasses(c.painter, back, panel, dark, slide, shown);
            // What's written comes out along with the glass, without being written again.
            const bool growing = m_grown.x != m_height;
            if (growing) {
                c.painter.Above(panel.bottom);
            }
            if (m_canvas.view) {
                const float aside = Aside();
                const float bigger = Zoom() - 1, w = m_size.cx * bigger / 2, h = m_size.cy * bigger / 2;
                c.painter.Picture({aside - w, slide - h, m_size.cx + aside + w, m_size.cy + slide + h}, m_canvas.view.Get(), shown);
            }
            if (growing) {
                c.painter.Above(1e6f);
            }
            Pictures(c.painter, slide, shown);
            c.painter.End();
        });
    }

    virtual bool Escape() { return false; }  // Or true if it does something else than closing.

   protected:
    static constexpr float kMargin = 34;
    float Shown() const { return m_shown.x; }
    // How far down the glass goes right now, while it's getting bigger or smaller.
    float Bottom() const { return Inside().top + m_grown.x; }
    POINT Origin() const { return m_origin; }

    virtual void Paint(Pen& pen, Color ink, bool dark) = 0;
    virtual void Prepare(Compositor&) {}  // Textures that are needed for drawing.
    // What it's all on: one piece of glass, unless it's made of more.
    virtual void Glasses(GlassPainter& painter, const Backdrops& back, const D2D_RECT_F& panel, bool dark, float /*slide*/, float opacity) {
        GlassStyle glass = Popup::FrostedGlass(m_scale, dark);
        glass.radius = Radius() * m_scale;
        glass.bevel = 15 * m_scale;
        glass.depth *= 1.4f;
        painter.Glass(panel, glass, back.soft, 28 * m_scale, opacity);
    }
    virtual float Aside() const { return 0; }  // How far the writing is moved to the right.
    virtual float Zoom() const { return 1; }   // How much bigger it is for now, around the middle.
    virtual void Behind(const Backdrops&) {}
    virtual bool KeepsOpen() const { return false; }  // Although another window has the keyboard.
    virtual bool OnGlass(float x, float y) const {
        D2D_RECT_F in = Inside();
        in.bottom = in.top + m_height;
        return In(in, x, y);
    }
    virtual void Pictures(GlassPainter&, float /*slide*/, float /*opacity*/) {}
    virtual void PicturesLost() {}
    virtual float Radius() const { return 24; }
    virtual void Tick() {}
    virtual void Closed() {}
    virtual void Dismiss() { Close(); }  // Alt+F4.
    virtual void Hidden() {}
    virtual void Down(float, float) {}
    virtual void Move(float, float, bool /*pressed*/) {}
    virtual void Up(float, float) {}
    virtual void Menu(float, float) {}  // The right button.
    virtual void Wheel(float, float, float /*steps*/) {}
    virtual void Key(WPARAM) {}
    virtual void Char(wchar_t) {}
    virtual LRESULT Other(HWND window, UINT message, WPARAM wParam, LPARAM lParam) { return DefWindowProcW(window, message, wParam, lParam); }

    // `x` and `y` are of the glass, `most` is the height that it can grow to.
    // Without `take`, it leaves the keyboard to the window that has it.
    // How much smaller something has to be for the room that's there.
    static float Fitting(float size, float room) { return std::clamp(room / std::max(size, 1.0f), 0.5f, 1.0f); }
    void Show(float x, float y, float width, float height, float most, float scale, HWND back, bool take = true) {
        m_scale = scale;
        if (back) {
            m_back = back;
        }
        const float m = kMargin * scale;
        m_origin = {(LONG)std::round(x - m), (LONG)std::round(y - m)};
        m_size = {(LONG)std::ceil(width + 2 * m), (LONG)std::ceil(most + 2 * m)};
        m_height = height;
        m_grown = {height, 0};
        SetWindowPos(m_window, HWND_TOPMOST, m_origin.x, m_origin.y, m_size.cx, m_size.cy, SWP_NOACTIVATE);
        m_open = true;
        // Without it, also a click leaves the keyboard where it is.
        const LONG_PTR style = GetWindowLongPtrW(m_window, GWL_EXSTYLE);
        SetWindowLongPtrW(m_window, GWL_EXSTYLE, take ? style & ~WS_EX_NOACTIVATE : style | WS_EX_NOACTIVATE);
        m_openedAt = Seconds();
        if (take) {
            ShowWindow(m_window, SW_SHOWNORMAL);
            SetForegroundWindow(m_window);
            if (GetForegroundWindow() != m_window) {
                // Only who had the last key may do that. This one means nothing.
                INPUT key[2]{};
                key[0].type = key[1].type = INPUT_KEYBOARD;
                key[0].ki.wVk = key[1].ki.wVk = 0xE8;
                key[1].ki.dwFlags = KEYEVENTF_KEYUP;
                SendInput(2, key, sizeof(INPUT));
                SetForegroundWindow(m_window);
            }
            SetFocus(m_window);
        } else {
            ShowWindow(m_window, SW_SHOWNOACTIVATE);
        }
        m_keeper.Opened();
        Repaint();
    }
    // Somewhere else on the screen.
    void Shift(LONG x, LONG y) {
        m_origin.x += x, m_origin.y += y;
        SetWindowPos(m_window, nullptr, m_origin.x, m_origin.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        m_dirty = true;
    }
    void Grow(float height) {
        if (height != m_height) {
            m_height = height;
            Repaint();
        }
    }
    D2D_RECT_F Inside() const {
        const float m = kMargin * m_scale;
        return {m, m, m_size.cx - m, m_size.cy - m};
    }
    static bool In(const D2D_RECT_F& r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

    HWND m_window = nullptr, m_back = nullptr;
    ID3D11Device* m_device = nullptr;
    float m_scale = 1, m_height = 0;
    double m_openedAt = 0;

   private:
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
        }
        auto* self = (Panel*)GetWindowLongPtrW(window, GWLP_USERDATA);
        if (message == WM_CLOSE && self) {
            self->Dismiss();  // Alt+F4 would end the window for good.
            return 0;
        }
        return self ? self->OnMessage(window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }
    LRESULT OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        const float x = (float)GET_X_LPARAM(lParam), y = (float)GET_Y_LPARAM(lParam);
        // While it goes away, the second click of a double click would open the same once more.
        if (!m_open && (message == WM_LBUTTONDOWN || message == WM_RBUTTONUP || message == WM_MOUSEWHEEL || message == WM_KEYDOWN || message == WM_CHAR)) {
            return 0;
        }
        switch (message) {
            case WM_LBUTTONDOWN: {
                if (!OnGlass(x, y)) {
                    Close();  // Next to it.
                    return 0;
                }
                m_pressed = true;
                SetCapture(window);
                Down(x, y);
                return 0;
            }
            case WM_MOUSEMOVE: {
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
                TrackMouseEvent(&track);
                Move(x, y, m_pressed);
                return 0;
            }
            case WM_MOUSELEAVE:
                Move(-1, -1, false);
                return 0;
            case WM_RBUTTONUP:
                Menu(x, y);
                return 0;
            case WM_LBUTTONUP:
                if (m_pressed) {
                    m_pressed = false;
                    ReleaseCapture();
                    Up(x, y);
                }
                return 0;
            case WM_CAPTURECHANGED:
                m_pressed = false;
                return 0;
            case WM_MOUSEWHEEL: {
                POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ScreenToClient(window, &p);
                Wheel((float)p.x, (float)p.y, GET_WHEEL_DELTA_WPARAM(wParam) / 120.0f);
                return 0;
            }
            case WM_KEYDOWN:
                if (wParam == VK_ESCAPE) {
                    if (!Escape()) {
                        Close();
                    }
                } else {
                    Key(wParam);
                }
                return 0;
            case WM_CHAR:
                Char((wchar_t)wParam);
                return 0;
            case WM_SYSKEYDOWN:
                if (wParam == VK_F4) {
                    Dismiss();
                }
                return 0;
            case WM_SYSKEYUP:  // Letting go of Alt would look for a menu.
            case WM_SYSCHAR:
                return 0;  // Alt is still down from the shortcut.
        }
        return Other(window, message, wParam, lParam);
    }

    std::unique_ptr<Surface> m_surface;
    Canvas m_canvas;
    POINT m_origin{};
    SIZE m_size{1, 1};
    Spring m_shown, m_grown;
    KeyboardKeeper m_keeper;
    bool m_open = false, m_dirty = false, m_paint = true, m_paintedDark = false, m_pressed = false;
};
