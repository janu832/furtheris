// A window that only shows something, and that clicks go through.
#pragma once
#include "../glass/compositor.h"

class Layer {
   public:
    HWND Window() const { return m_window; }
    bool IsShown() const { return m_shown; }
    const RECT& Area() const { return m_area; }

    bool Create(PCWSTR name) {
        if (m_window) {
            return true;
        }
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = [](HWND window, UINT message, WPARAM wParam, LPARAM lParam) -> LRESULT { return message == WM_CLOSE ? 0 : DefWindowProcW(window, message, wParam, lParam); };
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = name;
        RegisterClassExW(&wc);
        m_window = CreateWindowExW((g_testDraw ? 0 : WS_EX_NOREDIRECTIONBITMAP) | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, name, L"Furtheris",
                                   WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
        if (m_window) {
            SetPropW(m_window, L"NonRudeHWND", (HANDLE)TRUE);
            if (!g_testDraw) {
                SetLayeredWindowAttributes(m_window, 0, 255, LWA_ALPHA);
            }
        }
        return m_window != nullptr;
    }
    void Destroy() {
        m_surface = nullptr;
        if (m_window) {
            DestroyWindow(m_window);
            m_window = nullptr;
        }
        m_shown = false;
    }
    void Show(const RECT& r) {
        m_area = r;
        m_shown = true;
        SetWindowPos(m_window, HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    void Raise() {
        SetWindowPos(m_window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
    }
    // Nothing of it stays in memory.
    void Hide() {
        if (m_shown) {
            m_shown = false;
            ShowWindow(m_window, SW_HIDE);
            m_surface = nullptr;
        }
    }
    void Lost() { m_surface = nullptr; }

    // `draw` gets the painter, which has begun, and what's behind.
    template <class F>
    HRESULT Draw(Compositor& c, F&& draw) {
        const SIZE size{m_area.right - m_area.left, m_area.bottom - m_area.top};
        if (!m_surface || m_surface->size.cx != size.cx || m_surface->size.cy != size.cy) {
            HRESULT hr = c.Attach(m_window, size, m_surface);
            if (FAILED(hr)) {
                return hr;
            }
        }
        return c.Draw(*m_surface, {m_area.left, m_area.top}, [&](ID3D11RenderTargetView* target, const RECT& area, const Backdrops& back) {
            c.painter.Begin(c.Context(), target, area, IsDark());
            draw(c.painter, back);
            c.painter.End();
        });
    }

   private:
    HWND m_window = nullptr;
    std::unique_ptr<Surface> m_surface;
    RECT m_area{};
    bool m_shown = false;
};
