// Live pictures of an app's windows, above its icon in the dock.
#pragma once
#include "../core/settings.h"
#include "../glass/canvas.h"
#include "glyphs.h"
#include "window_shapes.h"
#include "windows.h"

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif

class Previews {
   public:
    std::function<void()> onUsed;

    HWND Window() const { return m_window; }
    bool IsOpen() const { return m_open; }
    bool Contains(POINT p) const { return m_open && PtInRect(&m_rect, p); }

    bool Create() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"FurtherisPreviews";
        RegisterClassExW(&wc);
        m_window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"Furtheris", WS_POPUP, 0,
                                   0, 1, 1, nullptr, nullptr, wc.hInstance, this);
        if (m_window) {
            DWORD round = 2;  // DWMWCP_ROUND
            DwmSetWindowAttribute(m_window, DWMWA_WINDOW_CORNER_PREFERENCE, &round, sizeof(round));
        }
        return m_window != nullptr;
    }

    void Destroy() {
        Close();
        m_target = nullptr;
        if (m_window) {
            SetWindowLongPtrW(m_window, GWLP_USERDATA, 0);
            DestroyWindow(m_window);
            m_window = nullptr;
        }
    }

    // Above a point, or next to it when the dock is at a side.
    void Open(const std::vector<HWND>& windows, int middle, int bottom, const RECT& screen, float scale, DockSide side = DockSide::kBottom) {
        if (m_open && windows == m_windows) {
            return;
        }
        Release();
        m_windows = windows;
        m_scale = scale;
        m_hot = -1;
        const float s = scale;
        const float room = screen.right - screen.left - 40 * s;
        const int fits = std::max(1, (int)((room - kPad * s) / ((kWidth + kPad) * s)));
        m_shown = std::min({(int)windows.size(), fits, 6});
        const int w = (int)((kPad + m_shown * (kWidth + kPad)) * s), h = (int)((kTitle + kHeight + kPad) * s);
        int x = std::clamp(middle - w / 2, (int)(screen.left + 10 * s), std::max((int)(screen.left + 10 * s), (int)(screen.right - 10 * s) - w));
        int y = bottom - h;
        if (side != DockSide::kBottom) {
            x = side == DockSide::kLeft ? middle : middle - w;
            y = std::clamp(bottom - h / 2, (int)(screen.top + 36 * s), std::max((int)(screen.top + 36 * s), (int)(screen.bottom - 10 * s) - h));
        }
        m_rect = {x, y, x + w, y + h};
        m_target = nullptr;
        SetWindowPos(m_window, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        for (int i = 0; i < m_shown; i++) {
            HTHUMBNAIL thumbnail = nullptr;
            if (SUCCEEDED(DwmRegisterThumbnail(m_window, windows[i], &thumbnail))) {
                m_thumbnails.push_back(thumbnail);
                SIZE size{};
                DwmQueryThumbnailSourceSize(thumbnail, &size);
                const D2D_RECT_F cell = Cell(i);
                const float cw = cell.right - cell.left, ch = kHeight * s, top = kTitle * s;
                float k = size.cx > 0 && size.cy > 0 ? std::min(cw / size.cx, ch / size.cy) : 1;
                const float tw = size.cx * k, th = size.cy * k;
                DWM_THUMBNAIL_PROPERTIES props{};
                props.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY;
                props.fVisible = TRUE;
                props.opacity = 255;
                props.rcDestination = {(LONG)(cell.left + (cw - tw) / 2), (LONG)(top + (ch - th) / 2),
                                       (LONG)(cell.left + (cw + tw) / 2), (LONG)(top + (ch + th) / 2)};
                DwmUpdateThumbnailProperties(thumbnail, &props);
            }
        }
        m_open = true;
        InvalidateRect(m_window, nullptr, FALSE);
    }

    void Close() {
        if (m_open) {
            Release();
            m_windows.clear();
            m_open = false;
            ShowWindow(m_window, SW_HIDE);
        }
    }

   private:
    static constexpr float kWidth = 208, kHeight = 124, kTitle = 34, kPad = 10;

    void Release() {
        for (HTHUMBNAIL thumbnail : m_thumbnails) {
            DwmUnregisterThumbnail(thumbnail);
        }
        m_thumbnails.clear();
    }

    D2D_RECT_F Cell(int i) const {
        const float left = (kPad + i * (kWidth + kPad)) * m_scale;
        return {left, 0, left + kWidth * m_scale, (kTitle + kHeight + kPad) * m_scale};
    }
    int At(int x) const {
        for (int i = 0; i < m_shown; i++) {
            const D2D_RECT_F r = Cell(i);
            if (x >= r.left - kPad / 2 * m_scale && x < r.right + kPad / 2 * m_scale) {
                return i;
            }
        }
        return -1;
    }
    bool OnClose(int i, int x, int y) const {
        return i >= 0 && x >= Cell(i).right - 26 * m_scale && y < kTitle * m_scale;
    }

    void Paint() {
        RECT client;
        GetClientRect(m_window, &client);
        if (!m_target) {
            D2D1_RENDER_TARGET_PROPERTIES props{};
            props.dpiX = props.dpiY = 96;
            D2D1_HWND_RENDER_TARGET_PROPERTIES hwnd{};
            hwnd.hwnd = m_window;
            hwnd.pixelSize = {(UINT32)client.right, (UINT32)client.bottom};
            if (!Ui::D2d() || FAILED(Ui::D2d()->CreateHwndRenderTarget(&props, &hwnd, &m_target))) {
                return;
            }
        }
        const bool dark = IsDark();
        const float s = m_scale;
        const Color ink = dark ? Color{1, 1, 1} : Color{0.05f, 0.055f, 0.07f};
        m_target->BeginDraw();
        D2D1_COLOR_F back = dark ? D2D1_COLOR_F{0.125f, 0.13f, 0.145f, 1} : D2D1_COLOR_F{0.965f, 0.97f, 0.98f, 1};
        m_target->Clear(&back);
        {
            Pen pen(m_target.Get());
            for (int i = 0; i < m_shown; i++) {
                const D2D_RECT_F r = Cell(i);
                if (i == m_hot) {
                    pen.Fill({r.left - 5 * s, 5 * s, r.right + 5 * s, r.bottom - 5 * s}, 8 * s, {ink.r, ink.g, ink.b, 0.10f});
                }
                pen.Fill({r.left, kTitle * s, r.right, (kTitle + kHeight) * s}, 5 * s, {ink.r, ink.g, ink.b, 0.05f});
                const bool hot = i == m_hot;
                pen.Text(windows::Title(m_windows[i]), {r.left + 4 * s, 3 * s, r.right - (hot ? 28 : 4) * s, kTitle * s}, 12.5f * s,
                         {ink.r, ink.g, ink.b, 0.90f});
                if (hot) {
                    const float x = r.right - 13 * s, y = (kTitle + 3) / 2 * s, a = 3.6f * s;
                    if (m_onClose) {
                        pen.Fill({x - 10 * s, y - 10 * s, x + 10 * s, y + 10 * s}, 6 * s, {0.93f, 0.36f, 0.42f});
                    }
                    const Color c = m_onClose ? Color{1, 1, 1} : Color{ink.r, ink.g, ink.b, 0.7f};
                    pen.Line(x - a, y - a, x + a, y + a, c, 1.4f * s);
                    pen.Line(x - a, y + a, x + a, y - a, c, 1.4f * s);
                }
            }
        }
        if (m_target->EndDraw() == D2DERR_RECREATE_TARGET) {
            m_target = nullptr;
        }
    }

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
        }
        auto* self = (Previews*)GetWindowLongPtrW(window, GWLP_USERDATA);
        if (message == WM_CLOSE && self) {
            self->Close();  // Alt+F4 would end the window for good.
            return 0;
        }
        return self ? self->OnMessage(window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
    }

    LRESULT OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        const int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);
        switch (message) {
            case WM_PAINT: {
                PAINTSTRUCT ps;
                BeginPaint(window, &ps);
                Paint();
                EndPaint(window, &ps);
                return 0;
            }
            case WM_ERASEBKGND:
                return 1;
            case WM_MOUSEACTIVATE:
                return MA_NOACTIVATE;
            case WM_MOUSEMOVE: {
                const int hot = At(x);
                const bool onClose = OnClose(hot, x, y);
                if (hot != m_hot || onClose != m_onClose) {
                    m_hot = hot;
                    m_onClose = onClose;
                    InvalidateRect(window, nullptr, FALSE);
                    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
                    TrackMouseEvent(&track);
                }
                return 0;
            }
            case WM_MOUSELEAVE:
                m_hot = -1;
                m_onClose = false;
                InvalidateRect(window, nullptr, FALSE);
                return 0;
            case WM_LBUTTONUP:
            case WM_MBUTTONUP: {
                const int i = At(x);
                if (i < 0 || i >= (int)m_windows.size()) {
                    return 0;
                }
                HWND chosen = m_windows[i];
                const bool close = message == WM_MBUTTONUP || OnClose(i, x, y);
                if (close) {
                    windows::Command(chosen, SC_CLOSE);
                } else {
                    windows::Activate(chosen);
                }
                Close();
                if (onUsed) {
                    onUsed();
                }
                return 0;
            }
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    HWND m_window = nullptr;
    bool m_open = false, m_onClose = false;
    int m_shown = 0, m_hot = -1;
    float m_scale = 1;
    RECT m_rect{};
    std::vector<HWND> m_windows;
    std::vector<HTHUMBNAIL> m_thumbnails;
    ComPtr<ID2D1HwndRenderTarget> m_target;
};
