// Icon styles, the colors behind the music, the microphone and the old name.
#include "../src/shell/icon_styles.h"
#include "../src/shell/status.h"
#include "../src/widgets/cover_art.h"

static int g_failed = 0;
#define CHECK(x) ((x) ? (void)0 : (g_failed++, (void)std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x)))

// `plate` fills a rounded square, `sign` is what's in the middle of it.
template <class Plate, class Sign>
static IconImage Draw(Plate plate, Sign sign) {
    IconImage icon;
    icon.size = 256;
    icon.pixels.resize(256 * 256);
    for (int y = 0; y < 256; y++) {
        for (int x = 0; x < 256; x++) {
            uint32_t p = sign(x, y);
            if (!p) {
                const float u = std::max(0.0f, std::fabs(x - 127.5f) - 70), v = std::max(0.0f, std::fabs(y - 127.5f) - 70);
                p = std::hypot(u, v) < 50 ? plate(x, y) : 0;
            }
            icon.pixels[(size_t)y * 256 + x] = p;
        }
    }
    return icon;
}
static uint32_t Middle(const icon_styles::Glyph& g, float x, float y) { return g.pixels[(size_t)(y * g.size) * g.size + (size_t)(x * g.size)]; }

int wmain() {
    using namespace icon_styles;
    const auto nothing = [](int, int) { return 0u; };
    const auto bar = [](int x, int y) { return x > 78 && x < 178 && y > 78 && y < 178 && !(x > 108 && x < 148 && y > 108 && y < 148) ? 0xFFFFFFFFu : 0u; };
    const auto blue = [](int, int y) { return 0xFF000000u | (uint32_t)(30 + y / 8) << 16 | (uint32_t)(90 + y / 6) << 8 | 240u; };

    // A white ring on blue: only the ring is left, and as large as it can be.
    Glyph g = Cut(Draw(blue, bar), false);
    CHECK(g.hadPlate && g.size == 192);
    CHECK((Middle(g, 0.1f, 0.5f) >> 24) > 240 && (Middle(g, 0.1f, 0.5f) & 255) > 235);
    CHECK((Middle(g, 0.5f, 0.5f) >> 24) < 10);
    // In the dark look it takes over the blue.
    g = Cut(Draw(blue, bar), true);
    CHECK((Middle(g, 0.1f, 0.5f) & 255) > 220 && (Middle(g, 0.1f, 0.5f) >> 16 & 255) < 90);
    // A black sign on white can be seen on black.
    g = Cut(Draw([](int, int) { return 0xFFFFFFFFu; }, [&](int x, int y) { return bar(x, y) ? 0xFF000000u : 0u; }), true);
    CHECK(g.hadPlate && (Middle(g, 0.1f, 0.5f) & 255) > 70);
    // Without a plate it's the whole thing.
    g = Cut(Draw(nothing, bar), false);
    CHECK(!g.hadPlate && (Middle(g, 0.1f, 0.5f) >> 24) > 240 && g.scale > 0.7f);
    // One color all over has nothing on it.
    g = Cut(Draw(blue, nothing), false);
    CHECK(!g.hadPlate && !g.pixels.empty());
    // Nothing at all doesn't break it.
    g = Cut(Draw(nothing, nothing), true);
    CHECK(g.pixels.empty());
    for (uint32_t p : Cut(Draw(blue, bar), true).pixels) {
        const uint32_t a = p >> 24;
        if ((p & 255) > a || (p >> 8 & 255) > a || (p >> 16 & 255) > a) {
            CHECK(!"premultiplied");
            break;
        }
    }

    // White has to be readable on the colors of any cover.
    Cover cover;
    cover.size = 64;
    for (uint32_t color : {0x00FFFFFFu, 0x00FFEE22u, 0x0066FFFFu, 0x00000000u, 0x00FF2020u}) {
        cover.pixels.assign(64 * 64, color);
        const auto mood = music::Mood(&cover);
        CHECK(mood.size() == 48 * 48);
        const uint32_t p = mood[48 * 24 + 24];
        CHECK((p >> 16 & 255) * 0.3f + (p >> 8 & 255) * 0.59f + (p & 255) * 0.11f < 135);
    }
    CHECK(music::Mood(nullptr).size() == 48 * 48);

    // A song that's repeated starts again, also when its app doesn't say so.
    MusicState song{true, true, true, L"Song", L"Someone", 170, 180, 100};
    CHECK(song.Now(105) == 175 && song.Now(111) == 180 && std::fabs(song.Now(130) - 20) < 0.001 && std::fabs(song.Now(310) - 20) < 0.001);
    song.playing = false;
    CHECK(song.Now(130) == 170);

    CHECK(microphone::PathOf(L"C:#Apps#Some App.exe") == L"C:\\Apps\\Some App.exe");
    CHECK(microphone::NameOfPackage(L"Microsoft.WindowsCamera_8wekyb3d8bbwe") == L"Windows Camera");
    CHECK(microphone::NameOfPackage(L"Zoom_abc") == L"Zoom");
    CHECK(microphone::IsMixer(L"C:#Program Files (x86)#VB#Voicemeeter#voicemeeterpro.exe") && !microphone::IsMixer(L"C:#Discord#Discord.exe"));
    WCHAR own[MAX_PATH];
    GetModuleFileNameW(nullptr, own, MAX_PATH);
    CHECK(microphone::Runs(own) && !microphone::Runs(L"C:\\nobody has this.exe"));

    // The settings from before the new name.
    WCHAR temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    const std::filesystem::path root = std::wstring(temp) + L"furtheris-legacy", from = root / L"Tafla", to = root / L"Furtheris";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(from / L"notes");
    std::filesystem::create_directories(from / L"inside");
    auto write = [](const std::filesystem::path& path, std::string text) { std::ofstream(path, std::ios::binary) << text; };
    auto read = [](const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), {});
    };
    write(from / L"pins.txt", "tafla:files\r\nC:\\Tafla\\a.exe\r\n");
    write(from / L"settings.ini", std::string("t\0a\0f\0l\0a\0:\0b\0", 14));
    write(from / L"notes" / L"mine.txt", "tafla:files");
    write(from / L"inside" / L"x.dll", "x");
    write(from / L"dock.state", "x");
    legacy::Copy(from.wstring(), to.wstring());
    CHECK(read(to / L"pins.txt") == "furtheris:files\r\nC:\\Tafla\\a.exe\r\n");
    CHECK(read(to / L"settings.ini") == std::string("f\0u\0r\0t\0h\0e\0r\0i\0s\0:\0b\0", 22));
    CHECK(read(to / L"notes" / L"mine.txt") == "tafla:files");
    CHECK(!std::filesystem::exists(to / L"inside") && !std::filesystem::exists(to / L"dock.state") && std::filesystem::exists(from / L"pins.txt"));
    // Only once.
    write(from / L"pins.txt", "other");
    legacy::Copy(from.wstring(), to.wstring());
    CHECK(read(to / L"pins.txt").starts_with("furtheris"));
    std::filesystem::remove_all(root);

    std::puts(g_failed ? "looks: FAILED" : "looks: ok");
    return g_failed;
}
