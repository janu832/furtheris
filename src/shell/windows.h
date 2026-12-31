// Things done with windows of other apps.
#pragma once
#include "../core/away.h"
#include "../shots/options.h"
#include "apps.h"
#include "settings_links.h"
#include "taskbar.h"

namespace windows {

inline void Activate(HWND window) {
    if (IsIconic(window)) {
        ShowWindowAsync(window, SW_RESTORE);
    }
    SetForegroundWindow(window);
}

// Only who got the last key or click can come to the front. For what opens without
// one, like from a corner of the screen: a key that does nothing.
inline void MayComeToFront() {
    INPUT keys[2]{};
    for (INPUT& key : keys) {
        key.type = INPUT_KEYBOARD;
        key.ki.wVk = 0xE8;
    }
    keys[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, keys, sizeof(INPUT));
}

inline void Command(HWND window, WPARAM command) {
    PostMessageW(window, WM_SYSCOMMAND, command, 0);
}

inline void ToggleMaximize(HWND window) {
    if (GetWindowLongW(window, GWL_STYLE) & WS_MAXIMIZEBOX) {
        Command(window, IsZoomed(window) ? SC_RESTORE : SC_MAXIMIZE);
    }
}

// Puts what can be seen of a window into a part of the free area of its
// monitor. Real windows are bigger, by their invisible borders.
inline void Place(HWND window, float left, float top, float right, float bottom) {
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi)) {
        return;
    }
    if (IsZoomed(window) || IsIconic(window)) {
        ShowWindow(window, SW_RESTORE);
    }
    const RECT& w = mi.rcWork;
    const float cx = (float)(w.right - w.left), cy = (float)(w.bottom - w.top);
    RECT want{w.left + (LONG)(cx * left), w.top + (LONG)(cy * top), w.left + (LONG)(cx * right), w.top + (LONG)(cy * bottom)};
    RECT real, seen;
    if (GetWindowRect(window, &real) &&
        SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &seen, sizeof(seen)))) {
        want.left += real.left - seen.left, want.top += real.top - seen.top;
        want.right += real.right - seen.right, want.bottom += real.bottom - seen.bottom;
    }
    SetWindowPos(window, nullptr, want.left, want.top, want.right - want.left, want.bottom - want.top,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
}

// Moves windows out from under the menu bar, which ends at `bottom`.
inline void PushBelow(const RECT& screen, int bottom) {
    struct Data {
        RECT screen;
        int bottom;
    } data{screen, bottom};
    EnumWindows(
        [](HWND window, LPARAM param) {
            const Data& d = *(const Data*)param;
            RECT seen, real;
            if (IsAppWindow(window) && !IsZoomed(window) && !IsIconic(window) && (GetWindowLongW(window, GWL_STYLE) & WS_CAPTION) == WS_CAPTION &&
                SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &seen, sizeof(seen))) &&
                GetWindowRect(window, &real) && seen.top >= d.screen.top && seen.top < d.bottom && seen.right > d.screen.left &&
                seen.left < d.screen.right) {
                SetWindowPos(window, nullptr, real.left, real.top + d.bottom - seen.top, 0, 0,
                             SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
            }
            return TRUE;
        },
        (LPARAM)&data);
}

inline std::wstring Title(HWND window) {
    WCHAR text[256] = L"";
    InternalGetWindowText(window, text, ARRAYSIZE(text));
    return text;
}

inline std::wstring ClassOf(HWND window) {
    WCHAR text[64] = L"";
    GetClassNameW(window, text, ARRAYSIZE(text));
    return text;
}

inline bool IsDesktop(HWND window) {
    const std::wstring name = window ? ClassOf(window) : L"";
    return !window || window == GetShellWindow() || name == L"Progman" || name == L"WorkerW" || (g_film && name == L"FurtherisStage");
}

// One that nobody sees, like those with which some programs only watch which app is used.
// They can have the keyboard for a moment without anything being chosen.
inline bool IsUnseen(HWND window) {
    DWORD cloaked = 0;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    if (!IsWindowVisible(window) || cloaked || ClassOf(window).starts_with(L"RzMonitor") || Title(window).starts_with(L"RzMonitor")) {
        return true;  // The last ones are of Razer Synapse.
    }
    if (IsIconic(window) || IsDesktop(window)) {
        return false;
    }
    RECT r{};
    BYTE alpha = 255;
    DWORD flags = 0;
    return !GetWindowRect(window, &r) || r.right - r.left < 2 || r.bottom - r.top < 2 || !MonitorFromRect(&r, MONITOR_DEFAULTTONULL) ||
           (GetLayeredWindowAttributes(window, nullptr, &alpha, &flags) && (flags & LWA_ALPHA) && alpha == 0);
}

// The icons on the desktop, by the command in its own menu. Windows remembers it.
inline bool DesktopIcons() {
    DWORD hidden = 0, size = sizeof(hidden);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", L"HideIcons", RRF_RT_REG_DWORD, nullptr, &hidden, &size);
    return hidden == 0;
}
inline void SetDesktopIcons(bool on) {
    if (DesktopIcons() == on) {
        return;
    }
    HWND view = FindWindowExW(FindWindowW(L"Progman", nullptr), nullptr, L"SHELLDLL_DefView", nullptr);
    for (HWND w = nullptr; !view && (w = FindWindowExW(nullptr, w, L"WorkerW", nullptr));) {
        view = FindWindowExW(w, nullptr, L"SHELLDLL_DefView", nullptr);
    }
    PostMessageW(view, WM_COMMAND, 0x7402, 0);
}

// What cuts out a part of the screen, with its buttons.
inline bool IsSnipping(HWND window) {
    if (ClassOf(window) == shots::kBarClass) {
        return true;
    }
    DWORD pid = 0, size = 1024;
    GetWindowThreadProcessId(window, &pid);
    WCHAR path[1024] = L"";
    if (HANDLE process = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr) {
        QueryFullProcessImageNameW(process, 0, path, &size);
        CloseHandle(process);
    }
    const std::wstring name = PathFindFileNameW(path);
    return _wcsicmp(name.c_str(), L"SnippingTool.exe") == 0 || _wcsicmp(name.c_str(), L"ScreenClippingHost.exe") == 0 || _wcsicmp(name.c_str(), L"ScreenSketch.exe") == 0;
}

inline void Keys(std::initializer_list<WORD> keys) {
    std::vector<INPUT> input;
    for (WORD key : keys) {
        INPUT i{};
        i.type = INPUT_KEYBOARD;
        i.ki.wVk = key;
        input.push_back(i);
    }
    for (auto key = std::rbegin(keys); key != std::rend(keys); ++key) {
        INPUT i{};
        i.type = INPUT_KEYBOARD;
        i.ki.wVk = *key;
        i.ki.dwFlags = KEYEVENTF_KEYUP;
        input.push_back(i);
    }
    SendInput((UINT)input.size(), input.data(), sizeof(INPUT));
}

inline void Open(PCWSTR what, PCWSTR arguments = nullptr) {
    if (const int page = settings_links::PageOf(what); g_settings.system && page != settings_links::kNone) {
        taskbar::Start(page == settings_links::kAny ? L"--system" : Format(L"--system %d", page));
        return;
    }
    away::Open(what, arguments ? arguments : L"");
}

}  // namespace windows
