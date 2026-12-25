// Loaded into an app by its own user interface framework, with the interface
// that Microsoft made for tools like Live Visual Tree. It changes how parts of
// the window look, and changes them back when Furtheris says so. It never hooks or
// patches anything, and never fails loudly: without it, the app looks normal.
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <ocidl.h>
#include <xamlom.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdarg>
#include <map>
#include <string>
#include <vector>

#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

#include "inside.h"
#include "lights.h"
#include "rules.h"

static HMODULE g_module;
static std::wstring g_logPath;
static HANDLE g_stop, g_go, g_build;
static std::atomic<bool> g_stopping = false;

static void Write(PCWSTR format, ...) {
    if (g_logPath.empty()) {
        return;
    }
    WCHAR text[1200];
    va_list list;
    va_start(list, format);
    int n = vswprintf(text, ARRAYSIZE(text) - 20, format, list);
    va_end(list);
    if (n < 0) {
        return;
    }
    if (text[0] != L' ' && n > 0) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        n += swprintf(text + n, 16, L"  [%02d.%03d]", t.wSecond, t.wMilliseconds);
    }
    wcscpy(text + n, L"\r\n");
    char bytes[4000];
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, bytes, sizeof(bytes), nullptr, nullptr) - 1;
    HANDLE file = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(file, bytes, size, &written, nullptr);
        CloseHandle(file);
    }
}

// ---- A new window is held back ----

static constexpr DWORD kCloak = 13;  // DWMWA_CLOAK

static bool Unveil(HWND window) {
    if (!RemovePropW(window, inside::kVeiled)) {
        return false;
    }
    const BOOL off = FALSE;
    DwmSetWindowAttribute(window, kCloak, &off, sizeof(off));
    return true;
}

static bool Veil(HWND window) {
    const BOOL on = TRUE;
    SetPropW(window, inside::kVeiled, (HANDLE)1);
    const HRESULT hr = DwmSetWindowAttribute(window, kCloak, &on, sizeof(on));
    // Whatever else goes wrong, it's shown.
    SetTimer(window, 0x7AF1A, 2000, [](HWND w, UINT, UINT_PTR id, DWORD) {
        KillTimer(w, id);
        if (Unveil(w)) {
            Write(L"shown without waiting any longer");
        }
    });
    return SUCCEEDED(hr);
}

// Before the app's window gets a message, for as long as Furtheris needs this.
extern "C" LRESULT CALLBACK FurtherisEarly(int code, WPARAM wParam, LPARAM lParam) {
    static thread_local HWND last = nullptr;
    const HWND window = code >= 0 ? ((const CWPSTRUCT*)lParam)->hwnd : nullptr;
    if (window && window != last && !IsWindowVisible(window)) {
        if (AppOf(window)) {
            // It may be too early for that, and then the next message is the time.
            last = Veil(window) ? window : nullptr;
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

static bool IsDark() {
    DWORD light = 1, size = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme",
                 RRF_RT_REG_DWORD, nullptr, &light, &size);
    return light == 0;
}

// ---- One for every thread that has a window ----

class Tap;

struct Element {
    InstanceHandle handle, parent;
    std::wstring type, name;
    bool styled = false;
};

struct Change {
    InstanceHandle element;
    unsigned property;
    bool hadOwn;
    InstanceHandle before;
};

struct Recolored {
    InstanceHandle brush;
    std::wstring before;
};

// How the user wants it, from Furtheris's own settings.
struct Wishes {
    int glass = 55;  // How strong the glass is colored, percent.
    bool operator==(const Wishes&) const = default;

    static Wishes Read() {
        static const std::wstring file = [] {
            WCHAR folder[MAX_PATH] = L"";
            GetEnvironmentVariableW(L"LOCALAPPDATA", folder, MAX_PATH);
            return std::wstring(folder) + L"\\Furtheris\\settings.ini";
        }();
        Wishes w;
        w.glass = std::clamp((int)GetPrivateProfileIntW(L"dock", L"notepadglass", w.glass, file.c_str()), 0, 100);
        return w;
    }
};

class Thread {
   public:
    ComPtr<IVisualTreeService3> tree;
    ComPtr<IXamlDiagnostics> diagnostics;

    static Thread& Get() {
        static thread_local Thread* thread = nullptr;
        if (!thread) {
            thread = new Thread;  // Lives as long as the app.
            thread->Start();
        }
        return *thread;
    }

    void Added(const VisualElement& e, InstanceHandle parent) {
        if (g_stopping) {
            return;
        }
        m_elements[e.Handle] = {e.Handle, parent, e.Type ? e.Type : L"", e.Name ? e.Name : L"", false};
        if (m_elements.size() == 1) {
            SetTimer(m_window, kBackdrop, 700, nullptr);  // Also when it starts again.
            SetTimer(m_window, kSettle, 1, nullptr);
            m_settle = 0;
        }
        m_new.push_back(e.Handle);
        if (m_settle > 2) {
            SettleSoon();
        }
        SetTimer(m_window, kStyle, 1, nullptr);
        if (!m_told) {
            SetTimer(m_window, kTell, 2500, nullptr);
        }
    }
    void Removed(InstanceHandle handle) { m_elements.erase(handle); }

    static void StopAll() {
        g_stopping = true;
        for (HWND w = nullptr; (w = FindWindowExW(HWND_MESSAGE, w, kClass, nullptr));) {
            DWORD pid = 0;
            GetWindowThreadProcessId(w, &pid);
            if (pid == GetCurrentProcessId()) {
                PostMessageW(w, WM_APP, 0, 0);
            }
        }
    }

   private:
    static constexpr WCHAR kClass[] = L"FurtherisInside";
    static constexpr UINT_PTR kStyle = 1, kTell = 2, kBackdrop = 3, kSettle = 4;

    void Start() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = Proc;
        wc.hInstance = g_module;
        wc.lpszClassName = kClass;
        RegisterClassExW(&wc);
        m_window = CreateWindowExW(0, kClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, g_module, this);
    }

    static LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
        }
        auto* self = (Thread*)GetWindowLongPtrW(window, GWLP_USERDATA);
        if (self && message == WM_TIMER) {
            if (wParam == kStyle) {
                KillTimer(window, kStyle);
                self->Style();
            } else if (wParam == kTell) {
                KillTimer(window, kTell);
                self->Tell();
            } else if (wParam == kSettle) {
                self->Settle();
            } else if (wParam == kBackdrop) {
                self->Backdrops();
            }
            return 0;
        }
        if (self && message == WM_APP) {
            self->Undo();
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    // The one whose window is on this thread.
    static const App* TheApp() {
        const App* app = nullptr;
        EnumThreadWindows(GetCurrentThreadId(), [](HWND window, LPARAM out) {
            const App* found = AppOf(window);
            if (found) {
                *(const App**)out = found;
            }
            return (BOOL)!found;
        }, (LPARAM)&app);
        return app;
    }

    // ---- Parts of the window ----

    void Style() {
        const bool dark = IsDark();
        const App* app = TheApp();
        std::vector<InstanceHandle> list = std::move(m_new);
        m_new.clear();
        for (InstanceHandle handle : list) {
            const auto at = m_elements.find(handle);
            if (at == m_elements.end() || at->second.styled || g_stopping) {
                continue;
            }
            at->second.styled = true;
            m_looks = 12;
            for (size_t i = 0; app && i < app->ruleCount; i++) {
                const Rule& rule = app->rules[i];
                if (Fits(rule, at->second.type.c_str(), at->second.name.c_str()) && Within(at->second, rule.within)) {
                    Set(at->second, rule.property, rule.valueType, dark ? rule.dark : rule.light);
                }
            }
        }
    }

    bool Within(const Element& e, PCWSTR type) {
        InstanceHandle parent = e.parent;
        for (int i = 0; i < 2 && type[0]; i++) {
            const auto at = m_elements.find(parent);
            if (at == m_elements.end()) {
                return false;
            }
            if (wcsstr(at->second.type.c_str(), type)) {
                return true;
            }
            parent = at->second.parent;
        }
        return !type[0];
    }

    HRESULT Make(PCWSTR type, PCWSTR value, InstanceHandle* made) {
        BSTR t = SysAllocString(type), v = SysAllocString(value);
        const HRESULT hr = tree->CreateInstance(t, v, made);
        SysFreeString(t);
        SysFreeString(v);
        return hr;
    }

    // The app picks a brush for the open tab when it's shown, so this looks
    // for a while until there is one.
    void Tints() {
        // Often after a change, and then every few seconds.
        if (m_looks > 0 ? (m_looks--, false) : ++m_idle % 5 != 0) {
            return;
        }
        const bool dark = IsDark();
        const App* app = TheApp();
        for (auto& [handle, e] : m_elements) {
            for (size_t i = 0; app && i < app->tintCount; i++) {
                const Tint& tint = app->tints[i];
                unsigned index = 0;
                InstanceHandle brush = 0;
                if (!Fits(tint, e.type.c_str(), e.name.c_str()) || FAILED(tree->GetPropertyIndex(handle, tint.property, &index)) ||
                    FAILED(tree->GetProperty(handle, index, &brush)) || !brush || m_brushes.contains(brush)) {
                    continue;
                }
                std::wstring color;
                Chain(brush, [&](const PropertyChainSource&, const PropertyChainValue& value) {
                    if (value.PropertyName && wcscmp(value.PropertyName, L"Color") == 0 && value.Value && !value.Overridden) {
                        color = value.Value;
                    }
                });
                m_brushes[brush] = true;
                if (color.empty() || color == L"Transparent" || color.starts_with(L"#00")) {
                    continue;
                }
                InstanceHandle made = 0;
                HRESULT hr = tree->GetPropertyIndex(brush, kBrushColor, &index);
                if (SUCCEEDED(hr)) hr = Make(kColor, dark ? tint.dark : tint.light, &made);
                if (SUCCEEDED(hr)) hr = tree->SetProperty(brush, made, index);
                if (SUCCEEDED(hr)) {
                    m_recolored.push_back({brush, color});
                }
                Write(L"tint %ls: was %ls, 0x%08lX", e.name.c_str(), color.c_str(), (unsigned long)hr);
            }
        }
    }

    void Set(const Element& e, PCWSTR property, PCWSTR type, PCWSTR value) {
        unsigned index = 0;
        InstanceHandle made = 0;
        Change change{e.handle, 0, false, 0};
        HRESULT hr = tree->GetPropertyIndex(e.handle, property, &index);
        const bool found = SUCCEEDED(hr);
        if (found) {
            hr = Make(type, value, &made);
        }
        if (SUCCEEDED(hr)) {
            change.property = index;
            const bool again = std::any_of(m_changes.begin(), m_changes.end(),
                                           [&](const Change& c) { return c.element == e.handle && c.property == index; });
            if (again) {
                tree->SetProperty(e.handle, made, index);
                return;
            }
            change.hadOwn = HasOwn(e.handle, index);
            if (change.hadOwn && FAILED(tree->GetProperty(e.handle, index, &change.before))) {
                change.hadOwn = false;
            }
            hr = tree->SetProperty(e.handle, made, index);
        }
        if (SUCCEEDED(hr)) {
            m_changes.push_back(change);
        }
        // Each kind once, as there can be a hundred tabs.
        if (m_said[e.name + property]++ == 0) {
            Write(L"set %ls %ls = %ls: 0x%08lX, found %d, made %d", e.name.c_str(), property, value, (unsigned long)hr, found, made != 0);
        }
    }

    // Whether it's set on this very part: by the app, or by the template that
    // the part comes from. Such a value has to be put back, as clearing would
    // lose it, and a binding too.
    bool HasOwn(InstanceHandle handle, unsigned index) {
        bool own = false;
        Chain(handle, [&](const PropertyChainSource& source, const PropertyChainValue& value) {
            own |= value.Index == index && source.Source != BaseValueSourceUnknown && source.Source != BaseValueSourceDefault &&
                   source.Source != BaseValueSourceBuiltInStyle && source.Source != BaseValueSourceStyle && source.Source != Inherited;
        });
        return own;
    }
    template <class F>
    HRESULT Chain(InstanceHandle handle, F&& each) {
        unsigned sources = 0, values = 0;
        PropertyChainSource* source = nullptr;
        PropertyChainValue* value = nullptr;
        const HRESULT hr = tree->GetPropertyValuesChain(handle, &sources, &source, &values, &value);
        if (FAILED(hr)) {
            return hr;
        }
        for (unsigned i = 0; i < values; i++) {
            if (value[i].PropertyChainIndex < sources) {
                each(source[value[i].PropertyChainIndex], value[i]);
            }
            SysFreeString(value[i].Type);
            SysFreeString(value[i].DeclaringType);
            SysFreeString(value[i].ValueType);
            SysFreeString(value[i].ItemType);
            SysFreeString(value[i].Value);
            SysFreeString(value[i].PropertyName);
        }
        for (unsigned i = 0; i < sources; i++) {
            SysFreeString(source[i].TargetType);
            SysFreeString(source[i].Name);
            SysFreeString(source[i].SrcInfo.FileName);
            SysFreeString(source[i].SrcInfo.Hash);
        }
        CoTaskMemFree(source);
        CoTaskMemFree(value);
        return S_OK;
    }

    // ---- What's behind the window ----

    void Backdrops() {
        if (g_stopping) {
            return;
        }
        Tints();
        m_wishes = Wishes::Read();
        EnumThreadWindows(GetCurrentThreadId(), [](HWND window, LPARAM self) {
            if (AppOf(window) && !IsIconic(window)) {
                ((Thread*)self)->Dress(window);
            }
            return TRUE;
        }, (LPARAM)this);
        if (++m_round == 12) {
            for (auto& [window, look] : m_looksOf) {
                Colors(window);
            }
        }
    }

    // The app and its framework set some things again after a change, and not
    // at once. So we look a few times in a row.
    void Settle() {
        static constexpr UINT delays[] = {16, 40, 100, 250, 500};
        KillTimer(m_window, kSettle);
        if (g_stopping) {
            return;
        }
        if (m_settle < (int)ARRAYSIZE(delays)) {
            SetTimer(m_window, kSettle, delays[m_settle++], nullptr);
        }
        Backdrops();
        for (auto& [window, look] : m_looksOf) {
            if (look.active && look.stale && !IsIconic(window)) {
                look.stale = false;
                Glass(window, look);
            } else if (look.active) {
                Sheet(window, 0);
            }
        }
    }
    void SettleSoon() {
        m_settle = 0;
        SetTimer(m_window, kSettle, 1, nullptr);
    }

    // One window of the app, and how it was.
    struct Look {
        int backdrop = 0;
        bool knownBackdrop = false, active = false, stale = false;
        WNDPROC before = nullptr;
        HWND lights = nullptr, strip = nullptr;
        int rounds = 0, tabsWidth = 0, middle = 0, bottom = 0;
        bool dark = false, front = false;
        Wishes wishes;
    };

    void Dress(HWND window) {
        Look& look = m_looksOf[window];
        const bool dark = IsDark(), first = !look.active;
        if (first) {
            look.active = true;
            look.front = GetForegroundWindow() == window;
            look.knownBackdrop = SUCCEEDED(DwmGetWindowAttribute(window, kType, &look.backdrop, sizeof(look.backdrop)));
            RECT buttons{};
            DwmGetWindowAttribute(window, 5 /*DWMWA_CAPTION_BUTTON_BOUNDS*/, &buttons, sizeof(buttons));
            Write(L"window: backdrop %d, caption buttons %ld,%ld,%ld,%ld", look.backdrop, buttons.left, buttons.top, buttons.right, buttons.bottom);
            if (!look.before) {
                s_thread = this;
                look.before = (WNDPROC)SetWindowLongPtrW(window, GWLP_WNDPROC, (LONG_PTR)WindowProc);
            }
            // The buttons of Windows go, and ours come.
            look.lights = Lights::Create(window, g_module);
            look.strip = Strip::Create(window, g_module);
            if (look.lights) {
                Caption(window, false);
            }
            Write(L"lights %d, strip %d, after %llu ms", look.lights != nullptr, look.strip != nullptr, Age());
        }
        if (first || look.dark != dark || look.wishes != m_wishes) {
            look.dark = dark;
            look.wishes = m_wishes;
            Glass(window, look);
        } else {
            int now = 0;
            const int want = kNoBackdrop;
            if (look.knownBackdrop && SUCCEEDED(DwmGetWindowAttribute(window, kType, &now, sizeof(now))) && now != want) {
                DwmSetWindowAttribute(window, kType, &want, sizeof(want));
            }
        }
        Papers(window, look);
        Arrange(window, look);
        if (++look.rounds >= 3 && Unveil(window)) {
            Write(L"shown after %llu ms", Age());
        }
    }

    void Glass(HWND window, const Look& look) {
        const int want = kNoBackdrop;
        const HRESULT hr = DwmSetWindowAttribute(window, kType, &want, sizeof(want));
        const bool accent = Accent(window, true, look.dark, m_wishes.glass);
        Sheet(window, 0);
        Write(L"glass %d%%: 0x%08lX, %d", m_wishes.glass, (unsigned long)hr, accent);
    }

    // How long this process has been running.
    static ULONGLONG Age() {
        FILETIME made{}, other{}, now{};
        GetProcessTimes(GetCurrentProcess(), &made, &other, &other, &other);
        GetSystemTimeAsFileTime(&now);
        auto whole = [](const FILETIME& t) { return (ULONGLONG)t.dwHighDateTime << 32 | t.dwLowDateTime; };
        return (whole(now) - whole(made)) / 10000;
    }

    // The buttons and the tabs next to them.
    void Arrange(HWND window, Look& look) {
        const float s = GetDpiForWindow(window) / 96.0f;
        RECT client{};
        GetClientRect(window, &client);
        if (IsIconic(window) || client.right <= 0) {
            return;
        }
        // The tabs are in the uppermost of the windows inside, however deep it
        // is. Menus leave such windows behind too, but without a size.
        struct Search {
            HWND window;
            LONG least;
            RECT tabs;
        } search{window, (LONG)(20 * s), {0, LONG_MAX, 0, 0}};
        EnumChildWindows(window, [](HWND w, LPARAM param) {
            auto& found = *(Search*)param;
            WCHAR name[64] = L"";
            RECT r;
            if (GetClassNameW(w, name, ARRAYSIZE(name)) && wcscmp(name, L"Microsoft.UI.Content.DesktopChildSiteBridge") == 0 && IsWindowVisible(w) &&
                GetWindowRect(w, &r) && r.bottom - r.top >= found.least && r.right - r.left >= found.least && r.top < found.tabs.top) {
                found.tabs = r;
            }
            return TRUE;
        }, (LPARAM)&search);
        RECT tabs = search.tabs;
        if (tabs.top != LONG_MAX) {
            MapWindowPoints(nullptr, window, (POINT*)&tabs, 2);
        }
        const bool usual = tabs.top >= 0 && tabs.top < 40 * s && tabs.bottom < 80 * s;
        look.middle = usual ? (tabs.top + tabs.bottom) / 2 : (int)(26 * s);
        look.bottom = usual ? tabs.bottom : (int)(42 * s);
        int left = (int)(Lights::kWidth * s), right = client.right;
        // File Explorer marks by itself where there's nothing but the row: next to the tabs.
        if (HWND free = FindWindowExW(window, nullptr, L"TITLE_BAR_SCAFFOLDING_WINDOW_CLASS", nullptr)) {
            RECT r{};
            GetWindowRect(free, &r);
            MapWindowPoints(nullptr, window, (POINT*)&r, 2);
            left = std::max(left, (int)r.left);
            right = std::min(right, (int)r.right);
            look.middle = (int)(24 * s);
            look.bottom = std::max((int)(20 * s), (int)r.bottom);
        }
        if (look.lights) {
            Lights::Place(look.lights, look.middle, look.dark, look.front);
        }
        if (look.strip) {
            const RECT none{};
            Strip::Place(look.strip, look.lights, left, right, look.bottom, usual ? tabs : none);
        }
        // As wide as the app makes them, less the room for our buttons.
        // The narrowest one counts, if there are more windows.
        int width = std::max(120, (int)(client.right / s) - 250);
        for (auto& [other, its] : m_looksOf) {
            RECT r{};
            if (other != window && its.active && !IsIconic(other) && GetClientRect(other, &r) && r.right > 0) {
                width = std::min(width, std::max(120, (int)(r.right * 96.0f / GetDpiForWindow(other)) - 250));
            }
        }
        if (width != look.tabsWidth) {
            for (auto& [handle, e] : m_elements) {
                if (e.name == L"Tabs" && EndsWith(e.type.c_str(), L".TabView")) {
                    look.tabsWidth = width;
                    Set(e, kMaxWidth, kDouble, std::to_wstring(width).c_str());
                }
            }
        }
    }

    // The icon of Windows. Its buttons go together with the frame, see Sheet.
    // The window keeps its menu, as moving it depends on that.
    static void Caption(HWND window, bool on) {
        const DWORD options[] = {on ? 0u : 6u, 6};  // No icon, and no menu under it.
        if (HMODULE theme = GetModuleHandleW(L"uxtheme.dll")) {
            auto set = (HRESULT(WINAPI*)(HWND, int, const void*, DWORD))(void*)GetProcAddress(theme, "SetWindowThemeAttribute");
            if (set) {
                set(window, 1, options, sizeof(options));
            }
        }
        SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME);
    }

    // How far the frame reaches into the window. There, Windows would paint its
    // own buttons, and black instead of our glass.
    static void Sheet(HWND window, int top) {
        const MARGINS margins{0, 0, top, 0};
        DwmExtendFrameIntoClientArea(window, &margins);
    }

    // What the app has painted itself goes: its icon, and what's behind the
    // paper. All the rest is in windows of their own.
    static void Wipe(HWND window, const Look& look) {
        const float s = GetDpiForWindow(window) / 96.0f;
        RECT r;
        GetClientRect(window, &r);
        bool all = true;
        for (HWND paper = nullptr; (paper = FindWindowExW(window, paper, kPaper, nullptr));) {
            all &= !IsWindowVisible(paper) || GetPropW(paper, kKeyed);
        }
        if (HDC dc = GetDC(window)) {
            PatBlt(dc, 0, 0, all ? r.right : (int)(40 * s), all ? r.bottom : look.bottom, BLACKNESS);
            ReleaseDC(window, dc);
        }
    }

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        Thread* self = s_thread;
        const auto at = self ? self->m_looksOf.find(window) : std::map<HWND, Look>::iterator();
        if (!self || at == self->m_looksOf.end()) {
            return DefWindowProcW(window, message, wParam, lParam);
        }
        LRESULT given = 0;
        if (at->second.active && ToEditor(window, message, wParam, lParam, given)) {
            return given;
        }
        const WNDPROC before = at->second.before;
        const LRESULT result = CallWindowProcW(before, window, message, wParam, lParam);
        if (message == WM_NCDESTROY) {
            self->m_looksOf.erase(window);
            if (self->m_looksOf.empty()) {
                // File Explorer has a thread for each window, which ends now.
                self->Forget();
            }
            return result;
        }
        const auto now = self->m_looksOf.find(window);
        if (now == self->m_looksOf.end() || !now->second.active) {
            return result;
        }
        Look& look = now->second;
        switch (message) {
            case WM_NCHITTEST:
                // The buttons of Windows aren't visible, so they do nothing.
                return look.lights && (result == HTCLOSE || result == HTMINBUTTON || result == HTMAXBUTTON || result == HTSYSMENU) ? HTCAPTION : result;
            case WM_ERASEBKGND:
            case WM_PAINT:
                if (const App* app = AppOf(window); look.lights && app && app->papers) {
                    Wipe(window, look);
                }
                break;
            case WM_NCACTIVATE:
                look.front = wParam != 0;
                [[fallthrough]];
            case WM_ACTIVATE:
                // Also while it's being minimized: that's still seen for a moment.
                Sheet(window, 0);
                if (!IsIconic(window) && look.lights && look.middle) {
                    Lights::Place(look.lights, look.middle, look.dark, look.front);
                }
                self->SettleSoon();
                break;
            case WM_SIZE:
            case WM_DPICHANGED:
                if (wParam == SIZE_MINIMIZED && message == WM_SIZE) {
                    // Nothing has a size now. Afterwards, all is done again.
                    look.stale = true;
                    Sheet(window, 0);
                    Write(L"minimized");
                    break;
                }
                Sheet(window, 0);
                self->SettleSoon();
                break;
            case WM_WINDOWPOSCHANGED:
                // Only for a new size, frame or state, not while it's moved.
                if (const UINT flags = ((const WINDOWPOS*)lParam)->flags; !(flags & SWP_NOSIZE) || (flags & (SWP_FRAMECHANGED | 0x8000))) {
                    Sheet(window, 0);
                }
                break;
            case WM_SHOWWINDOW:
            case WM_STYLECHANGED:
            case WM_NCPAINT:
                Sheet(window, 0);
                break;
            case WM_PARENTNOTIFY:
                if (LOWORD(wParam) == WM_CREATE) {
                    self->SettleSoon();  // Another tab has got its paper.
                }
                break;
            case WM_ENTERSIZEMOVE:
                Write(L"moving");
                break;
        }
        return result;
    }

    static constexpr DWORD kType = 38;  // DWMWA_SYSTEMBACKDROP_TYPE
    static constexpr int kNoBackdrop = 1;

    // Blurs what's behind and colors it. Windows itself uses this for the taskbar.
    static bool Accent(HWND window, bool on, bool dark, int strength) {
        struct Policy {
            int state, flags;
            DWORD color;
            int animation;
        } accent{on ? 4 : 0, 0, (DWORD)std::clamp(strength * 255 / 100, 8, 250) << 24 | (dark ? 0x120E0Du : 0xFAF7F5u), 0};
        struct Data {
            int attribute;
            void* data;
            SIZE_T size;
        } data{19, &accent, sizeof(accent)};
        static const auto set = (BOOL(WINAPI*)(HWND, Data*))(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute");
        return set && set(window, &data);
    }

    // The text of each tab is in a window of its own. All that has the color of
    // the paper is left out of it, so that only the text is on the glass.
    static constexpr WCHAR kPaper[] = L"NotepadTextBox", kKeyed[] = L"FurtherisPaper";

    static HWND EditorOf(HWND paper) {
        HWND editor = FindWindowExW(paper, nullptr, L"RichEditD2DPT", nullptr);
        return editor ? editor : GetWindow(paper, GW_CHILD);
    }
    static COLORREF PaperColor(HWND paper, bool dark) {
        const COLORREF usual = dark ? RGB(39, 39, 39) : RGB(249, 249, 249);
        HWND editor = EditorOf(paper);
        if (!editor) {
            return usual;
        }
        // Tells the color from before, which is set again at once.
        const COLORREF color = (COLORREF)SendMessageW(editor, WM_USER + 67 /*EM_SETBKGNDCOLOR*/, 0, usual);
        SendMessageW(editor, WM_USER + 67, 0, color);
        Write(L"paper color %d,%d,%d", GetRValue(color), GetGValue(color), GetBValue(color));
        const int light = GetRValue(color) + GetGValue(color) + GetBValue(color);
        return color >> 24 || (light < 384) != dark ? usual : color;
    }

    void Papers(HWND window, Look& look) {
        for (HWND paper = nullptr; (paper = FindWindowExW(window, paper, kPaper, nullptr));) {
            const HANDLE state = GetPropW(paper, kKeyed);
            const HANDLE want = (HANDLE)(INT_PTR)(look.dark ? 2 : 1);
            if (state == want || !EditorOf(paper)) {
                continue;
            }
            SetPropW(paper, kKeyed, want);
            const COLORREF key = PaperColor(paper, look.dark);
            SetWindowLongW(paper, GWL_EXSTYLE, GetWindowLongW(paper, GWL_EXSTYLE) | WS_EX_LAYERED);
            const BOOL done = SetLayeredWindowAttributes(paper, key, 255, LWA_COLORKEY);
            Again(paper);
            RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE);
            Write(L"paper on glass: %d", done);
        }
    }
    static void Again(HWND window) {
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    }
    static void PapersBack(HWND window) {
        for (HWND paper = nullptr; (paper = FindWindowExW(window, paper, kPaper, nullptr));) {
            if (RemovePropW(paper, kKeyed)) {
                SetWindowLongW(paper, GWL_EXSTYLE, GetWindowLongW(paper, GWL_EXSTYLE) & ~WS_EX_LAYERED);
                Again(paper);
            }
        }
    }

    // For the mouse, what's left out isn't there. Then the app's window gets
    // it, and we give it to the text. Returns the editor at a point, or null.
    static HWND EditorAt(HWND window, POINT screen) {
        for (HWND paper = nullptr; (paper = FindWindowExW(window, paper, kPaper, nullptr));) {
            RECT r;
            if (GetPropW(paper, kKeyed) && IsWindowVisible(paper) && GetWindowRect(paper, &r) && PtInRect(&r, screen)) {
                return EditorOf(paper);
            }
        }
        return nullptr;
    }
    static bool ToEditor(HWND window, UINT message, WPARAM wParam, LPARAM lParam, LRESULT& result) {
        const bool mouse = message >= WM_MOUSEFIRST && message <= WM_MOUSELAST, wheel = message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL;
        if (!mouse && message != WM_SETCURSOR && message != WM_NCHITTEST && message != WM_CONTEXTMENU) {
            return false;
        }
        POINT at{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (message == WM_SETCURSOR) {
            GetCursorPos(&at);
        } else if (mouse && !wheel) {
            ClientToScreen(window, &at);
        }
        HWND editor = GetCapture() == window ? nullptr : EditorAt(window, at);
        if (!editor) {
            return false;
        }
        if (message == WM_NCHITTEST) {
            result = HTCLIENT;
            return true;
        }
        if (message == WM_SETCURSOR || message == WM_CONTEXTMENU) {
            wParam = (WPARAM)editor;
        } else if (!wheel) {
            ScreenToClient(editor, &at);
            lParam = MAKELPARAM(at.x, at.y);
        }
        result = SendMessageW(editor, message, wParam, lParam);
        return true;
    }

    // What color each area really has on the screen: single points without text.
    static void Colors(HWND window) {
        RECT r;
        if (GetForegroundWindow() != window || !GetClientRect(window, &r)) {
            return;
        }
        MapWindowPoints(window, nullptr, (POINT*)&r, 2);
        const float s = GetDpiForWindow(window) / 96.0f;
        const struct {
            PCWSTR name;
            LONG x, y;
        } points[] = {{L"title", r.right - (LONG)(160 * s), r.top + (LONG)(8 * s)},
                      {L"old buttons", r.right - (LONG)(24 * s), r.top + (LONG)(5 * s)},
                      {L"icon", r.left + (LONG)(8 * s), r.top + (LONG)(26 * s)},
                      {L"toolbar", r.right - (LONG)(5 * s), r.top + (LONG)(58 * s)},
                      {L"paper", r.right - (LONG)(30 * s), (r.top + r.bottom) / 2},
                      {L"status", r.right - (LONG)(12 * s), r.bottom - (LONG)(6 * s)}};
        if (HDC screen = GetDC(nullptr)) {
            for (auto& point : points) {
                const COLORREF c = GetPixel(screen, point.x, point.y);
                Write(L"color of %ls: %d,%d,%d", point.name, GetRValue(c), GetGValue(c), GetBValue(c));
                COLORREF key;
                HWND paper = FindWindowExW(window, nullptr, kPaper, nullptr);
                if (wcscmp(point.name, L"paper") == 0 && paper && GetLayeredWindowAttributes(paper, &key, nullptr, nullptr) && key == c) {
                    Write(L"the paper is still there");
                }
            }
            ReleaseDC(nullptr, screen);
        }
    }

    // ---- Back to normal ----

    void Undo() {
        for (size_t i = m_changes.size(); i-- > 0;) {
            const Change& c = m_changes[i];
            if (m_elements.contains(c.element)) {
                c.hadOwn ? tree->SetProperty(c.element, c.before, c.property) : tree->ClearProperty(c.element, c.property);
            }
        }
        for (auto& [window, look] : m_looksOf) {
            if (!look.active || !IsWindow(window)) {
                continue;
            }
            look.active = false;
            Accent(window, false, false, 0);
            Unveil(window);
            Sheet(window, look.bottom);
            DwmSetWindowAttribute(window, kType, &look.backdrop, sizeof(look.backdrop));
            if (look.lights) {
                DestroyWindow(look.lights);
                look.lights = nullptr;
                Caption(window, true);
            }
            if (look.strip) {
                DestroyWindow(look.strip);
                look.strip = nullptr;
            }
            PapersBack(window);
            look.rounds = 0;
            look.tabsWidth = 0;
            // If someone else has hooked in after us, ours stays and just passes on.
            if (look.before && (WNDPROC)GetWindowLongPtrW(window, GWLP_WNDPROC) == WindowProc) {
                SetWindowLongPtrW(window, GWLP_WNDPROC, (LONG_PTR)look.before);
                look.before = nullptr;
            }
        }
        for (size_t i = m_recolored.size(); i-- > 0;) {
            const Recolored& r = m_recolored[i];
            unsigned index = 0;
            InstanceHandle made = 0;
            if (SUCCEEDED(tree->GetPropertyIndex(r.brush, kBrushColor, &index)) && SUCCEEDED(Make(kColor, r.before.c_str(), &made))) {
                tree->SetProperty(r.brush, made, index);
            }
        }
        Write(L"undone: %zu changes, %zu tints, %zu windows", m_changes.size(), m_recolored.size(), m_looksOf.size());
        std::erase_if(m_looksOf, [](auto& entry) { return !entry.second.before; });
        Forget();
    }
    void Forget() {
        m_round = 0;
        m_recolored.clear();
        m_brushes.clear();
        m_changes.clear();
        m_new.clear();
        m_elements.clear();
        KillTimer(m_window, kBackdrop);
        KillTimer(m_window, kStyle);
        KillTimer(m_window, kSettle);
        KillTimer(m_window, kTell);
    }

    // ---- How the app is built, to know what can be changed ----
    // Only parts and colors. No text, no names of files.

    void Tell() {
        m_told = true;
        if (g_logPath.empty() || g_stopping) {
            return;
        }
        Write(L"-- windows, dark %d --", IsDark());
        EnumThreadWindows(GetCurrentThreadId(), [](HWND window, LPARAM) {
            if (IsWindowVisible(window) || AppOf(window)) {
                TellWindow(window, 0);
            }
            return TRUE;
        }, 0);
        Write(L"-- parts: %zu --", m_elements.size());
        std::multimap<InstanceHandle, InstanceHandle> children;
        for (auto& [handle, e] : m_elements) {
            if (!m_elements.contains(e.parent)) {
                children.insert({0, handle});
            } else {
                children.insert({e.parent, handle});
            }
        }
        int left = 900;
        TellParts(children, 0, 0, left);
        Write(L"-- end --");
    }
    static void TellWindow(HWND window, int depth) {
        WCHAR name[128] = L"";
        RECT r;
        GetClassNameW(window, name, ARRAYSIZE(name));
        GetWindowRect(window, &r);
        Write(L"%*ls%ls %08lX %08lX %ldx%ld at %ld,%ld", depth * 2, L"", name, (unsigned long)GetWindowLongW(window, GWL_STYLE),
              (unsigned long)GetWindowLongW(window, GWL_EXSTYLE), r.right - r.left, r.bottom - r.top, r.left, r.top);
        for (HWND child = GetWindow(window, GW_CHILD); child && depth < 8; child = GetWindow(child, GW_HWNDNEXT)) {
            TellWindow(child, depth + 1);
        }
    }
    void TellParts(const std::multimap<InstanceHandle, InstanceHandle>& children, InstanceHandle parent, int depth, int& left) {
        const auto [from, to] = children.equal_range(parent);
        std::map<std::wstring, int> kinds;
        for (auto at = from; at != to && left > 0 && depth < 60; ++at) {
            const Element& e = m_elements[at->second];
            // Two of many tabs are enough.
            if (parent && ++kinds[e.type + L"#" + e.name] > 2) {
                continue;
            }
            left--;
            std::wstring facts;
            Chain(e.handle, [&](const PropertyChainSource& source, const PropertyChainValue& value) {
                static const PCWSTR kinds[] = {L"Background", L"BorderBrush", L"BorderThickness", L"CornerRadius", L"Fill", L"Margin", L"Padding",
                                               L"ActualWidth", L"ActualHeight", L"Opacity", L"Visibility", L"SystemBackdrop"};
                bool wanted = false;
                for (PCWSTR kind : kinds) {
                    wanted |= value.PropertyName && wcscmp(value.PropertyName, kind) == 0;
                }
                if (!wanted || value.Overridden || source.Source == BaseValueSourceDefault || !value.Value || facts.size() > 700) {
                    return;
                }
                std::wstring text = value.Value;
                InstanceHandle brush = 0;
                if ((wcscmp(value.PropertyName, L"Background") == 0 || wcscmp(value.PropertyName, L"BorderBrush") == 0) &&
                    SUCCEEDED(tree->GetProperty(e.handle, value.Index, &brush)) && brush) {
                    text = Color(brush, L"");
                } else if (value.MetadataBits & IsValueHandle) {
                    text = Color((InstanceHandle)_wcstoui64(value.Value, nullptr, 10), value.ValueType);
                }
                facts += L" ";
                facts += value.PropertyName;
                facts += L"=" + text + (source.Source == BaseValueSourceLocal ? L"!" : L"");
            });
            Write(L"%*ls%ls%ls%ls%ls", depth, L"", e.type.starts_with(L"Microsoft.UI.Xaml.") ? e.type.c_str() + 18 : e.type.c_str(),
                  e.name.empty() ? L"" : L" #", e.name.c_str(), facts.c_str());
            TellParts(children, e.handle, depth + 1, left);
        }
    }
    std::wstring Color(InstanceHandle brush, PCWSTR type) {
        std::wstring text = type ? type : L"?";
        if (const size_t dot = text.find_last_of(L'.'); dot != std::wstring::npos) {
            text = text.substr(dot + 1);
        }
        Chain(brush, [&](const PropertyChainSource&, const PropertyChainValue& value) {
            if (value.PropertyName && value.Value && !value.Overridden && !(value.MetadataBits & IsValueHandle) &&
                (wcscmp(value.PropertyName, L"Color") == 0 || wcscmp(value.PropertyName, L"TintColor") == 0 ||
                 (wcscmp(value.PropertyName, L"Opacity") == 0 && wcscmp(value.Value, L"1") != 0))) {
                text += L":" + std::wstring(value.Value);
            }
        });
        return text;
    }

    HWND m_window = nullptr;
    std::map<InstanceHandle, Element> m_elements;
    std::vector<InstanceHandle> m_new;
    std::vector<Change> m_changes;
    std::map<HWND, Look> m_looksOf;
    static inline thread_local Thread* s_thread = nullptr;
    std::vector<Recolored> m_recolored;
    std::map<InstanceHandle, bool> m_brushes;
    std::map<std::wstring, int> m_said;
    Wishes m_wishes;
    int m_looks = 0, m_idle = 0, m_round = 0, m_settle = 0;
    bool m_told = false;
};

// ---- What the framework talks to ----

class Tap : public IObjectWithSite, public IVisualTreeServiceCallback2 {
   public:
    virtual ~Tap() = default;
    STDMETHODIMP QueryInterface(REFIID id, void** out) override {
        if (id == IID_IUnknown || id == IID_IObjectWithSite) {
            *out = static_cast<IObjectWithSite*>(this);
        } else if (id == __uuidof(IVisualTreeServiceCallback) || id == __uuidof(IVisualTreeServiceCallback2)) {
            *out = static_cast<IVisualTreeServiceCallback2*>(this);
        } else {
            *out = nullptr;
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return ++m_count; }
    STDMETHODIMP_(ULONG) Release() override {
        const ULONG left = --m_count;
        if (!left) {
            delete this;
        }
        return left;
    }

    STDMETHODIMP SetSite(IUnknown* site) override {
        if (!site) {
            m_tree = nullptr;
            m_diagnostics = nullptr;
            return S_OK;
        }
        if (FAILED(site->QueryInterface(__uuidof(IVisualTreeService3), (void**)m_tree.ReleaseAndGetAddressOf())) ||
            FAILED(site->QueryInterface(__uuidof(IXamlDiagnostics), (void**)m_diagnostics.ReleaseAndGetAddressOf()))) {
            return E_NOINTERFACE;
        }
        BSTR data = nullptr;
        if (SUCCEEDED(m_diagnostics->GetInitializationData(&data)) && data) {
            g_logPath = data;
        }
        SysFreeString(data);
        return Begin();
    }
    HRESULT Begin() {
        g_stop = CreateEventW(nullptr, TRUE, FALSE, inside::StopName(GetCurrentProcessId()).c_str());
        g_go = CreateEventW(nullptr, FALSE, FALSE, inside::GoName(GetCurrentProcessId()).c_str());
        WCHAR self[MAX_PATH] = L"";
        GetModuleFileNameW(g_module, self, MAX_PATH);
        g_build = CreateEventW(nullptr, TRUE, FALSE, inside::BuildName(GetCurrentProcessId(), self).c_str());  // For as long as the app runs.
        Write(L"inside of %lu", GetCurrentProcessId());
        // Asking for the parts waits for this very thread, so another one asks.
        AddRef();
        if (HANDLE thread = CreateThread(nullptr, 0, Ask, this, 0, nullptr)) {
            CloseHandle(thread);
        } else {
            Release();
        }
        return S_OK;
    }
    HRESULT Take(IUnknown* site, PCWSTR log) {
        g_logPath = log;
        if (FAILED(site->QueryInterface(__uuidof(IVisualTreeService3), (void**)m_tree.ReleaseAndGetAddressOf())) ||
            FAILED(site->QueryInterface(__uuidof(IXamlDiagnostics), (void**)m_diagnostics.ReleaseAndGetAddressOf()))) {
            return E_NOINTERFACE;
        }
        return Begin();
    }
    STDMETHODIMP GetSite(REFIID, void** out) override {
        *out = nullptr;
        return E_NOTIMPL;
    }

    STDMETHODIMP OnVisualTreeChange(ParentChildRelation relation, VisualElement element, VisualMutationType change) override {
        if (!g_stopping) {
            Thread& thread = Thread::Get();
            thread.tree = m_tree;
            thread.diagnostics = m_diagnostics;
            change == Add ? thread.Added(element, relation.Parent) : thread.Removed(element.Handle);
        }
        // The framework hands these over to us.
        SysFreeString(element.Type);
        SysFreeString(element.Name);
        SysFreeString(element.SrcInfo.FileName);
        SysFreeString(element.SrcInfo.Hash);
        return S_OK;
    }
    STDMETHODIMP OnElementStateChanged(InstanceHandle, VisualElementState, LPCWSTR) override { return S_OK; }

   private:
    // Furtheris asks for it, or has ended without asking.
    static bool WaitForEnd() {
        HANDLE here = OpenMutexW(SYNCHRONIZE | MUTEX_MODIFY_STATE, FALSE, inside::kHere);
        const HANDLE both[] = {g_stop, here};
        const DWORD end = WaitForMultipleObjects(here ? 2 : 1, both, FALSE, INFINITE);
        const bool gone = end == WAIT_OBJECT_0 + 1 || end == WAIT_ABANDONED_0 + 1;
        if (gone) {
            ReleaseMutex(here);
        }
        if (here) {
            CloseHandle(here);
        }
        return gone;
    }

    // After an update of Furtheris, the newer build goes on, without the app having
    // to be closed. It's in the same folder as this one.
    bool HandOver() {
        WCHAR self[MAX_PATH] = L"", file[64] = L"", local[MAX_PATH] = L"";
        GetModuleFileNameW(g_module, self, MAX_PATH);
        GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
        GetPrivateProfileStringW(L"inside", L"part", L"", file, ARRAYSIZE(file), (std::wstring(local) + L"\\Furtheris\\settings.ini").c_str());
        const std::wstring path = self, folder = path.substr(0, path.find_last_of(L'\\') + 1);
        if (!file[0] || wcspbrk(file, L"\\/:") || path == folder + file) {
            return false;
        }
        HMODULE next = LoadLibraryW((folder + file).c_str());
        auto take = next ? (HRESULT(WINAPI*)(IUnknown*, PCWSTR))(void*)GetProcAddress(next, "FurtherisTakeOver") : nullptr;
        if (!take) {
            return false;
        }
        Write(L"handed over to %ls", file);
        // The names are for the next one.
        CloseHandle(g_stop);
        CloseHandle(g_go);
        CloseHandle(g_build);
        g_stop = g_go = g_build = nullptr;
        take(m_tree.Get(), g_logPath.c_str());
        return true;
    }

    static DWORD WINAPI Ask(void* param) {
        Tap* self = (Tap*)param;
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        ComPtr<IVisualTreeService3> tree = self->m_tree;
        while (g_stop && g_go) {
            const HRESULT hr = tree->AdviseVisualTreeChange(self);
            Write(L"advise: 0x%08lX", (unsigned long)hr);
            Write(L"%ls", WaitForEnd() ? L"Furtheris is gone" : L"asked to stop");
            Thread::StopAll();
            tree->UnadviseVisualTreeChange(self);
            WaitForSingleObject(g_go, INFINITE);
            if (self->HandOver()) {
                break;
            }
            ResetEvent(g_stop);
            g_stopping = false;
        }
        tree = nullptr;
        self->Release();
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
        return 0;
    }

    std::atomic<ULONG> m_count{1};
    ComPtr<IVisualTreeService3> m_tree;
    ComPtr<IXamlDiagnostics> m_diagnostics;
};

class Factory : public IClassFactory {
   public:
    STDMETHODIMP QueryInterface(REFIID id, void** out) override {
        if (id == IID_IUnknown || id == IID_IClassFactory) {
            *out = this;
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return 2; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }
    STDMETHODIMP CreateInstance(IUnknown* outer, REFIID id, void** out) override {
        if (outer) {
            return CLASS_E_NOAGGREGATION;
        }
        Tap* tap = new Tap;
        const HRESULT hr = tap->QueryInterface(id, out);
        tap->Release();
        return hr;
    }
    STDMETHODIMP LockServer(BOOL) override { return S_OK; }
};

STDAPI DllGetClassObject(REFCLSID clsid, REFIID id, void** out) {
    static Factory factory;
    *out = nullptr;
    return IsEqualCLSID(clsid, inside::kTap) ? factory.QueryInterface(id, out) : CLASS_E_CLASSNOTAVAILABLE;
}
extern "C" HRESULT WINAPI FurtherisTakeOver(IUnknown* site, PCWSTR log) {
    Tap* tap = new Tap;
    const HRESULT hr = tap->Take(site, log);
    tap->Release();
    return hr;
}
STDAPI DllCanUnloadNow() { return S_FALSE; }

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        // Stays until the app ends, as its windows still call us.
        HMODULE pinned;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (PCWSTR)&DllMain, &pinned);
    }
    return TRUE;
}
