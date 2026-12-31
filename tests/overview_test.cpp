// All windows: when it stays open although something else got the keyboard, and which
// windows only watch.
#include "../src/core/base.h"
#include "../src/core/lang.h"
#include <shlwapi.h>

#include "../src/core/settings.h"
#include "../src/shell/overview.h"

#define CHECK(x) if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); return 1; }

static HWND Make(DWORD ex, int w, int h, PCWSTR title = L"One", int x = 50) {
    HWND window = CreateWindowExW(ex, L"Static", title, WS_POPUP | WS_VISIBLE, x, 50, w, h, nullptr, nullptr, nullptr, nullptr);
    return window;
}

int wmain() {
    using O = Overview;
    CHECK(O::WhenLost(false, 0.2, false, 0) == O::kTakeBack && O::WhenLost(true, 0.8, false, 3) == O::kTakeBack);  // The app before it, or one from the side.
    CHECK(O::WhenLost(true, 5, false, 0) == O::kLeave);     // Another app was chosen.
    CHECK(O::WhenLost(true, 5, true, 1) == O::kTakeBack);   // One that only watches.
    CHECK(O::WhenLost(true, 5, true, 12) == O::kWait);      // No fight that never ends.
    CHECK(O::WhenLost(false, 5, false, 12) == O::kWait);    // It never got it: open until something is clicked.

    CHECK(!windows::IsUnseen(Make(0, 200, 100)));
    CHECK(windows::IsUnseen(Make(0, 0, 0)) && windows::IsUnseen(Make(0, 200, 100, L"RzMonitorForegroundWindow")) && windows::IsUnseen(Make(0, 200, 100, L"One", -9000)));
    HWND clear = Make(WS_EX_LAYERED, 200, 100);
    SetLayeredWindowAttributes(clear, 0, 0, LWA_ALPHA);
    CHECK(windows::IsUnseen(clear));
    ShowWindow(clear, SW_HIDE);
    CHECK(windows::IsUnseen(clear));

    // A real one, from which the keyboard is taken twice.
    g_testDraw = true;
    Overview all;
    HWND other = Make(0, 300, 200), before = Make(0, 100, 100);
    std::vector<Overview::One> list(1);
    list[0].window = other, list[0].title = L"One", list[0].place = {50, 50, 350, 250};
    const RECT screen{0, 0, 1000, 700};
    CHECK(all.Open(std::move(list), screen, screen, 1, before));
    auto run = [&](double seconds) {
        for (const double until = Seconds() + seconds; Seconds() < until; Sleep(8)) {
            MSG m;
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&m);
                DispatchMessageW(&m);
            }
            all.Step(0.016f);
        }
    };
    run(0.3);
    SetForegroundWindow(before);  // Like the control center, when it gives it back.
    run(0.6);
    CHECK(all.IsOpen() && GetForegroundWindow() == all.Window());
    run(0.6);
    SetForegroundWindow(other);  // Later that's someone's wish.
    run(0.5);
    CHECK(!all.IsOpen());
    all.Destroy();
    printf("overview: ok\n");
}
