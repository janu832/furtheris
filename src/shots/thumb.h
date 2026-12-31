// The small picture in the corner after a screenshot or a recording. A click opens it, it can
// be dragged into another program, and thrown out to the right.
#pragma once
#include "bar.h"

namespace shots {

class Thumb {
   public:
    ~Thumb() {
        m_menu.Destroy();
        m_surface = nullptr;
        if (m_window) {
            SetWindowLongPtrW(m_window, GWLP_USERDATA, 0);
            DestroyWindow(m_window);
        }
    }

    // How big a picture is shown.
    static SIZE Fit(int width, int height, float scale) {
        const float k = std::min({208 * scale / std::max(width, 1), 132 * scale / std::max(height, 1), 1.0f});
        return {std::max((LONG)(44 * scale), std::lround(width * k)), std::max((LONG)(30 * scale), std::lround(height * k))};
    }

    // Stays for a few seconds. `file` may be one that's only kept for this.
    void Run(const Image& image, const std::wstring& file, HMONITOR monitor) {
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (!image || !GetMonitorInfoW(monitor, &info)) {
            return;
        }
        for (HWND other = nullptr; (other = FindWindowExW(nullptr, other, kThumbClass, nullptr));) {
            PostMessageW(other, WM_CLOSE, 0, 0);
        }
        UINT dpi = 96, same = 96;
        GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &same);
        m_scale = dpi / 96.0f;
        m_screen = info.rcMonitor;
        m_file = file;
        m_picture = Fit(image.width, image.height, m_scale);
        const float s = m_scale;
        const LONG around = (LONG)(kAround * s);
        // As far as the edge of the screen, which it slides out over.
        m_window = Make();
        m_area = {m_screen.right - m_picture.cx - 2 * around, m_screen.bottom - m_picture.cy - 2 * around, m_screen.right, m_screen.bottom};
        if (!m_window || !m_menu.Create() || FAILED(m_glass.Init(monitor)) || !Shrink(image)) {
            Log(L"Screenshot: no small picture in the corner");
            return;
        }
        SetWindowDisplayAffinity(m_window, WDA_EXCLUDEFROMCAPTURE);
        const bool sees = SetWindowDisplayAffinity(m_menu.Window(), WDA_EXCLUDEFROMCAPTURE);
        pictures::g_wanted = sees && FindWindowW(cursor::kWindow, nullptr);
        SetWindowPos(m_window, HWND_TOPMOST, m_area.left, m_area.top, m_area.right - m_area.left, m_area.bottom - m_area.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        m_shown = {0, 0};
        m_slide = {m_picture.cx * 0.35f, 0};
        double before = Seconds(), until = before + 5.5;
        bool gone = false;
        while (!gone) {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            const double now = Seconds();
            const float dt = (float)std::min(now - before, 0.05);
            before = now;
            // While it's pointed at or its menu is open, it waits.
            if (m_hot || m_menu.IsVisible() || m_held) {
                until = std::max(until, now + 1.5);
            }
            m_leaving |= now > until;
            const float out = m_picture.cx + 2.0f * around, to = m_leaving ? out : m_held ? std::max(0.0f, m_pulled) : 0;
            bool moves = false;
            if (!m_slide.IsAt(to, 0.3f)) {
                m_slide.Step(to, m_held ? 1500 : m_leaving ? 170 : 260, m_held ? 77 : m_leaving ? 26 : 30, dt);
                moves = true;
            } else if (m_slide.x != to) {
                m_slide = {to, 0};
                moves = true;
            }
            if (!m_shown.IsAt(1, 0.004f)) {
                m_shown.Step(1, 240, 31, dt);
                moves = true;
            }
            gone = m_leaving && m_slide.x > out - 2;
            HRESULT hr = S_OK;
            bool drew = false;
            const unsigned changed = m_menu.IsVisible() && sees && !g_testDraw ? m_glass.Capture({m_menu.Area()}) : 0;
            if (changed) {
                m_menu.Invalidate();
            }
            if (moves || m_paint || !m_surface) {
                hr = Draw();
                drew = true;
            }
            if (SUCCEEDED(hr) && m_menu.Step(dt)) {
                hr = m_menu.Draw(m_glass);
                drew = true;
            }
            if (SUCCEEDED(hr) && drew) {
                hr = m_glass.Commit();
            }
            if (FAILED(hr)) {
                break;
            }
            if (!drew) {
                MsgWaitForMultipleObjectsEx(0, nullptr, 40, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            } else if (g_testDraw || FAILED(DwmFlush())) {
                Sleep(12);
            }
        }
        ShowWindow(m_window, SW_HIDE);
        m_glass.StopCapture();
    }
    bool WasUsed() const { return m_used; }

   private:
    static constexpr float kAround = 26;

    HWND Make() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = [](HWND window, UINT message, WPARAM wParam, LPARAM lParam) -> LRESULT {
            if (message == WM_NCCREATE) {
                SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
            }
            auto* self = (Thumb*)GetWindowLongPtrW(window, GWLP_USERDATA);
            return self ? self->OnMessage(window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
        };
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kThumbClass;
        RegisterClassExW(&wc);
        const HWND window = CreateWindowExW((g_testDraw ? 0 : WS_EX_NOREDIRECTIONBITMAP) | WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kThumbClass, L"Furtheris", WS_POPUP, 0, 0, 1, 1, nullptr,
                                            nullptr, wc.hInstance, this);
        if (window && !g_testDraw) {
            SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA);
        }
        return window;
    }

    // Smaller only once, with all that's in the big one.
    bool Shrink(const Image& image) {
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICBitmap> big;
        ComPtr<IWICBitmapScaler> scaler;
        const UINT w = m_picture.cx, h = m_picture.cy;
        m_pixels.resize((size_t)w * h);
        return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) &&
               SUCCEEDED(wic->CreateBitmapFromMemory(image.width, image.height, GUID_WICPixelFormat32bppPBGRA, image.width * 4, (UINT)image.pixels.size() * 4, (BYTE*)image.pixels.data(), &big)) &&
               SUCCEEDED(wic->CreateBitmapScaler(&scaler)) && SUCCEEDED(scaler->Initialize(big.Get(), w, h, WICBitmapInterpolationModeFant)) &&
               SUCCEEDED(scaler->CopyPixels(nullptr, w * 4, w * h * 4, (BYTE*)m_pixels.data()));
    }

    HRESULT Draw() {
        const SIZE size{m_area.right - m_area.left, m_area.bottom - m_area.top};
        if (!m_surface) {
            const HRESULT hr = m_glass.Attach(m_window, size, m_surface);
            if (FAILED(hr)) {
                return hr;
            }
        }
        if (std::exchange(m_paint, false)) {
            m_canvas.Paint(m_glass.Device(), (float)size.cx, (float)size.cy, [&](Pen& pen) { Paint(pen); });
        }
        return m_glass.Draw(*m_surface, {m_area.left, m_area.top}, [&](ID3D11RenderTargetView* target, const RECT& area, const Backdrops&) {
            GlassPainter& painter = m_glass.painter;
            painter.Begin(m_glass.Context(), target, area, IsDark());
            if (m_canvas.view) {
                painter.Picture({m_slide.x, 0, m_slide.x + size.cx, (float)size.cy}, m_canvas.view.Get(), std::clamp(m_shown.x, 0.0f, 1.0f));
            }
            painter.End();
        });
    }
    void Paint(Pen& pen) {
        const float s = m_scale, a = std::floor(kAround * s), round = 9 * s;
        const D2D_RECT_F r{a, a, a + m_picture.cx, a + m_picture.cy};
        for (int i = 14; i > 0; i--) {
            const float o = i * 1.5f * s, down = 5 * s;
            pen.Fill({r.left - o, r.top - o + down, r.right + o, r.bottom + o + down}, round + o, {0, 0, 0, 0.034f * (1 - i / 15.0f) + 0.004f});
        }
        pen.Fill(r, round, {0.93f, 0.93f, 0.94f});  // Behind what's transparent.
        ComPtr<ID2D1Bitmap> bitmap;
        ComPtr<ID2D1BitmapBrush> brush;
        const D2D1_BITMAP_PROPERTIES props{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
        if (SUCCEEDED(pen.t->CreateBitmap({(UINT)m_picture.cx, (UINT)m_picture.cy}, m_pixels.data(), m_picture.cx * 4, &props, &bitmap)) && SUCCEEDED(pen.t->CreateBitmapBrush(bitmap.Get(), nullptr, nullptr, &brush))) {
            const D2D1_MATRIX_3X2_F there{{{1, 0, 0, 1, r.left, r.top}}};
            brush->SetTransform(&there);
            const D2D1_ROUNDED_RECT shape{r, round, round};
            pen.t->FillRoundedRectangle(&shape, brush.Get());
        }
        pen.Stroke({r.left + 0.5f * s, r.top + 0.5f * s, r.right - 0.5f * s, r.bottom - 0.5f * s}, round - 0.5f * s, {1, 1, 1, m_hot ? 0.95f : 0.62f}, 1 * s);
    }

    bool On(POINT p) const {
        const LONG a = (LONG)(kAround * m_scale);
        return p.x >= a && p.y >= a && p.x < a + m_picture.cx && p.y < a + m_picture.cy;
    }
    bool IsThere() const { return GetFileAttributesW(m_file.c_str()) != INVALID_FILE_ATTRIBUTES; }
    void Open() {
        m_used = m_leaving = true;
        if (!IsThere()) {
            return;
        }
        windows::MayComeToFront();
        if (g_settings.ownApps && m_file.ends_with(L".png")) {
            taskbar::Spawn(L"--view \"" + m_file + L"\"");
        } else {
            ShellExecuteW(nullptr, nullptr, m_file.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
    }
    void Show() {
        m_used = m_leaving = true;
        windows::MayComeToFront();
        if (g_settings.files) {
            taskbar::Spawn(L"--files \"/select " + m_file + L"\"");
        } else {
            ShellExecuteW(nullptr, nullptr, L"explorer.exe", (L"/select,\"" + m_file + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
        }
    }
    void Delete() {
        m_leaving = true;
        std::wstring path = m_file;
        path.push_back(0);  // It's a list, which ends with an empty one.
        SHFILEOPSTRUCTW what{};
        what.wFunc = FO_DELETE, what.pFrom = path.c_str(), what.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING | FOF_SILENT;
        SHFileOperationW(&what);
    }
    void DragOut() {
        ComPtr<IShellItem> item;
        ComPtr<IDataObject> data;
        DWORD effect = 0;
        if (SUCCEEDED(SHCreateItemFromParsingName(m_file.c_str(), nullptr, IID_PPV_ARGS(&item))) && SUCCEEDED(item->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&data)))) {
            // Windows takes the mouse until it's let go of, in a loop of its own.
            SHDoDragDrop(m_window, data.Get(), nullptr, DROPEFFECT_COPY | DROPEFFECT_MOVE | DROPEFFECT_LINK, &effect);
            if (effect != DROPEFFECT_NONE) {
                m_used = m_leaving = true;
            }
        }
    }
    void OpenMenu(POINT at) {
        MenuEntries all;
        auto add = [&](PCWSTR text, std::function<void()> action) {
            MenuEntry e;
            e.text = text;
            e.action = std::move(action);
            all.push_back(e);
        };
        if (IsThere()) {
            add(T(L"Otwórz"), [this] { Open(); });
            add(T(L"Pokaż w Plikach"), [this] { Show(); });
            all.push_back(MenuEntry::Line());
            add(T(L"Usuń"), [this] { Delete(); });
        }
        add(T(L"Zamknij"), [this] { m_leaving = true; });
        m_menu.Open(std::move(all), at, Popup::Above, Ui::Right, m_screen, m_scale, nullptr);
    }

    LRESULT OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        const POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        switch (message) {
            case WM_CLOSE:
                m_leaving = true;
                return 0;
            case WM_ERASEBKGND:
                return 1;
            case WM_MOUSEACTIVATE:
                return MA_NOACTIVATE;
            case WM_NCHITTEST: {
                // Its shadow doesn't take clicks from what's there.
                POINT p = at;
                ScreenToClient(window, &p);
                return On(p) || m_held ? HTCLIENT : HTTRANSPARENT;
            }
            case WM_MOUSEMOVE:
                if (!std::exchange(m_hot, true)) {
                    m_paint = true;
                    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
                    TrackMouseEvent(&track);
                }
                if (m_held) {
                    const int dx = at.x - m_from.x, dy = at.y - m_from.y, far_ = std::max((int)(5 * m_scale), GetSystemMetrics(SM_CXDRAG));
                    if (!m_swipes && std::max(std::abs(dx), std::abs(dy)) > far_) {
                        // To the right throws it out, and every other way takes the file along.
                        m_swipes = dx > std::abs(dy);
                        if (!m_swipes) {
                            m_held = false;
                            ReleaseCapture();
                            DragOut();
                            return 0;
                        }
                    }
                    m_pulled = m_swipes ? (float)dx : 0;
                }
                return 0;
            case WM_MOUSELEAVE:
                m_hot = false;
                m_paint = true;
                return 0;
            case WM_LBUTTONDOWN:
                m_held = true;
                m_swipes = false;
                m_pulled = 0;
                m_from = at;
                SetCapture(window);
                return 0;
            case WM_LBUTTONUP:
                if (std::exchange(m_held, false)) {
                    ReleaseCapture();
                    if (!m_swipes) {
                        Open();
                    } else if (m_pulled > 30 * m_scale) {
                        m_leaving = true;
                    }
                }
                return 0;
            case WM_CAPTURECHANGED:
                m_held = false;
                return 0;
            case WM_RBUTTONUP: {
                POINT p = at;
                ClientToScreen(window, &p);
                OpenMenu(p);
                return 0;
            }
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    HWND m_window = nullptr;
    Compositor m_glass;
    std::unique_ptr<Surface> m_surface;
    Canvas m_canvas;
    Popup m_menu;
    std::vector<uint32_t> m_pixels;
    std::wstring m_file;
    RECT m_screen{}, m_area{};
    SIZE m_picture{};
    POINT m_from{};
    float m_scale = 1, m_pulled = 0;
    Spring m_slide, m_shown;
    bool m_paint = true, m_hot = false, m_held = false, m_swipes = false, m_leaving = false, m_used = false;
};

}  // namespace shots
