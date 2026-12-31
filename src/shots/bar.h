// The bar at the bottom of the screen for screenshots and recordings, with what's chosen
// on the screen behind it: all of it, a window, or a part with handles. Also the cross that
// takes a part right away.
#pragma once
#include "../cursor/host.h"
#include "../shell/popup.h"
#include "../shell/windows.h"
#include "options.h"
#include "picture.h"
#include "sound.h"

namespace shots {

// What was chosen.
struct Taken {
    int mode = -1;  // Of Mode, or -1 for nothing.
    HMONITOR monitor = nullptr;
    RECT part{};  // On the desktop.
    HWND window = nullptr;
    bool shadow = true;
};

namespace icons {
// 0 all of the screen, 1 a window, 2 a part. With a dot, it's for recording.
inline void Kind(Pen& p, int mode, float x, float y, float s, Color c, bool chosen) {
    const float u = s / 20, w = 9.5f * u, h = 7.2f * u, line = 1.35f * u;
    const int kind = KindOf(mode);
    if (kind == kScreen) {
        p.Stroke({x - w, y - h, x + w, y + h}, 2.2f * u, c, line);
        p.Fill({x - w + 2.3f * u, y - h + 2.3f * u, x + w - 2.3f * u, y + h - 2.3f * u}, 0.8f * u, {c.r, c.g, c.b, c.a * 0.32f});
    } else if (kind == kWindow) {
        p.Stroke({x - w, y - h, x + w, y + h}, 2.6f * u, c, line);
        p.Line(x - w, y - h + 4.0f * u, x + w, y - h + 4.0f * u, c, line);
        for (int i = 0; i < 3; i++) {
            p.Dot(x - w + (2.6f + 2.4f * i) * u, y - h + 2.0f * u, 0.72f * u, c);
        }
    } else {
        // Dashes, with the corners whole.
        for (int i = 0; i < 4; i++) {
            const float dx = i & 1 ? 1.0f : -1.0f, dy = i & 2 ? 1.0f : -1.0f;
            p.Path({{x + dx * (w - 3.4f * u), y + dy * h}, {x + dx * (w - 0.9f * u), y + dy * h}, {x + dx * w, y + dy * (h - 0.9f * u)}, {x + dx * w, y + dy * (h - 3.0f * u)}}, false, c, line);
        }
        for (float dy : {-1.0f, 1.0f}) {
            p.Line(x - 3.2f * u, y + dy * h, x - 1.4f * u, y + dy * h, c, line);
            p.Line(x + 1.4f * u, y + dy * h, x + 3.2f * u, y + dy * h, c, line);
        }
        for (float dx : {-1.0f, 1.0f}) {
            p.Line(x + dx * w, y - 1.1f * u, x + dx * w, y + 1.1f * u, c, line);
        }
    }
    if (IsRecording(mode)) {
        // It stands free from what's behind it.
        const float cx = x + w - 0.6f * u, cy = y + h - 0.4f * u;
        const D2D1_ANTIALIAS_MODE before = p.t->GetAntialiasMode();
        ComPtr<ID2D1DeviceContext> context;
        if (SUCCEEDED(p.t->QueryInterface(IID_PPV_ARGS(&context)))) {
            context->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
            p.Dot(cx, cy, 5.9f * u, chosen ? Color{c.r * 0.17f, c.g * 0.17f, c.b * 0.17f, 0.17f} : Color{0, 0, 0, 0});
            context->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
        }
        p.t->SetAntialiasMode(before);
        p.Arc(cx, cy, 4.2f * u, 0, 2 * glyphs::kPi, c, 1.2f * u);
        p.Dot(cx, cy, 2.3f * u, c);
    }
}

inline void Camera(Pen& p, float x, float y, float s, Color c, Color edge) {
    const float u = s / 20;
    for (int turn = 0; turn < 2; turn++) {
        const float o = turn ? 0 : 1.2f * u;
        const Color color = turn ? c : edge;
        p.Fill({x - 4.4f * u - o, y - 7.4f * u - o, x + 4.4f * u + o, y - 2 * u}, 2.2f * u, color);
        p.Fill({x - 10 * u - o, y - 5.4f * u - o, x + 10 * u + o, y + 7.4f * u + o}, 2.6f * u + o, color);
    }
    p.Dot(x, y + 0.9f * u, 4.1f * u, edge);
    p.Dot(x, y + 0.9f * u, 2.6f * u, c);
}
}  // namespace icons

// A cursor that's drawn here.
template <class F>
HCURSOR MakeCursor(int size, F&& draw) {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<ID2D1RenderTarget> target;
    const D2D1_RENDER_TARGET_PROPERTIES props{D2D1_RENDER_TARGET_TYPE_SOFTWARE, {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96, D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT};
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
        FAILED(wic->CreateBitmap(size, size, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap)) || FAILED(Ui::D2d()->CreateWicBitmapRenderTarget(bitmap.Get(), &props, &target))) {
        return nullptr;
    }
    target->BeginDraw();
    const D2D1_COLOR_F clear{0, 0, 0, 0};
    target->Clear(&clear);
    {
        Pen pen(target.Get());
        draw(pen, size / 2.0f);
    }
    Sheet sheet(size, size);
    if (FAILED(target->EndDraw()) || !sheet.bits || FAILED(bitmap->CopyPixels(nullptr, size * 4, size * size * 4, (BYTE*)sheet.bits))) {
        return nullptr;
    }
    // Cursors want colors that aren't multiplied.
    for (int i = 0; i < size * size; i++) {
        uint32_t& p = sheet.bits[i];
        if (const uint32_t a = p >> 24) {
            p = a << 24 | std::min(255u, (p >> 16 & 255) * 255 / a) << 16 | std::min(255u, (p >> 8 & 255) * 255 / a) << 8 | std::min(255u, (p & 255) * 255 / a);
        }
    }
    ICONINFO info{FALSE, (DWORD)size / 2, (DWORD)size / 2, CreateBitmap(size, size, 1, 1, nullptr), nullptr};
    BITMAPINFO bits{};
    bits.bmiHeader = {sizeof(BITMAPINFOHEADER), size, -size, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* to = nullptr;
    info.hbmColor = CreateDIBSection(nullptr, &bits, DIB_RGB_COLORS, &to, nullptr, 0);
    HCURSOR cursor = nullptr;
    if (to && info.hbmMask) {
        memcpy(to, sheet.bits, (size_t)size * size * 4);
        cursor = CreateIconIndirect(&info);
    }
    DeleteObject(info.hbmColor);
    DeleteObject(info.hbmMask);
    return cursor;
}

// What a press on a part of the screen gets hold of. -1 is next to it, 8 is the middle, and
// others are an edge or a corner: 0 1 2 / 3 . 4 / 5 6 7.
inline int Grip(const RECT& r, POINT at, float reach) {
    const float mx = (r.left + r.right) / 2.0f, my = (r.top + r.bottom) / 2.0f;
    const float xs[] = {(float)r.left, mx, (float)r.right}, ys[] = {(float)r.top, my, (float)r.bottom};
    int best = -1;
    float least = reach;
    for (int i = 0, k = 0; i < 9; i++) {
        if (i == 4) {
            continue;
        }
        const float d = std::max(std::fabs(at.x - xs[i % 3]), std::fabs(at.y - ys[i / 3]));
        if (d < least) {
            least = d, best = k;
        }
        k++;
    }
    if (best >= 0) {
        return best;
    }
    // The lines between the handles work too.
    const bool along = at.x >= r.left && at.x <= r.right, down = at.y >= r.top && at.y <= r.bottom;
    const float near_ = reach * 0.5f;
    if (along && std::abs(at.y - r.top) < near_) return 1;
    if (along && std::abs(at.y - r.bottom) < near_) return 6;
    if (down && std::abs(at.x - r.left) < near_) return 3;
    if (down && std::abs(at.x - r.right) < near_) return 4;
    return along && down ? 8 : -1;
}
// Moves what was grabbed. It can be turned over, and stays on the screen.
inline RECT Dragged(RECT r, int grip, SIZE by, SIZE screen) {
    if (grip == 8) {
        const LONG x = std::clamp(r.left + by.cx, 0L, std::max(0L, screen.cx - (r.right - r.left))), y = std::clamp(r.top + by.cy, 0L, std::max(0L, screen.cy - (r.bottom - r.top)));
        return {x, y, x + r.right - r.left, y + r.bottom - r.top};
    }
    if (grip == 0 || grip == 3 || grip == 5) r.left += by.cx;
    if (grip == 2 || grip == 4 || grip == 7) r.right += by.cx;
    if (grip <= 2) r.top += by.cy;
    if (grip >= 5) r.bottom += by.cy;
    auto in = [](LONG v, LONG most) { return std::clamp(v, 0L, most); };
    r = {in(r.left, screen.cx), in(r.top, screen.cy), in(r.right, screen.cx), in(r.bottom, screen.cy)};
    if (r.left > r.right) std::swap(r.left, r.right);
    if (r.top > r.bottom) std::swap(r.top, r.bottom);
    return r;
}

class Bar {
   public:
    // `cross` takes a part without any bar.
    Bar(Options& options, bool cross) : o(options), m_cross(cross), m_mode(cross ? kPart : options.mode) {}
    ~Bar() {
        m_menu.Destroy();
        m_surface = nullptr;
        if (m_window) {
            SetWindowLongPtrW(m_window, GWLP_USERDATA, 0);
            DestroyWindow(m_window);
        }
        for (HCURSOR cursor : {m_crossCursor, m_camera}) {
            if (cursor) {
                DestroyIcon(cursor);
            }
        }
    }

    Taken Run() {
        POINT cursor;
        GetCursorPos(&cursor);
        if (!Create() || !Place(MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY))) {
            Log(L"Screenshot: the bar can't be drawn");
            return {};
        }
        windows::MayComeToFront();
        SetForegroundWindow(m_window);
        SetFocus(m_window);
        double before = Seconds();
        while (!m_over) {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    return {};
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            const double now = Seconds();
            Step((float)std::min(now - before, 0.05));
            before = now;
            if (g_testDraw || FAILED(DwmFlush())) {
                Sleep(12);
            }
        }
        ShowWindow(m_window, SW_HIDE);
        return m_taken;
    }

   private:
    enum Part { kNone = -1, kClose = kModes, kOptions, kTake, kParts };

    bool Create() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = [](HWND window, UINT message, WPARAM wParam, LPARAM lParam) -> LRESULT {
            if (message == WM_NCCREATE) {
                SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
            }
            auto* self = (Bar*)GetWindowLongPtrW(window, GWLP_USERDATA);
            return self ? self->OnMessage(window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
        };
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kBarClass;
        RegisterClassExW(&wc);
        m_window = CreateWindowExW((g_testDraw ? 0 : WS_EX_NOREDIRECTIONBITMAP) | WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kBarClass, L"Furtheris", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, this);
        if (!m_window || !m_menu.Create()) {
            return false;
        }
        SetPropW(m_window, L"NonRudeHWND", (HANDLE)TRUE);
        if (!g_testDraw) {
            SetLayeredWindowAttributes(m_window, 0, 255, LWA_ALPHA);
        }
        // The glass looks at the screen, where the bar itself mustn't be.
        m_sees = SetWindowDisplayAffinity(m_window, WDA_EXCLUDEFROMCAPTURE) && SetWindowDisplayAffinity(m_menu.Window(), WDA_EXCLUDEFROMCAPTURE);
        pictures::g_wanted = m_sees && FindWindowW(cursor::kWindow, nullptr);
        const int size = GetSystemMetrics(SM_CXCURSOR);
        m_crossCursor = MakeCursor(size, [&](Pen& p, float c) {
            const float r = size * 0.40f, k = size / 32.0f;
            for (auto [width, color] : {std::pair{3.0f * k, Color{1, 1, 1, 0.85f}}, {1.2f * k, Color{0.05f, 0.05f, 0.06f}}}) {
                p.Arc(c, c, r * 0.52f, 0, 2 * glyphs::kPi, color, width);
                p.Line(c - r, c, c + r, c, color, width);
                p.Line(c, c - r, c, c + r, color, width);
            }
        });
        m_camera = MakeCursor(size, [&](Pen& p, float c) { icons::Camera(p, c, c, size * 0.78f, {0.08f, 0.08f, 0.09f}, {1, 1, 1}); });
        return true;
    }

    // The bar is on one screen, where the mouse is.
    bool Place(HMONITOR monitor) {
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (!GetMonitorInfoW(monitor, &info)) {
            return false;
        }
        m_surface = nullptr;
        m_ground.Reset();
        m_face.Reset();
        m_menu.Lost();
        m_glass = std::make_unique<Compositor>();
        const HRESULT hr = m_glass->Init(monitor);
        if (FAILED(hr)) {
            Log(Format(L"Screenshot: no glass, 0x%08X", hr));
            return false;
        }
        UINT dpi = 96, same = 96;
        GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &same);
        m_monitor = monitor;
        m_scale = dpi / 96.0f;
        m_screen = info.rcMonitor;
        m_origin = {m_screen.left, m_screen.top};
        m_size = {m_screen.right - m_screen.left, m_screen.bottom - m_screen.top};
        const RECT middle{m_size.cx / 4, m_size.cy / 4, m_size.cx * 3 / 4, m_size.cy * 3 / 4};
        const bool kept = o.remember && o.part.right > o.part.left && o.part.bottom > o.part.top;
        m_part = m_cross ? RECT{} : Fitted(kept ? o.part : middle, m_size, Least());
        m_barX = m_size.cx / 2.0f, m_barY = m_size.cy - 112 * m_scale;
        SetWindowPos(m_window, HWND_TOPMOST, m_screen.left, m_screen.top, m_size.cx, m_size.cy, SWP_SHOWWINDOW);
        Arrange();
        m_paintGround = m_paintFace = true;
        LookAround(true);
        return true;
    }
    LONG Least() const { return (LONG)(24 * m_scale); }

    // ---- The bar ----

    bool HasTake() const { return KindOf(m_mode) != kWindow; }
    std::wstring TakeName() const { return IsRecording(m_mode) ? T(L"Nagraj") : T(L"Zrób zrzut"); }

    void Arrange() {
        const float s = m_scale, high = 52 * s, button = 44 * s;
        const float options = Ui::Width(T(L"Opcje"), 13 * s) + 36 * s, take = HasTake() ? Ui::Width(TakeName(), 13 * s, true) + 28 * s : 0;
        const float wide = 40 * s + 6 * button + 4 * 1 * s + 2 * 17 * s + options + (take ? take + 6 * s : 0) + 10 * s;
        const float x0 = std::clamp(m_barX - wide / 2, 8 * s, std::max(8 * s, m_size.cx - wide - 8 * s)), y0 = std::clamp(m_barY - high, 8 * s, std::max(8 * s, m_size.cy - high - 8 * s));
        m_bar = {std::round(x0), std::round(y0), std::round(x0 + wide), std::round(y0 + high)};
        std::fill(std::begin(m_parts), std::end(m_parts), D2D_RECT_F{});
        const float top = m_bar.top + 7 * s, bottom = m_bar.bottom - 7 * s;
        m_parts[kClose] = {m_bar.left + 8 * s, top, m_bar.left + 34 * s, bottom};
        float x = m_bar.left + 40 * s;
        for (int i = 0; i < kModes; i++) {
            if (i == kRecordScreen) {
                m_lines[0] = x + 8 * s;
                x += 17 * s;
            }
            m_parts[i] = {x, top, x + button, bottom};
            x += button + (i % 3 < 2 ? 1 * s : 0);
        }
        m_lines[1] = x + 8 * s;
        x += 17 * s;
        m_parts[kOptions] = {x, top, x + options, bottom};
        x += options + 6 * s;
        if (take) {
            m_parts[kTake] = {x, top, x + take, bottom};
        }
        m_paintFace = true;
    }
    int PartAt(float x, float y) const {
        for (int i = 0; i < kParts; i++) {
            const D2D_RECT_F& r = m_parts[i];
            if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) {
                return i;
            }
        }
        return kNone;
    }
    bool HasBar() const { return !m_cross && !m_dragging; }
    bool OnBar(float x, float y) const { return HasBar() && x >= m_bar.left && x < m_bar.right && y >= m_bar.top && y < m_bar.bottom; }
    static PCWSTR Name(int mode) {
        switch (mode) {
            case kScreen: return T(L"Zrzut całego ekranu");
            case kWindow: return T(L"Zrzut wybranego okna");
            case kPart: return T(L"Zrzut wybranej części");
            case kRecordScreen: return T(L"Nagraj cały ekran");
            case kRecordWindow: return T(L"Nagraj wybrane okno");
            case kRecordPart: return T(L"Nagraj wybraną część");
            case kClose: return T(L"Zamknij");
        }
        return L"";
    }

    void PaintFace(Pen& pen, bool dark) {
        const float s = m_scale;
        const Color ink = dark ? Color{1, 1, 1, 0.95f} : Color{0.05f, 0.055f, 0.07f, 0.95f};
        auto faint = [&](float a) { return Color{ink.r, ink.g, ink.b, ink.a * a}; };
        if (m_countUntil > 0) {
            const float x = m_bar.left + 28 * s, y = (m_bar.top + m_bar.bottom) / 2, left = (float)std::max(0.0, m_countUntil - Seconds());
            pen.Arc(x, y, 14 * s, 0, 2 * glyphs::kPi, faint(0.2f), 2.6f * s);
            if (left > 0.02f) {
                pen.Arc(x, y, 14 * s, -glyphs::kPi / 2, -glyphs::kPi / 2 + 2 * glyphs::kPi * left / std::max(1, o.timer), theme::Ring(), 2.6f * s);
            }
            pen.Text(std::to_wstring((int)std::ceil(left)), {x - 14 * s, y - 10 * s, x + 14 * s, y + 9 * s}, 13 * s, ink, true, Ui::Center);
            const D2D_RECT_F& r = m_parts[kClose];
            pen.Fill(r, (r.bottom - r.top) / 2, faint(m_hot == kClose ? 0.24f : 0.14f));
            pen.Text(T(L"Anuluj"), {r.left, r.top, r.right, r.bottom - 1 * s}, 13 * s, ink, true, Ui::Center);
            return;
        }
        for (float x : m_lines) {
            pen.Fill({x, m_bar.top + 13 * s, x + std::max(1.0f, 1 * s), m_bar.bottom - 13 * s}, 0, faint(0.2f));
        }
        for (int i = 0; i < kParts; i++) {
            const D2D_RECT_F& r = m_parts[i];
            const float x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
            if (r.right <= r.left) {
                continue;
            }
            if (i == kClose) {
                pen.Dot(x, y, 8 * s, faint(m_hot == i ? 0.78f : 0.58f));
                const float a = 2.8f * s;
                const Color c = dark ? Color{0.1f, 0.1f, 0.12f} : Color{1, 1, 1};
                pen.Line(x - a, y - a, x + a, y + a, c, 1.5f * s);
                pen.Line(x - a, y + a, x + a, y - a, c, 1.5f * s);
            } else if (i < kModes) {
                if (i == m_mode || i == m_hot) {
                    pen.Fill(r, 9 * s, faint(i == m_mode ? 0.18f : 0.08f));
                }
                icons::Kind(pen, i, x, y, 24 * s, ink, i == m_mode);
            } else if (i == kOptions) {
                if (m_hot == i || m_menu.IsOpen()) {
                    pen.Fill(r, 9 * s, faint(m_menu.IsOpen() ? 0.18f : 0.08f));
                }
                pen.Text(T(L"Opcje"), {r.left + 10 * s, r.top, r.right, r.bottom - 1 * s}, 13 * s, ink);
                const float cx = r.right - 14 * s, a = 3.2f * s;
                pen.Path({{cx - a, y - a / 2}, {cx, y + a / 2}, {cx + a, y - a / 2}}, false, ink, 1.5f * s);
            } else {
                pen.Fill(r, 9 * s, faint(m_hot == i ? 0.24f : 0.14f));
                pen.Text(TakeName(), {r.left, r.top, r.right, r.bottom - 1 * s}, 13 * s, ink, true, Ui::Center);
            }
        }
        // The name of what's under the pointer.
        if (m_hot >= 0 && m_hot <= kClose && m_named && !m_menu.IsOpen()) {
            const D2D_RECT_F& r = m_parts[m_hot];
            const float w = Ui::Width(Name(m_hot), 12 * s) + 18 * s, x = std::clamp((r.left + r.right) / 2, w / 2 + 4 * s, m_size.cx - w / 2 - 4 * s);
            const D2D_RECT_F tip{x - w / 2, m_bar.top - 34 * s, x + w / 2, m_bar.top - 10 * s};
            pen.Fill(tip, 6 * s, dark ? Color{0.17f, 0.175f, 0.19f, 0.97f} : Color{0.97f, 0.97f, 0.98f, 0.97f});
            pen.Stroke(tip, 6 * s, faint(0.18f), 1);
            pen.Text(Name(m_hot), {tip.left, tip.top, tip.right, tip.bottom - 1 * s}, 12 * s, ink, false, Ui::Center);
        }
    }

    // ---- What's behind it ----

    static void CutOut(Pen& pen, const D2D_RECT_F& r, Color c) {
        pen.t->PushAxisAlignedClip(&r, D2D1_ANTIALIAS_MODE_ALIASED);
        const D2D1_COLOR_F color{c.r, c.g, c.b, c.a};
        pen.t->Clear(&color);
        pen.t->PopAxisAlignedClip();
    }
    static D2D_RECT_F ToF(const RECT& r) { return {(float)r.left, (float)r.top, (float)r.right, (float)r.bottom}; }

    void PaintGround(Pen& pen) {
        const float s = m_scale;
        const D2D_RECT_F all{0, 0, (float)m_size.cx, (float)m_size.cy};
        const Color nothing{0, 0, 0, g_testDraw ? 0.012f : 0};  // There, the mouse would go through what's empty.
        CutOut(pen, all, nothing);
        const int kind = KindOf(m_mode);
        if (kind == kWindow) {
            if (m_hotWindow < 0) {
                return;
            }
            const RECT hot = Local(m_all[m_hotWindow].frame);
            const Color accent = theme::Accent();
            pen.Fill(ToF(hot), m_all[m_hotWindow].full ? 0 : 8 * s, {accent.r, accent.g, accent.b, 0.42f});
            for (int i = 0; i < m_hotWindow; i++) {
                const RECT above = Local(m_all[i].frame);
                if (RECT both; IntersectRect(&both, &above, &hot)) {
                    CutOut(pen, ToF(both), nothing);
                }
            }
            return;
        }
        if (kind == kScreen) {
            return;
        }
        const D2D_RECT_F r = ToF(m_part);
        const bool some = m_part.right > m_part.left && m_part.bottom > m_part.top;
        if (m_cross) {
            if (some) {
                CutOut(pen, r, {0.16f, 0.16f, 0.17f, 0.32f});
                pen.Stroke({r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f}, 0, {1, 1, 1, 0.85f}, 1);
            }
            // Where the pointer is, or how big it is by now.
            const bool held = m_grip != kFree;
            const std::wstring a = std::to_wstring(held ? m_part.right - m_part.left : m_at.x), b = std::to_wstring(held ? m_part.bottom - m_part.top : m_at.y);
            const float wide = std::max(Ui::Width(a, 11 * s), Ui::Width(b, 11 * s)) + 4 * s;
            float x = m_at.x + 12 * s, y = m_at.y + 10 * s;
            if (x + wide > m_size.cx) x = m_at.x - 12 * s - wide;
            if (y + 28 * s > m_size.cy) y = m_at.y - 38 * s;
            for (auto [dx, dy, c] : {std::tuple{-1, 0, Color{1, 1, 1, 0.9f}}, {1, 0, Color{1, 1, 1, 0.9f}}, {0, -1, Color{1, 1, 1, 0.9f}}, {0, 1, Color{1, 1, 1, 0.9f}}, {0, 0, Color{0.05f, 0.05f, 0.06f}}}) {
                const float ox = x + dx * s, oy = y + dy * s;
                pen.Text(a, {ox, oy, ox + wide, oy + 14 * s}, 11 * s, c);
                pen.Text(b, {ox, oy + 13 * s, ox + wide, oy + 27 * s}, 11 * s, c);
            }
            return;
        }
        pen.Fill(all, 0, {0, 0, 0, 0.38f});
        CutOut(pen, r, nothing);
        const float line = std::max(1.0f, std::round(s));
        pen.Stroke({r.left - line / 2, r.top - line / 2, r.right + line / 2, r.bottom + line / 2}, 0, {1, 1, 1, 0.9f}, line);
        const float mx = (r.left + r.right) / 2, my = (r.top + r.bottom) / 2;
        for (int i = 0; i < 9; i++) {
            if (i != 4) {
                const float x = i % 3 == 0 ? r.left : i % 3 == 1 ? mx : r.right, y = i / 3 == 0 ? r.top : i / 3 == 1 ? my : r.bottom;
                pen.Dot(x, y, 5.5f * s, {0.25f, 0.25f, 0.27f, 0.9f});
                pen.Dot(x, y, 4.4f * s, {1, 1, 1});
            }
        }
        if (m_grip != kFree) {
            const std::wstring size = Format(L"%d × %d", (int)(m_part.right - m_part.left), (int)(m_part.bottom - m_part.top));
            const float w = Ui::Width(size, 12 * s, true) + 18 * s, y = r.bottom + 40 * s < m_size.cy ? r.bottom + 14 * s : r.bottom - 36 * s;
            pen.Fill({mx - w / 2, y, mx + w / 2, y + 22 * s}, 7 * s, {0.1f, 0.1f, 0.11f, 0.85f});
            pen.Text(size, {mx - w / 2, y, mx + w / 2, y + 21 * s}, 12 * s, {1, 1, 1}, true, Ui::Center);
        }
    }

    // ---- Windows, from the top one down ----

    struct One {
        HWND window;
        RECT frame;
        bool full;
    };
    RECT Local(RECT r) const {
        OffsetRect(&r, -m_screen.left, -m_screen.top);
        return r;
    }
    void LookAround(bool now) {
        if (KindOf(m_mode) != kWindow || (!now && Seconds() < m_lookAt)) {
            return;
        }
        m_lookAt = Seconds() + 0.3;
        std::vector<One> all;
        DWORD shell = 0;
        GetWindowThreadProcessId(FindWindowW(L"FurtherisDock", nullptr), &shell);
        const std::tuple<std::vector<One>*, DWORD, RECT> with{&all, shell, m_screen};
        EnumWindows([](HWND window, LPARAM to) -> BOOL {
            auto& [all, shell, screen] = *(const std::tuple<std::vector<One>*, DWORD, RECT>*)to;
            const LONG ex = GetWindowLongW(window, GWL_EXSTYLE);
            DWORD pid = 0, cloaked = 0;
            GetWindowThreadProcessId(window, &pid);
            WCHAR name[64] = L"";
            GetClassNameW(window, name, ARRAYSIZE(name));
            if (!IsWindowVisible(window) || IsIconic(window) || pid == GetCurrentProcessId() || (ex & WS_EX_TRANSPARENT) || (shell && pid == shell && (ex & WS_EX_TOPMOST)) || windows::IsDesktop(window) ||
                wcscmp(name, L"Shell_TrayWnd") == 0 || wcscmp(name, kThumbClass) == 0 || (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked)) {
                return TRUE;
            }
            const RECT frame = FrameOf(window);
            RECT seen;
            if (frame.right - frame.left > 24 && frame.bottom - frame.top > 24 && IntersectRect(&seen, &frame, &screen)) {
                all->push_back({window, frame, IsZoomed(window) || EqualRect(&seen, &screen)});
            }
            return TRUE;
        }, (LPARAM)&with);
        const bool same = all.size() == m_all.size() && std::equal(all.begin(), all.end(), m_all.begin(), [](const One& a, const One& b) { return a.window == b.window && EqualRect(&a.frame, &b.frame); });
        if (!same) {
            m_all = std::move(all);
            m_hotWindow = -1;
            m_paintGround = true;
        }
        PointAtWindow();
    }
    void PointAtWindow() {
        int hot = -1;
        const POINT p{m_at.x + m_screen.left, m_at.y + m_screen.top};
        for (int i = 0; i < (int)m_all.size() && hot < 0 && !OnBar((float)m_at.x, (float)m_at.y); i++) {
            hot = PtInRect(&m_all[i].frame, p) ? i : -1;
        }
        if (hot != m_hotWindow) {
            m_hotWindow = hot;
            m_paintGround = true;
        }
    }

    // ---- Every picture ----

    void Step(float dt) {
        const double now = Seconds();
        if (m_countUntil > 0) {
            m_paintFace = true;
            if (now >= m_countUntil) {
                m_over = true;
                return;
            }
        } else if (POINT cursor; GetCursorPos(&cursor) && !m_dragging && m_grip == kFree && !m_menu.IsVisible() && !PtInRect(&m_screen, cursor)) {
            // To another screen, together with the mouse.
            if (HMONITOR other = MonitorFromPoint(cursor, MONITOR_DEFAULTTONULL); other && other != m_monitor && !Place(other)) {
                m_over = true;
                return;
            }
        }
        LookAround(false);
        if (m_hot >= 0 && !m_named && now - m_hotAt > 0.55) {
            m_named = m_paintFace = true;
        }
        if (m_menu.IsOpen() != m_menuWas) {
            m_menuWas = m_menu.IsOpen();
            m_paintFace = true;
        }
        const RECT bar{m_origin.x + (LONG)m_bar.left, m_origin.y + (LONG)m_bar.top, m_origin.x + (LONG)m_bar.right, m_origin.y + (LONG)m_bar.bottom};
        const unsigned changed = m_sees && !g_testDraw ? m_glass->Capture({bar, m_menu.Area()}) : 0;
        if (changed & 2) {
            m_menu.Invalidate();
        }
        HRESULT hr = S_OK;
        bool drew = false;
        if (m_paintGround || m_paintFace || ((changed & 1) && !m_cross) || !m_surface) {
            hr = Draw();
            drew = true;
        }
        if (SUCCEEDED(hr) && m_menu.Step(dt)) {
            hr = m_menu.Draw(*m_glass);
            drew = true;
        }
        if (SUCCEEDED(hr) && drew) {
            hr = m_glass->Commit();
        }
        if (FAILED(hr)) {
            Log(Format(L"Screenshot: can't draw, 0x%08X", hr));
            // The graphics card may be back already. More than once in a row, it isn't.
            if (++m_failed > 3 || !Place(m_monitor)) {
                m_taken = {};
                m_over = true;
            }
        }
    }

    HRESULT Draw() {
        const bool dark = IsDark(), counts = m_countUntil > 0;
        const SIZE size = counts ? SIZE{m_pill.right - m_pill.left, m_pill.bottom - m_pill.top} : m_size;
        if (!m_surface || m_surface->size.cx != size.cx || m_surface->size.cy != size.cy) {
            const HRESULT hr = m_glass->Attach(m_window, size, m_surface);
            if (FAILED(hr)) {
                return hr;
            }
        }
        if (std::exchange(m_paintGround, false) && !counts) {
            m_ground.Paint(m_glass->Device(), (float)size.cx, (float)size.cy, [&](Pen& pen) { PaintGround(pen); });
        }
        if (std::exchange(m_paintFace, false)) {
            m_face.Paint(m_glass->Device(), (float)size.cx, (float)size.cy, [&](Pen& pen) {
                if (HasBar()) {
                    PaintFace(pen, dark);
                }
            });
        }
        return m_glass->Draw(*m_surface, m_origin, [&](ID3D11RenderTargetView* target, const RECT& area, const Backdrops& back) {
            GlassPainter& painter = m_glass->painter;
            const D2D_RECT_F all{0, 0, (float)size.cx, (float)size.cy};
            painter.Begin(m_glass->Context(), target, area, dark);
            if (m_ground.view && !counts) {
                painter.Picture(all, m_ground.view.Get(), 1);
            }
            if (HasBar()) {
                GlassStyle glass = Popup::FrostedGlass(m_scale, dark);
                glass.radius = counts ? (m_bar.bottom - m_bar.top) / 2 : 18 * m_scale;
                painter.Glass(m_bar, glass, back.soft, 24 * m_scale, 1);
                if (m_face.view) {
                    painter.Picture(all, m_face.view.Get(), 1);
                }
            }
            painter.End();
        });
    }

    // ---- What's done with it ----

    void SetMode(int mode) {
        if (mode == m_mode) {
            return;
        }
        m_mode = mode;
        if (!m_cross) {
            o.mode = mode;
            o.Save();
        }
        m_hotWindow = -1;
        Arrange();
        LookAround(true);
        m_paintGround = true;
        SetTheCursor();
    }

    // The part, all of the screen, or the window under the pointer.
    void Take(bool shadow = true) {
        const int kind = KindOf(m_mode);
        if ((kind == kWindow && m_hotWindow < 0) || (kind == kPart && (m_part.right - m_part.left < 2 || m_part.bottom - m_part.top < 2))) {
            return;
        }
        m_taken = {m_mode, m_monitor, m_screen, kind == kWindow ? m_all[m_hotWindow].window : nullptr, shadow};
        if (kind == kPart) {
            m_taken.part = m_part;
            OffsetRect(&m_taken.part, m_screen.left, m_screen.top);
            if (!m_cross) {
                o.part = m_part;
                o.Save();
            }
        } else if (kind == kWindow) {
            IntersectRect(&m_taken.part, &m_all[m_hotWindow].frame, &m_screen);
        }
        if (m_cross || !o.timer) {
            m_over = true;
            return;
        }
        // The rest of the screen can be used until then, so only a small one stays.
        const float s = m_scale;
        const LONG w = (LONG)(190 * s), h = (LONG)(96 * s), x = (m_screen.left + m_screen.right - w) / 2, y = m_screen.top + (LONG)(m_barY - 26 * s) - h / 2;
        m_pill = {x, y, x + w, y + h};
        m_countUntil = Seconds() + o.timer;
        m_surface = nullptr;
        m_origin = {x, y};
        const float wide = 134 * s, high = 44 * s, left = std::round((w - wide) / 2), top = std::round((h - high) / 2);
        m_bar = {left, top, left + wide, top + high};
        std::fill(std::begin(m_parts), std::end(m_parts), D2D_RECT_F{});
        m_parts[kClose] = {m_bar.left + 52 * s, m_bar.top + 8 * s, m_bar.right - 9 * s, m_bar.bottom - 8 * s};
        m_hot = kNone;
        m_named = false;
        m_paintFace = true;
        SetWindowLongW(m_window, GWL_EXSTYLE, GetWindowLongW(m_window, GWL_EXSTYLE) | WS_EX_NOACTIVATE);
        SetWindowPos(m_window, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
        // What was used before can be used again.
        for (HWND next = m_window; (next = GetWindow(next, GW_HWNDNEXT));) {
            if (IsWindowVisible(next) && !IsIconic(next) && !(GetWindowLongW(next, GWL_EXSTYLE) & (WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE))) {
                SetForegroundWindow(next);
                break;
            }
        }
    }
    void Cancel() {
        m_taken = {};
        m_over = true;
    }

    void OpenOptions() {
        MenuEntries all;
        auto title = [&](PCWSTR text) {
            if (!all.empty()) {
                all.push_back(MenuEntry::Line());
            }
            MenuEntry e;
            e.text = text;
            e.enabled = false;
            all.push_back(e);
        };
        auto choice = [&](std::wstring text, bool on, std::function<void()> change) {
            MenuEntry e;
            e.text = std::move(text);
            e.checked = on;
            e.action = [this, change] {
                change();
                o.Save();
                m_paintFace = true;
                windows::MayComeToFront();
                SetForegroundWindow(m_window);
            };
            all.push_back(e);
        };
        const bool records = IsRecording(m_mode);
        title(T(L"Zapisuj w"));
        choice(T(L"Pulpit"), o.target == kDesktop, [this] { o.target = kDesktop; });
        choice(T(L"Dokumenty"), o.target == kDocuments, [this] { o.target = kDocuments; });
        if (!records) {
            choice(T(L"Schowek"), o.target == kClipboard, [this] { o.target = kClipboard; });
            choice(T(L"Podgląd"), o.target == kPreview, [this] { o.target = kPreview; });
        }
        if (!o.folder.empty()) {
            const size_t slash = o.folder.find_last_of(L'\\');
            choice(slash + 1 < o.folder.size() ? o.folder.substr(slash + 1) : o.folder, o.target == kFolder, [this] { o.target = kFolder; });
        }
        choice(T(L"Inne miejsce..."), false, [this] { PickFolder(); });
        title(T(L"Minutnik"));
        choice(T(L"Brak"), o.timer == 0, [this] { o.timer = 0; });
        for (int seconds : {5, 10}) {
            choice(Format(T(L"%d sekund"), seconds), o.timer == seconds, [this, seconds] { o.timer = seconds; });
        }
        if (records) {
            title(T(L"Mikrofon"));
            const std::vector<Microphone> found = Microphones();
            const bool there = std::any_of(found.begin(), found.end(), [&](const Microphone& one) { return one.id == o.microphone; });
            choice(T(L"Brak"), !there, [this] { o.microphone.clear(); });
            for (const Microphone& one : found) {
                choice(one.name, one.id == o.microphone, [this, id = one.id] { o.microphone = id; });
            }
        }
        title(T(L"Opcje"));
        if (records) {
            choice(T(L"Nagrywaj dźwięk komputera"), o.sound, [this] { o.sound = !o.sound; });
        }
        choice(T(L"Pokazuj miniaturę"), o.thumbnail, [this] { o.thumbnail = !o.thumbnail; });
        choice(T(L"Pamiętaj ostatnie zaznaczenie"), o.remember, [this] { o.remember = !o.remember; });
        if (records) {
            choice(T(L"Pokazuj kliknięcia myszy"), o.clicks, [this] { o.clicks = !o.clicks; });
        } else {
            choice(T(L"Pokazuj wskaźnik myszy"), o.pointer, [this] { o.pointer = !o.pointer; });
        }
        const D2D_RECT_F& r = m_parts[kOptions];
        m_menu.Open(std::move(all), {m_screen.left + (LONG)((r.left + r.right) / 2), m_screen.top + (LONG)(m_bar.top - 8 * m_scale)}, Popup::Above, Ui::Center, m_screen, m_scale, m_window);
        m_paintFace = true;
    }

    void PickFolder() {
        // The window for that opens below ours otherwise.
        ShowWindow(m_window, SW_HIDE);
        ComPtr<IFileOpenDialog> dialog;
        ComPtr<IShellItem> item;
        PWSTR path = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))) && SUCCEEDED(dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM)) &&
            SUCCEEDED(dialog->Show(nullptr)) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            o.folder = path;
            o.target = kFolder;
        }
        CoTaskMemFree(path);
        SetWindowPos(m_window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        m_paintGround = m_paintFace = true;
    }

    // ---- The mouse and the keyboard ----

    void SetTheCursor() {
        const float x = (float)m_at.x, y = (float)m_at.y;
        const int kind = KindOf(m_mode);
        HCURSOR cursor = nullptr;
        if (m_countUntil <= 0 && !OnBar(x, y) && !m_dragging) {
            if (kind != kPart) {
                cursor = m_camera;
            } else {
                static const PCWSTR sizes[] = {IDC_SIZENWSE, IDC_SIZENS, IDC_SIZENESW, IDC_SIZEWE, IDC_SIZEWE, IDC_SIZENESW, IDC_SIZENS, IDC_SIZENWSE, IDC_SIZEALL};
                const int grip = m_cross ? kFree : m_grip != kFree ? m_grip : Grip(m_part, m_at, 11 * m_scale);
                cursor = grip == kFree || grip == kNew ? m_crossCursor : LoadCursorW(nullptr, sizes[grip]);
            }
        }
        SetCursor(cursor ? cursor : LoadCursorW(nullptr, IDC_ARROW));
    }

    void Down(POINT at) {
        const float x = (float)at.x, y = (float)at.y;
        if (OnBar(x, y)) {
            m_down = PartAt(x, y);
            if (m_down == kNone && m_countUntil <= 0) {
                m_dragBar = true;  // It can be put somewhere else.
                m_from = at;
            }
            SetCapture(m_window);
            return;
        }
        if (m_countUntil > 0 || KindOf(m_mode) != kPart) {
            return;
        }
        const int grip = m_cross ? kFree : Grip(m_part, at, 11 * m_scale);
        m_before = m_part;
        m_from = at;
        m_grip = grip == kFree ? kNew : grip;
        if (m_grip == kNew) {
            m_part = {at.x, at.y, at.x, at.y};
        }
        m_dragging = !m_cross && m_grip != 8;
        m_paintGround = m_paintFace = true;
        SetCapture(m_window);
    }
    void Move(POINT at) {
        const POINT before = std::exchange(m_at, at);
        if (m_dragBar) {
            m_barX = (m_bar.left + m_bar.right) / 2 + at.x - m_from.x, m_barY = m_bar.bottom + at.y - m_from.y;
            m_from = at;
            Arrange();
            return;
        }
        if (m_grip != kFree) {
            if (m_grip == kNew && GetKeyState(VK_SPACE) < 0) {
                // The space bar moves what's drawn, until it's let go of.
                const SIZE by{at.x - before.x, at.y - before.y};
                m_part = Dragged(m_part, 8, by, m_size);
                m_from.x += by.cx, m_from.y += by.cy;
            } else if (m_grip == kNew) {
                m_part = Dragged({m_from.x, m_from.y, m_from.x, m_from.y}, 7, {at.x - m_from.x, at.y - m_from.y}, m_size);
            } else {
                m_part = Dragged(m_before, m_grip, {at.x - m_from.x, at.y - m_from.y}, m_size);
            }
            m_paintGround = true;
            return;
        }
        const int hot = OnBar((float)at.x, (float)at.y) ? PartAt((float)at.x, (float)at.y) : kNone;
        if (hot != m_hot) {
            m_hot = hot;
            m_hotAt = Seconds();
            m_named = false;
            m_paintFace = true;
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, m_window, 0};
            TrackMouseEvent(&track);
        }
        if (KindOf(m_mode) == kWindow) {
            PointAtWindow();
        }
        m_paintGround |= m_cross && KindOf(m_mode) == kPart;
    }
    void Up(POINT at) {
        const float x = (float)at.x, y = (float)at.y;
        const bool pressed = GetCapture() == m_window;
        const int down = std::exchange(m_down, kNone);
        const bool barMoved = std::exchange(m_dragBar, false);
        const int grip = std::exchange(m_grip, kFree);
        ReleaseCapture();
        if (barMoved) {
            return;
        }
        if (grip != kFree) {
            m_dragging = false;
            m_paintGround = m_paintFace = true;
            const bool small = m_part.right - m_part.left < 3 || m_part.bottom - m_part.top < 3;
            if (m_cross) {
                if (small) {
                    m_part = {};
                } else {
                    Take();
                }
                return;
            }
            // A click next to it doesn't make it go away.
            m_part = small ? m_before : Fitted(m_part, m_size, std::min(Least(), 8L));
            return;
        }
        if (OnBar(x, y)) {
            const int part = PartAt(x, y);
            if (!pressed || part != down || part == kNone) {
                return;
            }
            if (part < kModes) {
                SetMode(part);
            } else if (part == kClose) {
                Cancel();
            } else if (part == kOptions) {
                OpenOptions();
            } else if (part == kTake) {
                Take();
            }
            return;
        }
        if (m_countUntil <= 0 && KindOf(m_mode) != kPart && Seconds() - m_menuAt > 0.3) {
            Take(GetKeyState(VK_MENU) >= 0);
        }
    }

    LRESULT OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        const POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (m_over && message != WM_DESTROY) {
            return DefWindowProcW(window, message, wParam, lParam);
        }
        switch (message) {
            case WM_CLOSE:
                Cancel();
                return 0;
            case WM_ERASEBKGND:
                return 1;
            case WM_SETCURSOR:
                SetTheCursor();
                return TRUE;
            case WM_LBUTTONDOWN:
            case WM_LBUTTONDBLCLK:
                // The click that only closes the menu does nothing else.
                if (m_menu.IsOpen()) {
                    m_menu.Close();
                    m_menuAt = Seconds();
                    return 0;
                }
                m_at = at;
                Down(at);
                SetTheCursor();
                return 0;
            case WM_MOUSEMOVE:
                if (at.x != m_at.x || at.y != m_at.y) {
                    Move(at);
                    SetTheCursor();
                }
                return 0;
            case WM_LBUTTONUP:
                Up(at);
                return 0;
            case WM_CAPTURECHANGED:
                if (m_grip != kFree && (HWND)lParam != window) {
                    m_grip = kFree;
                    m_dragging = false;
                    m_part = m_cross ? RECT{} : m_before;
                    m_paintGround = m_paintFace = true;
                }
                return 0;
            case WM_MOUSELEAVE:
                if (m_hot >= 0) {
                    m_hot = kNone;
                    m_paintFace = true;
                }
                return 0;
            case WM_RBUTTONUP:
                if (m_cross) {
                    Cancel();
                }
                return 0;
            case WM_DISPLAYCHANGE:
                if (m_countUntil <= 0 && !Place(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY))) {
                    Cancel();
                }
                return 0;
            case WM_KEYDOWN:
                if (wParam == VK_ESCAPE) {
                    Cancel();
                } else if (wParam == VK_RETURN && m_countUntil <= 0) {
                    Take();
                } else if (wParam == VK_SPACE && m_cross && m_grip == kFree && !(lParam & 1 << 30)) {
                    SetMode(m_mode == kPart ? kWindow : kPart);
                }
                return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    static constexpr int kFree = -1, kNew = 9;  // Next to the numbers of Grip.

    Options& o;
    const bool m_cross;
    int m_mode;
    Taken m_taken;
    bool m_over = false, m_sees = false;
    HWND m_window = nullptr;
    HMONITOR m_monitor = nullptr;
    HCURSOR m_crossCursor = nullptr, m_camera = nullptr;
    std::unique_ptr<Compositor> m_glass;
    std::unique_ptr<Surface> m_surface;
    Canvas m_ground, m_face;
    Popup m_menu;
    RECT m_screen{}, m_part{}, m_before{}, m_pill{};
    POINT m_origin{}, m_at{-1, -1}, m_from{};
    SIZE m_size{};
    float m_scale = 1, m_barX = 0, m_barY = 0, m_lines[2]{};
    D2D_RECT_F m_bar{}, m_parts[kParts]{};
    int m_hot = kNone, m_down = kNone, m_grip = kFree, m_hotWindow = -1, m_failed = 0;
    bool m_paintGround = true, m_paintFace = true, m_named = false, m_menuWas = false, m_dragging = false, m_dragBar = false;
    double m_hotAt = 0, m_lookAt = 0, m_countUntil = 0, m_menuAt = 0;
    std::vector<One> m_all;
};

}  // namespace shots
