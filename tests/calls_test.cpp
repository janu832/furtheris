// The voice channel in Discord: what its buttons are called, and its window read by
// what's made for screen readers.
#include "../src/shell/calls.h"

#define CHECK(x) if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); return 1; }

int wmain() {
    using namespace calls;
    CHECK(IsDiscord(L"C:\\Users\\a\\AppData\\Local\\Discord\\app-1.0.9275\\Discord.exe") && IsDiscord(L"D:\\discordcanary.EXE") && !IsDiscord(L"C:\\Discord\\Update.exe") && !IsDiscord(L""));
    CHECK(Which(L"Mute") == kMute && Which(L"Unmute") == kUnmute && Which(L"Disconnect") == kLeave && Which(L"Mute Channel") == kOther && Which(L"") == kOther);
    std::wstring channel, server;
    CHECK(Split(L"General / Our server", channel, server) && channel == L"General" && server == L"Our server");
    CHECK(Split(L"a / b / c", channel, server) && channel == L"a / b" && server == L"c");
    CHECK(!Split(L"General", channel, server) && !Split(L" / x", channel, server) && !Split(L"x / ", channel, server));
    CHECK(IsChannel(L"General (voice channel), 2 users", L"General") && !IsChannel(L"General 2 (voice channel)", L"General") && !IsChannel(L"General", L"General") && !IsChannel(L"x (voice channel)", L""));
    CHECK(WindowOf(L"C:\\nothing\\Discord.exe") == nullptr);
    {
        MuteGuess g;
        CHECK(g.Now(0, true, 1) == 0 && g.Now(-1, true, 1) == -1);
        // In the background it goes on telling the old, for as long as it takes.
        g.Pressed(1);
        CHECK(g.Now(0, false, 2) == 1 && g.Now(0, false, 60) == 1 && g.Now(-1, false, 61) == 1);
        CHECK(g.Now(1, true, 62) == 1 && g.Now(0, true, 63) == 0);  // Drawn, and then switched in Discord.
        // There and back.
        g.Pressed(1);
        CHECK(g.Now(0, false, 70) == 1);
        g.Pressed(0);
        CHECK(g.Now(0, false, 71) == 0 && g.Now(1, false, 72) == 1);
        // A click that did nothing.
        g.Pressed(0);
        CHECK(g.Now(1, false, 80) == 0 && g.Now(1, true, 81) == 0 && g.Now(1, true, 84) == 1);
    }
    Watcher watcher;
    watcher.ToggleMute();  // Without a call there's nothing to switch.
    CHECK(!watcher.Get().on && watcher.Get().muted == -1);
    watcher.Start();
    Sleep(300);
    CHECK(!watcher.Get().on);
    watcher.Stop();
    printf("ok\n");
}
