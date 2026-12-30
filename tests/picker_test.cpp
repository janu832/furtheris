// Choosing a file in ours for an app of another process, while that app is minimized and
// comes back. With "shell" as the first argument, Furtheris is running with windows on the
// side: picker_test.exe shell
#include "../src/apps/system_dialog.h"
#include <cstdio>
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::fflush(stdout); Stop(); ExitProcess(1); } } while (0)

static HWND g_app, g_dialog;
static bool g_save;
static std::vector<HANDLE> g_started;
static std::wstring g_taken;

static void Stop() { for (HANDLE p : g_started) TerminateProcess(p, 0); }
static LRESULT CALLBACK Proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_SIZE && w == g_app) ShowOwnedPopups(w, a != SIZE_MINIMIZED);  // Windows does that by itself, Wine doesn't.
    return DefWindowProcW(w, m, a, b);
}
static INT_PTR CALLBACK DialogProc(HWND w, UINT m, WPARAM a, LPARAM) {
    if (m == WM_COMMAND && (LOWORD(a) == IDOK || LOWORD(a) == IDCANCEL)) {
        if (LOWORD(a) == IDOK) g_taken = dialogs::TextOf(g_save ? GetDlgItem(w, 1001) : GetDlgItem(GetDlgItem(w, 1148), 5));
        EnableWindow(g_app, TRUE);
        DestroyWindow(w);
        return TRUE;
    }
    return m == WM_INITDIALOG;
}
static void Wait(DWORD ms) {
    for (const ULONGLONG until = GetTickCount64() + ms; GetTickCount64() < until;) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        Sleep(5);
    }
}
template <class F> static bool Until(F f, DWORD ms = 12000) { for (DWORD t = 0; t < ms; t += 50) { if (f()) return true; Wait(50); } return f(); }

// Like the one of Windows, as far as it's looked at.
static void Ask(bool save) {
    g_save = save;
    alignas(4) struct { DLGTEMPLATE t; WORD rest[3]; } none{{WS_POPUP | WS_CAPTION | WS_SYSMENU, 0, 0, 40, 40, 300, 160}, {}};
    g_dialog = CreateDialogIndirectParamW(nullptr, &none.t, g_app, DialogProc, 0);
    SetWindowTextW(g_dialog, save ? L"Save As" : L"Open");
    auto child = [&](HWND in, PCWSTR type, PCWSTR text, int id, int y) { return CreateWindowW(type, text, WS_CHILD | WS_VISIBLE, 10, y, 200, 24, in, (HMENU)(INT_PTR)id, nullptr, nullptr); };
    child(g_dialog, L"DUIViewWndClassName", L"", 0, 0);
    child(save ? g_dialog : child(g_dialog, L"TestHolder", L"", 1148, 40), L"Edit", save ? L"picture.png" : L"", save ? 1001 : 5, save ? 40 : 0);
    child(g_dialog, L"Button", L"OK", IDOK, 80), child(g_dialog, L"Button", L"Cancel", IDCANCEL, 110);
    EnableWindow(g_app, FALSE);
    ShowWindow(g_dialog, SW_SHOW), SetForegroundWindow(g_dialog);
}
static HWND Picker() {
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"FurtherisFiles", nullptr));) if (GetPropW(w, dialogs::kPicker) == g_dialog) return w;
    return nullptr;
}
static HANDLE Run(const std::wstring& arguments) {
    std::wstring line = L"build\\Furtheris.exe " + arguments;
    STARTUPINFOW si{}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) g_started.push_back(pi.hProcess);
    return pi.hProcess;
}

int wmain(int argc, wchar_t** argv) {
    const bool shell = argc > 1 && !wcscmp(argv[1], L"shell");
    WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    for (PCWSTR name : {L"TestApp", L"TestHolder", L"DUIViewWndClassName"}) { wc.lpszClassName = name; RegisterClassW(&wc); }
    HWND other = nullptr;
    if (shell) {
        Run(L"--studio");
        Wait(9000);
        Run(L"--files C:\\windows");  // One that has nothing to do with it.
        CHECK(Until([&] { other = FindWindowW(L"FurtherisFiles", nullptr); return other && IsWindowVisible(other); }));
        Wait(1500);
    }
    g_app = CreateWindowW(L"TestApp", L"Some app", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 300, 100, 700, 500, nullptr, nullptr, nullptr, nullptr);
    SetForegroundWindow(g_app);
    if (shell) CHECK(Until([&] { if (GetForegroundWindow() != g_app) SetForegroundWindow(g_app); return IsIconic(other) != FALSE; }));  // To the side.
    for (bool save : {false, true}) {
        Ask(save);
        Run(Format(L"--pick %llu", (unsigned long long)(ULONG_PTR)g_dialog));
        CHECK(Until([] { return Picker() && IsWindowVisible(Picker()); }));
        const HWND picker = Picker();
        Wait(300), SetForegroundWindow(picker);
        Wait(4500);  // Longer than it takes to give up on ours.
        std::printf("%s: app %s, ours %s, other Files %s\n", save ? "save" : "open", IsIconic(g_app) ? "minimized" : "there", IsWindow(picker) && IsWindowVisible(picker) ? "there" : "gone", !other ? "-" : IsIconic(other) ? "on the side" : "in front");
        CHECK(!IsIconic(g_app) && IsWindow(picker) && IsWindowVisible(picker) && (!other || IsIconic(other)));
        // Away, and back.
        ShowWindow(g_app, SW_MINIMIZE);
        CHECK(Until([&] { return !IsWindowVisible(picker); }, 3000));
        Wait(4500);
        CHECK(IsWindow(picker) && IsWindow(g_dialog));
        ShowWindow(g_app, SW_RESTORE), SetForegroundWindow(g_app);
        CHECK(Until([&] { return IsWindow(picker) && IsWindowVisible(picker) && GetForegroundWindow() == picker; }, 4000));
        Wait(1000);
        CHECK(!IsIconic(g_app));
        if (save) {
            PostMessageW(picker, WM_KEYDOWN, VK_RETURN, 0);
            CHECK(Until([] { return !IsWindow(g_dialog); }, 4000) && g_taken.find(L"picture.png") != std::wstring::npos);
        } else {
            PostMessageW(picker, WM_CLOSE, 0, 0);
            CHECK(Until([] { return !IsWindow(g_dialog); }, 4000) && g_taken.empty());
        }
        CHECK(Until([&] { return !IsWindow(picker); }, 4000) && IsWindowEnabled(g_app));
    }
    Stop();
    std::puts("picker: ok");
    return 0;
}
