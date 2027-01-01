// Furtheris ends while windows of files are open: File Explorer shows the same folder
// instead, and a dialog of Windows is there again in place of our picker. If another
// Furtheris takes over, all stays.
#include "../src/apps/hand_back.h"
#include <cstdio>

static std::vector<HANDLE> g_started;
static void Stop() { for (HANDLE p : g_started) TerminateProcess(p, 0); }
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::fflush(stdout); Stop(); ExitProcess(1); } } while (0)

static void Wait(DWORD ms) {
    for (const ULONGLONG until = GetTickCount64() + ms; GetTickCount64() < until;) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        Sleep(5);
    }
}
template <class F> static bool Until(F f, DWORD ms = 12000) { for (DWORD t = 0; t < ms; t += 50) { if (f()) return true; Wait(50); } return f(); }
static PROCESS_INFORMATION Run(std::wstring line) {
    STARTUPINFOW si{}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) g_started.push_back(pi.hProcess);
    return pi;
}
static int Count(PCWSTR type) { int n = 0; for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, type, nullptr));) n += IsWindowVisible(w) != 0; return n; }
// The program of Wine has a window of another class than that of Windows.
static std::vector<HWND> Explorers(PCWSTR title) {
    std::vector<HWND> all;
    for (PCWSTR type : {L"CabinetWClass", L"ExplorerWClass"})
        for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, type, nullptr));) if (StrStrIW(dialogs::TextOf(w).c_str(), title)) all.push_back(w);
    return all;
}
// Like Furtheris that ends in any way, with the one who watches it.
static void End() {
    const PROCESS_INFORMATION shell = Run(L"build\\handback_test.exe wait");
    Run(Format(L"build\\Furtheris.exe --watch-detached %u", shell.dwProcessId));
    Wait(700);
    CHECK(Count(handback::kWindows) > 0);
    TerminateProcess(shell.hProcess, 0);
}

int wmain(int argc, wchar_t**) {
    if (argc > 1) { Sleep(30000); return 0; }
    WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.lpszClassName = L"Shell_TrayWnd"; RegisterClassW(&wc);
    if (!FindWindowW(L"Shell_TrayWnd", nullptr)) CreateWindowW(wc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, nullptr, nullptr);
    WCHAR temp[MAX_PATH]; GetTempPathW(MAX_PATH, temp);
    const std::wstring one = std::wstring(temp) + L"handback one", two = std::wstring(temp) + L"handback-two";
    CreateDirectoryW(one.c_str(), nullptr), CreateDirectoryW(two.c_str(), nullptr);
    Run(L"build\\Furtheris.exe --files \"" + one + L"\"");
    CHECK(Until([] { return Count(handback::kWindows) == 1; }));
    Run(L"build\\Furtheris.exe --files \"" + two + L"\"");
    CHECK(Until([] { return Count(handback::kWindows) == 2; }));

    HANDLE replacing = CreateMutexW(nullptr, FALSE, handback::kReplacing);
    End(); Wait(2500);
    CHECK(Count(handback::kWindows) == 2 && Explorers(L"handback").empty());
    CloseHandle(replacing);

    End();
    CHECK(Until([] { return Count(handback::kWindows) == 0; }));
    CHECK(Until([] { return Explorers(L"handback one").size() == 1 && Explorers(L"handback-two").size() == 1; }, 20000));
    for (HWND w : Explorers(L"handback")) PostMessageW(w, WM_CLOSE, 0, 0);

    // A dialog, hidden while ours is there for it.
    bool cancelled = false;
    static bool* s_cancelled = &cancelled;
    alignas(4) struct { DLGTEMPLATE t; WORD rest[3]; } none{{WS_POPUP | WS_CAPTION | WS_SYSMENU, 0, 0, 40, 40, 300, 160}, {}};
    HWND dialog = CreateDialogIndirectParamW(nullptr, &none.t, nullptr, [](HWND, UINT m, WPARAM a, LPARAM) -> INT_PTR { *s_cancelled |= m == WM_CLOSE || (m == WM_COMMAND && LOWORD(a) == IDCANCEL); return m == WM_INITDIALOG; }, 0);
    auto child = [&](PCWSTR type, PCWSTR text, int id, int y) { CreateWindowW(type, text, WS_CHILD | WS_VISIBLE, 10, y, 200, 24, dialog, (HMENU)(INT_PTR)id, nullptr, nullptr); };
    WNDCLASSW dc{}; dc.lpfnWndProc = DefWindowProcW; dc.lpszClassName = L"DUIViewWndClassName"; RegisterClassW(&dc);
    child(dc.lpszClassName, L"", 0, 0), child(L"Edit", L"picture.png", 1001, 40), child(L"Button", L"OK", IDOK, 80), child(L"Button", L"Cancel", IDCANCEL, 110);
    SetWindowTextW(dialog, L"Save As"), ShowWindow(dialog, SW_SHOW), dialogs::Hide(dialog);
    Run(Format(L"build\\Furtheris.exe --pick %llu", (unsigned long long)(ULONG_PTR)dialog));
    CHECK(Until([] { return Count(handback::kWindows) == 1; }));
    End();
    CHECK(Until([] { return Count(handback::kWindows) == 0; }));
    Wait(300);
    CHECK(IsWindow(dialog) && IsWindowVisible(dialog) && !GetPropW(dialog, dialogs::kHidden) && !cancelled);
    Stop();
    RemoveDirectoryW(one.c_str()), RemoveDirectoryW(two.c_str());
    std::puts("handback: ok");
}
