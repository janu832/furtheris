// The icons that apps put in the corner of the taskbar. Apps send them to the window
// of the taskbar, whichever is found first, so there's one of ours before it: it
// remembers them and passes everything on. A click goes to the app itself.
#pragma once
#include <map>
#include <thread>

#include "../core/join.h"
#include "panel.h"
#include "taskbar.h"

namespace tray {

struct Picture {
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;
};
struct Icon {
    HWND window = nullptr;
    UINT id = 0, message = 0, version = 0;
    GUID guid{};
    bool hidden = false;
    std::wstring tip, path;
    std::shared_ptr<Picture> picture;
};

// What to draw of an icon in the one color of the menu bar. Of a picture that fills its
// tile it's the tile with what's on it cut out, of others all of it.
inline std::vector<BYTE> InOneColor(const Picture& p) {
    const int n = p.width * p.height;
    std::vector<BYTE> all(n);
    auto part = [&](int i, int shift) { return (int)(p.pixels[i] >> shift & 255); };
    int left = p.width, top = p.height, right = -1, bottom = -1, solid = 0;
    std::map<int, int> colors;
    for (int i = 0; i < n; i++) {
        const int alpha = part(i, 24);
        all[i] = (BYTE)alpha;
        if (alpha > 24) {
            left = std::min(left, i % p.width), right = std::max(right, i % p.width);
            top = std::min(top, i / p.width), bottom = std::max(bottom, i / p.width);
        }
        if (alpha > 230) {
            solid++;
            colors[part(i, 16) >> 5 << 6 | part(i, 8) >> 5 << 3 | part(i, 0) >> 5]++;
        }
    }
    if (right < left || solid * 10 < (right - left + 1) * (bottom - top + 1) * 6) {
        return all;
    }
    const auto most = std::max_element(colors.begin(), colors.end(), [](auto& a, auto& b) { return a.second < b.second; });
    const int r = (most->first >> 6) * 32 + 16, g = (most->first >> 3 & 7) * 32 + 16, b = (most->first & 7) * 32 + 16;
    std::vector<int> apart(n);
    int farthest = 0, differ = 0;
    for (int i = 0; i < n; i++) {
        // The soft edge of the tile isn't a part of what's on it.
        if (all[i] > 230) {
            apart[i] = std::max({std::abs(part(i, 16) - r), std::abs(part(i, 8) - g), std::abs(part(i, 0) - b)});
            farthest = std::max(farthest, apart[i]);
            differ += apart[i] > 70;
        }
    }
    if (farthest < 90 || differ * 100 < solid * 4 || differ * 100 > solid * 75) {
        return all;
    }
    for (int i = 0; i < n; i++) {
        all[i] = (BYTE)(all[i] * (255 - std::clamp((apart[i] - 34) * 255 / std::max(1, farthest * 8 / 10 - 34), 0, 255)) / 255);
    }
    return all;
}

// Those that are also shown in the menu bar. Remembered by the program, as windows and
// numbers are others after the next start, and its folder after the next update.
class Pins {
   public:
    void Load() {
        m_keys.clear();
        std::wstring line;
        for (WCHAR c : Wide(ReadFileText(Path())) + L"\n") {
            if (c != L'\n') {
                line += c == L'\r' ? L"" : std::wstring(1, c);
            } else if (!line.empty()) {
                m_keys.push_back(std::exchange(line, L""));
            }
        }
    }
    bool Has(const std::wstring& key) const { return std::find(m_keys.begin(), m_keys.end(), key) != m_keys.end(); }
    void Toggle(const std::wstring& key) {
        if (!std::erase(m_keys, key)) {
            m_keys.push_back(key);
        }
        std::string text;
        for (const std::wstring& one : m_keys) {
            text += Utf8(one + L"\n");
        }
        WriteFileText(Path(), text, false);
    }
    // For each of `icons`.
    static std::vector<std::wstring> Keys(const std::vector<Icon>& icons) {
        std::vector<std::wstring> keys;
        std::map<std::wstring, int> seen;
        for (const Icon& icon : icons) {
            const std::wstring name = Lower(icon.path.empty() ? icon.tip : FileName(icon.path));
            WCHAR guid[64] = L"";
            if (!IsEqualGUID(icon.guid, GUID{})) {
                StringFromGUID2(icon.guid, guid, ARRAYSIZE(guid));
            }
            keys.push_back(name + L"|" + (guid[0] ? guid : std::to_wstring(++seen[name])));
        }
        return keys;
    }
    // Those that are there now, in the order in which they were pinned.
    std::vector<Icon> Of(const std::vector<Icon>& icons) const {
        const std::vector<std::wstring> keys = Keys(icons);
        std::vector<Icon> all;
        for (const std::wstring& key : m_keys) {
            if (const auto at = std::find(keys.begin(), keys.end(), key); at != keys.end()) {
                all.push_back(icons[at - keys.begin()]);
            }
        }
        return all;
    }

   private:
    static std::wstring Path() { return DataFolder() + L"\\bar.txt"; }
    std::vector<std::wstring> m_keys;
};

// How Windows packs it for the way, the same for all kinds of apps.
#pragma pack(push, 1)
struct Packed {
    DWORD signature, message;
    DWORD size, window;
    UINT id, flags, callback;
    DWORD icon;
    WCHAR tip[128];
    DWORD state, stateMask;
    WCHAR info[256];
    UINT version;
    WCHAR infoTitle[64];
    DWORD infoFlags;
    GUID guid;
    DWORD balloonIcon;
};
#pragma pack(pop)

inline std::shared_ptr<Picture> PictureOf(HICON icon) {
    ICONINFO parts{};
    auto picture = std::make_shared<Picture>();
    if (!icon || !GetIconInfo(icon, &parts)) {
        return nullptr;
    }
    BITMAP bm{};
    HBITMAP main = parts.hbmColor ? parts.hbmColor : parts.hbmMask;
    GetObjectW(main, sizeof(bm), &bm);
    const int w = bm.bmWidth, h = parts.hbmColor ? bm.bmHeight : bm.bmHeight / 2;
    if (w > 0 && h > 0 && w <= 256 && h <= 256) {
        // Drawn on black and on white, which tells how much of it is there.
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
        uint32_t *black = nullptr, *white = nullptr;
        HBITMAP a = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void**)&black, nullptr, 0), b = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void**)&white, nullptr, 0);
        if (a && b) {
            std::fill(black, black + w * h, 0u);
            std::fill(white, white + w * h, 0x00FFFFFFu);
            HGDIOBJ old = SelectObject(dc, a);
            DrawIconEx(dc, 0, 0, icon, w, h, 0, nullptr, DI_NORMAL);
            SelectObject(dc, b);
            DrawIconEx(dc, 0, 0, icon, w, h, 0, nullptr, DI_NORMAL);
            SelectObject(dc, old);
            GdiFlush();
            picture->width = w, picture->height = h;
            picture->pixels.resize((size_t)w * h);
            for (int i = 0; i < w * h; i++) {
                const int apart = std::clamp((int)(white[i] >> 8 & 255) - (int)(black[i] >> 8 & 255), 0, 255);
                const uint32_t alpha = 255 - apart;
                auto part = [&](int shift) { return std::min(black[i] >> shift & 255, alpha) << shift; };
                picture->pixels[i] = alpha << 24 | part(16) | part(8) | part(0);
            }
        }
        DeleteObject(a);
        DeleteObject(b);
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
    }
    DeleteObject(parts.hbmColor);
    DeleteObject(parts.hbmMask);
    return picture->width ? picture : nullptr;
}

class Host {
   public:
    std::atomic<ULONGLONG> asked = 0;  // When apps were asked to tell about their icons again.

    ~Host() { Stop(); }
    void Start() {
        if (m_thread.joinable()) {
            return;
        }
        m_thread = std::thread([this] { Run(); });
    }
    void Stop() {
        if (m_thread.joinable()) {
            if (HWND window = m_window) {
                PostMessageW(window, WM_CLOSE, 0, 0);
            }
            JoinThread(m_thread);
        }
        std::lock_guard lock(m_mutex);
        m_icons.clear();
    }
    bool IsOn() const { return m_window != nullptr; }
    void Pretend() {
        std::lock_guard lock(m_mutex);
        for (PCWSTR name : {L"Chat", L"Cloud", L"Sound"}) {
            Icon icon;
            icon.tip = name, icon.id = (UINT)m_icons.size() + 1;
            // A white shape on a round tile, a shape alone, and one with holes.
            auto p = std::make_shared<Picture>();
            p->width = p->height = 32;
            for (int i = 0; i < 32 * 32; i++) {
                const float x = i % 32 - 15.5f, y = i / 32 - 15.5f, away = std::hypot(x, y);
                const bool eyes = std::hypot(std::fabs(x) - 5, y) < 3.4f || (std::fabs(y - 8) < 1.4f && std::fabs(x) < 6);
                const bool cloud = std::hypot(x + 6, y - 3) < 7 || std::hypot(x - 4, y) < 9 || (std::fabs(x) < 9 && y > 3 && y < 10);
                p->pixels.push_back(icon.id == 1 ? (away > 15 ? 0 : eyes ? 0xFFFFFFFF : 0xFF5865F2) : icon.id == 2 ? (cloud ? 0xFF2F8FE8 : 0) : away < 14 && (away > 10 || away < 4) ? 0xFFE8A02F : 0);
            }
            icon.picture = std::move(p);
            m_icons.push_back(icon);
        }
        m_serial++;
    }
    unsigned Serial() const { return m_serial; }
    std::vector<Icon> Get() {
        std::lock_guard lock(m_mutex);
        std::erase_if(m_icons, [](const Icon& icon) { return icon.window && !IsWindow(icon.window); });
        std::vector<Icon> all;
        for (const Icon& icon : m_icons) {
            if (!icon.hidden && icon.picture) {
                all.push_back(icon);
            }
        }
        return all;
    }

    // Tells the app what the mouse did on its icon.
    static void Click(const Icon& icon, bool right, POINT at) {
        DWORD pid = 0;
        GetWindowThreadProcessId(icon.window, &pid);
        AllowSetForegroundWindow(pid);  // Or its menu wouldn't close by a click next to it.
        auto tell = [&](UINT message) {
            const bool newer = icon.version >= NOTIFYICON_VERSION_4;
            PostMessageW(icon.window, icon.message, newer ? MAKEWPARAM(at.x, at.y) : icon.id, newer ? MAKELPARAM(message, icon.id) : (LPARAM)message);
        };
        tell(right ? WM_RBUTTONDOWN : WM_LBUTTONDOWN);
        tell(right ? WM_RBUTTONUP : WM_LBUTTONUP);
        if (icon.version >= NOTIFYICON_VERSION) {
            tell(right ? WM_CONTEXTMENU : NIN_SELECT);
        }
    }

    // What an app sent. Public for the test.
    void Take(const Packed& p, size_t size) {
        if (size < offsetof(Packed, tip) || p.signature != 0x34753423) {
            return;
        }
        const HWND window = (HWND)(ULONG_PTR)p.window;
        const bool guided = size >= sizeof(Packed) - 4 && (p.flags & NIF_GUID);
        std::lock_guard lock(m_mutex);
        auto at = std::find_if(m_icons.begin(), m_icons.end(), [&](const Icon& one) { return guided ? IsEqualGUID(one.guid, p.guid) : one.window == window && one.id == p.id; });
        if (p.message == NIM_DELETE) {
            if (at != m_icons.end()) {
                m_icons.erase(at);
                m_serial++;
            }
            return;
        }
        if (p.message == NIM_SETVERSION) {
            if (at != m_icons.end()) {
                at->version = p.version;
            }
            return;
        }
        if (p.message != NIM_ADD && p.message != NIM_MODIFY) {
            return;
        }
        if (at == m_icons.end()) {
            if (p.message == NIM_MODIFY && !(p.flags & NIF_ICON)) {
                return;
            }
            Icon icon;
            icon.window = window, icon.id = p.id;
            icon.path = PathOf(window);
            m_icons.push_back(std::move(icon));
            at = m_icons.end() - 1;
        }
        at->window = window, at->id = p.id;
        if (guided) {
            at->guid = p.guid;
        }
        if (p.flags & NIF_MESSAGE) {
            at->message = p.callback;
        }
        if (p.flags & NIF_TIP) {
            at->tip = std::wstring(p.tip, wcsnlen(p.tip, 128));
        }
        if ((p.flags & NIF_STATE) && (p.stateMask & NIS_HIDDEN)) {
            at->hidden = p.state & NIS_HIDDEN;
        }
        if (p.flags & NIF_ICON) {
            at->picture = PictureOf((HICON)(ULONG_PTR)p.icon);
        }
        // Volume, network and battery of Windows itself: they're in our menu bar.
        if (guided && (p.guid.Data1 & 0xFFFFFFF0) == 0x7820AE70) {
            at->hidden = true;
        }
        m_serial++;
    }

   private:
    static std::wstring PathOf(HWND window) {
        DWORD pid = 0, size = 1024;
        GetWindowThreadProcessId(window, &pid);
        WCHAR path[1024] = L"";
        if (HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
            QueryFullProcessImageNameW(process, 0, path, &size);
            CloseHandle(process);
        }
        return path;
    }

    void Run() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
        s_instance = this;
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"Shell_TrayWnd";
        RegisterClassExW(&wc);
        const HWND real = taskbar::Main();
        RECT r{};
        GetWindowRect(real, &r);
        HWND window = real ? CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"", WS_POPUP, r.left, r.top, r.right - r.left, r.bottom - r.top, nullptr, nullptr, wc.hInstance, nullptr) : nullptr;
        if (!window) {
            return;
        }
        SetPropW(window, taskbar::kOurs, (HANDLE)1);
        ChangeWindowMessageFilterEx(window, WM_COPYDATA, MSGFLT_ALLOW, nullptr);
        m_window = window;
        Keep();
        SetTimer(window, 1, 1000, nullptr);
        // Those that are there already tell about themselves once more.
        asked = GetTickCount64();
        SendNotifyMessageW(HWND_BROADCAST, RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
        // When Explorer restarts, it mustn't find this one: the new Explorer would
        // then give no space at the edges of the screen to anyone.
        DWORD pid = 0;
        GetWindowThreadProcessId(real, &pid);
        const HANDLE explorer = OpenProcess(SYNCHRONIZE, FALSE, pid);
        for (bool quit = false, gone = false; !quit;) {
            if (MsgWaitForMultipleObjects(explorer && !gone, &explorer, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 && explorer && !gone) {
                gone = true;
                DestroyWindow(window);
            }
            MSG msg;
            while (!quit && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                quit = msg.message == WM_QUIT;
                DispatchMessageW(&msg);
            }
        }
        if (explorer) {
            CloseHandle(explorer);
        }
        m_window = nullptr;
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        s_instance = nullptr;
    }
    // Before the one of Windows, or it wouldn't be found.
    void Keep() {
        const HWND real = taskbar::Main();
        if (FindWindowW(L"Shell_TrayWnd", nullptr) != m_window) {
            SetWindowPos(m_window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
        }
        // Apps that show progress on the taskbar look for this on it.
        if (HANDLE band = real ? GetPropW(real, L"TaskbandHWND") : nullptr; band != GetPropW(m_window, L"TaskbandHWND")) {
            band ? (void)SetPropW(m_window, L"TaskbandHWND", band) : (void)RemovePropW(m_window, L"TaskbandHWND");
        }
    }
    static LRESULT Pass(UINT message, WPARAM wParam, LPARAM lParam) {
        DWORD_PTR result = 0;
        const HWND real = taskbar::Main();
        return real && SendMessageTimeoutW(real, message, wParam, lParam, SMTO_ABORTIFHUNG, 3500, &result) ? (LRESULT)result : 0;
    }
    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        Host* self = s_instance;
        switch (message) {
            case WM_COPYDATA: {
                const auto* data = (const COPYDATASTRUCT*)lParam;
                if (self && data && data->dwData == 1 && data->lpData) {
                    Packed packed{};
                    memcpy(&packed, data->lpData, std::min<size_t>(data->cbData, sizeof(packed)));
                    self->Take(packed, data->cbData);
                }
                return Pass(message, wParam, lParam);
            }
            case WM_TIMER:
                if (self) {
                    self->Keep();
                }
                return 0;
            case WM_DISPLAYCHANGE:
                // Also here, Explorer would mix up this window with its own. It's made anew later.
                RemovePropW(window, L"TaskbandHWND");
                DestroyWindow(window);
                return 0;
            case WM_CLOSE:
                if (wParam == 0 && lParam == 0) {
                    RemovePropW(window, L"TaskbandHWND");
                    DestroyWindow(window);
                }
                return 0;
            case WM_DESTROY:
                PostQuitMessage(0);
                return 0;
            case WM_COMMAND:
            case WM_SYSCOMMAND:
                return Pass(message, wParam, lParam);
        }
        static const UINT created = RegisterWindowMessageW(L"TaskbarCreated");
        if (message >= WM_USER && message != created) {
            return Pass(message, wParam, lParam);
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    std::thread m_thread;
    std::atomic<HWND> m_window = nullptr;
    std::atomic<unsigned> m_serial = 0;
    std::mutex m_mutex;
    std::vector<Icon> m_icons;
    inline static Host* s_instance = nullptr;
};

}  // namespace tray

// The icons in a list, with their names. Under the arrows in the menu bar.
class TrayPanel : public Panel {
   public:
    tray::Host* host = nullptr;
    tray::Pins* pins = nullptr;
    std::function<void()> showTaskbar, onPins;

    void Open(float x, float y, const RECT& screen, float scale, HWND back) {
        m_icons = host->Get();
        m_keys = tray::Pins::Keys(m_icons);
        m_serial = host->Serial();
        m_hot = m_down = kNone;
        const float w = kWidth * scale;
        m_scale = scale;
        Show(std::clamp(x - w / 2, screen.left + 10 * scale, screen.right - w - 10 * scale), y, w, High(), (kRow * kMost + 70) * scale, scale, back);
    }

   protected:
    void Tick() override {
        if (IsOpen() && host->Serial() != m_serial) {
            m_serial = host->Serial();
            m_icons = host->Get();
            m_keys = tray::Pins::Keys(m_icons);
            Grow(High());
            Repaint();
        }
    }
    void Hidden() override {
        m_icons.clear();
        m_keys.clear();
    }
    void Paint(Pen& pen, Color ink, bool) override {
        const D2D_RECT_F in = Inside();
        const float s = m_scale;
        auto tone = [&](float a) { return Color{ink.r, ink.g, ink.b, a}; };
        for (int i = 0; i < Count(); i++) {
            const D2D_RECT_F r = Row(i);
            const float y = (r.top + r.bottom) / 2;
            if (i == m_hot) {
                pen.Fill(r, 9 * s, tone(i == m_down ? 0.17f : 0.10f));
            }
            const tray::Picture& p = *m_icons[i].picture;
            const float half = 9 * s;
            ComPtr<ID2D1Bitmap> bitmap;
            D2D1_BITMAP_PROPERTIES props{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
            if (SUCCEEDED(pen.t->CreateBitmap({(UINT)p.width, (UINT)p.height}, p.pixels.data(), p.width * 4, &props, &bitmap))) {
                const D2D_RECT_F to{std::round(r.left + 10 * s), std::round(y - half), std::round(r.left + 10 * s) + 2 * half, std::round(y - half) + 2 * half};
                pen.t->DrawBitmap(bitmap.Get(), &to, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
            }
            const bool pinned = pins->Has(m_keys[i]);
            if (pinned || i == m_hot) {
                const D2D_RECT_F to = PinOf(i);
                const bool hot = i == m_hot && m_onPin;
                if (hot) {
                    pen.Fill(to, 7 * s, tone(0.14f));
                }
                glyphs::Pin(pen, (to.left + to.right) / 2, (to.top + to.bottom) / 2, 15 * s, tone(pinned || hot ? 0.95f : 0.45f), pinned);
            }
            pen.Text(NameOf(m_icons[i]), {r.left + 38 * s, r.top, r.right - 38 * s, r.bottom - s}, 13 * s, tone(0.93f));
        }
        if (!Count()) {
            pen.Text(T(L"Żaden program nic tu nie ma"), {in.left + 18 * s, in.top + 8 * s, in.right - 12 * s, in.top + 42 * s}, 13 * s, tone(0.55f));
        }
        const D2D_RECT_F last = Row(kTaskbar);
        pen.Line(in.left + 16 * s, last.top - 5 * s, in.right - 16 * s, last.top - 5 * s, tone(0.12f), 1);
        if (m_hot == kTaskbar) {
            pen.Fill(last, 9 * s, tone(0.10f));
        }
        pen.Text(T(L"Pokaż pasek zadań Windows"), {last.left + 10 * s, last.top, last.right, last.bottom - s}, 13 * s, tone(0.72f));
    }
    void Down(float x, float y) override {
        m_down = At(x, y);
        m_downPin = OnPin(m_down, x, y);
        Repaint();
    }
    void Move(float x, float y, bool) override {
        const int hot = At(x, y);
        if (const bool onPin = OnPin(hot, x, y); hot != m_hot || onPin != m_onPin) {
            m_hot = hot;
            m_onPin = onPin;
            Repaint();
        }
    }
    void Up(float x, float y) override {
        const int at = At(x, y), down = std::exchange(m_down, (int)kNone);
        Repaint();
        if (at == down && OnPin(at, x, y)) {
            if (m_downPin) {
                pins->Toggle(m_keys[at]);
                onPins();
            }
        } else if (at == down && at != kNone && !m_downPin) {
            Use(at, false);
        }
    }
    void Menu(float x, float y) override {
        if (const int at = At(x, y); at >= 0 && at != kTaskbar) {
            Use(at, true);
        }
    }

   private:
    static constexpr float kWidth = 264, kRow = 34;
    static constexpr int kMost = 14, kTaskbar = 1000, kNone = -1;

    int Count() const { return std::min((int)m_icons.size(), kMost); }
    float High() const { return (std::max(1, Count()) * kRow + 16 + 9 + kRow) * m_scale; }
    D2D_RECT_F Row(int i) const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale, y = in.top + 8 * s + (i == kTaskbar ? std::max(1, Count()) * kRow + 9 : i * kRow) * s;
        return {in.left + 8 * s, y, in.right - 8 * s, y + kRow * s};
    }
    D2D_RECT_F PinOf(int i) const {
        const D2D_RECT_F r = Row(i);
        const float s = m_scale;
        return {r.right - 32 * s, r.top + 4 * s, r.right - 5 * s, r.bottom - 4 * s};
    }
    bool OnPin(int i, float x, float y) const { return i >= 0 && i < Count() && x >= PinOf(i).left && y >= Row(i).top && y < Row(i).bottom; }
    int At(float x, float y) const {
        for (int i = 0; i < Count(); i++) {
            if (In(Row(i), x, y)) {
                return i;
            }
        }
        return In(Row(kTaskbar), x, y) ? kTaskbar : kNone;
    }
    static std::wstring NameOf(const tray::Icon& icon) {
        std::wstring name = icon.tip.substr(0, icon.tip.find_first_of(L"\r\n"));
        if (name.empty()) {
            name = FileName(icon.path);
            name = name.substr(0, name.rfind(L'.'));
        }
        return name;
    }
    void Use(int i, bool right) {
        if (i == kTaskbar) {
            Close(false);
            showTaskbar();
            return;
        }
        const tray::Icon icon = m_icons[i];
        POINT at;
        GetCursorPos(&at);
        Close(false);
        if (icon.window) {
            tray::Host::Click(icon, right, at);
        }
    }

    std::vector<tray::Icon> m_icons;
    std::vector<std::wstring> m_keys;
    bool m_onPin = false, m_downPin = false;
    unsigned m_serial = 0;
    int m_hot = kNone, m_down = kNone;
};
