// Title bars of our own over the ones of other apps. Nothing is loaded into
// those apps: a frame is a separate window that follows the real one.
#pragma once
#include <d2d1.h>
#include <dwrite.h>

#include <functional>
#include <thread>

#include "../core/settings.h"
#include "../core/stats.h"
#include "../core/window_buttons.h"
#include "../shell/windows.h"
#include "snap.h"

inline constexpr WCHAR kTestWindowClass[] = L"FurtherisTestWindow";

class Frames {
   public:
    std::atomic<bool> everywhere = false;   // Not only on the test window.
    std::atomic<bool> corners = false;      // Circles instead of the buttons of apps that draw their own title bar.
    std::atomic<bool> windowsDrag = false;  // Windows moves the window, and we follow.

    std::atomic<int> top = INT_MIN;         // Where the menu bar ends, on its monitor.
    std::atomic<HMONITOR> home = nullptr;

    std::function<void(HWND)> onCreated;    // Any window, on our thread. Set before the start.
    std::function<void(HWND)> onShown;
    std::function<void(HWND)> onMinimized;

    void Start() {
        m_thread = std::thread([this] { Run(); });
    }
    void Stop() {
        if (m_thread.joinable()) {
            if (HWND control = m_control) {
                PostMessageW(control, WM_CLOSE, 0, 0);
            }
            m_thread.join();
        }
    }
    // Apps without our frames, by their lowercase path.
    static std::wstring PathOf(HWND window) {
        DWORD pid = 0, size = 1024;
        GetWindowThreadProcessId(window, &pid);
        WCHAR path[1024] = L"";
        if (HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
            QueryFullProcessImageNameW(process, 0, path, &size);
            CloseHandle(process);
        }
        return Lower(path);
    }
    bool IsExcluded(const std::wstring& path) {
        std::lock_guard lock(m_mutex);
        LoadExcluded();
        return std::find(m_excluded.begin(), m_excluded.end(), path) != m_excluded.end();
    }
    void SetExcluded(const std::wstring& path, bool excluded) {
        {
            std::lock_guard lock(m_mutex);
            LoadExcluded();
            std::erase(m_excluded, path);
            if (excluded && !path.empty()) {
                m_excluded.push_back(path);
            }
            std::string text;
            for (auto& line : m_excluded) {
                text += Utf8(line) + "\n";
            }
            WriteFileText(DataFolder() + L"\\frames-off.txt", text, false);
        }
        Refresh();
    }
    // Whether a window could have a frame, if its app isn't excluded.
    static bool IsPossible(HWND window) {
        LONG style = GetWindowLongW(window, GWL_STYLE);
        RECT r;
        return (style & WS_CAPTION) == WS_CAPTION && (style & WS_SYSMENU) && IsAppWindow(window) &&
               (IsIconic(window) || GetCaption(window, r)) && !IsOutOfReach(window);
    }

    void Refresh() {
        if (HWND control = m_control) {
            PostMessageW(control, WM_APP, 0, 0);
        }
    }

    void Repaint() {
        if (HWND control = m_control) {
            PostMessageW(control, WM_APP + 1, 0, 0);
        }
    }

    // Called once per frame of the monitor: measures whether a dragged window
    // and its title bar are in the same place.
    void Sample() {
        HWND target = m_dragTarget, frame = m_dragFrame;
        RECT a, b;
        if (!target || !frame || !GetBounds(target, a) || !GetWindowRect(frame, &b)) {
            m_sampled = {};
            return;
        }
        if (a.left != m_sampled.x || a.top != m_sampled.y) {
            g_stats.Lag(m_dragMode, std::abs(a.left - b.left) + std::abs(a.top - b.top));
            m_sampled = {a.left, a.top};
        }
    }

   private:
    struct Frame {
        HWND target = nullptr;
        HWND window = nullptr;
        RECT rect{};
        std::wstring title;
        bool active = false, zoomed = false, visible = false;
        int hot = -1, down = -1;
        bool dragging = false, moved = false;
        SnapZone snap;
        POINT dragCursor{}, lastCursor{};
        RECT dragRect{};
        double heldUntil = 0;  // Above all normal windows until then.
        // For an app that draws its own title bar, only its buttons are covered.
        bool corner = false;
        SIZE box{};            // How big they are.
        LONG gap = 0;          // How far from the right edge.
        LONG width = 0;        // Of the window when that was found out.
        COLORREF color = CLR_INVALID;
        double lookAt = 0, colorAt = 0;
    };
    enum { kClose, kMinimize, kMaximize, kButtons };

    static bool GetBounds(HWND window, RECT& r) {
        return SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r)));
    }

    // Windows doesn't let us touch apps that run as administrator.
    static bool IsOutOfReach(HWND window) {
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        static const bool self = IsElevated(GetCurrentProcessId());
        return !self && IsElevated(pid);
    }

    static bool IsElevated(DWORD pid) {
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid), token = nullptr;
        TOKEN_ELEVATION elevation{1};
        DWORD size = sizeof(elevation);
        if (process) {
            if (OpenProcessToken(process, TOKEN_QUERY, &token)) {
                GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size);
                CloseHandle(token);
            }
            CloseHandle(process);
        }
        return elevation.TokenIsElevated != 0;
    }

    // Finds the title bar. Fails for apps that draw their own.
    static bool GetCaption(HWND window, RECT& r) {
        TITLEBARINFO info{};
        info.cbSize = sizeof(info);
        POINT client{0, 0};
        if (!GetBounds(window, r) || !GetTitleBarInfo(window, &info) || !ClientToScreen(window, &client)) {
            return false;
        }
        const int bottom = info.rcTitleBar.bottom, height = bottom - r.top;
        const int dpi = (int)GetDpiForWindow(window);
        r.bottom = bottom;
        return height >= MulDiv(18, dpi, 96) && height <= MulDiv(56, dpi, 96) && client.y >= bottom - 1 &&
               r.right - r.left > MulDiv(140, dpi, 96);
    }

    // Browsers, and others that draw all of their window. Their buttons are found by
    // asking the window what's at a point, like Windows does it for the mouse.
    static int HitAt(HWND window, int x, int y) {
        DWORD_PTR hit = 0;
        return SendMessageTimeoutW(window, WM_NCHITTEST, 0, MAKELPARAM(x, y), SMTO_ABORTIFHUNG | SMTO_BLOCK, 40, &hit) ? (int)hit : -1;
    }
    static bool IsButton(int hit) { return hit == HTCLOSE || hit == HTMAXBUTTON || hit == HTMINBUTTON; }
    static bool FindCorner(HWND window, Frame& f) {
        RECT r;
        if (!GetBounds(window, r)) {
            return false;
        }
        const int dpi = (int)GetDpiForWindow(window), y = r.top + MulDiv(14, dpi, 96), step = std::max(2, MulDiv(6, dpi, 96));
        int left = 0, right = 0, seen = 0;
        for (int x = r.right - MulDiv(3, dpi, 96); x > r.right - MulDiv(260, dpi, 96) && x > r.left; x -= step) {
            const int hit = HitAt(window, x, y);
            if (hit < 0) {
                return false;
            }
            if (IsButton(hit)) {
                right = right ? right : x;
                left = x;
                seen |= hit == HTCLOSE ? 1 : hit == HTMAXBUTTON ? 2 : 4;
            } else if (seen) {
                break;
            }
        }
        f.width = r.right - r.left;
        if (seen != 7) {
            // Discord has them in its page, where nobody but itself knows them.
            const std::wstring path = PathOf(window);
            if (path.ends_with(L"\\discord.exe") || path.ends_with(L"\\discordptb.exe") || path.ends_with(L"\\discordcanary.exe")) {
                f.box = {MulDiv(88, dpi, 96), MulDiv(IsZoomed(window) ? 32 : 32, dpi, 96)}, f.gap = 0;
                return HitAt(window, r.right - MulDiv(14, dpi, 96), y) == HTCLIENT;
            }
            return false;
        }
        while (IsButton(HitAt(window, left - 1, y))) {
            left--;
        }
        while (right < r.right && IsButton(HitAt(window, right + 1, y))) {
            right++;
        }
        int bottom = y;
        while (bottom < y + MulDiv(50, dpi, 96) && IsButton(HitAt(window, (left + right) / 2, bottom + 1))) {
            bottom++;
        }
        f.box = {right - left + 1, bottom - r.top + 1};
        f.gap = std::max(0L, r.right - right - 1);
        return f.box.cx >= MulDiv(60, dpi, 96) && f.box.cx <= MulDiv(220, dpi, 96) && f.box.cy >= MulDiv(18, dpi, 96);
    }
    static bool IsCornerPossible(HWND window) {
        const LONG style = GetWindowLongW(window, GWL_STYLE);
        RECT r;
        return (style & WS_THICKFRAME) && (style & WS_MINIMIZEBOX) && !(style & WS_CHILD) && IsAppWindow(window) && !IsOutOfReach(window) && (IsIconic(window) || !GetCaption(window, r));
    }
    // What's next to the buttons. The screen is asked, as the windows of browsers are
    // drawn by the graphics card.
    static COLORREF ColorNextTo(const RECT& r) {
        HDC screen = GetDC(nullptr);
        const int h = r.bottom - r.top;
        const COLORREF a = GetPixel(screen, r.left - 3, r.top + h * 2 / 5), b = GetPixel(screen, r.left - 5, r.top + h * 3 / 4);
        ReleaseDC(nullptr, screen);
        auto apart = [&](int shift) { return std::abs((int)(a >> shift & 255) - (int)(b >> shift & 255)); };
        return a == CLR_INVALID || b == CLR_INVALID || apart(0) + apart(8) + apart(16) > 24 ? CLR_INVALID : a;
    }
    // Where a frame has to be now. False if there's nothing to cover.
    bool PlaceOf(Frame& f, RECT& r) {
        if (!f.corner) {
            return GetCaption(f.target, r);
        }
        if (!GetBounds(f.target, r)) {
            return false;
        }
        const double now = Seconds();
        const bool zoomed = IsZoomed(f.target);
        if (!f.box.cx || zoomed != f.zoomed || (f.width != r.right - r.left && now > f.lookAt) || now > f.lookAt + 4) {
            f.lookAt = now + 0.6;
            Frame found;
            if (!FindCorner(f.target, found)) {
                f.box = {};
                return false;
            }
            f.box = found.box, f.gap = found.gap, f.width = found.width;
        }
        r.right -= f.gap;
        r.left = r.right - f.box.cx, r.bottom = r.top + f.box.cy;
        return true;
    }

    bool IsWanted(HWND window) {
        WCHAR name[64] = L"";
        GetClassNameW(window, name, ARRAYSIZE(name));
        const bool test = wcscmp(name, kTestWindowClass) == 0, corner = corners && !test && IsCornerPossible(window);
        if (!test && !everywhere && !corner) {
            return false;
        }
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        if (pid == GetCurrentProcessId()) {
            return false;  // The settings.
        }
        if (film::Theirs(window)) {
            return false;
        }
        if (GetPropW(window, L"FurtherisDialogHidden")) {
            return false;  // Ours is shown instead of it.
        }
        if (FindWindowExW(window, nullptr, L"FurtherisLights", nullptr)) {
            return false;  // Has our look from inside.
        }
        return (corner || (IsPossible(window) && (test || everywhere))) && (test || !IsExcluded(PathOf(window)));
    }

    // Called with the lock.
    void LoadExcluded() {
        if (m_excludedLoaded) {
            return;
        }
        m_excludedLoaded = true;
        const std::wstring all = Wide(ReadFileText(DataFolder() + L"\\frames-off.txt"));
        for (size_t start = 0; start < all.size();) {
            const size_t end = std::min(all.find(L'\n', start), all.size());
            if (end > start) {
                m_excluded.push_back(all.substr(start, end - start));
            }
            start = end + 1;
        }
    }

    void Run() {
        s_instance = this;
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, IID_PPV_ARGS(&m_d2d));
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)m_dwrite.GetAddressOf());

        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"FurtherisFrame";
        RegisterClassExW(&wc);
        HWND control = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
        SetTimer(control, 1, 250, nullptr);

        const DWORD flags = WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS;
        HWINEVENTHOOK hooks[] = {
            SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_MINIMIZEEND, nullptr, OnEvent, 0, 0, flags),
            SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_NAMECHANGE, nullptr, OnEvent, 0, 0, flags),
            SetWinEventHook(EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED, nullptr, OnEvent, 0, 0, flags),
        };
        m_control = control;
        FindAll();

        for (bool quit = false; !quit;) {
            MSG msg;
            while (!quit && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                quit = msg.message == WM_QUIT;
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (quit) {
                break;
            }
            Frame* dragged = nullptr;
            for (auto& f : m_list) {
                dragged = f->dragging ? f.get() : dragged;
            }
            if (!dragged) {
                WaitMessage();
            } else if (!ButtonIsDown()) {
                EndDrag(*dragged);
            } else {
                // Follows the cursor itself, once for each picture on the
                // screen. The mouse messages may go to the other app, as that
                // one is in front now.
                Drag(*dragged);
                const double before = Seconds();
                DwmFlush();
                if (Seconds() - before < 0.002) {
                    Sleep(5);
                }
            }
        }
        m_control = nullptr;
        for (HWINEVENTHOOK hook : hooks) {
            UnhookWinEvent(hook);
        }
        m_hint.Hide();
        while (!m_list.empty()) {
            Remove(m_list.back()->target);
        }
        DestroyWindow(control);
        m_d2d = nullptr;
        m_dwrite = nullptr;
        CoUninitialize();
    }

    void FindAll() {
        std::vector<HWND> gone;
        for (auto& f : m_list) {
            if (!IsWindow(f->target) || !IsWanted(f->target)) {
                gone.push_back(f->target);
            }
        }
        for (HWND target : gone) {
            Remove(target);
        }
        EnumWindows(
            [](HWND window, LPARAM param) {
                ((Frames*)param)->Consider(window);
                return TRUE;
            },
            (LPARAM)this);
    }

    Frame* Find(HWND target) {
        for (auto& f : m_list) {
            if (f->target == target) {
                return f.get();
            }
        }
        return nullptr;
    }

    void Consider(HWND target) {
        if (Find(target) || !IsWanted(target)) {
            return;
        }
        auto f = std::make_unique<Frame>();
        f->target = target;
        f->corner = corners && IsCornerPossible(target);
        f->window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"FurtherisFrame", L"", WS_POPUP,
                                    0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), f.get());
        if (!f->window) {
            return;
        }
        WCHAR name[64] = L"";
        GetClassNameW(target, name, ARRAYSIZE(name));
        if (wcscmp(name, kTestWindowClass) == 0) {
            // For the plan B, in case that frames are late: this is allowed or not.
            COLORREF color = RGB(120, 190, 220);
            HRESULT hr = DwmSetWindowAttribute(target, DWMWA_BORDER_COLOR, &color, sizeof(color));
            Log(Format(L"Border color of another app: 0x%08X", hr));
        }
        m_list.push_back(std::move(f));
        Follow(*m_list.back(), true);
        Restack(*m_list.back());
    }

    void Remove(HWND target) {
        for (size_t i = 0; i < m_list.size(); i++) {
            if (m_list[i]->target == target) {
                if (m_dragTarget == target) {
                    m_dragTarget = nullptr;
                }
                std::unique_ptr<Frame> f = std::move(m_list[i]);
                m_list.erase(m_list.begin() + i);
                SetWindowLongPtrW(f->window, GWLP_USERDATA, 0);
                DestroyWindow(f->window);
                return;
            }
        }
    }

    static void CALLBACK OnEvent(HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG child, DWORD, DWORD) {
        Frames* self = s_instance;
        if (self && event == EVENT_OBJECT_REORDER && window == GetDesktopWindow()) {
            self->RestackAll();  // The order of windows has changed.
            return;
        }
        if (!self || object != OBJID_WINDOW || child != CHILDID_SELF || !window) {
            return;
        }
        if (event == EVENT_OBJECT_CREATE) {
            if (self->onCreated) {
                self->onCreated(window);
            }
            return;
        }
        if ((event == EVENT_OBJECT_SHOW || event == EVENT_OBJECT_UNCLOAKED) && self->onShown) {
            self->onShown(window);
        }
        Frame* f = self->Find(window);
        switch (event) {
            case EVENT_OBJECT_LOCATIONCHANGE:
                if (f && !f->dragging) {
                    self->Follow(*f, false);
                }
                break;
            case EVENT_OBJECT_DESTROY:
            case EVENT_OBJECT_HIDE:
            case EVENT_OBJECT_CLOAKED:
                if (f) {
                    self->Remove(window);
                }
                break;
            case EVENT_OBJECT_SHOW:
            case EVENT_OBJECT_UNCLOAKED:
                if (!f && GetAncestor(window, GA_ROOT) == window) {
                    self->Consider(window);
                }
                break;
            case EVENT_OBJECT_NAMECHANGE:
                if (f) {
                    f->colorAt = 0;
                    self->Follow(*f, true);
                }
                break;
            case EVENT_SYSTEM_FOREGROUND:
                self->Consider(window);
                self->RestackAll();
                break;
            case EVENT_SYSTEM_MINIMIZESTART:
                if (event == EVENT_SYSTEM_MINIMIZESTART && self->onMinimized) {
                    self->onMinimized(window);
                }
                [[fallthrough]];
            case EVENT_SYSTEM_MINIMIZEEND:
                if (f) {
                    self->Follow(*f, true);
                }
                break;
            case EVENT_SYSTEM_MOVESIZESTART:
                if (f && !f->dragging) {
                    self->m_dragMode = 1;
                    self->m_dragFrame = f->window;
                    self->m_dragTarget = window;
                }
                break;
            case EVENT_SYSTEM_MOVESIZEEND:
                self->m_dragTarget = nullptr;
                break;
        }
    }

    void RestackAll() {
        for (auto& f : m_list) {
            bool active = GetForegroundWindow() == f->target;
            if (active != f->active) {
                f->colorAt = std::min(f->colorAt, Seconds() + 0.15);
                Follow(*f, true);
            }
            Restack(*f);
        }
    }

    static bool IsTopmost(HWND window) { return (GetWindowLongW(window, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0; }

    static void Insert(HWND window, HWND after) {
        SetWindowPos(window, after, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING);
    }

    // Above every normal window, but still behind the dock and the menu bar.
    static void InsertOnTop(HWND window) {
        HWND last = HWND_TOPMOST;
        for (HWND w = GetTopWindow(nullptr); w && IsTopmost(w); w = GetWindow(w, GW_HWNDNEXT)) {
            last = w != window ? w : last;
        }
        Insert(window, last);
    }

    // When its window comes to the front, that would cover our frame until
    // Windows tells us. So the frame goes there first, and waits.
    static void Hold(Frame& f) {
        f.heldUntil = Seconds() + 0.4;
        if (!IsTopmost(f.target)) {
            InsertOnTop(f.window);
        }
    }

    // Right above its window, so that others cover both in the same way.
    static void Restack(Frame& f) {
        if (!f.visible || f.dragging || f.down >= 0 || Seconds() < f.heldUntil) {
            return;
        }
        HWND above = GetWindow(f.target, GW_HWNDPREV);
        const bool topmost = IsTopmost(f.target);
        if (above == f.window && IsTopmost(f.window) == topmost) {
            return;
        }
        if (above == f.window) {
            above = GetWindow(f.window, GW_HWNDPREV);
        }
        if (topmost) {
            Insert(f.window, above ? above : HWND_TOPMOST);
        } else if (above && !IsTopmost(above)) {
            Insert(f.window, above);
        } else {
            // Behind a topmost window, it would become topmost too.
            Insert(f.window, IsTopmost(f.window) ? HWND_NOTOPMOST : HWND_TOP);
            if (GetWindow(f.target, GW_HWNDPREV) != f.window) {
                // Windows may refuse to put it before the app in front.
                InsertOnTop(f.window);
                Insert(f.window, HWND_NOTOPMOST);
            }
        }
    }

    void Follow(Frame& f, bool repaint) {
        RECT r;
        bool visible = !IsIconic(f.target) && IsWindowVisible(f.target) && !GetPropW(f.target, L"FurtherisDialogHidden") && PlaceOf(f, r);
        if (!visible) {
            if (f.visible) {
                f.visible = false;
                ShowWindow(f.window, SW_HIDE);
            }
            return;
        }
        bool zoomed = IsZoomed(f.target);
        repaint |= r.right - r.left != f.rect.right - f.rect.left || r.bottom - r.top != f.rect.bottom - f.rect.top ||
                   zoomed != f.zoomed || !f.visible;
        bool moved = r.left != f.rect.left || r.top != f.rect.top;
        f.rect = r;
        f.zoomed = zoomed;
        if (f.corner && Seconds() > f.colorAt) {
            // The color of its bar, which another tab or theme can change.
            f.colorAt = Seconds() + (GetForegroundWindow() == f.target ? 0.4 : 2);
            const HWND at = WindowFromPoint({r.left - 4, r.top + (r.bottom - r.top) / 2});
            const COLORREF color = GetAncestor(at, GA_ROOT) == f.target ? ColorNextTo(r) : CLR_INVALID;
            if (color != CLR_INVALID && color != f.color) {
                f.color = color;
                repaint = true;
            }
        }
        if (f.corner && f.color == CLR_INVALID) {
            f.color = IsDark() ? RGB(32, 33, 36) : RGB(222, 225, 230);
        }
        if (repaint) {
            Paint(f);
        } else if (moved) {
            Move(f);
        }
        if (!f.visible) {
            f.visible = true;
            ShowWindow(f.window, SW_SHOWNOACTIVATE);
            Restack(f);
            Paint(f);  // Again, in case what was painted while hidden is lost.
        }
    }

    static void Move(const Frame& f) {
        SetWindowPos(f.window, nullptr, f.rect.left, f.rect.top, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING | SWP_NOREDRAW);
    }

    // On the right, closing stays in the corner.
    static D2D1_ROUNDED_RECT Button(int i, float height, float s, float right = 0) {
        const float size = buttons::kSize * s, step = buttons::kStep * s;
        float x = right ? right - 13 * s - size - (i == kClose ? 0 : i == kMaximize ? 1 : 2) * step : 13 * s + i * step, y = (height - size) / 2;
        return {{x, y, x + size, y + size}, size / 2, size / 2};
    }

    int ButtonAt(const Frame& f, int x, int y) const {
        const float s = GetDpiForWindow(f.window) / 96.0f;
        for (int i = 0; i < kButtons; i++) {
            D2D_RECT_F r = Button(i, (float)(f.rect.bottom - f.rect.top), s, f.corner ? (float)(f.rect.right - f.rect.left) : 0).rect;
            if (x >= r.left - 4 * s && x < r.right + 5 * s && y >= r.top - 6 * s && y < r.bottom + 6 * s) {
                return i;
            }
        }
        return -1;
    }

    void Paint(Frame& f) {
        const int w = f.rect.right - f.rect.left, h = f.rect.bottom - f.rect.top;
        WCHAR title[256] = L"";
        // Doesn't wait for the app, unlike WM_GETTEXT.
        InternalGetWindowText(f.target, title, ARRAYSIZE(title));
        f.title = title;
        f.active = GetForegroundWindow() == f.target;

        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        void* bits = nullptr;
        HDC screen = GetDC(nullptr);
        HDC dc = CreateCompatibleDC(screen);
        HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        HGDIOBJ old = SelectObject(dc, bitmap);
        D2D1_RENDER_TARGET_PROPERTIES props{};
        props.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
        props.dpiX = props.dpiY = 96;
        ComPtr<ID2D1DCRenderTarget> target;
        const RECT whole{0, 0, w, h};
        if (bitmap && m_d2d && SUCCEEDED(m_d2d->CreateDCRenderTarget(&props, &target)) &&
            SUCCEEDED(target->BindDC(dc, &whole))) {
            PaintBar(target.Get(), f, (float)w, (float)h, GetDpiForWindow(f.target) / 96.0f);
            POINT at{f.rect.left, f.rect.top}, from{0, 0};
            SIZE size{w, h};
            BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            UpdateLayeredWindow(f.window, screen, &at, &size, dc, &from, 0, &blend, ULW_ALPHA);
        }
        target = nullptr;
        SelectObject(dc, old);
        DeleteObject(bitmap);
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
    }

    void PaintBar(ID2D1RenderTarget* t, const Frame& f, float w, float h, float s) {
        const bool dark = IsDark();
        ComPtr<ID2D1SolidColorBrush> brush;
        D2D1_COLOR_F color{0, 0, 0, 1};
        t->CreateSolidColorBrush(&color, nullptr, &brush);
        auto set = [&](float r, float g, float b, float a) {
            D2D1_COLOR_F c{r, g, b, a};
            brush->SetColor(&c);
            return brush.Get();
        };

        t->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        t->BeginDraw();
        D2D1_COLOR_F clear{0, 0, 0, 0};
        t->Clear(&clear);

        if (f.corner) {
            // As if it was a part of the app's own bar.
            const float round = f.zoomed ? 0 : 8 * s;
            const float red = GetRValue(f.color) / 255.0f, green = GetGValue(f.color) / 255.0f, blue = GetBValue(f.color) / 255.0f;
            D2D1_ROUNDED_RECT bar{{-20 * s, 0, w, h + 20 * s}, round, round};
            t->FillRoundedRectangle(&bar, set(red, green, blue, 1));
            const bool darkBar = red * 0.3f + green * 0.59f + blue * 0.11f < 0.5f;
            for (int i = 0; i < kButtons; i++) {
                const D2D1_ROUNDED_RECT r = Button(i, h, s, w);
                buttons::Paint(t, i, (r.rect.left + r.rect.right) / 2, (r.rect.top + r.rect.bottom) / 2, s, f.active || f.hot >= 0, f.hot >= 0, f.down == i && f.hot == i, darkBar);
            }
            t->EndDraw();
            return;
        }

        // Rounded like Windows does it, and straight at the bottom.
        const float radius = f.zoomed ? 0 : 8 * s;
        D2D1_ROUNDED_RECT bar{{0, 0, w, h + 20 * s}, radius, radius};
        const float top = dark ? 0.24f : 0.985f, bottom = dark ? 0.165f : 0.925f;
        const float fade = f.active ? 0 : (dark ? -0.03f : 0.01f);
        D2D1_GRADIENT_STOP stops[] = {{0, {top + fade, top + fade, top + fade + 0.012f, 1}},
                                      {1, {bottom + fade, bottom + fade, bottom + fade + 0.012f, 1}}};
        ComPtr<ID2D1GradientStopCollection> collection;
        ComPtr<ID2D1LinearGradientBrush> gradient;
        t->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &collection);
        D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES line{{0, 0}, {0, h}};
        t->CreateLinearGradientBrush(&line, nullptr, collection.Get(), &gradient);
        t->FillRoundedRectangle(&bar, gradient.Get());
        // Light on the upper edge.
        D2D1_ROUNDED_RECT rim{{0.5f, 0.5f, w - 0.5f, h + 20 * s}, radius, radius};
        t->DrawRoundedRectangle(&rim, set(1, 1, 1, dark ? 0.20f : 0.85f), std::max(1.0f, s));
        D2D_RECT_F hairline{0, h - std::max(1.0f, std::floor(s)), w, h};
        t->FillRectangle(&hairline, set(0, 0, 0, dark ? 0.35f : 0.08f));

        for (int i = 0; i < kButtons; i++) {
            const D2D1_ROUNDED_RECT r = Button(i, h, s);
            buttons::Paint(t, i, (r.rect.left + r.rect.right) / 2, (r.rect.top + r.rect.bottom) / 2, s, f.active || f.hot >= 0, f.hot >= 0,
                           f.down == i && f.hot == i, dark);
        }

        ComPtr<IDWriteTextFormat> format;
        const float side = 90 * s;
        if (m_dwrite && w > 2 * side + 30 * s &&
            SUCCEEDED(m_dwrite->CreateTextFormat(L"Segoe UI Variable Text", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                                 DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.5f * s, L"en-us",
                                                 &format))) {
            DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            ComPtr<IDWriteInlineObject> dots;
            m_dwrite->CreateEllipsisTrimmingSign(format.Get(), &dots);
            format->SetTrimming(&trimming, dots.Get());
            format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            const float c = dark ? 1.0f : 0.0f;
            D2D_RECT_F r{side, 0, w - side, h};
            t->DrawText(f.title.c_str(), (UINT32)f.title.size(), format.Get(), &r,
                        set(c, c, c, f.active ? 0.88f : 0.45f), D2D1_DRAW_TEXT_OPTIONS_CLIP,
                        DWRITE_MEASURING_MODE_NATURAL);
        }
        t->EndDraw();
    }

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
        }
        auto* f = (Frame*)GetWindowLongPtrW(window, GWLP_USERDATA);
        if (f && s_instance) {
            return s_instance->OnFrameMessage(*f, window, message, wParam, lParam);
        }
        if (s_instance && window == s_instance->m_control) {
            switch (message) {
                case WM_CLOSE:
                    PostQuitMessage(0);
                    return 0;
                case WM_APP:
                    s_instance->FindAll();
                    return 0;
                case WM_APP + 1:
                    for (auto& frame : s_instance->m_list) {
                        s_instance->Follow(*frame, true);
                    }
                    return 0;
                case WM_TIMER:
                    // For what events don't tell about.
                    s_instance->RestackAll();
                    for (auto& frame : s_instance->m_list) {
                        if (!frame->dragging) {
                            s_instance->Follow(*frame, false);
                        }
                    }
                    return 0;
            }
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    LRESULT OnFrameMessage(Frame& f, HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        const int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);
        switch (message) {
            case WM_MOUSEACTIVATE:
                return MA_NOACTIVATE;
            case WM_SETCURSOR: {
                POINT at;
                GetCursorPos(&at);
                ScreenToClient(window, &at);
                const int edge = f.corner ? 0 : EdgeAt(f, at.x, at.y);
                SetCursor(LoadCursorW(nullptr, edge == WMSZ_TOPLEFT    ? IDC_SIZENWSE
                                               : edge == WMSZ_TOPRIGHT ? IDC_SIZENESW
                                               : edge                  ? IDC_SIZENS
                                                                       : IDC_ARROW));
                return TRUE;
            }
            case WM_LBUTTONDOWN:
                if (!IsWindowEnabled(f.target)) {
                    // It has a question open, which comes first.
                    SetForegroundWindow(GetLastActivePopup(f.target));
                    return 0;
                }
                Hold(f);
                if (GetForegroundWindow() != f.target) {
                    SetForegroundWindow(f.target);
                }
                if (const int edge = f.corner ? 0 : EdgeAt(f, x, y)) {
                    // Our frame covers the edge that windows are resized by.
                    ReleaseCapture();
                    PostMessageW(f.target, WM_SYSCOMMAND, SC_SIZE | edge, 0);
                    return 0;
                }
                f.down = ButtonAt(f, x, y);
                if (f.down >= 0) {
                    SetCapture(window);
                    Paint(f);
                } else if (windowsDrag || f.corner) {
                    // As if the real title bar was pressed.
                    ReleaseCapture();
                    PostMessageW(f.target, WM_SYSCOMMAND, SC_MOVE | HTCAPTION, 0);
                } else {
                    SetCapture(window);
                    f.dragging = true;
                    f.moved = false;
                    f.snap = {};
                    GetCursorPos(&f.dragCursor);
                    f.lastCursor = f.dragCursor;
                    GetWindowRect(f.target, &f.dragRect);
                }
                return 0;
            case WM_MOUSEMOVE:
                if (!f.dragging) {
                    int hot = ButtonAt(f, x, y);
                    if (hot != f.hot) {
                        f.hot = hot;
                        Paint(f);
                        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
                        TrackMouseEvent(&track);
                    }
                }
                return 0;
            case WM_MOUSELEAVE:
                if (f.hot >= 0) {
                    f.hot = -1;
                    Paint(f);
                }
                return 0;
            case WM_LBUTTONUP: {
                int pressed = f.down;
                bool same = pressed >= 0 && ButtonAt(f, x, y) == pressed;
                if (f.dragging) {
                    EndDrag(f);
                }
                ReleaseCapture();
                if (same) {
                    Press(f, pressed);
                }
                return 0;
            }
            case WM_LBUTTONDBLCLK:
                if (ButtonAt(f, x, y) < 0 && !EdgeAt(f, x, y) && IsWindowEnabled(f.target)) {
                    Press(f, kMaximize);
                }
                return 0;
            case WM_RBUTTONUP: {
                POINT at;
                GetCursorPos(&at);
                SetForegroundWindow(f.target);
                // The app's own window menu.
                PostMessageW(f.target, 0x0313, 0, MAKELPARAM(at.x, at.y));
                return 0;
            }
            case WM_CAPTURECHANGED:
                // Not the end of dragging: that's when the button is up.
                f.down = -1;
                Follow(f, true);
                return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    // Which edge of the window is at a point of the frame, as WMSZ_*, or 0.
    static int EdgeAt(const Frame& f, int x, int y) {
        if (f.zoomed || !(GetWindowLongW(f.target, GWL_STYLE) & WS_THICKFRAME)) {
            return 0;
        }
        const float s = GetDpiForWindow(f.window) / 96.0f;
        const int w = f.rect.right - f.rect.left, corner = (int)(12 * s);
        if (y >= (int)(4 * s)) {
            return 0;
        }
        return x < corner ? WMSZ_TOPLEFT : x >= w - corner ? WMSZ_TOPRIGHT : WMSZ_TOP;
    }

    static void Press(const Frame& f, int button) {
        const LONG style = GetWindowLongW(f.target, GWL_STYLE);
        if (button == kClose) {
            PostMessageW(f.target, WM_SYSCOMMAND, SC_CLOSE, 0);
        } else if (button == kMinimize && (style & WS_MINIMIZEBOX)) {
            PostMessageW(f.target, WM_SYSCOMMAND, SC_MINIMIZE, 0);
        } else if (button == kMaximize && (style & WS_MAXIMIZEBOX)) {
            PostMessageW(f.target, WM_SYSCOMMAND, IsZoomed(f.target) ? SC_RESTORE : SC_MAXIMIZE, 0);
        }
    }

    static bool ButtonIsDown() { return GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) < 0; }

    void EndDrag(Frame& f) {
        if (!f.dragging) {
            return;
        }
        Drag(f);
        const SnapZone snap = f.moved ? f.snap : SnapZone{};
        f.dragging = false;
        f.heldUntil = 0;
        m_dragTarget = nullptr;
        m_hint.Hide();
        ReleaseCapture();
        if (snap.kind == SnapZone::Maximize && (GetWindowLongW(f.target, GWL_STYLE) & WS_MAXIMIZEBOX)) {
            windows::Command(f.target, SC_MAXIMIZE);
        } else if (snap.kind == SnapZone::Part) {
            windows::Place(f.target, snap.left, snap.top, snap.right, snap.bottom);
        }
        Restack(f);
        Follow(f, true);
    }

    // Moves both windows at the same time.
    void Drag(Frame& f) {
        POINT cursor;
        GetCursorPos(&cursor);
        if (cursor.x == f.lastCursor.x && cursor.y == f.lastCursor.y) {
            return;
        }
        f.lastCursor = cursor;
        int dx = cursor.x - f.dragCursor.x, dy = cursor.y - f.dragCursor.y;
        if (!f.moved) {
            if (std::abs(dx) < GetSystemMetrics(SM_CXDRAG) && std::abs(dy) < GetSystemMetrics(SM_CYDRAG)) {
                return;
            }
            f.moved = true;
            if (IsZoomed(f.target)) {
                // Comes off the edge of the screen, with the cursor on the bar.
                float part = (float)(f.dragCursor.x - f.dragRect.left) / std::max(1L, f.dragRect.right - f.dragRect.left);
                int grip = f.dragCursor.y - f.dragRect.top;
                ShowWindow(f.target, SW_RESTORE);
                RECT r;
                GetWindowRect(f.target, &r);
                int width = r.right - r.left, height = r.bottom - r.top;
                f.dragRect.left = f.dragCursor.x - (int)(part * width);
                f.dragRect.top = f.dragCursor.y - grip;
                f.dragRect.right = f.dragRect.left + width;
                f.dragRect.bottom = f.dragRect.top + height;
                Follow(f, true);
            }
            m_dragMode = 0;
            m_dragFrame = f.window;
            m_dragTarget = f.target;
        }
        RECT now, bounds;
        if (!GetWindowRect(f.target, &now) || !GetBounds(f.target, bounds)) {
            return;
        }
        // The real window is bigger than what can be seen of it.
        const int insetX = bounds.left - now.left, insetY = bounds.top - now.top;
        const int left = f.dragRect.left + dx;
        int top = f.dragRect.top + dy;
        if (MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST) == home) {
            // Not under the menu bar, where it couldn't be caught again.
            top = std::max(top, this->top - insetY);
        }
        SetWindowPos(f.target, nullptr, left, top, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS);
        OffsetRect(&f.rect, left + insetX - f.rect.left, top + insetY - f.rect.top);
        Move(f);

        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if ((GetWindowLongW(f.target, GWL_STYLE) & WS_THICKFRAME) &&
            GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST), &mi)) {
            f.snap = SnapAt(cursor, mi.rcMonitor, 2, (mi.rcMonitor.bottom - mi.rcMonitor.top) / 7);
            m_hint.Show(f.snap, mi.rcWork, f.target);
        }
    }

    std::thread m_thread;
    std::atomic<HWND> m_control = nullptr;
    std::atomic<HWND> m_dragTarget = nullptr, m_dragFrame = nullptr;
    std::atomic<int> m_dragMode = 0;
    POINT m_sampled{};
    std::vector<std::unique_ptr<Frame>> m_list;
    ComPtr<ID2D1Factory> m_d2d;
    ComPtr<IDWriteFactory> m_dwrite;
    SnapHint m_hint;
    std::mutex m_mutex;
    std::vector<std::wstring> m_excluded;
    bool m_excludedLoaded = false;
    inline static Frames* s_instance = nullptr;
};
