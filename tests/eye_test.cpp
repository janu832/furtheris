// What the glass looks at when it looks past our windows.
#include <cstdio>
#include <set>

#include "../src/glass/capture.h"

#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static bool Has(const RECT& a, const RECT& b) { return a.left <= b.left && a.top <= b.top && a.right >= b.right && a.bottom >= b.bottom; }

int wmain() {
    std::set<std::pair<LONG, LONG>> sizes;
    const LONG screens[][2] = {{1920, 1080}, {2560, 1440}, {1366, 768}, {1080, 1920}};
    for (auto& [w, h] : screens) {
        sizes.clear();
        for (LONG x = -100; x < w; x += 37) {
            for (LONG y = -100; y < h; y += 41) {
                for (LONG size : {1L, 60L, 250L, 700L, 5000L}) {
                    const RECT r{std::max(0L, x), std::max(0L, y), std::min(w, x + size + 100), std::min(h, y + size + 100)};
                    const RECT l = LookFor(r, w, h);
                    CHECK(Has(l, r) && Has(RECT{0, 0, w, h}, l));
                    sizes.insert({l.right - l.left, l.bottom - l.top});
                }
            }
        }
        CHECK(sizes.size() <= 20);  // Each keeps memory.
    }
    // The bar and the dock aren't one, but the icons on the dock are.
    std::vector<RECT> looks{{0, 0, 1920, 38}, {600, 980, 1300, 1080}, {620, 970, 700, 1060}, {1200, 970, 1290, 1060}, {900, 0, 1100, 40}};
    MergeLooks(looks);
    const RECT bar{0, 0, 1920, 40}, dock{600, 970, 1300, 1080};
    CHECK(looks.size() == 2 && Has(looks[0], bar) && Has(looks[1], dock));
    looks = {{0, 0, 10, 10}};
    MergeLooks(looks);
    CHECK(looks.size() == 1);
    std::puts("eye: ok");
}
