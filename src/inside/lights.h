// The three window buttons on the left, like on our own frames, but as a small
// window inside of the app's window. So they move together with it.
#pragma once
#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "../core/window_buttons.h"

class Lights {
   public:
    static constexpr int kWidth = 82, kHeight = 28;  // At 100%.
    static constexpr float kLeft = 14;
    static constexpr WCHAR kClass[] = L"FurtherisLights";

    static HWND Create(HWND parent, HINSTANCE module) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = Proc;
        wc.hInstance = module;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kClass;
        RegisterClassExW(&wc);
        auto* self = new Lights;
        self->m_parent = parent;
        HWND window = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOPARENTNOTIFY, kClass, L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 1, 1, parent,
                                      nullptr, module, self);
        if (!window) {
            delete self;
        }
        return window;
    }

    // In the parent's own pixels. `middle` is where the tabs have their middle.
    static void Place(HWND window, int middle, bool dark, bool active) {
        auto* self = Of(window);
        if (!self) {
            return;
        }
        const float s = GetDpiForWindow(self->m_parent) / 96.0f;
        const RECT r{0, middle - (int)(kHeight * s) / 2, (int)(kWidth * s), 0};
        if (GetWindow(self->m_parent, GW_CHILD) != window || !EqualRect(&r, &self->m_at)) {
            self->m_at = r;
            SetWindowPos(window, HWND_TOP, r.left, r.top, r.right, (int)(kHeight * s), SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
        if (s != self->m_scale || dark != self->m_dark || active != self->m_active || !self->m_painted) {
            self->m_scale = s;
            self->m_dark = dark;
            self->m_active = active;
            self->Paint(window);
        }
    }

    static int At(float x, float y) {
        for (int i = 0; i < 3; i++) {
            const float left = kLeft + buttons::kStep * i;
            if (x >= left - 5 && x < left + buttons::kStep - 5 && y >= 1 && y < kHeight - 1) {
                return i;
            }
        }
        return -1;
    }

   private:
    static Lights* Of(HWND window) { return (Lights*)GetWindowLongPtrW(window, GWLP_USERDATA); }

    static LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
        }
        Lights* self = Of(window);
        if (!self) {
            return DefWindowProcW(window, message, wParam, lParam);
        }
        const int at = At(GET_X_LPARAM(lParam) / self->m_scale, GET_Y_LPARAM(lParam) / self->m_scale);
        switch (message) {
            case WM_NCHITTEST:
                return HTCLIENT;
            case WM_MOUSEACTIVATE:
                return MA_ACTIVATE;
            case WM_MOUSEMOVE: {
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
                TrackMouseEvent(&track);
                self->Hot(window, at);
                return 0;
            }
            case WM_MOUSELEAVE:
                self->Hot(window, -1);
                return 0;
            case WM_LBUTTONDOWN:
            case WM_LBUTTONDBLCLK:
                self->m_down = at;
                SetCapture(window);
                self->Paint(window);
                return 0;
            case WM_LBUTTONUP: {
                const int pressed = self->m_down;
                self->m_down = -1;
                ReleaseCapture();
                self->Paint(window);
                if (pressed >= 0 && pressed == at) {
                    HWND parent = self->m_parent;
                    PostMessageW(parent, WM_SYSCOMMAND,
                                 pressed == 0 ? SC_CLOSE : pressed == 1 ? SC_MINIMIZE : IsZoomed(parent) ? SC_RESTORE : SC_MAXIMIZE, 0);
                }
                return 0;
            }
            case WM_CAPTURECHANGED:
                self->m_down = -1;
                return 0;
            case WM_NCDESTROY:
                SetWindowLongPtrW(window, GWLP_USERDATA, 0);
                delete self;
                return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    void Hot(HWND window, int at) {
        if (at != m_hot) {
            m_hot = at;
            Paint(window);
        }
    }

    static float Line(float x, float y, float ax, float ay, float bx, float by) {
        const float dx = bx - ax, dy = by - ay;
        const float t = std::clamp(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
        return std::hypot(x - ax - t * dx, y - ay - t * dy);
    }

    void Paint(HWND window) {
        const float s = m_scale;
        const int w = (int)(kWidth * s), h = (int)(kHeight * s);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        void* bits = nullptr;
        HDC dc = CreateCompatibleDC(nullptr);
        HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bitmap) {
            DeleteDC(dc);
            return;
        }
        const bool lit = m_active || m_hot >= 0;
        for (int py = 0; py < h; py++) {
            for (int px = 0; px < w; px++) {
                // Almost nothing, so that the space between them takes the mouse as well.
                float c[3] = {0, 0, 0}, alpha = 1.0f / 255;
                auto over = [&](float r, float g, float b, float a) {
                    const float ink[3] = {r, g, b};
                    for (int k = 0; k < 3; k++) {
                        c[k] = ink[k] * a + c[k] * (1 - a);
                    }
                    alpha = a + alpha * (1 - a);
                };
                const int i = std::clamp((int)(((px + 0.5f) / s - kLeft + (buttons::kStep - buttons::kSize) / 2) / buttons::kStep), 0, 2);
                const float r = buttons::kSize / 2 * s, x = (px + 0.5f) - (kLeft + buttons::kStep * i) * s - r, y = (py + 0.5f) - h / 2.0f;
                const float body = std::clamp(r + 0.5f - std::hypot(x, y), 0.0f, 1.0f);
                if (body > 0) {
                    const float k = m_down == i && m_hot == i ? 0.78f : 1.0f, plain = m_dark ? 1.0f : 0.0f;
                    const buttons::Rgb color = buttons::At(i, (y + r) / (2 * r));
                    lit ? over(color.r * k, color.g * k, color.b * k, body) : over(plain, plain, plain, (m_dark ? 0.22f : 0.17f) * body);
                    if (m_hot >= 0) {
                        const float d = buttons::kSignSize * s, half = buttons::kSignWidth / 2 * s;
                        float sign;
                        if (i == 0) {
                            sign = std::min(Line(x, y, -d * 0.8f, -d * 0.8f, d * 0.8f, d * 0.8f), Line(x, y, -d * 0.8f, d * 0.8f, d * 0.8f, -d * 0.8f)) - half;
                        } else if (i == 1) {
                            sign = Line(x, y, -d * 1.15f, 0, d * 1.15f, 0) - half;
                        } else {
                            // Two corners that point away from each other.
                            sign = std::max(std::max(std::fabs(x), std::fabs(y)) - d * 0.92f, (d * 0.39f - std::fabs(x + y)) * 0.707f);
                        }
                        over(0, 0, 0, buttons::kSignAlpha * std::clamp(0.5f - sign, 0.0f, 1.0f));
                    }
                }
                auto byte = [](float v) { return (DWORD)std::lround(std::clamp(v, 0.0f, 1.0f) * 255); };
                ((DWORD*)bits)[py * w + px] = byte(alpha) << 24 | byte(c[0]) << 16 | byte(c[1]) << 8 | byte(c[2]);
            }
        }
        HGDIOBJ old = SelectObject(dc, bitmap);
        POINT from{0, 0};
        SIZE size{w, h};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        m_painted = UpdateLayeredWindow(window, nullptr, nullptr, &size, dc, &from, 0, &blend, ULW_ALPHA);
        SelectObject(dc, old);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }

    HWND m_parent = nullptr;
    RECT m_at{-1, -1, -1, -1};
    float m_scale = 1;
    bool m_dark = false, m_active = false, m_painted = false;
    int m_hot = -1, m_down = -1;
};

// Where there's nothing in the row of the tabs, the window is moved by our own
// strip. The app's framework has areas for that too, but they depend on a frame
// that isn't there anymore.
class Strip {
   public:
    static constexpr WCHAR kClass[] = L"FurtherisStrip";

    static HWND Create(HWND parent, HINSTANCE module) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = Proc;
        wc.hInstance = module;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
        wc.lpszClassName = kClass;
        RegisterClassExW(&wc);
        HWND window = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOPARENTNOTIFY, kClass, L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 1, 1, parent,
                                      nullptr, module, nullptr);
        if (window) {
            // Can't be seen, but it takes the mouse.
            SetLayeredWindowAttributes(window, 0, 1, LWA_ALPHA);
        }
        return window;
    }

    // From `left` to the right edge, without the tabs. Right under the buttons.
    static void Place(HWND window, HWND lights, int left, int width, int height, const RECT& tabs) {
        const RECT want{left, 0, std::max(left + 1, width), std::max(1, height)};
        RECT now;
        GetWindowRect(window, &now);
        MapWindowPoints(nullptr, GetParent(window), (POINT*)&now, 2);
        RECT hole = tabs;
        OffsetRect(&hole, -left, 0);
        const RECT old{(LONG)(INT_PTR)GetPropW(window, L"l"), (LONG)(INT_PTR)GetPropW(window, L"t"), (LONG)(INT_PTR)GetPropW(window, L"r"),
                       (LONG)(INT_PTR)GetPropW(window, L"b")};
        const bool moved = !EqualRect(&now, &want);
        if (moved || !EqualRect(&old, &hole)) {
            HRGN region = CreateRectRgn(0, 0, want.right - want.left, want.bottom);
            HRGN inner = CreateRectRgnIndirect(&hole);
            CombineRgn(region, region, inner, RGN_DIFF);
            DeleteObject(inner);
            SetWindowRgn(window, region, FALSE);
            SetPropW(window, L"l", (HANDLE)(INT_PTR)hole.left);
            SetPropW(window, L"t", (HANDLE)(INT_PTR)hole.top);
            SetPropW(window, L"r", (HANDLE)(INT_PTR)hole.right);
            SetPropW(window, L"b", (HANDLE)(INT_PTR)hole.bottom);
        }
        if (moved || GetWindow(window, GW_HWNDPREV) != lights || !IsWindowVisible(window)) {
            SetWindowPos(window, lights ? lights : HWND_TOP, want.left, 0, want.right - want.left, want.bottom, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
    }

   private:
    static LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        HWND parent = GetParent(window);
        switch (message) {
            case WM_NCHITTEST: {
                // The upper edge still changes the size.
                RECT r;
                GetWindowRect(window, &r);
                const bool edge = GET_Y_LPARAM(lParam) - r.top < (LONG)(5 * GetDpiForWindow(parent) / 96);
                return edge && !IsZoomed(parent) ? HTTRANSPARENT : HTCLIENT;
            }
            case WM_MOUSEACTIVATE:
                return MA_ACTIVATE;
            case WM_LBUTTONDOWN:
                ReleaseCapture();
                // Windows itself moves it, with snapping and all.
                DefWindowProcW(parent, WM_SYSCOMMAND, SC_MOVE | HTCAPTION, (LPARAM)GetMessagePos());
                return 0;
            case WM_LBUTTONDBLCLK:
                PostMessageW(parent, WM_SYSCOMMAND, IsZoomed(parent) ? SC_RESTORE : SC_MAXIMIZE, 0);
                return 0;
            case WM_RBUTTONUP: {
                const DWORD at = GetMessagePos();
                PostMessageW(parent, 0x0313, 0, (LPARAM)at);  // The window's own menu.
                return 0;
            }
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }
};
