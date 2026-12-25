// Loads the part for other apps like the framework does it, with a pretend
// window tree, and checks what it changes, and that it changes it back.
#include "inside_mock.h"

static int g_clicks = 0; static LPARAM g_click = 0; static COLORREF g_color = RGB(250, 250, 249);
static LRESULT CALLBACK Editor(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_USER + 67) { const COLORREF old = g_color; g_color = (COLORREF)b; return old; }
    if (m == WM_LBUTTONDOWN) { g_clicks++; g_click = b; return 0; }
    return DefWindowProcW(w, m, a, b);
}
static LRESULT Hit(HWND w) { return SendMessageW(w, WM_NCHITTEST, 0, MAKELPARAM(0, 0)); }

int wmain(int argc, WCHAR**) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    g_ui = GetCurrentThreadId();
    WCHAR log[MAX_PATH]; GetTempPathW(MAX_PATH, log); wcscat(log, L"furtheris-inside.txt"); DeleteFileW(log);
    WNDCLASSW wc{}; wc.lpfnWndProc = Proc; wc.lpszClassName = L"Notepad"; RegisterClassW(&wc);
    HMODULE part = LoadLibraryW(L"build\\FurtherisInside.dll");
    CHECK(part);
    // Held back from its first message, before it's visible.
    HHOOK hook = SetWindowsHookExW(WH_CALLWNDPROC, (HOOKPROC)(void*)GetProcAddress(part, "FurtherisEarly"), part, g_ui); CHECK(hook);
    g_window = CreateWindowW(L"Notepad", L"", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 20, 20, 600, 400, nullptr, nullptr, nullptr, nullptr);
    UnhookWindowsHookEx(hook); CHECK(GetPropW(g_window, inside::kVeiled));
    WNDCLASSW pc{}; pc.lpfnWndProc = DefWindowProcW; pc.lpszClassName = L"NotepadTextBox"; RegisterClassW(&pc);
    HWND paper = CreateWindowW(L"NotepadTextBox", L"", WS_CHILD | WS_VISIBLE, 0, 50, 300, 100, g_window, nullptr, nullptr, nullptr);
    WNDCLASSW ic{}; ic.lpfnWndProc = DefWindowProcW; ic.lpszClassName = L"Microsoft.UI.Content.DesktopChildSiteBridge"; RegisterClassW(&ic);
    CreateWindowW(ic.lpszClassName, L"", WS_CHILD | WS_VISIBLE, 40, 10, 380, 32, g_window, nullptr, nullptr, nullptr);
    CreateWindowW(ic.lpszClassName, L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, g_window, nullptr, nullptr, nullptr);  // Left by a menu.
    const WNDPROC proc = (WNDPROC)GetWindowLongPtrW(g_window, GWLP_WNDPROC);
    WNDCLASSW ec{}; ec.lpfnWndProc = Editor; ec.lpszClassName = L"RichEditD2DPT"; RegisterClassW(&ec);
    HWND editor = CreateWindowW(ec.lpszClassName, L"", WS_CHILD | WS_VISIBLE, 0, 0, 300, 100, paper, nullptr, nullptr, nullptr);
    g_nodes[501] = {0, L"Microsoft.UI.Xaml.Media.SolidColorBrush", L"", {{10, 502}}}; g_values[502] = L"#FF282828";
    auto get = (HRESULT(STDAPICALLTYPE*)(REFCLSID, REFIID, void**))(void*)GetProcAddress(part, "DllGetClassObject");
    CHECK(get);
    IClassFactory* factory = nullptr; IObjectWithSite* tap = nullptr; void* wrong = nullptr;
    CHECK(FAILED(get(IID_IUnknown, IID_IClassFactory, &wrong)));
    CHECK(SUCCEEDED(get(inside::kTap, IID_IClassFactory, (void**)&factory)) && SUCCEEDED(factory->CreateInstance(nullptr, IID_IObjectWithSite, (void**)&tap)));
    CHECK(SUCCEEDED(tap->SetSite(static_cast<IVisualTreeService3*>(&g_site))));
    Wait(700);
    CHECK(Value(3, 8) == L"13,13,13,13" && Value(4, 7) == L"0" && Value(5, 7) == L"-" && Value(1, 7) == L"-");
    Wait(900);
    CHECK(Value(501, 10).ends_with(L"FFFFFF") && Value(501, 10) != L"#FF282828");  // The brush, not the tab.
    // The toolbar has no color of its own, and its line is gone. Others stay.
    CHECK(Value(22, 9) == L"#00FFFFFF" && Value(23, 7) == L"0" && Value(24, 7) == L"-");
    // Only the text is left of the paper, and the mouse still gets there.
    COLORREF key = 0; DWORD flags = 0;
    CHECK(!GetPropW(g_window, inside::kVeiled));
    CHECK(GetLayeredWindowAttributes(paper, &key, nullptr, &flags) && flags == LWA_COLORKEY && key == RGB(250, 250, 249) && g_color == key);
    SendMessageW(g_window, WM_LBUTTONDOWN, 0, MAKELPARAM(30, 90)); CHECK(g_clicks == 1 && g_click == MAKELPARAM(30, 40));
    SendMessageW(g_window, WM_LBUTTONDOWN, 0, MAKELPARAM(30, 300)); CHECK(g_clicks == 1);
    // The next tab has a paper of its own.
    HWND second = CreateWindowW(L"NotepadTextBox", L"", WS_CHILD, 0, 50, 300, 100, g_window, nullptr, nullptr, nullptr);
    CreateWindowW(ec.lpszClassName, L"", WS_CHILD | WS_VISIBLE, 0, 0, 300, 100, second, nullptr, nullptr, nullptr);
    Wait(100); CHECK(GetWindowLongW(second, GWL_EXSTYLE) & WS_EX_LAYERED);
    // Our buttons instead of the ones of Windows, and room for them.
    RECT client; GetClientRect(g_window, &client);
    CHECK(Value(20, 11) == L"34,0,0,0" && Value(20, 12) == std::to_wstring(client.right - 250));
    HWND lights = FindWindowExW(g_window, nullptr, L"FurtherisLights", nullptr);
    RECT at; CHECK(lights && IsWindowVisible(lights) && GetWindowRect(lights, &at)); MapWindowPoints(nullptr, g_window, (POINT*)&at, 2);
    CHECK(at.left == 0 && (at.top + at.bottom) / 2 == 26 && GetWindow(g_window, GW_CHILD) == lights);
    CHECK((GetWindowLongW(g_window, GWL_STYLE) & WS_SYSMENU) && Hit(g_window) == HTCAPTION);
    // The strip to move by: next to the buttons, above and beside the tabs.
    HWND strip = FindWindowExW(g_window, nullptr, L"FurtherisStrip", nullptr);
    CHECK(strip && IsWindowVisible(strip) && GetWindow(lights, GW_HWNDNEXT) == strip);
    auto under = [&](int x, int y) { return ChildWindowFromPointEx(g_window, {x, y}, CWP_SKIPINVISIBLE); };
    HRGN region = CreateRectRgn(0, 0, 0, 0); GetWindowRgn(strip, region); GetWindowRect(strip, &at); MapWindowPoints(nullptr, g_window, (POINT*)&at, 2);
    CHECK(at.left == 82 && at.right == client.right && at.bottom == 42 && under(30, 26) == lights);
    CHECK(PtInRegion(region, 200 - 82, 5) && !PtInRegion(region, 200 - 82, 20) && PtInRegion(region, 500 - 82, 20));
    POINT edge{300, 2}, inner{500, 20}; ClientToScreen(g_window, &edge); ClientToScreen(g_window, &inner);
    CHECK(SendMessageW(strip, WM_NCHITTEST, 0, MAKELPARAM(edge.x, edge.y)) == HTTRANSPARENT && SendMessageW(strip, WM_NCHITTEST, 0, MAKELPARAM(inner.x, inner.y)) == HTCLIENT);
    if (argc > 1) { SetWindowPos(g_window, nullptr, 400, 300, 0, 0, SWP_NOSIZE | SWP_NOZORDER); SetForegroundWindow(g_window); Wait(6000); }
    SetWindowPos(g_window, nullptr, 0, 0, 700, 400, SWP_NOMOVE | SWP_NOZORDER); Wait(150);
    GetClientRect(strip, &at); CHECK(at.right == client.right + 100 - 82);
    CHECK(Value(20, 12) == std::to_wstring(client.right - 150));
    SendMessageW(lights, WM_LBUTTONDOWN, 0, MAKELPARAM(19, 14)); SendMessageW(lights, WM_LBUTTONUP, 0, MAKELPARAM(60, 14)); Wait(50); CHECK(g_closed == 0);
    SendMessageW(lights, WM_LBUTTONDOWN, 0, MAKELPARAM(19, 14)); SendMessageW(lights, WM_LBUTTONUP, 0, MAKELPARAM(19, 14)); Wait(50); CHECK(g_closed == 1);
    SendMessageW(lights, WM_LBUTTONDOWN, 0, MAKELPARAM(63, 14)); SendMessageW(lights, WM_LBUTTONUP, 0, MAKELPARAM(63, 14)); Wait(300); CHECK(IsZoomed(g_window));
    SendMessageW(lights, WM_LBUTTONDOWN, 0, MAKELPARAM(63, 14)); SendMessageW(lights, WM_LBUTTONUP, 0, MAKELPARAM(63, 14)); Wait(300); CHECK(!IsZoomed(g_window));
    // With a real mouse, by the strip.
    RECT before, after; GetWindowRect(g_window, &before); SetForegroundWindow(g_window);
    SetWindowPos(g_window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); Wait(200);  // Nothing else may be over it.
    static POINT grip; grip = {500, 20}; ClientToScreen(g_window, &grip);
    HANDLE hand = CreateThread(nullptr, 0, [](void*) -> DWORD {
        auto mouse = [](DWORD what) { INPUT in{}; in.type = INPUT_MOUSE; in.mi.dwFlags = what; SendInput(1, &in, sizeof(in)); Sleep(60); };
        SetCursorPos(grip.x, grip.y); Sleep(60); mouse(MOUSEEVENTF_LEFTDOWN);
        for (int i = 1; i <= 10; i++) { INPUT in{}; in.type = INPUT_MOUSE; in.mi.dwFlags = MOUSEEVENTF_MOVE; in.mi.dx = 5; in.mi.dy = 3; SendInput(1, &in, sizeof(in)); Sleep(20); }
        mouse(MOUSEEVENTF_LEFTUP); return 0; }, nullptr, 0, nullptr);
    Wait(1000); WaitForSingleObject(hand, 1000);
    SetWindowPos(g_window, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    GetWindowRect(g_window, &after); std::printf("moved by %ld, %ld\n", after.left - before.left, after.top - before.top);
    CHECK(after.left > before.left + 20 && after.top > before.top + 10);
    // Minimized, nothing changes, and afterwards all is as before.
    SendMessageW(lights, WM_LBUTTONDOWN, 0, MAKELPARAM(41, 14)); SendMessageW(lights, WM_LBUTTONUP, 0, MAKELPARAM(41, 14)); Wait(1600); CHECK(IsIconic(g_window));
    CHECK(Value(20, 12) == std::to_wstring(client.right - 150));
    ShowWindow(g_window, SW_RESTORE); Wait(300); CHECK(!IsIconic(g_window));
    GetWindowRect(lights, &at); MapWindowPoints(nullptr, g_window, (POINT*)&at, 2); CHECK(at.left == 0 && (at.top + at.bottom) / 2 == 26 && IsWindowVisible(lights));
    CHECK(Value(20, 12) == std::to_wstring(client.right - 150) && IsWindowVisible(strip));
    // A new tab later on, and one that's closed.
    g_nodes[6] = {1, L"Microsoft.UI.Xaml.Controls.Border", L"TabSeparator", {}};
    g_site.Tell(6, Add); Wait(200); CHECK(Value(6, 7) == L"0");
    g_site.Tell(6, Remove); g_nodes.erase(6); Wait(2600);
    // Back to normal: the app's own value too.
    HANDLE stop = OpenEventW(EVENT_MODIFY_STATE, FALSE, inside::StopName(GetCurrentProcessId()).c_str()), go = OpenEventW(EVENT_MODIFY_STATE, FALSE, inside::GoName(GetCurrentProcessId()).c_str());
    CHECK(stop && go);
    CHECK(GetWindowLongW(paper, GWL_EXSTYLE) & WS_EX_LAYERED);
    SetEvent(stop); Wait(400);
    CHECK(Value(3, 8) == L"-" && Value(4, 7) == L"0.9" && Value(501, 10) == L"#FF282828" && Value(22, 9) == L"brush" && Value(20, 11) == L"-" && Value(20, 12) == L"-");
    CHECK(!IsWindow(lights) && (GetWindowLongW(g_window, GWL_STYLE) & WS_SYSMENU) && Hit(g_window) == HTCLOSE && (WNDPROC)GetWindowLongPtrW(g_window, GWLP_WNDPROC) == proc);
    CHECK(!(GetWindowLongW(paper, GWL_EXSTYLE) & WS_EX_LAYERED) && !(GetWindowLongW(second, GWL_EXSTYLE) & WS_EX_LAYERED));
    SendMessageW(g_window, WM_LBUTTONDOWN, 0, MAKELPARAM(30, 90)); CHECK(g_clicks == 1 && IsWindow(editor));
    // Furtheris is back, and then it ends without a word.
    HANDLE here = CreateMutexW(nullptr, TRUE, inside::kHere);
    SetEvent(go); Wait(1600);
    CHECK(Value(3, 8) == L"13,13,13,13" && Value(4, 7) == L"0" && Value(501, 10) != L"#FF282828");
    CHECK(FindWindowExW(g_window, nullptr, L"FurtherisLights", nullptr) && FindWindowExW(g_window, nullptr, L"FurtherisStrip", nullptr));
    ReleaseMutex(here); Wait(400);
    CHECK(!FindWindowExW(g_window, nullptr, L"FurtherisLights", nullptr) && !FindWindowExW(g_window, nullptr, L"FurtherisStrip", nullptr));
    CHECK(Value(3, 8) == L"-" && Value(4, 7) == L"0.9" && Value(501, 10) == L"#FF282828");
    FILE* f = _wfopen(log, L"rb"); CHECK(f); static char text[9000]; fread(text, 1, sizeof(text) - 1, f); fclose(f); std::puts(text);
    CHECK(strstr(text, "TabContainer") && strstr(text, "-- end --"));
    std::puts("inside: ok");
}
