// The small widgets: what they show, and what can be clicked on them.
// With a file name as an argument it also draws all of them, to look at.
#include "../src/core/base.h"
#include "../src/core/lang.h"
#include <wincodec.h>
#include <shlwapi.h>
#include <functional>

#include "../src/core/settings.h"
#include "../src/widgets/card_widget.h"

#define CHECK(x) if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); return 1; }

static bool Save(PCWSTR path, const std::function<void(Pen&)>& draw, int w, int h) {
    ComPtr<IWICImagingFactory> wic; ComPtr<IWICBitmap> bitmap; ComPtr<ID2D1RenderTarget> target;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    if (!wic || FAILED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap))) return false;
    D2D1_RENDER_TARGET_PROPERTIES props{}; props.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}; props.dpiX = props.dpiY = 96;
    if (FAILED(Ui::D2d()->CreateWicBitmapRenderTarget(bitmap.Get(), &props, &target))) return false;
    target->BeginDraw(); D2D1_COLOR_F back{0.36f, 0.45f, 0.60f, 1}; target->Clear(&back);
    { Pen pen(target.Get()); draw(pen); }
    if (FAILED(target->EndDraw())) return false;
    ComPtr<IStream> out; ComPtr<IWICBitmapEncoder> encoder; ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(SHCreateStreamOnFileEx(path, STGM_CREATE | STGM_WRITE, 0, TRUE, nullptr, &out)) || FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))) return false;
    encoder->Initialize(out.Get(), WICBitmapEncoderNoCache); encoder->CreateNewFrame(&frame, nullptr); frame->Initialize(nullptr);
    return SUCCEEDED(frame->WriteSource(bitmap.Get(), nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}

int wmain(int argc, WCHAR** argv) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    using namespace cards;
    Data d;
    d.now = {2026, 12, 5, 25, 18, 42, 7, 0};
    // The month starts on a Tuesday.
    CHECK(Month(d.now, 0).size() == 32 && Month(d.now, 0)[1] == 1 && Month(d.now, 6)[2] == 1);
    SYSTEMTIME leap{2028, 2, 2, 29, 1, 0, 0, 0};
    CHECK(Month(leap, 0).back() == 29);

    schedule::Reminders reminders;
    const long long wall = schedule::Wall(d.now), today = schedule::Midnight(wall);
    reminders.lists = {{1, 0, L"Dom"}, {2, 2, L"Praca"}};
    reminders.all = {{1, 1, L"Bez daty", L"", 0}, {2, 1, L"Jutro", L"", today + schedule::kDay}, {3, 2, L"Zadzwonić do Oli", L"", today + 20 * 3600, true}, {4, 1, L"Oddać książki", L"", today - schedule::kDay}, {5, 1, L"Zrobione", L"", today, false, true}};
    d.reminders = &reminders;
    bool only = false;
    auto todos = Todos(d, only);
    CHECK(only && todos.size() == 2 && todos[0].what->id == 4 && todos[0].late && todos[1].what->id == 3 && !todos[1].late);
    CHECK(PartAt(kReminders, kSmall, d, 24, 70) == kRow && PartAt(kReminders, kSmall, d, 24, 99) == kRow + 1 && PartAt(kReminders, kSmall, d, 24, 128) == kNothing && PartAt(kReminders, kLarge, d, 200, 78) == kNothing);
    const std::wstring before = Stamp(kReminders, kSmall, d, {});
    reminders.all[2].done = reminders.all[3].done = true;
    todos = Todos(d, only);
    CHECK(!only && todos.size() == 2 && todos[0].what->id == 2 && todos[1].what->id == 1 && Stamp(kReminders, kSmall, d, {}) != before);
    reminders.all[2].done = reminders.all[3].done = false;

    schedule::Clocks clocks;
    d.clocks = &clocks;
    CHECK(PartAt(kTimer, kSmall, d, 48, 65) == kPreset && PartAt(kTimer, kMedium, d, 52 + 78 * 3, 96) == kPreset + 3 && PartAt(kTimer, kLarge, d, 238, 262) == kPreset + 3);
    CHECK(CitiesOf(d).size() == 4);
    clocks.cities = {L"warsaw", L"nowhere"};
    CHECK(CitiesOf(d).size() == 4 && std::wstring(CitiesOf(d)[0]->id) == L"warsaw");

    Own own;
    CHECK(GoalOf(own, d.now).wall == today + 7 * schedule::kDay);
    own.config = Format(L"%lld|Wakacje", today + 30 * schedule::kDay);
    CHECK(GoalOf(own, d.now).name == L"Wakacje" && GoalOf(own, d.now).wall == today + 30 * schedule::kDay);

    // Pulled close to another one, it's held in line with it and a gap away.
    const RECT screen{0, 0, 1920, 1080}, free{0, 30, 1920, 1000};
    const std::vector<D2D_RECT_F> rest{{1000, 200, 1160, 360}};
    float x = 0, y = 0;
    D2D_RECT_F r{1181, 204, 1341, 364};
    Cards::Snap(r, rest, screen, free, 1, x, y);
    CHECK(r.left == 1178 && r.right == 1338 && r.top == 200 && x == 1169 && y == 200);
    r = {1400, 500, 1560, 660};
    Cards::Snap(r, rest, screen, free, 1, x, y);
    CHECK(r.left == 1400 && r.top == 500 && x == -1 && y == -1);
    r = {875, 700, 1035, 860};
    Cards::Snap(r, rest, screen, free, 1, x, y);
    CHECK(r.left == 880 && r.top == 700 && x == 960);

    // The eclipses of 2026 and 2027 were at a new or a full moon, to the hour.
    auto utc = [](int y, int mo, int da, int hour, int minute) { SYSTEMTIME t{(WORD)y, (WORD)mo, 0, (WORD)da, (WORD)hour, (WORD)minute, 0, 0}; return (double)schedule::Wall(t); };
    CHECK(std::fabs(MoonNext(utc(2026, 8, 1, 0, 0), 0) - utc(2026, 8, 12, 17, 37)) < 3600 && std::fabs(MoonNext(utc(2026, 8, 13, 0, 0), 180) - utc(2026, 8, 28, 4, 18)) < 3600);
    CHECK(std::fabs(MoonNext(utc(2027, 7, 20, 0, 0), 0) - utc(2027, 8, 2, 10, 5)) < 3600 && MoonNext(utc(2026, 8, 12, 20, 0), 0) > utc(2026, 9, 10, 0, 0));
    const Over over = OverAt(d.now, 0);
    CHECK(over.dayOfYear == 359 && over.daysOfYear == 365 && over.day > 0.77 && over.day < 0.79 && over.week > 0.68 && over.week < 0.69 && over.month < 0.80 && over.year < 0.985);
    CHECK(Space(182ULL << 30) == L"182 GB" && Space(2048ULL << 30) == L"2.0 TB" && Space(5ULL << 30) == L"5.0 GB");

    if (argc > 1) {
        d.disks = {{L"Windows", L"C:", 41ULL << 30, 476ULL << 30}, {L"Gry", L"D:", 402ULL << 30, 931ULL << 30}, {L"Zdjęcia i filmy z wakacji", L"E:", 90ULL << 30, 3726ULL << 30}};
        reminders.all.push_back({6, 1, L"Kupić prezent dla mamy", L"", today + 3 * schedule::kDay + 17 * 3600, true});
        d.status.battery = 76, d.status.charging = true;
        d.load.cpu = 0.34f, d.load.memory = 0.61f, d.load.used = 9800LL << 20, d.load.total = 16LL << 30;
        for (int i = 0; i < 70; i++) d.cpu.push_back(0.3f + 0.2f * std::sin(i * 0.35f) + 0.1f * std::sin(i * 1.3f)), d.memory.push_back(0.55f + 0.05f * std::sin(i * 0.1f));
        d.heavy = {{L"Chrome", 12, 1800LL << 20}, {L"Spotify", 4, 310LL << 20}, {L"Discord", 3, 420LL << 20}, {L"Furtheris", 1, 70LL << 20}, {L"System", 0.6f, 20LL << 20}};
        const float s = 1.5f;
        const int w = (int)(720 * s), h = (int)(366 * s);
        const bool saved = Save(argv[1], [&](Pen& pen) {
            for (int kind = 0; kind <= kKinds; kind++) {
                const int k = kind == kKinds ? (int)kTimer : kind;
                if (kind == kKinds) clocks.timers = {{1, L"Makaron", 600000, schedule::Now() + 421000, 0}};
                own = Example(k);
                for (int size = 0; size < kSizes; size++) {
                    const D2D1_SIZE_F full = SizeOf(size);
                    D2D1_MATRIX_3X2_F at{}; at._11 = at._22 = s;
                    at._31 = (kind % 3) * w + (size == kLarge ? 366 : 10) * s; at._32 = (kind / 3) * h + (size == kMedium ? 188 : 10) * s;
                    pen.t->SetTransform(&at);
                    const bool dark = kind % 2;
                    pen.Fill({0, 0, full.width, full.height}, 25, dark ? Color{0.12f, 0.13f, 0.16f, 0.88f} : Color{1, 1, 1, 0.86f});
                    Painter(pen, dark, d, own, kNothing, kNothing).Paint(k, size);
                }
            }
        }, w * 3, h * 5);
        CHECK(saved);
    }
    printf("ok\n");
}
