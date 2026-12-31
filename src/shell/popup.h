// A glass menu, used by the menu bar and the dock.
#pragma once
#include "../core/settings.h"
#include "../glass/canvas.h"
#include "../glass/compositor.h"
#include "glyphs.h"
#include "menus.h"

class Popup {
   public:
    enum Side { Below, Above, RightOf, LeftOf };

    HWND Window() const { return m_window; }
    bool IsOpen() const { return m_open; }
    bool IsVisible() const { return m_open || m_shown.x > 0.01f; }
    RECT Area() const { return {m_origin.x, m_origin.y, m_origin.x + m_size.cx, m_origin.y + m_size.cy}; }

    bool Create() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"FurtherisPopup";
        RegisterClassExW(&wc);
        m_window = CreateWindowExW((g_testDraw ? 0 : WS_EX_NOREDIRECTIONBITMAP) | WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                                   wc.lpszClassName, L"Furtheris", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, this);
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

    // `at` is where the edge of the menu goes: its left, or its middle, or its
    // right, by `align`. `back` gets the keyboard again when the menu closes.
    void Open(MenuEntries entries, POINT at, Side side, Ui::Align align, const RECT& screen, float scale, HWND back) {
        m_stack.clear();
        m_entries = std::move(entries);
        if (m_entries.empty()) {
            Close();
            return;
        }
        m_at = at, m_side = side, m_align = align, m_screen = screen, m_scale = scale;
        if (back) {
            m_back = back;
        }
        m_shown = {m_open ? 1.0f : 0.0f, 0};
        m_open = true;
        m_hot = -1;
        m_drag = -1;
        Place();
        ShowWindow(m_window, SW_SHOWNORMAL);
        SetForegroundWindow(m_window);
        SetFocus(m_window);
        m_openedAt = Seconds();
    }

    void Close(bool giveBack = true) {
        if (!m_open) {
            return;
        }
        m_open = false;
        m_drag = -1;
        // Moves the keyboard back to the app, unless another one took it.
        if (giveBack && m_back && IsWindow(m_back) && GetForegroundWindow() == m_window) {
            SetForegroundWindow(m_back);
        }
    }

    // Called for every frame. Returns whether it has to be drawn.
    bool Step(float dt) {
        if (m_open && GetForegroundWindow() != m_window && Seconds() - m_openedAt > 0.25) {
            Close(false);  // Something else was clicked.
        }
        const float target = m_open ? 1.0f : 0.0f;
        if (!m_shown.IsAt(target, 0.004f)) {
            m_shown.Step(target, m_open ? 900 : 700, m_open ? 52 : 53, dt);
            m_dirty = true;
        } else if (m_shown.x != target) {
            m_shown = {target, 0};
            m_dirty = true;
        }
        if (!m_open && m_shown.x < 0.02f && IsWindowVisible(m_window)) {
            m_shown = {};
            ShowWindow(m_window, SW_HIDE);
            m_entries.clear();
        }
        return m_dirty && IsVisible();
    }

    void Invalidate() { m_dirty = true; }
    void Repaint() { m_paint = m_dirty = true; }
    void Lost() {
        m_surface = nullptr;
        m_canvas.Reset();
        m_paint = m_dirty = true;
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
        if (m_paint || m_paintedDark != dark) {
            m_paint = false;
            m_paintedDark = dark;
            m_canvas.Paint(c.Device(), (float)m_size.cx, (float)m_size.cy, [&](Pen& pen) { Paint(pen, dark); });
        }
        const float shown = std::clamp(m_shown.x, 0.0f, 1.0f);
        const float slide = (1 - shown) * 7 * m_scale * (m_side == Below ? -1 : 1);
        return c.Draw(*m_surface, m_origin, [&](ID3D11RenderTargetView* target, const RECT& area, const Backdrops& back) {
            const float m = kMargin * m_scale;
            const D2D_RECT_F panel{m, m + slide, m_size.cx - m, m_size.cy - m + slide};
            c.painter.Begin(c.Context(), target, area, dark);
            c.painter.Glass(panel, FrostedGlass(m_scale, dark), back.soft, 24 * m_scale, shown);
            if (m_canvas.view) {
                c.painter.Picture({0, slide, (float)m_size.cx, m_size.cy + slide}, m_canvas.view.Get(), shown);
            }
            c.painter.End();
        });
    }

    // Glass that's calm enough to read on.
    // `clear` is how much of the wish for clear glass it follows.
    static GlassStyle FrostedGlass(float s, bool dark, float clear = 0.55f) {
        GlassStyle glass;
        glass.radius = 15 * s;
        glass.bevel = 11 * s;
        glass.depth = 18 * s * g_settings.refraction / 100;
        glass.dispersion = 0.08f * g_settings.refraction / 100;
        glass.blur = 13 * s;
        glass.shadow = 0.34f;
        const float colors[2][4] = {{0.985f, 0.99f, 1.0f, 0.60f}, {0.075f, 0.08f, 0.095f, 0.52f}};
        std::copy(colors[dark], colors[dark] + 4, glass.tint);
        glass.Clear(clear * g_settings.clearness / 100);
        return glass;
    }

   private:
    static constexpr float kMargin = 30, kPad = 6, kRow = 27, kLine = 11, kSlider = 40;

    float RowHeight(const MenuEntry& e) const {
        return (e.separator ? kLine : e.change ? kSlider : kRow) * m_scale;
    }

    void Place() {
        const float s = m_scale;
        float width = 190 * s, height = 0;
        bool checks = false;
        for (auto& e : m_entries) {
            checks |= e.checked;
        }
        m_indent = (checks || !m_stack.empty() ? 26 : 14) * s;
        for (auto& e : m_entries) {
            float w = m_indent + Ui::Width(e.text, 13 * s) + (e.hint.empty() ? 0 : Ui::Width(e.hint, 12.5f * s) + 30 * s) +
                      (e.children ? 26 * s : 14 * s) + 2 * kPad * s;
            width = std::max(width, e.change ? 230 * s : w);
            height += RowHeight(e);
        }
        width = std::min(width, 460 * s);
        const float room = (float)(m_screen.bottom - m_screen.top) - 70 * s;
        m_full = height;
        height = std::min(height, room);
        m_scroll = 0;
        const float m = kMargin * s;
        m_size = {(LONG)std::ceil(width + 2 * m), (LONG)std::ceil(height + 2 * kPad * s + 2 * m)};
        float x = m_align == Ui::Left ? m_at.x - m : m_align == Ui::Center ? m_at.x - m_size.cx / 2.0f : m_at.x - m_size.cx + m;
        if (m_side == RightOf || m_side == LeftOf) {
            x = m_side == RightOf ? m_at.x - m : m_at.x - m_size.cx + m;
        }
        x = std::clamp(x, m_screen.left - m + 6 * s, std::max(m_screen.left - m + 6 * s, m_screen.right - m_size.cx + m - 6 * s));
        float y = m_side == Below ? m_at.y - m : m_side == Above ? m_at.y - m_size.cy + m : m_at.y - m_size.cy / 2.0f;
        if (m_side == RightOf || m_side == LeftOf) {
            y = std::clamp(y, m_screen.top - m + 34 * s, std::max(m_screen.top - m + 34 * s, m_screen.bottom - m_size.cy + m - 6 * s));
        }
        m_origin = {(LONG)std::round(x), (LONG)std::round(y)};
        SetWindowPos(m_window, HWND_TOPMOST, m_origin.x, m_origin.y, m_size.cx, m_size.cy, SWP_NOACTIVATE);
        m_paint = m_dirty = true;
    }

    D2D_RECT_F RowRect(int index) const {
        const float m = kMargin * m_scale, p = kPad * m_scale;
        float y = m + p - m_scroll;
        for (int i = 0; i < index; i++) {
            y += RowHeight(m_entries[i]);
        }
        return {m + p, y, m_size.cx - m - p, y + RowHeight(m_entries[index])};
    }

    int RowAt(float x, float y) const {
        const float edge = (kMargin + kPad) * m_scale;
        if (y < edge || y > m_size.cy - edge) {
            return -1;
        }
        for (int i = 0; i < (int)m_entries.size(); i++) {
            const D2D_RECT_F r = RowRect(i);
            if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) {
                return m_entries[i].separator || !m_entries[i].enabled ? -1 : i;
            }
        }
        return -1;
    }

    void Paint(Pen& pen, bool dark) {
        const float s = m_scale, edge = (kMargin + kPad) * s;
        const Color ink = dark ? Color{1, 1, 1, 0.94f} : Color{0.05f, 0.055f, 0.07f, 0.94f};
        D2D_RECT_F clip{0, edge - 1, (float)m_size.cx, m_size.cy - edge + 1};
        pen.t->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_ALIASED);
        for (int i = 0; i < (int)m_entries.size(); i++) {
            const MenuEntry& e = m_entries[i];
            const D2D_RECT_F r = RowRect(i);
            const float middle = (r.top + r.bottom) / 2;
            if (e.separator) {
                pen.Fill({r.left + 8 * s, middle - 0.5f, r.right - 8 * s, middle + 0.5f}, 0, {ink.r, ink.g, ink.b, 0.16f});
                continue;
            }
            if (e.change) {
                PaintSlider(pen, e, r, ink);
                continue;
            }
            Color text = ink;
            if (!e.enabled) {
                text.a = 0.36f;
            } else if (i == m_hot) {
                pen.Fill(r, 8 * s, theme::With(theme::Accent(), 0.94f));
                text = {1, 1, 1, 1};
            }
            if (i == 0 && !m_stack.empty()) {
                glyphs::Chevron(pen, r.left + 13 * s, middle, 14 * s, text, true);
            } else if (e.checked) {
                glyphs::Check(pen, r.left + 13 * s, middle, 14 * s, text);
            }
            pen.Text(e.text, {r.left + m_indent, r.top, r.right - 10 * s, r.bottom}, 13 * s, text, i == 0 && !m_stack.empty());
            Color faint = text;
            faint.a *= i == m_hot ? 0.85f : 0.55f;
            if (e.children) {
                glyphs::Chevron(pen, r.right - 13 * s, middle, 13 * s, faint, false);
            } else if (!e.hint.empty()) {
                pen.Text(e.hint, {r.left, r.top, r.right - 10 * s, r.bottom}, 12.5f * s, faint, false, Ui::Right);
            }
        }
        pen.t->PopAxisAlignedClip();
    }

    void SliderTrack(const D2D_RECT_F& r, float& left, float& right) const {
        left = r.left + 40 * m_scale;
        right = r.right - 18 * m_scale;
    }

    void PaintSlider(Pen& pen, const MenuEntry& e, const D2D_RECT_F& r, Color ink) {
        const float s = m_scale, y = (r.top + r.bottom) / 2, v = std::clamp(e.value(), 0.0f, 1.0f);
        float left, right;
        SliderTrack(r, left, right);
        glyphs::Speaker(pen, r.left + 19 * s, y, 17 * s, ink, v, v <= 0);
        pen.Fill({left, y - 3 * s, right, y + 3 * s}, 3 * s, {ink.r, ink.g, ink.b, 0.18f});
        const float knob = left + (right - left) * v;
        pen.Fill({left, y - 3 * s, std::max(knob, left + 6 * s), y + 3 * s}, 3 * s, theme::Ring());
        pen.Fill({knob - 12 * s, y - 7 * s, knob + 12 * s, y + 10 * s}, 8.5f * s, {0, 0, 0, 0.16f});
        pen.Fill({knob - 12 * s, y - 8.5f * s, knob + 12 * s, y + 8.5f * s}, 8.5f * s, {1, 1, 1});
    }

    void Slide(int i, float x) {
        float left, right;
        SliderTrack(RowRect(i), left, right);
        m_entries[i].change(std::clamp((x - left) / (right - left), 0.0f, 1.0f));
        m_paint = m_dirty = true;
    }

    void Choose(int i) {
        if (i < 0 || i >= (int)m_entries.size() || !m_entries[i].enabled || m_entries[i].separator || m_entries[i].change) {
            return;
        }
        if (i == 0 && !m_stack.empty()) {
            m_entries = std::move(m_stack.back());
            m_stack.pop_back();
            m_hot = -1;
            Place();
            return;
        }
        if (m_entries[i].children) {
            MenuEntries inner = m_entries[i].children();
            if (inner.empty()) {
                return;
            }
            MenuEntry title;
            title.text = m_entries[i].text;
            inner.insert(inner.begin(), title);
            m_stack.push_back(std::move(m_entries));
            m_entries = std::move(inner);
            m_hot = -1;
            Place();
            return;
        }
        auto action = m_entries[i].action;
        Close();
        if (action) {
            action();
        }
    }

    void Move(int step) {
        const int n = (int)m_entries.size();
        int i = m_hot;
        for (int k = 0; k < n; k++) {
            i = i < 0 ? (step > 0 ? 0 : n - 1) : (i + step + n) % n;
            if (!m_entries[i].separator && m_entries[i].enabled) {
                break;
            }
        }
        m_hot = i;
        const D2D_RECT_F r = RowRect(i);
        const float edge = (kMargin + kPad) * m_scale;
        Scroll(r.top < edge ? r.top - edge : r.bottom > m_size.cy - edge ? r.bottom - (m_size.cy - edge) : 0);
        m_paint = m_dirty = true;
    }

    void Scroll(float by) {
        const float room = m_size.cy - 2 * (kMargin + kPad) * m_scale;
        m_scroll = std::clamp(m_scroll + by, 0.0f, std::max(0.0f, m_full - room));
        m_paint = m_dirty = true;
    }

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
        }
        auto* self = (Popup*)GetWindowLongPtrW(window, GWLP_USERDATA);
        if (message == WM_CLOSE && self) {
            self->Close();  // Alt+F4 would end the window for good.
            return 0;
        }
        return self ? self->OnMessage(window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }

    LRESULT OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        const float x = (float)GET_X_LPARAM(lParam), y = (float)GET_Y_LPARAM(lParam);
        // While it goes away, the second click of a double click would do the same once more.
        if (!m_open && (message == WM_LBUTTONDOWN || message == WM_LBUTTONUP || message == WM_MOUSEWHEEL || message == WM_KEYDOWN)) {
            return 0;
        }
        switch (message) {
            case WM_MOUSEMOVE: {
                if (m_drag >= 0) {
                    Slide(m_drag, x);
                    return 0;
                }
                const int hot = RowAt(x, y);
                if (hot != m_hot) {
                    m_hot = hot;
                    m_paint = m_dirty = true;
                    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
                    TrackMouseEvent(&track);
                }
                return 0;
            }
            case WM_MOUSELEAVE:
                if (m_hot >= 0 && m_drag < 0) {
                    m_hot = -1;
                    m_paint = m_dirty = true;
                }
                return 0;
            case WM_LBUTTONDOWN: {
                const float m = kMargin * m_scale;
                if (x < m || y < m || x > m_size.cx - m || y > m_size.cy - m) {
                    Close();  // On the shadow.
                    return 0;
                }
                const int row = RowAt(x, y);
                if (row >= 0 && m_entries[row].change) {
                    m_drag = row;
                    SetCapture(window);
                    Slide(row, x);
                }
                return 0;
            }
            case WM_LBUTTONUP:
                if (m_drag >= 0) {
                    ReleaseCapture();
                } else {
                    Choose(RowAt(x, y));
                }
                return 0;
            case WM_CAPTURECHANGED:
                m_drag = -1;
                return 0;
            case WM_MOUSEWHEEL: {
                const float steps = GET_WHEEL_DELTA_WPARAM(wParam) / 120.0f;
                for (auto& e : m_entries) {
                    if (e.change) {
                        e.change(std::clamp(e.value() + steps * 0.04f, 0.0f, 1.0f));
                        m_paint = m_dirty = true;
                        return 0;
                    }
                }
                Scroll(-steps * 54 * m_scale);
                return 0;
            }
            case WM_KEYDOWN:
                switch (wParam) {
                    case VK_ESCAPE:
                        Close();
                        break;
                    case VK_DOWN:
                    case VK_UP:
                        Move(wParam == VK_DOWN ? 1 : -1);
                        break;
                    case VK_RETURN:
                    case VK_SPACE:
                        Choose(m_hot);
                        break;
                    case VK_RIGHT:
                        if (m_hot >= 0 && m_entries[m_hot].children) {
                            Choose(m_hot);
                        }
                        break;
                    case VK_LEFT:
                        if (!m_stack.empty()) {
                            Choose(0);
                        }
                        break;
                }
                return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    HWND m_window = nullptr, m_back = nullptr;
    std::unique_ptr<Surface> m_surface;
    Canvas m_canvas;
    MenuEntries m_entries;
    std::vector<MenuEntries> m_stack;
    POINT m_at{}, m_origin{};
    SIZE m_size{1, 1};
    RECT m_screen{};
    Side m_side = Below;
    Ui::Align m_align = Ui::Left;
    float m_scale = 1, m_indent = 0, m_scroll = 0, m_full = 0;
    Spring m_shown;
    double m_openedAt = 0;
    int m_hot = -1, m_drag = -1;
    bool m_open = false, m_dirty = false, m_paint = true, m_paintedDark = false;
};
