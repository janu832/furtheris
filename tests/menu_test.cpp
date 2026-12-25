// Reads the menus of a real window, like the menu bar does. Runs on Windows or Wine.
#include "../src/shell/menus.h"
#include "../src/shell/apps.h"

#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static int g_command, g_opened;

static LRESULT CALLBACK Proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_COMMAND) g_command = LOWORD(a);
    if (m == WM_INITMENUPOPUP && LOWORD(b) == 0) {
        g_opened++;
        // Filled only when it opens, like many apps do.
        if (GetMenuItemCount((HMENU)a) == 0) {
            AppendMenuW((HMENU)a, MF_STRING, 10, L"&Nowy\tCtrl+N");
            AppendMenuW((HMENU)a, MF_SEPARATOR, 0, nullptr);
            AppendMenuW((HMENU)a, MF_SEPARATOR, 0, nullptr);
            AppendMenuW((HMENU)a, MF_STRING | MF_GRAYED, 11, L"Zapisz");
            HMENU sub = CreatePopupMenu();
            AppendMenuW(sub, MF_STRING | MF_CHECKED, 12, L"A && B");
            AppendMenuW((HMENU)a, MF_POPUP, (UINT_PTR)sub, L"&Więcej");
            AppendMenuW((HMENU)a, MF_SEPARATOR, 0, nullptr);
        }
    }
    return DefWindowProcW(w, m, a, b);
}

int wmain() {
    const std::wstring notepad = L"microsoft.windowsnotepad_8wekyb3d8bbwe!app", exe = L"c:\\program files\\windowsapps\\microsoft.windowsnotepad_11\\notepad\\notepad.exe";
    CHECK(IsSameApp(notepad, notepad, exe) && IsSameApp(L"c:\\windows\\system32\\notepad.exe", notepad, exe));
    CHECK(IsSameApp(L"c:\\program files\\windowsapps\\microsoft.windowsnotepad_10\\notepad\\notepad.exe", notepad, exe));
    CHECK(!IsSameApp(L"c:\\tools\\notepad.exe", notepad, exe) && !IsSameApp(L"c:\\windows\\system32\\notepad.exe", L"c:\\tools\\notepad.exe", L""));
    std::wstring text, hint;
    SplitMenuText(L"Z&apisz jako...\tCtrl+Shift+S", text, hint);
    CHECK(text == L"Zapisz jako..." && hint == L"Ctrl+Shift+S");

    WNDCLASSW wc{};
    wc.lpfnWndProc = Proc;
    wc.lpszClassName = L"MenuTest";
    RegisterClassW(&wc);
    HMENU menu = CreateMenu();
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)CreatePopupMenu(), L"&Plik");
    AppendMenuW(menu, MF_STRING, 99, L"Not a menu");
    HWND w = CreateWindowW(L"MenuTest", L"Test", WS_OVERLAPPEDWINDOW, 0, 0, 300, 200, nullptr, menu, nullptr, nullptr);
    CHECK(appmenu::Titles(nullptr).empty());
    auto titles = appmenu::Titles(w);
    CHECK(titles.size() == 1 && titles[0].text == L"Plik");
    MenuEntries entries = titles[0].build();
    CHECK(g_opened >= 1);
    CHECK(entries.size() == 4);
    CHECK(entries[0].text == L"Nowy" && entries[0].hint == L"Ctrl+N" && entries[0].enabled);
    CHECK(entries[1].separator && !entries[2].separator);
    CHECK(entries[2].text == L"Zapisz" && !entries[2].enabled);
    CHECK(entries[3].text == L"Więcej" && entries[3].children);
    MenuEntries inner = entries[3].children();
    CHECK(inner.size() == 1 && inner[0].text == L"A & B" && inner[0].checked);
    inner[0].action();
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
    CHECK(g_command == 12);
    std::puts("menus: ok");
}
