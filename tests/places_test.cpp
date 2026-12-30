// Windows come back to where they were.
#include <winsock2.h>
#include "../src/glass/compositor.h"
#include "../src/shell/pulls.h"
#include <cstdio>
#include <cstdlib>
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)
static void Pump(int ms) { for (const double until = Seconds() + ms / 1000.0; Seconds() < until; Sleep(2)) { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m); } }
static RECT Real(HWND w) { RECT r{}; GetWindowRect(w, &r); return r; }
int wmain() {
    WNDCLASSW c{};
    c.lpfnWndProc = DefWindowProcW, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"Some";
    RegisterClassW(&c);
    HWND w = CreateWindowExW(0, c.lpszClassName, L"Some", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 200, 120, 500, 400, nullptr, nullptr, c.hInstance, nullptr);
    Pump(300);
    Pulls pulls;
    const RECT was = Real(w);
    pulls.Keep(w);
    const RECT seen = pulls.PlaceOf(w);
    CHECK(pulls.Remembers(w) && !pulls.WasSnapped(w));
    ShowWindow(w, SW_SHOWMINNOACTIVE);
    Pump(200);
    RECT place = pulls.PlaceOf(w);
    CHECK(IsIconic(w) && pulls.Remembers(w) && EqualRect(&place, &seen));
    // Someone else chooses another place meanwhile, and that counts.
    WINDOWPLACEMENT p{};
    p.length = sizeof(p);
    GetWindowPlacement(w, &p);
    OffsetRect(&p.rcNormalPosition, 60, 10);
    p.showCmd = SW_SHOWMINNOACTIVE;
    SetWindowPlacement(w, &p);
    Pump(100);
    CHECK(!pulls.Remembers(w) && !pulls.WasSnapped(w));
    place = pulls.PlaceOf(w);
    CHECK(place.left == seen.left + 60 && place.top == seen.top + 10);
    CHECK(!Pulls::PutBack(w, was));  // Not while it's minimized.
    ShowWindow(w, SW_RESTORE);
    Pump(200);
    // An app that comes back a bit beside is put back, with its size.
    SetWindowPos(w, nullptr, was.left + 7, was.top - 5, 520, 400, SWP_NOZORDER);
    Pump(100);
    CHECK(Pulls::PutBack(w, was));
    Pump(200);
    const RECT now = Real(w);
    CHECK(EqualRect(&now, &was) && !Pulls::PutBack(w, was) && !Pulls::PutBack(w, {}));
    std::puts("places: ok");
    return 0;
}
