// The glass digits of the clock, and the shapes and the blur of the cursor.
#include "../src/cursor/motion.h"
#include "../src/widgets/clock_face.h"

static int failed = 0;
static void Check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAILED %s\n", what);
        failed++;
    }
}

int wmain() {
    // A disk of radius 60 in the middle of 200 x 200.
    const int n = 200;
    std::vector<float> cover(n * n);
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            cover[y * n + x] = std::clamp(60.5f - std::hypot(x - 99.5f, y - 99.5f), 0.0f, 1.0f);
        }
    }
    const auto d = Relief::Distances(cover, n, n);
    float worst = 0;
    for (int x = 0; x < n; x++) {
        worst = std::max(worst, std::fabs(d[100 * n + x] - (std::hypot(x - 99.5f, 0.5f) - 60)));
    }
    Check(worst < 0.6f, "distances");
    const Relief r = Relief::Make(cover, n, n, 9);
    auto at = [&](int x) { return r.texels[100 * n + x]; };
    Check(at(100).distance < 0 && at(5).distance > 0, "inside is negative");
    Check(at(155).bevelX > 12000 && at(44).bevelX < -12000, "the bevel points out");
    Check(std::abs(at(100).bevelX) < 600, "flat in the middle");
    // A square gets round corners, and keeps its sides.
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            cover[y * n + x] = x >= 50 && x < 150 && y >= 50 && y < 150;
        }
    }
    const Relief square = Relief::Make(cover, n, n, 12);
    Check(square.texels[51 * n + 51].distance > 0, "round corner");
    Check(square.texels[100 * n + 52].distance < 0 && square.texels[100 * n + 47].distance > 0, "straight side");

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Relief::Text({L"9"});  // Loads the fonts.
    const double start = Seconds();
    const Relief text = Relief::Text({L"10:09"});
    std::printf("digits: %d x %d in %.0f ms\n", text.width, text.height, (Seconds() - start) * 1000);
    Check(text.width > 300 && text.height == 296, "text");
    Check(Relief::Text({L"10", L"09"}).height > 500, "two lines");

    g_settings = Settings();
    g_settings.clock = true;
    SYSTEMTIME t{2026, 12, 4, 24, 10, 9, 36, 0};
    for (int look = 0; look < clock_face::kLooks; look++) {
        g_settings.clockLook = look;
        ClockFace face;
        Check(face.Set(t, 1.5f) && !face.Set(t, 1.5f), "changes once");
        const SIZE size = face.Size();
        const D2D_RECT_F c = face.Content();
        Check(size.cx > 200 && size.cy > 200 && c.right < size.cx && c.bottom < size.cy && c.left > 0, "size");
        g_settings.clockSize = 300;
        face.Set(t, 1.5f);
        Check(face.Size().cx > size.cx * 3 / 2, "twice as big");
        g_settings.clockSize = 150;
    }

    using namespace cursor;
    for (int i = 0; i < (int)Shape::Count; i++) {
        const auto shape = BakeShape((Shape)i);
        size_t inside = 0;
        for (auto& texel : shape) {
            inside += texel.distance < 0;
        }
        Check(inside > 1200 && inside < shape.size() / 2, "cursor shape");
    }
    GlassConstants c{};
    c.scale = 56;
    Trail trail;
    for (int i = 0; i <= 10; i++) {
        trail.Add({i * 40, i * 10}, i * 0.004, 1, 0.04f);
    }
    RECT area = trail.Fill(c, 0.040, 0.6f, 0.04f);
    Check(c.pathCount > 20 && area.left < -300 && area.right == 0, "motion blur");
    trail.Fill(c, 1.0, 0.6f, 0.04f);
    Check(c.pathCount == 0, "the blur ends");
    std::puts(failed ? "clock: FAILED" : "clock: ok");
    return failed;
}
