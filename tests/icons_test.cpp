// The icons that Furtheris comes with: which app each is for, and how the styles color them.
#include "../src/core/base.h"
#include "../src/apps/apps.h"

#define CHECK(x) if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); return 1; }

int wmain() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    using namespace icon_set;
    for (size_t i = 1; i < std::size(kNames); i++) CHECK(wcscmp(kNames[i - 1], kNames[i]) < 0);  // Their numbers follow from this.
    CHECK(Core(L"Wi-Fi") == L"wifi" && Core(L"Activity Monitor") == L"activitymonitor" && Core(L"Źródło") == L"zrodlo");
    CHECK(Number(L"about") == kFirst && Number(L"wifi") == kFirst + (int)std::size(kNames) - 1 && Number(L"chrome") == 0);
    CHECK(!Resource(kFirst) && !LoadFromSet(kFirst, 64));  // They aren't in the tests, and that's no problem.

    // A white dot on blue, with round corners.
    IconImage icon; icon.size = 128; icon.fullBleed = true; icon.pixels.resize(128 * 128);
    for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) {
        const float u = std::max(std::fabs(x - 63.5f) - 36, 0.0f), v = std::max(std::fabs(y - 63.5f) - 36, 0.0f);
        icon.pixels[y * 128 + x] = std::hypot(u, v) > 28 ? 0 : std::hypot(x - 63.5f, y - 63.5f) < 30 ? 0xFFFFFFFF : 0xFF2060F0;
    }
    const auto glassy = icon_styles::Glassy(icon);
    const uint32_t middle = glassy.pixels[64 * 128 + 64], plate = glassy.pixels[64 * 128 + 14];
    CHECK(glassy.hadPlate && glassy.scale == 1 && middle >> 24 > 250 && plate >> 24 > 140 && plate >> 24 < 215);  // Glass shows through.
    CHECK((plate & 255) > (plate >> 16 & 255) * 3 && (plate & 255) <= plate >> 24);  // Still blue, and premultiplied.
    const auto white = icon_styles::Cut(icon, false), dark = icon_styles::Cut(icon, true);
    const uint32_t w = white.pixels[(size_t)white.size * white.size / 2 + white.size / 2], d = dark.pixels[(size_t)dark.size * dark.size / 2 + dark.size / 2];
    CHECK(white.hadPlate && (w >> 16 & 255) == (w & 255) && w >> 24 > 250 && (d & 255) > (d >> 16 & 255) * 3);

    // Black on white becomes white on the dark.
    for (uint32_t& p : icon.pixels) p = p == 0xFFFFFFFF ? 0xFF101010 : p ? 0xFFF4F4F4 : 0;
    const auto black = icon_styles::Cut(icon, true);
    // A folder fills nearly all of its square, but its color isn't a background.
    std::vector<uint32_t> px(256 * 256);
    for (int y = 24; y < 232; y++) {
        for (int x = 8; x < 248; x++) {
            const bool there = y >= 44 || x < 120, clip = y > 160 && x > 62 && x < 194;
            px[(size_t)y * 256 + x] = !there ? 0 : clip ? 0xFF1C7FD0 : y < 70 ? 0xFFDC9E21 : 0xFFFFD060;
        }
    }
    const auto folder = PrepareIcon(256, 256, px);
    CHECK(folder && !icon_styles::Look(*folder, 2).hadPlate);
    CHECK(black.hadPlate && (black.pixels[(size_t)black.size * black.size / 2 + black.size / 2] & 255) > 190);

    // Colored ones are dark in the dark theme, unless that's turned off.
    g_settings.iconStyle = icon_styles::kColor; g_settings.iconDark = true; g_settings.theme = 2; g_settings.Apply();
    CHECK(IsDark() && icon_styles::Current() == icon_styles::kDark);
    g_settings.iconDark = false; CHECK(icon_styles::Current() == icon_styles::kColor);
    g_settings.iconDark = true; g_settings.theme = 1; g_settings.Apply(); CHECK(!IsDark() && icon_styles::Current() == icon_styles::kColor);
    g_settings.iconStyle = icon_styles::kTinted; g_settings.theme = 2; g_settings.Apply(); CHECK(icon_styles::Current() == icon_styles::kTinted);

    // A face: the light half is bright, the other isn't, and lines turn around.
    IconImage face; face.size = 64; face.fullBleed = true; face.drawing = IconImage::kFace; face.pixels.resize(64 * 64);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) face.pixels[y * 64 + x] = (x == 16 || x == 48) && y > 20 && y < 30 ? 0xFF000000 : x < 32 ? 0xFF1E9BF5 : 0xFFFFFFFF;
    const auto turned = icon_styles::Cut(face, false);
    auto alpha = [&](int x, int y) { return turned.pixels[y * 64 + x] >> 24; };
    CHECK(turned.scale == 1 && alpha(40, 40) > 230 && alpha(10, 40) < 60 && alpha(16, 25) > 230 && alpha(48, 25) < 60);

    // A small icon in a thin frame is only the small icon, and a ring with something in it stays.
    std::vector<uint32_t> framed(256 * 256), ring(256 * 256);
    for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) {
        const int e = std::max(std::abs(2 * x - 255), std::abs(2 * y - 255)); const bool middle = x >= 104 && x < 152 && y >= 104 && y < 152; const double d = std::hypot(x - 127.5, y - 127.5);
        framed[y * 256 + x] = middle ? 0xFF2040C0 : e > 245 && e < 251 ? 0xFFC0C0C0 : 0; ring[y * 256 + x] = middle ? 0xFF2040C0 : d > 118 && d < 122 ? 0xFFC0C0C0 : 0;
    }
    CHECK(PrepareIcon(256, 256, framed)->size == 48 && PrepareIcon(256, 256, ring)->size > 230);

    const std::vector<uint32_t> four = {0xFF000000, 0xFFFFFFFF, 0xFFFFFFFF, 0xFF000000};
    CHECK((GlassIcons::Scale(four, 2, 1)[0] & 255) >= 127 && (GlassIcons::Scale(four, 2, 1)[0] & 255) <= 128 && GlassIcons::Scale(four, 2, 4)[0] == 0xFF000000);
    GlassLook look; look.style = icon_styles::kTinted; look.tint = {0.1f, 0.2f, 0.3f};
    CHECK(look.Ink().b > 0.9f && look.Ink().b > look.Ink().r);
    printf("ok\n");
}
