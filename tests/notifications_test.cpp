// What apps send as notifications, and the database that Windows keeps them in.
#include "../src/shell/notifications.h"

static int g_failed = 0;
#define CHECK(x) ((x) ? (void)0 : (g_failed++, (void)std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x)))

using namespace notifications;

static bool Run(void* db, const std::string& sql) {
    auto run = (int (*)(void*, const char*, void*, void*, char**))(void*)GetProcAddress(GetModuleHandleW(L"winsqlite3.dll"), "sqlite3_exec");
    return run && run(db, sql.c_str(), nullptr, nullptr, nullptr) == 0;
}

int wmain() {
    Note note;
    CHECK(Read(L"<?xml version=\"1.0\"?><toast launch=\"a=1&amp;b=&quot;2&quot;\" activationType='protocol'><!-- > --><visual><binding template=\"ToastGeneric\">"
               L"<text hint-maxLines='1'> Ania &lt;3 </text><text>Zażółć &#x1F600;&#33;</text><text placement=\"attribution\">przez stronę</text>"
               L"<image placement=\"appLogoOverride\" src=\"file:///C:/a%20b/c.png\"/></binding></visual><actions>"
               L"<input id=\"x\" type=\"text\"/><action content=\"Odpowiedz\" arguments=\"r\" hint-inputId=\"x\"/><action content=\"Pokaż\" arguments=\"https://a.b/?c=1&amp;d>e\" activationType=\"protocol\"/>"
               L"<action content=\"\" arguments=\"dismiss\" activationType=\"system\"/><action content=\"Menu\" arguments=\"m\" placement=\"contextMenu\"/></actions></toast>", note));
    CHECK(note.title == L"Ania <3" && note.body == L"Zażółć \xD83D\xDE00!" && note.launch == L"a=1&b=\"2\"" && note.type == L"protocol");
    CHECK(note.logo == L"C:\\a b\\c.png");
    CHECK(note.buttons.size() == 1 && note.buttons[0].text == L"Pokaż" && note.buttons[0].arguments == L"https://a.b/?c=1&d>e");
    note = {};
    CHECK(Read(L"<toast><visual><binding template='ToastText01'><text id='1'><![CDATA[a < b]]></text></binding></visual></toast>", note) && note.title == L"a < b");
    CHECK(!note.waits);
    note = {};
    CHECK(Read(L"<toast scenario='incomingCall'><visual><binding><text>a</text></binding></visual></toast>", note) && note.waits);
    // What's broken is left out, and doesn't break anything.
    for (PCWSTR bad : {L"", L"<", L"<toast", L"<toast a=", L"<toast a=\"", L"</toast></toast>", L"<toast><visual><binding><text>", L"&&&;", L"<![CDATA[", L"<!--", L"<a b='c' d>"}) {
        note = {};
        CHECK(!Read(bad, note));
    }
    note = {};
    CHECK(Read(L"<toast><visual><binding><image placement='appLogoOverride' src='file://server/x.png'/><text>x</text>", note) && note.logo.empty());

    CHECK(When(Now(), Now()) == std::wstring(T(L"teraz")) && When(Now() - 5 * 600000000LL, Now()) == L"5 min");

    const Sqlite& s = Sqlite::Get();
    if (!s) {
        std::puts("notifications: ok (without a database)");
        return g_failed;
    }
    WCHAR temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    const std::wstring file = std::wstring(temp) + L"furtheris ą.db";
    DeleteFileW(file.c_str()), DeleteFileW((file + L"-wal").c_str());
    void* db = nullptr;
    CHECK(s.open(Utf8(file).c_str(), &db, 6, nullptr) == 0);
    const long long now = Now();
    auto add = [&](int order, int app, const char* type, const char* text, long long time, long long until) {
        return Run(db, "INSERT INTO Notification VALUES(" + std::to_string(order) + "," + std::to_string(order) + "," + std::to_string(app) + ",'" + type +
                           "',CAST('<toast><visual><binding><text>" + text + "</text></binding></visual></toast>' AS BLOB)," + std::to_string(until) + "," + std::to_string(time) + ",'Xml')");
    };
    CHECK(Run(db, "PRAGMA journal_mode=WAL; CREATE TABLE NotificationHandler(RecordId INTEGER PRIMARY KEY, PrimaryId TEXT); CREATE TABLE HandlerAssets(HandlerId INTEGER, AssetKey TEXT, AssetValue TEXT);"
                  "CREATE TABLE Notification([Order] INTEGER PRIMARY KEY, Id INTEGER, HandlerId INTEGER, Type TEXT, Payload BLOB, ExpiryTime INT64, ArrivalTime INT64, PayloadType TEXT);"
                  "INSERT INTO NotificationHandler VALUES(1,'com.chat'),(2,'Mail_x!App'); INSERT INTO HandlerAssets VALUES(1,'DisplayName','Czat ż')"));
    CHECK(add(1, 1, "toast", "stare", now - 9000, 0) && add(2, 2, "toast", "nowe ł", now - 10, now + 99999999999LL));
    CHECK(add(3, 1, "toast", "po czasie", now, now - 5) && add(4, 1, "tile", "kafelek", now, 0));
    // While Windows has it open.
    std::vector<Note> notes;
    CHECK(Load(file, notes));
    CHECK(notes.size() == 2 && notes[0].title == L"nowe ł" && notes[0].app == L"Mail_x!App" && notes[1].name == L"Czat ż");
    s.close(db);
    CHECK(!Load(file + L".none", notes) && notes.empty());
    DeleteFileW(file.c_str());

    std::puts(g_failed ? "notifications: FAILED" : "notifications: ok");
    return g_failed;
}
