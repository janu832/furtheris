#include "../src/apps/file_model.h"
#include "../src/apps/app_window.h"
#include "../src/apps/system.h"
#include "../src/apps/system_dialog.h"
#include "../src/shell/settings_links.h"
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

static FILETIME At(WORD year, WORD month, WORD day, WORD hour = 12) {
    SYSTEMTIME local{year, month, 0, day, hour}, utc{};
    FILETIME time{};
    TzSpecificLocalTimeToSystemTime(nullptr, &local, &utc);
    SystemTimeToFileTime(&utc, &time);
    return time;
}

int wmain() {
    // Thursday.
    const FILETIME now = At(2026, 12, 24);
    CHECK(files::AgeOf(At(2026, 12, 24, 0), now) == 0 && files::AgeOf(At(2026, 12, 25), now) == 0 && files::AgeOf(At(2026, 12, 23, 23), now) == 1);
    CHECK(files::AgeOf(At(2026, 12, 21), now) == 2 && files::AgeOf(At(2026, 12, 20), now) == 3 && files::AgeOf(At(2026, 12, 14), now) == 3);
    CHECK(files::AgeOf(At(2026, 12, 13), now) == 4 && files::AgeOf(At(2026, 11, 30), now) == 5 && files::AgeOf(At(2026, 1, 1), now) == 6 && files::AgeOf(At(2025, 12, 31), now) == 7);
    // Sunday belongs to the week before it.
    CHECK(files::AgeOf(At(2026, 12, 21), At(2026, 12, 27)) == 2 && files::AgeOf(At(2026, 12, 20), At(2026, 12, 21)) == 1);
    CHECK(files::AgeOf(At(2026, 12, 10), At(2027, 1, 20)) == 5);

    std::vector<FileEntry> list(4);
    list[0].name = L"stary", list[0].added = At(2024, 5, 5);
    list[1].name = L"nowy", list[1].added = At(2026, 12, 24, 9);
    list[2].name = L"nowszy", list[2].added = At(2026, 12, 24, 11);
    list[3].name = L"wczoraj", list[3].added = At(2026, 12, 23);
    const auto groups = files::GroupByAge(list, now);
    CHECK(list[0].name == L"nowszy" && list[1].name == L"nowy" && list[2].name == L"wczoraj" && list[3].name == L"stary");
    CHECK(groups.size() == 3 && groups[0].from == 0 && groups[1].from == 2 && groups[1].age == 1 && groups[2].from == 3 && groups[2].age == 7);

    CHECK((dialogs::PatternsOf(L"Obrazy (*.JPG;*.png)") == std::vector<std::wstring>{L"*.jpg", L"*.png"}));
    CHECK(dialogs::PatternsOf(L"Wszystkie pliki (*.*)").empty() && dialogs::PatternsOf(L"Wszystkie").empty());

    auto split = [](PCWSTR line, PCWSTR program, PCWSTR rest) {
        const auto [a, b] = sys::SplitCommand(line);
        return a == program && b == rest;
    };
    CHECK(split(L"\"C:\\a b\\c.exe\" /x  y", L"C:\\a b\\c.exe", L"/x  y") && split(L"C:\\a b\\c.exe /x", L"C:\\a b\\c.exe", L"/x"));
    CHECK(split(L"\"C:\\c.exe\"", L"C:\\c.exe", L"") && split(L"C:\\C.EXE", L"C:\\C.EXE", L"") && split(L"MsiExec.exe /I{1}", L"MsiExec.exe", L"/I{1}") && split(L"", L"", L""));

    sys::Network net;
    net.name = L"A&B", net.secure = true;
    const std::wstring profile = sys::Wlan::Profile(net, L"<ha\"slo>");
    CHECK(profile.find(L"<hex>412642</hex><name>A&amp;B</name>") != std::wstring::npos && profile.find(L"&lt;ha&quot;slo&gt;") != std::wstring::npos);
    CHECK(profile.find(L"WPA2PSK") != std::wstring::npos && profile.find(L"open") == std::wstring::npos);
    net.secure = false;
    CHECK(sys::Wlan::Profile(net, L"").find(L"keyMaterial") == std::wstring::npos);
    using settings_links::PageOf;
    CHECK(PageOf(L"shell:AppsFolder\\windows.immersivecontrolpanel_cw5n1h2txyewy!microsoft.windows.immersivecontrolpanel") == settings_links::kAny);
    CHECK(PageOf(L"ms-settings:") == settings_links::kAny && PageOf(L"MS-Settings:Display") == 9 && PageOf(L"ms-settings:windowsupdate") == 17);
    CHECK(PageOf(L"ms-settings:fonts") == System::kFonts && PageOf(L"ms-settings:network-wifi") == System::kWifi && PageOf(L"ms-settings:nightlight") == System::kNight &&
          PageOf(L"ms-settings:recovery") == settings_links::kNone && PageOf(L"C:\\a.exe") == settings_links::kNone && PageOf(L"") == settings_links::kNone);

    // What goes to the part that runs as administrator.
    CHECK(admin::IsComputerName(L"Dom-1") && !admin::IsComputerName(L"") && !admin::IsComputerName(L"123") && !admin::IsComputerName(L"a b") && !admin::IsComputerName(L"abcdefghijklmnop") && !admin::IsComputerName(L"żaba"));
    CHECK(admin::AreAddresses(L"") && admin::AreAddresses(L"1.1.1.1, 8.8.8.8") && !admin::AreAddresses(L"1.1.1") && !admin::AreAddresses(L"1.1.1.300") && !admin::AreAddresses(L"1.1.1.1 & calc"));
    SYSTEMTIME t{};
    CHECK(admin::ReadTime(L"2026-12-31 21:15", t) && t.wYear == 2026 && t.wMonth == 12 && t.wDay == 31 && t.wHour == 21 && t.wMinute == 15);
    CHECK(!admin::ReadTime(L"2026-02-30 21:15", t) && !admin::ReadTime(L"2026-12-31 25:00", t) && !admin::ReadTime(L"jutro", t));
    CHECK(sys::Quoted(L"a\"b").find(L"a\"b") == std::wstring::npos);
    // A screen that is let go stands next to another one, never over it or away from it.
    for (const RECT from : {RECT{300, 200, 2220, 1280}, RECT{5000, 40, 6920, 1120}, RECT{100, -3000, 2020, -1920}, RECT{-1900, 1000, 20, 2080}}) {
        const RECT other{0, 0, 1920, 1080};
        RECT r = from, both, grown = other;
        sys::Attach(r, {other});
        CHECK(!IntersectRect(&both, &r, &other) && r.right - r.left == 1920 && r.bottom - r.top == 1080);
        InflateRect(&grown, 1, 1);
        CHECK(IntersectRect(&both, &r, &grown));
    }

    std::vector<uint32_t> straight{0x80FF8040, 0xFF102030, 0x00FFFFFF}, done{0x80804020, 0xFF102030, 0};
    Premultiply(straight);
    CHECK(straight == done);
    Premultiply(straight);
    CHECK(straight == done);
    std::puts("system: ok");
}
