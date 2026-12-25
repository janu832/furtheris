// Apps that move to another folder with every update.
#include "../src/shell/squirrel.h"

static int g_failed = 0;
#define CHECK(x) \
    if (!(x)) { \
        printf("%d: %s\n", __LINE__, #x); \
        g_failed++; \
    }

static void Touch(const std::wstring& path) { CloseHandle(CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr)); }

int wmain() {
    WCHAR temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    const std::wstring home = std::wstring(temp) + L"squirrel-test\\";
    squirrel::App app;
    CHECK(!squirrel::Split(L"C:\\Windows\\notepad.exe", app));
    CHECK(!squirrel::Split(L"C:\\Apps\\app-store\\x.exe", app));
    CHECK(!squirrel::Split(L"shell:AppsFolder\\Some.App", app));
    CHECK(!squirrel::Split(L"", app));
    CHECK(squirrel::Split(L"C:\\Users\\a\\Discord\\app-1.0.9275\\Discord.exe", app));
    CHECK(app.home == L"C:\\Users\\a\\Discord\\" && app.version == L"app-1.0.9275" && app.name == L"Discord.exe");
    CreateDirectoryW(home.c_str(), nullptr);
    for (PCWSTR version : {L"app-1.0.99", L"app-1.0.1000", L"app-1.0.2000"}) {
        CreateDirectoryW((home + version).c_str(), nullptr);
    }
    Touch(home + L"app-1.0.99\\Chat.exe"), Touch(home + L"app-1.0.1000\\Chat.exe");  // The last one isn't finished.
    const std::wstring old = home + L"app-1.0.98\\chat.exe";
    CHECK(!squirrel::Is(old, app) && squirrel::Newest(old) == old);
    Touch(home + L"Update.exe");
    CHECK(squirrel::Is(old, app));
    CHECK(squirrel::Newest(old) == home + L"app-1.0.1000\\chat.exe");
    CHECK(squirrel::Newest(home + L"app-1.0.1000\\Chat.exe") == home + L"app-1.0.1000\\Chat.exe");
    for (PCWSTR file : {L"app-1.0.99\\Chat.exe", L"app-1.0.1000\\Chat.exe", L"Update.exe"}) {
        DeleteFileW((home + file).c_str());
    }
    for (PCWSTR version : {L"app-1.0.99", L"app-1.0.1000", L"app-1.0.2000", L""}) {
        RemoveDirectoryW((home + version).c_str());
    }
    printf("squirrel: %s\n", g_failed ? "FAILED" : "ok");
    return g_failed;
}
