#include "../src/shell/dock_layout.h"
#include <cstdio>
#include <cstdlib>
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

int main() {
    DockMetrics m;
    std::vector<float> w(14, 1.0f), p(14, 1.0f);
    const float center = 1000;
    DockLayout rest = LayoutDock(m, w, p, center, 0, 0);
    CHECK(std::fabs(rest.right - rest.left - (2 * m.pad + 14 * m.icon + 13 * m.gap)) < 0.01f);
    CHECK(std::fabs((rest.left + rest.right) / 2 - center) < 0.01f);

    for (float amount : {0.0f, 0.3f, 1.0f}) {
        for (float c = rest.left - 100; c < rest.right + 100; c += 0.5f) {
            DockLayout l = LayoutDock(m, w, p, center, c, amount);
            // Nothing overlaps or changes order.
            float x = l.left;
            for (auto& s : l.slots) {
                CHECK(s.left > x && s.right > s.left);
                CHECK(s.Width() <= m.icon * m.magnify + 0.01f && s.Width() >= m.icon - 0.01f);
                x = s.right;
            }
            CHECK(l.right > x);
            // The same item is under the cursor with and without magnification.
            CHECK(DockHit(l, c) == DockHit(rest, c));
        }
    }
    // The icon under the cursor gets close to the full size.
    float middle = (rest.slots[6].left + rest.slots[6].right) / 2;
    CHECK(LayoutDock(m, w, p, center, middle, 1).slots[6].Width() > m.icon * m.magnify * 0.97f);
    // The panel keeps its width while the cursor moves along the middle.
    float a = 0;
    for (float c = rest.left + m.range + 1; c < rest.right - m.range - 1; c++) {
        DockLayout l = LayoutDock(m, w, p, center, c, 1);
        if (a) CHECK(std::fabs(l.right - l.left - a) < 0.05f);
        a = l.right - l.left;
    }
    // An item that isn't there yet takes no space.
    p[3] = 0;
    DockLayout without = LayoutDock(m, w, p, center, 0, 0);
    CHECK(std::fabs((rest.right - rest.left) - (without.right - without.left) - m.icon - m.gap) < 0.01f);
    CHECK(DockHit(LayoutDock(m, {}, {}, center, 0, 0), center) == -1);
    CHECK(DockTarget(rest, -5000) == 0);
    CHECK(DockTarget(rest, 5000) == 13);
    for (int i = 0; i < 14; i++) {
        CHECK(DockTarget(rest, (rest.slots[i].left + rest.slots[i].right) / 2) == i);
    }
    std::puts("layout: ok");
}
