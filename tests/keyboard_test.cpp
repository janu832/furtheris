// What was just opened stays open although something else gets the keyboard, until
// something else is chosen.
#include "../src/core/base.h"
#include "../src/core/lang.h"
#include <shlwapi.h>

#include "../src/core/settings.h"
#include "../src/shell/keyboard.h"

#define CHECK(x) if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); return 1; }

int wmain() {
    using K = KeyboardKeeper;
    CHECK(K::WhenLost({.since = 0.5}) == K::kTakeBack && K::WhenLost({.since = 0.5, .had = true, .claims = 3}) == K::kTakeBack);
    CHECK(K::WhenLost({.since = 5, .had = true}) == K::kLeave);                    // Another app was chosen, by keys.
    CHECK(K::WhenLost({.since = 0.1, .elsewhere = true}) == K::kLeave);            // Or by a click, also right away.
    CHECK(K::WhenLost({.since = 0.5, .pressed = true, .had = true}) == K::kLeave);  // Something in it was clicked that opens an app.
    CHECK(K::WhenLost({.since = 0.5, .ours = true, .had = true}) == K::kLeave);
    CHECK(K::WhenLost({.since = 5, .unseen = true, .had = true, .claims = 1}) == K::kTakeBack);
    CHECK(K::WhenLost({.since = 5, .same = true, .had = true, .claims = 12}) == K::kWait);  // It doesn't give in, but wasn't chosen.
    CHECK(K::WhenLost({.since = 5, .claims = 12}) == K::kWait);

    // A real window, from which the keyboard is taken.
    auto make = [] { return CreateWindowExW(0, L"Static", L"One", WS_POPUP | WS_VISIBLE, 50, 50, 200, 100, nullptr, nullptr, nullptr, nullptr); };
    auto wait = [](int ms) {
        for (const ULONGLONG until = GetTickCount64() + ms; GetTickCount64() < until; Sleep(5)) {
            for (MSG msg; PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&msg);
        }
    };
    auto give = [&](HWND to) {
        SetForegroundWindow(to);
        for (int i = 0; i < 50 && GetForegroundWindow() != to; i++) wait(20);
        return GetForegroundWindow() == to;
    };
    HWND own = make();
    SetForegroundWindow(own);
    K keeper;
    keeper.Opened();
    CHECK(!keeper.Look(own));
    // By a window of another program, as often as it's taken back.
    STARTUPINFOW start{sizeof(start)};
    PROCESS_INFORMATION program{};
    WCHAR line[] = L"notepad.exe";
    CHECK(CreateProcessW(nullptr, line, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &program));
    HWND thief = nullptr;
    for (int i = 0; i < 100 && !thief; i++) {
        Sleep(50);
        thief = FindWindowW(L"Notepad", nullptr);
    }
    CHECK(thief);
    wait(300);
    CHECK(give(own));
    keeper.Opened();
    for (int i = 0; i < 2; i++) {
        CHECK(give(thief));
        for (int k = 0; k < 5 && GetForegroundWindow() != own; k++) {
            CHECK(!keeper.Look(own));
            wait(60);
        }
        CHECK(GetForegroundWindow() == own);
        CHECK(!keeper.Look(own));
    }
    TerminateProcess(program.hProcess, 0);
    HWND other = make();
    wait(400);
    SetForegroundWindow(other);
    CHECK(GetForegroundWindow() == other && keeper.Look(own));  // Another one of ours.
    printf("OK\n");
    return 0;
}
