#include "../src/shell/window_shapes.h"
#include "../src/shell/units.h"
#include "../src/shell/clips.h"
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)
static std::wstring In(PCWSTR t) { auto a = units::Convert(t); return a ? a->text : L"-"; }
int wmain() {
    g_language = 1;
    const Box area{40, 60, 1880, 980};
    for (int n = 1; n < 24; n++) {
        std::vector<Box> all;
        for (int i = 0; i < n; i++) {
            const float w = 300.0f + 137 * i % 1500, h = 250.0f + 211 * i % 800, x = (float)(i * 97 % 900), y = (float)(i * 61 % 500);
            all.push_back({x, y, x + w, y + h});
        }
        const auto spread = SpreadWindows(all, area, 30, 34);
        for (int i = 0; i < n; i++) {
            const Box& a = spread[i];
            CHECK(a.W() > 20 && a.left >= area.left - 1 && a.right <= area.right + 1 && a.top >= area.top - 1 && a.bottom + 33 <= area.bottom + 1);
            CHECK(std::fabs(a.W() / a.H() - all[i].W() / all[i].H()) < 0.01f && a.W() <= all[i].W());
            for (int j = 0; j < i; j++) {
                const Box& b = spread[j];
                CHECK(a.left >= b.right || b.left >= a.right || a.top >= b.bottom || b.top >= a.bottom);
            }
        }
    }
    CHECK(SpreadWindows({}, area, 30, 34).empty());
    // Two next to each other stay in that order.
    auto two = SpreadWindows({{1000, 100, 1800, 700}, {50, 120, 850, 720}}, area, 30, 34);
    CHECK(two[1].right < two[0].left);

    const Box window{200, 100, 1000, 700};
    for (DockSide side : {DockSide::kBottom, DockSide::kLeft, DockSide::kRight}) {
        const Box goal = side == DockSide::kBottom ? Box{1300, 1010, 1342, 1040} : side == DockSide::kLeft ? Box{12, 800, 54, 830} : Box{1860, 800, 1902, 830};
        auto start = PullWindow(window, goal, 0, 40, side), end = PullWindow(window, goal, 1, 40, side);
        auto around = [](const std::vector<Strip>& strips) {
            Box b = strips[0].place;
            for (auto& s : strips) b = {std::min(b.left, s.place.left), std::min(b.top, s.place.top), std::max(b.right, s.place.right), std::max(b.bottom, s.place.bottom)};
            return b;
        };
        auto same = [](const Box& a, const Box& b) { return std::fabs(a.left - b.left) + std::fabs(a.top - b.top) + std::fabs(a.right - b.right) + std::fabs(a.bottom - b.bottom) < 0.5f; };
        CHECK(same(around(start), window) && same(around(end), goal));
        for (float t = 0; t <= 1; t += 0.05f) {
            for (auto& s : PullWindow(window, goal, t, 40, side)) CHECK(s.place.W() >= 0 && s.place.H() >= 0);
        }
    }
    const Box fit = FitInto({0, 0, 50, 50}, 1600, 1000);
    CHECK(std::fabs(fit.W() - 50) < 0.01f && std::fabs(fit.H() - 31.25f) < 0.01f && std::fabs(fit.top - 9.375f) < 0.01f);

    g_language = 2;
    CHECK(In(L"25 miles") == L"40.234 km");
    g_language = 1;
    CHECK(In(L"10 km") == L"6,214 mi" && In(L"10km to miles") == L"6,214 mi" && In(L"72 f") == L"22,222 °C" && In(L"100 °C na F") == L"212 °F");
    CHECK(In(L"3 lb w kg") == L"1,361 kg" && In(L"180 cm in ft") == L"5,906 ft" && In(L"1 200,5 g") == L"42,346 oz" && In(L"2 GB") == L"2048 MB");
    CHECK(In(L"5 mil") == L"8,047 km" && In(L"-40 c") == L"-40 °F" && In(L"60 mph") == L"96,561 km/h" && In(L"90 min") == L"1,5 h" && In(L"20 stopni c") == L"68 °F");
    for (PCWSTR bad : {L"10", L"km", L"", L"10 km kg", L"1.2.3 km", L"5 xyz", L"10 km to", L"word 5 km", L"10 km to mi now"}) CHECK(In(bad) == L"-");

    Clips clips;
    clips.Add(L"one"), clips.Add(L"two"), clips.Add(L"  \r\n"), clips.Add(L"one");
    CHECK(clips.All().size() == 2 && clips.All()[0].text == L"one" && clips.All()[1].text == L"two");
    for (int i = 0; i < 100; i++) clips.Add(Format(L"text %d", i));
    CHECK(clips.All().size() == Clips::kMost && clips.All()[0].text == L"text 99");
    {
        Clips large;
        for (wchar_t c = L'a'; c < L'a' + 20; c++) large.Add(std::wstring(200000, c));
        CHECK(large.All().size() == 7 && large.All()[0].text[0] == L'a' + 19);
    }
    CHECK(Clips::Line(L"  a\r\n\tb  c ") == L"a b c ");
    std::puts("shapes: ok");
}
