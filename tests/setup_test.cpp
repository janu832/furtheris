// The installer, our wallpaper and the way back from it, and what the screen with all apps leaves out.
#include "../src/setup/install.h"
#include "../src/shell/app_list.h"

static int g_failed = 0;
#define CHECK(x) ((x) ? (void)0 : (g_failed++, (void)std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x)))

int wmain() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    using namespace setup;
    CHECK(setup::Folder().size() > 15 && setup::Folder()[1] == L':' && Program().starts_with(setup::Folder()));

    // Our wallpaper, and back.
    const std::wstring wallpaper = Text(kDesktop, L"Wallpaper"), style = Text(kDesktop, L"WallpaperStyle"), tile = Text(kDesktop, L"TileWallpaper");
    const int apps = Number(kThemes, L"AppsUseLightTheme", 1), system = Number(kThemes, L"SystemUsesLightTheme", 1);
    const std::wstring theirs = L"C:\\Zdjęcia\\śnieg i 雪.jpg";
    DeleteFileW(BeforeFile().c_str());
    SetWallpaper(theirs, L"6", L"1");
    UseOwnWallpaper();  // Nothing to do.
    CHECK(Text(kDesktop, L"Wallpaper") == theirs);
    UseOurWallpaper();
    CHECK(HasOurWallpaper() && GetFileAttributesW(OurWallpaper().c_str()) != INVALID_FILE_ATTRIBUTES);
    UseOurWallpaper();  // Must not take ours for theirs.
    UseOwnWallpaper();
    CHECK(Text(kDesktop, L"Wallpaper") == theirs && Text(kDesktop, L"WallpaperStyle") == L"6" && Text(kDesktop, L"TileWallpaper") == L"1");
    CHECK(Number(kThemes, L"AppsUseLightTheme", 1) == apps && GetFileAttributesW(BeforeFile().c_str()) == INVALID_FILE_ATTRIBUTES);
    // A wallpaper that was chosen later stays.
    UseOurWallpaper();
    SetWallpaper(L"C:\\nowa.jpg", L"10", L"0");
    UseOwnWallpaper();
    CHECK(Text(kDesktop, L"Wallpaper") == L"C:\\nowa.jpg");
    // What 0.11 wrote down has the theme too.
    WriteFileText(BeforeFile(), "[before]\r\nwallpaper=C:\\a.jpg\r\nstyle=10\r\ntile=0\r\napps=1\r\nsystem=0\r\n", false);
    SetWallpaper(OurWallpaper(), L"10", L"0");
    UseOwnWallpaper();
    CHECK(Text(kDesktop, L"Wallpaper") == L"C:\\a.jpg" && Number(kThemes, L"AppsUseLightTheme", -1) == 1 && Number(kThemes, L"SystemUsesLightTheme", -1) == 0);
    SetWallpaper(wallpaper, style, tile);
    SetNumber(kThemes, L"AppsUseLightTheme", apps);
    SetNumber(kThemes, L"SystemUsesLightTheme", system);

    // The wallpaper.
    const auto pixels = wallpaper_art::Render(320, 180, true);
    WCHAR temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    const std::wstring picture = std::wstring(temp) + L"furtheris-setup-test.jpg";
    CHECK(pixels.size() == 320 * 180 && wallpaper_art::Save(picture, 320, 180, pixels));
    const std::string saved = ReadFileText(picture);
    CHECK(saved.size() > 1000 && saved.starts_with("\xFF\xD8\xFF"));

    // Replacing a program, also one that's in use.
    const std::wstring a = std::wstring(temp) + L"furtheris-setup-a.bin", b = std::wstring(temp) + L"furtheris-setup-b.bin";
    WriteFileText(a, "nowy", false);
    WriteFileText(b, "stary", false);
    CHECK(Copy(a, b) && ReadFileText(b) == "nowy");
    CHECK(!Copy(std::wstring(temp) + L"furtheris-nie-ma.bin", std::wstring(temp) + L"furtheris-setup-c.bin"));
    for (const std::wstring& file : {picture, a, b, std::wstring(temp) + L"furtheris-setup-c.bin"}) {
        DeleteFileW(file.c_str());
    }

    // Starting with Windows: in the list, and at once by a task.
    {
        using namespace autostart;
        const std::wstring was = Listed(), odd = L"C:\\Moje & <inne>\\Furtheris.exe";
        CHECK(UserSid().starts_with(L"S-1-") && ForXml(odd) == L"C:\\Moje &amp; &lt;inne&gt;\\Furtheris.exe");
        CHECK(TaskText(odd).find(L"<Command>C:\\Moje &amp; &lt;inne&gt;\\Furtheris.exe</Command><Arguments>--logon</Arguments>") != std::wstring::npos);
        Remove();
        CHECK(!IsOn() && Listed().empty());
        // Like 0.16.4 and before wrote it.
        const std::wstring old = L"\"" + Own() + L"\"";
        RegSetKeyValueW(HKEY_CURRENT_USER, kKey, L"Furtheris", REG_SZ, old.c_str(), (DWORD)(old.size() + 1) * sizeof(WCHAR));
        CHECK(!IsOn());
        autostart::Update();
        CHECK(IsOn() && Listed() == old + L" --logon" && IsAllowed());
        const BYTE off[12]{3};
        RegSetKeyValueW(HKEY_CURRENT_USER, kApproved, L"Furtheris", REG_BINARY, off, sizeof(off));
        CHECK(!IsAllowed() && IsOn());
        Set(true);
        CHECK(IsAllowed());
        if (HasTask(Own())) {  // Wine has no tasks.
            CHECK(!HasTask(L"C:\\x\\Furtheris.exe") && AddTask(odd) && HasTask(odd) && !HasTask(Own()));
        } else {
            std::puts("setup: no tasks here");
        }
        Set(false);
        CHECK(!IsOn() && Listed().empty() && !HasTask(odd) && !HasTask(Own()));
        if (!was.empty()) {
            RegSetKeyValueW(HKEY_CURRENT_USER, kKey, L"Furtheris", REG_SZ, was.c_str(), (DWORD)(was.size() + 1) * sizeof(WCHAR));
        }
        CHECK(SinceSignIn() >= -1);
    }

    using namespace app_list;
    CHECK(IsExtra(L"uninstall foo", L"foo") && IsExtra(L"foo", L"https://foo.com/") && IsExtra(L"foo manual", L"{X}\\foo\\Manual.PDF"));
    CHECK(!IsExtra(L"helper", L"helper.exe") && !IsExtra(L"readmill", L"readmill") && !IsExtra(L"uninstaller pro", L"x") == false);
    CHECK(IsTool(L"{D65231B0-B2F1-4857-A4CE-A8E7C6EA7D27}\\odbcad32.exe") && !IsTool(L"{1AC14E77-02E7-4E5D-B744-2EB1AE5198B7}\\mspaint.exe") && !IsTool(L"Spotify"));
    std::printf(g_failed ? "%d failed\n" : "setup: ok\n", g_failed);
    return g_failed != 0;
}
