#include "../src/shell/side_cards.h"
#include "../src/shell/side_list.h"
#include <cstdio>
#include <cstdlib>
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

// A desktop that does what it's told.
struct Desktop {
    SideList list;
    std::vector<SideList::Seen> all;
    HWND front = nullptr;
    std::vector<HWND> stubborn;

    static HWND W(int n) { return (HWND)(ULONG_PTR)(n * 16); }
    SideList::Seen& Get(HWND w) {
        for (auto& s : all) if (s.window == w) return s;
        std::abort();
    }
    void Open(int n, PCWSTR app) { all.insert(all.begin(), {W(n), app, false}); front = W(n); }
    void Front(HWND w) {
        auto s = Get(w);
        s.iconic = false;
        std::erase_if(all, [&](auto& o) { return o.window == w; });
        all.insert(all.begin(), s);
        front = w;
    }
    void Close(int n) { std::erase_if(all, [&](auto& o) { return o.window == W(n); }); if (front == W(n)) front = nullptr; }
    void Do(const SideList::Todo& todo) {
        for (HWND w : todo.send) {
            if (std::find(stubborn.begin(), stubborn.end(), w) == stubborn.end()) {
                Get(w).iconic = true;
                if (front == w) front = nullptr;
            }
        }
        for (HWND w : todo.bring) todo.front ? (void)(Get(w).iconic = false) : Front(w);
    }
    void Run(int looks = 20) { for (int i = 0; i < looks; i++) Do(list.Look(all, front)); }
    std::string Shown() { std::string t; for (int i = 1; i < 10; i++) for (auto& s : all) if (s.window == W(i) && !s.iconic) t += (char)('0' + i); return t; }
    // The side, by the top window of each.
    std::string Side() { std::string t; for (unsigned id : list.Side()) t += (char)('0' + (int)((ULONG_PTR)list.Waiting(id).front() / 16)); return t; }
};

int wmain() {
    // Turned: the side at the edge of the screen keeps its height, the other one gets lower.
    for (bool right : {false, true}) {
        for (float turn : {0.0f, 0.5f, 1.0f}) {
            const Box to{20, 300, 158, 390};
            const D3DMATRIX m = SideCards::Turned({148, 96}, to, turn, right);
            auto at = [&](float x, float y) {
                const float* a = (const float*)&m;
                const float w = x * a[3] + y * a[7] + a[15];
                return std::pair{(x * a[0] + y * a[4] + a[12]) / w, (x * a[1] + y * a[5] + a[13]) / w};
            };
            auto is = [](std::pair<float, float> p, float x, float y) { return std::fabs(p.first - x) < 0.02f && std::fabs(p.second - y) < 0.02f; };
            const float low = 90 * (1 - SideCards::kFar) * turn / 2, less = 138 * (1 - SideCards::kWide) * turn;
            const float l = right ? 148.0f : 0.0f, f = right ? 0.0f : 148.0f, edge = right ? to.right : to.left, far_ = right ? to.left + less : to.right - less;
            CHECK(is(at(l, 0), edge, to.top) && is(at(l, 96), edge, to.bottom));
            CHECK(is(at(f, 0), far_, to.top + low) && is(at(f, 96), far_, to.bottom - low));
        }
    }
    Desktop d;
    d.Open(1, L"mail"), d.Open(2, L"chat"), d.Open(3, L"web"), d.Open(4, L"web");
    d.Run();
    // Two windows of one app stay together, the others wait.
    CHECK(d.Shown() == "34" && d.Side().size() == 2 && d.list.Side().size() == 2);
    // A click: they change places.
    const std::string side = d.Side();
    const unsigned first = d.list.Side()[0];
    d.Do(d.list.Choose(first));
    d.Run();
    CHECK(d.Shown() == side.substr(0, 1) && d.Side()[1] == side[1] && d.list.Side().size() == 2);
    CHECK(d.list.Waiting(d.list.Side()[0]).size() == 2);
    // Alt+Tab to one that waits brings all of its app.
    d.Front(Desktop::W(3));
    d.Run();
    CHECK(d.Shown() == "34" && d.front == Desktop::W(3));
    // A new app takes over. It isn't sent away while it opens without the keyboard.
    d.Open(5, L"notes");
    d.front = Desktop::W(3);
    d.Run(3);
    CHECK(d.Shown() == "345");
    d.Front(Desktop::W(5));
    d.Run();
    CHECK(d.Shown() == "5" && d.list.Side().size() == 3);
    // A new window of an app that's used stays with it.
    d.Open(6, L"notes");
    d.Run();
    CHECK(d.Shown() == "56");
    // Put together, and they go and come together.
    unsigned web = 0;
    for (unsigned id : d.list.Side()) if (d.list.Waiting(id).size() == 2) web = id;
    d.Do(d.list.Join(web));
    d.Run();
    CHECK(d.Shown() == "3456" && d.list.IsMixed(d.list.Center()) && d.list.Side().size() == 2);
    d.Do(d.list.Choose(d.list.Side()[0]));
    d.Run();
    CHECK(d.Shown().size() == 1 && d.list.Side().size() == 2);
    unsigned mixed = 0;
    for (unsigned id : d.list.Side()) if (d.list.IsMixed(id)) mixed = id;
    CHECK(mixed && d.list.Waiting(mixed).size() == 4);
    d.list.Split(mixed);
    d.Run();
    CHECK(!d.list.IsMixed(mixed) && d.list.Side().size() == 3);
    // Minimized by hand: it's gone from here, and nothing comes instead.
    const std::string one = d.Shown();
    d.Get(d.front).iconic = true;
    d.front = nullptr;
    d.Run();
    CHECK(d.Shown().empty() && d.list.Center() == 0 && d.list.Side().size() == 4);
    d.Do(d.list.Choose(d.list.Side()[0]));
    d.Run();
    CHECK(!d.Shown().empty() && d.list.Side().size() == 3);
    // Closed ones leave.
    const int before = (int)d.list.Side().size();
    d.Close((int)((ULONG_PTR)d.list.Waiting(d.list.Side()[0]).front() / 16));
    if (d.list.Waiting(d.list.Side()[0]).size() == 1) d.Run();
    d.Run();
    CHECK((int)d.list.Side().size() <= before);
    // One that can't be sent away is only asked once.
    Desktop e;
    e.Open(1, L"admin"), e.Open(2, L"chat");
    e.stubborn = {Desktop::W(1)};
    int asked = 0;
    for (int i = 0; i < 60; i++) { auto todo = e.list.Look(e.all, e.front); asked += (int)todo.send.size(); e.Do(todo); }
    CHECK(asked == 1 && e.Shown() == "12" && e.list.Side().empty());
    // Minimized ones wait there too, and one that's minimized later goes there. They aren't
    // brought back by turning it off, as it wasn't us.
    Desktop m;
    m.Open(1, L"a"), m.Open(2, L"b"), m.Open(3, L"c"), m.Open(4, L"d");
    for (int i = 1; i < 4; i++) m.Get(Desktop::W(i)).iconic = true;
    m.Run();
    CHECK(m.Shown() == "4" && m.Side() == "321");
    m.Do(m.list.Choose(m.list.Side()[1]));
    m.Run();
    CHECK(m.Shown() == "2" && m.Side() == "341");
    m.Get(Desktop::W(2)).iconic = true, m.front = nullptr;
    m.Run();
    CHECK(m.Shown().empty() && m.Side() == "2341");
    CHECK(m.list.Clear() == std::vector<HWND>{Desktop::W(4)});
    // A film that filled the screen for a while is a window like others afterwards.
    Desktop v;
    v.Open(1, L"a"), v.Open(2, L"b"), v.Run();
    v.Get(Desktop::W(2)).fills = true, v.front = Desktop::W(2);
    v.Run();
    v.Open(3, L"c"), v.Run();
    CHECK(v.Shown() == "23");
    v.Get(Desktop::W(2)).fills = false;
    v.Run();
    CHECK(v.Shown() == "3");
    // Off: everything that was sent comes back, and nothing else.
    Desktop f;
    f.Open(1, L"a"), f.Open(2, L"b"), f.Open(3, L"c");
    f.Get(Desktop::W(1)).iconic = true;
    f.Run();
    const auto back = f.list.Clear();
    CHECK(back.size() == 1 && back[0] == Desktop::W(2) && f.list.Side().empty());
    std::puts("side: ok");
    return 0;
}
