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
    Watcher watcher;
    watcher.ToggleMute();  // Without a call there's nothing to switch.
    CHECK(!watcher.Get().on && watcher.Get().muted == -1);
    watcher.Start();
    Sleep(300);
    CHECK(!watcher.Get().on);
    watcher.Stop();
    printf("ok\n");
}
