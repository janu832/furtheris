// A still picture of a window, over the real one. After it was minimized, an app has to
// draw everything again, and until then Windows shows it black, white or gray.
#pragma once
#include <memory>
#include <thread>

#include "../glass/eye.h"

class Still {
   public:
    static inline bool s_eye = true;  // The test runs where there's no magnifier.
    ~Still() {
        if (m_window) {
            DestroyWindow(m_window);
        }
    }

    // What's on the screen in some place, without the windows in `past`. It's taken by
    // other threads, as it can take longer than a picture of the screen.
    class Shot {
       public:
        Shot(const RECT& r, const RECT& screen, std::vector<HWND> past) : m_rect(r), m_screen(screen), m_from(std::make_shared<Pixels>()) {
            std::thread([r, to = m_from] {
                std::vector<uint32_t> pixels = OfScreen(r);
                std::lock_guard lock(to->mutex);
                to->pixels = std::move(pixels);
                to->done = true;
            }).detach();
            if (s_eye && Eye::Ready()) {
                m_eye = std::make_unique<Eye>();
                m_eye->Hide(std::move(past));
                // Always the whole screen, as Windows keeps the memory for every size.
                m_eye->Look(0, screen, true);
            }
        }
        ~Shot() {
            if (m_eye) {
                // It may have to wait for a look that isn't over.
                std::thread([eye = std::move(m_eye)] {}).detach();
            }
        }
        // Whether it's there. Of the two, the one without the cursor is better, but
        // it's not sure that it shows everything.
        bool Take(std::vector<uint32_t>& pixels, bool late) {
            if (m_eye && m_seen.empty()) {
                for (Eye::Seen& seen : m_eye->Take()) {
                    m_seen = std::move(seen.pixels);
                }
            }
            std::lock_guard lock(m_from->mutex);
            if (!m_from->done || m_from->pixels.empty() || (m_eye && m_seen.empty() && !late)) {
                return false;
            }
            pixels = std::move(m_from->pixels);
            const LONG w = m_rect.right - m_rect.left, h = m_rect.bottom - m_rect.top, wide = m_screen.right - m_screen.left;
            how = L"screen";
            if (!m_seen.empty()) {
                auto at = [&](LONG x, LONG y) { return m_seen[(size_t)(y + m_rect.top - m_screen.top) * wide + x + m_rect.left - m_screen.left]; };
                int other = 0, all = 0;
                for (LONG y = h / 40; y < h; y += std::max(1L, h / 20)) {
                    for (LONG x = w / 40; x < w; x += std::max(1L, w / 20), all++) {
                        const uint32_t a = at(x, y), b = pixels[(size_t)y * w + x];
                        int apart = 0;
                        for (int k = 0; k < 24; k += 8) {
                            apart = std::max(apart, std::abs((int)(a >> k & 255) - (int)(b >> k & 255)));
                        }
                        other += apart > 12;
                    }
                }
                if (other * 12 < all) {
                    how = L"past ours";
                    for (LONG y = 0; y < h; y++) {
                        for (LONG x = 0; x < w; x++) {
                            pixels[(size_t)y * w + x] = at(x, y);
                        }
                    }
                }
            }
            return true;
        }
        const RECT& Rect() const { return m_rect; }
        PCWSTR how = L"";

       private:
        struct Pixels {
            std::mutex mutex;
            std::vector<uint32_t> pixels;
            bool done = false;
        };
        static std::vector<uint32_t> OfScreen(const RECT& r) {
            const LONG w = r.right - r.left, h = r.bottom - r.top;
            std::vector<uint32_t> pixels;
            BITMAPINFO info{};
            info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
            HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
            void* bits = nullptr;
            if (HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0)) {
                HGDIOBJ old = SelectObject(dc, bitmap);
                if (BitBlt(dc, 0, 0, w, h, screen, r.left, r.top, SRCCOPY)) {
                    GdiFlush();
                    pixels.assign((const uint32_t*)bits, (const uint32_t*)bits + (size_t)w * h);
                }
                SelectObject(dc, old);
                DeleteObject(bitmap);
            }
            DeleteDC(dc);
            ReleaseDC(nullptr, screen);
            return pixels;
        }

        RECT m_rect, m_screen;
        std::shared_ptr<Pixels> m_from;
        std::unique_ptr<Eye> m_eye;
        std::vector<uint32_t> m_seen;
    };

    // Right under `above`. Clicks go through it.
    bool Show(const RECT& r, const std::vector<uint32_t>& pixels, HWND above) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"FurtherisStill";
        RegisterClassExW(&wc);
        SIZE size{r.right - r.left, r.bottom - r.top};
        if ((LONG64)pixels.size() < (LONG64)size.cx * size.cy) {
            return false;
        }
        m_window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"Furtheris", WS_POPUP, r.left, r.top, size.cx, size.cy, nullptr, nullptr,
                                   wc.hInstance, nullptr);
        if (!m_window) {
            return false;
        }
        SetPropW(m_window, L"NonRudeHWND", (HANDLE)TRUE);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
        uint32_t* bits = nullptr;
        bool ok = false;
        if (HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void**)&bits, nullptr, 0)) {
            for (size_t i = 0; i < (size_t)size.cx * size.cy; i++) {
                bits[i] = pixels[i] | 0xFF000000;
            }
            HGDIOBJ old = SelectObject(dc, bitmap);
            POINT from{}, to{r.left, r.top};
            BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            ok = UpdateLayeredWindow(m_window, screen, &to, &size, dc, &from, 0, &blend, ULW_ALPHA);
            SelectObject(dc, old);
            DeleteObject(bitmap);
        }
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
        if (ok) {
            SetWindowPos(m_window, above, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
        return ok;
    }
    void Fade(float opacity) {
        const BYTE now = (BYTE)std::lround(255 * std::clamp(opacity, 0.0f, 1.0f));
        if (now != m_opacity) {
            m_opacity = now;
            BLENDFUNCTION blend{AC_SRC_OVER, 0, now, AC_SRC_ALPHA};
            UpdateLayeredWindow(m_window, nullptr, nullptr, nullptr, nullptr, nullptr, 0, &blend, ULW_ALPHA);
        }
    }

   private:
    HWND m_window = nullptr;
    BYTE m_opacity = 255;
};
