#include "../src/frames/snap.h"
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

int wmain() {
    const RECT screen{0, 0, 2560, 1440}, work{0, 30, 2560, 1370};
    CHECK(SnapAt({1200, 700}, screen, 2, 200).kind == SnapZone::None);
    CHECK(SnapAt({1200, 1}, screen, 2, 200).kind == SnapZone::Maximize);
    CHECK(SnapAt({1200, 1439}, screen, 2, 200).kind == SnapZone::None);
    RECT r = SnapRect(SnapAt({0, 700}, screen, 2, 200), work);
    CHECK(r.left == 0 && r.top == 30 && r.right == 1280 && r.bottom == 1370);
    r = SnapRect(SnapAt({2559, 10}, screen, 2, 200), work);
    CHECK(r.left == 1280 && r.top == 30 && r.right == 2560 && r.bottom == 700);
    r = SnapRect(SnapAt({0, 1400}, screen, 2, 200), work);
    CHECK(r.left == 0 && r.top == 700 && r.right == 1280 && r.bottom == 1370);
    // A monitor to the left of the main one.
    CHECK(SnapAt({-1920, 500}, {-1920, 0, 0, 1080}, 2, 200).left == 0);
    CHECK(SnapAt({-1, 500}, {-1920, 0, 0, 1080}, 2, 200).left == 0.5f);
    std::puts("snapping: ok");
}
