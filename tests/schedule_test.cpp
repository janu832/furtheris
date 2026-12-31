#include "../src/core/schedule.h"
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)
using namespace schedule;
static long long At(int y, int mo, int d, int h = 0, int m = 0) { SYSTEMTIME t{}; t.wYear = (WORD)y, t.wMonth = (WORD)mo, t.wDay = (WORD)d, t.wHour = (WORD)h, t.wMinute = (WORD)m; return Wall(t); }
static bool Is(PCWSTR typed, PCWSTR left, long long due, bool timed) {
    std::wstring text = typed; long long d = 0; bool t = false;
    const bool took = TakeDate(text, At(2026, 12, 25, 10, 30), d, t);  // A Friday.
    if (text != left || (took ? d : 0) != due || t != timed) { std::printf("%s -> %s %lld %d\n", Utf8(typed).c_str(), Utf8(text).c_str(), d - At(2026, 12, 25), t); return false; }
    return true;
}
int wmain() {
    g_language = 1;
    const long long wall = At(2026, 12, 25, 10, 30);
    CHECK(FromWall(wall).wHour == 10 && FromWall(wall).wDayOfWeek == 5 && Midnight(wall) == At(2026, 12, 25));
    Alarm a{7, 30, 0, true, L""};
    CHECK(a.Next(wall) == At(2026, 12, 26, 7, 30));
    a.hour = 11; CHECK(a.Next(wall) == At(2026, 12, 25, 11, 30));
    a.days = 1; CHECK(a.Next(wall) == At(2026, 12, 28, 11, 30));        // Monday.
    a.days = 16; CHECK(a.Next(At(2026, 12, 25, 11, 30)) == At(2027, 1, 1, 11, 30));  // Not the same one again.

    CHECK(Is(L"jutro 15:00 zadzwonić do mamy", L"zadzwonić do mamy", At(2026, 12, 26, 15), true));
    CHECK(Is(L"Zadzwonić o 9", L"Zadzwonić", At(2026, 12, 26, 9), true) && Is(L"Call mum at 5pm", L"Call mum", At(2026, 12, 25, 17), true));
    CHECK(Is(L"Rower w sobotę", L"Rower", At(2026, 12, 26), false) && Is(L"piątek sprzątanie", L"sprzątanie", At(2027, 1, 1), false));
    CHECK(Is(L"Kup 3 jajka", L"Kup 3 jajka", 0, false) && Is(L"jutro", L"jutro", 0, false) && Is(L"mecz 2:1", L"mecz 2:1", 0, false));
    // Days with a month, as the widget that counts down asks for them.
    CHECK(Is(L"1 lipca Wakacje", L"Wakacje", At(2027, 7, 1), false) && Is(L"July 1 Holidays", L"Holidays", At(2027, 7, 1), false) && Is(L"1st july 2028 Trip", L"Trip", At(2028, 7, 1), false));
    CHECK(Is(L"25 grudnia Święta", L"Święta", At(2026, 12, 25), false) && Is(L"Urodziny Oli 24 grudnia", L"Urodziny Oli", At(2027, 12, 24), false) && Is(L"Matura 5 maja 2027 o 9", L"Matura", At(2027, 5, 5, 9), true));
    CHECK(Is(L"1.07 Wakacje", L"Wakacje", At(2027, 7, 1), false) && Is(L"Egzamin 14.06.2027 10:00", L"Egzamin", At(2027, 6, 14, 10), true) && Is(L"29 lutego Przestępny", L"Przestępny", At(2028, 2, 29), false));
    CHECK(Is(L"Kup 2.05 kg mąki", L"Kup 2.05 kg mąki", 0, false) && Is(L"31 kwietnia nic", L"31 kwietnia nic", 0, false) && Is(L"Prezent dla Maja", L"Prezent dla Maja", 0, false) && Is(L"3.99 zł", L"3.99 zł", 0, false));

    Ringer r;
    r.clocks.alarms = {{10, 31, 0, true, L"Pobudka"}, {10, 31, 0, false, L"Nie"}};
    const int id = r.clocks.AddTimer(60000, L"Makaron", 1000);
    r.reminders.all = {{1, 1, L"Lek", L"", wall + 60, true}, {2, 1, L"Bez godziny", L"", At(2026, 12, 25), false}};
    CHECK(r.Due(2000, wall).empty());
    auto rings = r.Due(61000, wall + 60);
    CHECK(rings.size() == 3 && rings[0].title == L"Makaron" && rings[1].title == L"Pobudka" && rings[1].text == L"10:31" && rings[2].title == L"Lek");
    CHECK(r.clocksChanged && r.remindersChanged && !r.clocks.alarms[0].on && r.clocks.timers.empty() && r.Due(62000, wall + 61).empty());
    // Paused, and going on later.
    const int two = r.clocks.AddTimer(90000, L"", 0);
    CHECK(id == 1 && two == 1);
    r.clocks.Toggle(two, 30000); CHECK(r.clocks.Find(two)->Left(99999999) == 60000);
    r.clocks.Toggle(two, 100000); CHECK(r.clocks.Find(two)->endsAt == 160000);
    r.clocks.watch = {5, 7, {1, 2, 3}}; r.clocks.cities = {L"tokyo"};
    Clocks again; again.Read(r.clocks.Write());
    CHECK(again.Write() == r.clocks.Write() && again.watch.laps.size() == 3 && again.alarms[0].name == L"Pobudka" && again.cities[0] == L"tokyo");
    Reminders same; same.Read(r.reminders.Write()); CHECK(same.Write() != "" && same.all.size() == 2 && same.all[0].rung && same.all[0].text == L"Lek" && same.lists.size() == 1);
    CHECK(Long(59000) == L"00:59" && Long(3661000) == L"1:01:01" && Long(900, true) == L"00:01");
    int zones = 0; SYSTEMTIME t;
    for (auto& city : Cities()) zones += TimeIn(city, t);
    std::printf("%d of %zu zones known\n", zones, Cities().size());
    std::puts("schedule: ok");
}
