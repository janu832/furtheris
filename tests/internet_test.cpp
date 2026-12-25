// What comes from the internet, without asking it: JSON, the weather, prices,
// releases. And the calendar with its files.
#include "../src/core/base.h"
#include "../src/core/lang.h"
#include <shlwapi.h>
#include <functional>

#include "../src/core/events.h"
#include "../src/core/stocks.h"
#include "../src/core/updates.h"
#include "../src/core/weather.h"

#define CHECK(x) if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); return 1; }

int wmain(int argc, WCHAR** argv) {
    // ---- JSON ----
    Json j = Json::Read(R"( {"a": [1, -2.5e1, true, null, "x\"\u0142\ud83d\ude00\n"], "b": {"c": {}}, "d": []} )");
    CHECK(j["a"].Size() == 5 && j["a"][0].Number() == 1 && j["a"][1].Number() == -25 && j["a"][2].Is() && !j["a"][3] && j["a"][4].Text() == L"x\"ł\U0001F600\n");
    CHECK(j["b"]["c"].kind == Json::kFields && j["d"].Size() == 0 && !j["nope"]["not"][3]["there"] && j["a"][9].Number(7) == 7);
    for (const char* bad : {"", "{", "[1,", "{\"a\" 1}", "[1 2]", "\"abc", "{\"a\":\"\\u12\"}", "nul", "[1]]", "+1", "[1,]"}) CHECK(!Json::Read(bad));
    CHECK(!Json::Read(std::string(100000, '[')));

    // ---- The weather ----
    const std::string report = R"({"latitude":40.71,"utc_offset_seconds":-18000,"current":{"time":"2026-12-24T20:15","temperature_2m":3.4,"relative_humidity_2m":71,"apparent_temperature":-0.6,"is_day":0,"precipitation":0.00,"weather_code":71,"wind_speed_10m":14.5,"wind_direction_10m":310,"pressure_msl":1019.2},
      "hourly":{"time":["2026-12-24T00:00","2026-12-24T01:00"],"temperature_2m":[1.5,1.2],"weather_code":[3,0],"precipitation_probability":[10,null],"is_day":[0,0]},
      "daily":{"time":["2026-12-24","2026-12-25"],"weather_code":[71,2],"temperature_2m_max":[4.1,6.0],"temperature_2m_min":[-1.2,0.3],"sunrise":["2026-12-24T07:18","2026-12-25T07:18"],"sunset":["2026-12-24T16:33","2026-12-25T16:34"],"uv_index_max":[1.05,1.4],"precipitation_probability_max":[80,5]}})";
    const weather::Report r = weather::Read(report, {L"New York", 40.71, -74.01, true}, 5);
    CHECK(r && r.temperature == 3.4 && r.code == 71 && !r.day && r.offset == -18000 && r.hours.size() == 2 && r.hours[1].rain == 0 && r.days.size() == 2 && r.days[0].low == -1.2);
    CHECK(schedule::FromWall(r.days[1].sunset).wHour == 16 && schedule::FromWall(r.days[1].sunset).wMinute == 34 && r.days[1].wall - r.days[0].wall == schedule::kDay);
    CHECK(!weather::Read("{}", {}, 1) && !weather::Read("<html>", {}, 1) && !weather::Read(report.substr(0, 700), {}, 1));
    CHECK(weather::KindOf(0) == weather::kClear && weather::KindOf(66) == weather::kRain && weather::KindOf(86) == weather::kSnow && weather::KindOf(99) == weather::kStorm);
    CHECK(weather::NameNear(52.2, 21.0) == schedule::NameOf(*schedule::CityOf(L"warsaw")) && weather::Address({L"", 52.2297, 21.0122}).find(L"latitude=52.23&longitude=21.01") != std::wstring::npos);

    // ---- Prices ----
    const stocks::Quote q = stocks::Read(R"({"chart":{"result":[{"meta":{"currency":"USD","symbol":"AAPL","regularMarketPrice":345.67,"chartPreviousClose":342.43,"shortName":"Apple Inc."},"timestamp":[1,2,3],"indicators":{"quote":[{"close":[343.1,null,345.6]}]}}],"error":null}})");
    CHECK(q.symbol == L"AAPL" && q.price == 345.67 && q.line.size() == 2 && std::fabs(q.Change() - 0.946) < 0.001 && stocks::Read("{\"chart\":{\"result\":null}}").symbol.empty());
    CHECK(stocks::Split(L"aapl  ^gspc aapl evil/../x?") == (std::vector<std::wstring>{L"AAPL", L"^GSPC", L"EVIL..X"}) && stocks::Split(L"") == stocks::Usual());
    CHECK(net::Escape(L"Łódź a") == L"%C5%81%C3%B3d%C5%BA%20a" && net::Escape(L"^GSPC") == L"%5EGSPC");

    // ---- Releases ----
    CHECK(updates::IsNewer(L"v0.17", L"0.16") && updates::IsNewer(L"1.0", L"0.99.9") && updates::IsNewer(L"0.16.1", L"0.16") && !updates::IsNewer(L"0.16.0", L"0.16") && !updates::IsNewer(L"0.9", L"0.16") && !updates::IsNewer(L"", L"0.1"));
    const std::string sum(64, 'a');
    auto release = [&](const std::string& address, const std::string& digest, const char* more = "") {
        return updates::Read("{\"tag_name\":\"v0.17\",\"html_url\":\"https://github.com/janu832/furtheris/releases/tag/v0.17\"," + std::string(more) + "\"assets\":[{\"name\":\"notes.txt\"},{\"name\":\"Furtheris-0.17.exe\",\"size\":123,\"browser_download_url\":\"" + address + "\",\"digest\":\"" + digest + "\"}]}");
    };
    const std::string good = "https://github.com/janu832/furtheris/releases/download/v0.17/Furtheris-0.17.exe";
    CHECK(release(good, "sha256:" + sum) && release(good, "sha256:" + sum).size == 123 && release(good, "sha256:" + sum).digest.size() == 64);
    CHECK(!release(good, "") && !release(good, "md5:" + sum) && !release("https://example.com/Furtheris-0.17.exe", "sha256:" + sum) && !release(good, "sha256:" + sum, "\"draft\":true,") && !updates::Read("{\"message\":\"Not Found\"}"));
    updates::Sha256 hash;
    hash.Add("ab", 2), hash.Add("c", 1);
    CHECK(hash.Done() == L"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    // ---- The calendar ----
    using namespace events;
    Calendar c;
    const long long day = schedule::kDay, christmas = WallOf(2026, 12, 25);
    CHECK(Weekday(christmas) == 4 && DaysIn(2028, 2) == 29);
    Event e;
    e.id = 1, e.title = L"Raz", e.start = christmas + 18 * 3600, e.end = e.start + 3600, e.alert = 10;
    c.all.push_back(e);
    e = {}, e.id = 2, e.title = L"Co dwa tygodnie", e.start = WallOf(2026, 12, 1, 9 * 3600), e.end = e.start + 1800, e.repeat = kWeekly, e.every = 2, e.days = 1 << 1 | 1 << 3;  // Tuesday and Thursday.
    c.all.push_back(e);
    e = {}, e.id = 3, e.title = L"Ostatni dzień", e.start = WallOf(2026, 1, 31), e.end = e.start + day, e.allDay = true, e.repeat = kMonthly;
    c.all.push_back(e);
    e = {}, e.id = 4, e.title = L"Urodziny", e.start = WallOf(2000, 2, 29), e.end = e.start + day, e.allDay = true, e.repeat = kYearly;
    c.all.push_back(e);
    auto starts = [&](int id, long long from, long long to) {
        std::vector<int> days;
        for (auto& t : c.Between(from, to)) if (t.event->id == id) days.push_back(schedule::FromWall(t.start).wMonth * 100 + schedule::FromWall(t.start).wDay);
        return days;
    };
    CHECK(starts(1, christmas, christmas + day) == std::vector<int>{1225} && starts(1, christmas + day, christmas + 9 * day).empty() && starts(1, christmas + 18 * 3600 + 1800, christmas + day) == std::vector<int>{1225});
    CHECK(starts(2, WallOf(2026, 12, 1), WallOf(2027, 1, 1)) == (std::vector<int>{1201, 1203, 1215, 1217, 1229, 1231}));
    CHECK(starts(3, WallOf(2026, 1, 1), WallOf(2026, 8, 1)) == (std::vector<int>{131, 331, 531, 731}));
    CHECK(starts(4, WallOf(2025, 1, 1), WallOf(2029, 1, 1)) == std::vector<int>{229} && starts(4, WallOf(2027, 1, 1), WallOf(2028, 1, 1)).empty());
    c.all[1].until = WallOf(2026, 12, 16);
    CHECK(starts(2, WallOf(2026, 12, 1), WallOf(2027, 6, 1)) == (std::vector<int>{1201, 1203, 1215}));
    CHECK(c.Alerts(christmas + 17 * 3600 + 49 * 60, christmas + 17 * 3600 + 50 * 60).size() == 1 && c.Alerts(christmas + 17 * 3600 + 50 * 60, christmas + 18 * 3600).empty());
    // Written and read again it's the same.
    Calendar again;
    again.Read(c.Write());
    CHECK(again.all.size() == 4 && again.Write() == c.Write() && again.all[1].days == c.all[1].days);
    const std::vector<Event> files = ReadIcs(WriteIcs(c.all));
    CHECK(files.size() == 4 && files[0].title == L"Raz" && files[0].start == c.all[0].start && files[0].end == c.all[0].end && files[0].alert == 10 && files[1].every == 2 && files[1].days == c.all[1].days && files[1].until == c.all[1].until &&
          files[2].allDay && files[2].end == c.all[2].end && files[3].repeat == kYearly);
    const std::vector<Event> other = ReadIcs("BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nSUMMARY:Spotkanie\\, wa\r\n żne\r\nDTSTART;TZID=\"Europe/Warsaw\":20261228T100000\r\nDURATION:PT1H30M\r\nRRULE:FREQ=DAILY;COUNT=3\r\nBEGIN:VALARM\r\nTRIGGER:-P1D\r\nEND:VALARM\r\nEND:VEVENT\r\n"
                                             "BEGIN:VEVENT\r\nSUMMARY:Odwołane\r\nSTATUS:CANCELLED\r\nDTSTART;VALUE=DATE:20261230\r\nEND:VEVENT\r\nBEGIN:VEVENT\r\nSUMMARY:Bez daty\r\nEND:VEVENT\r\nBEGIN:VEVENT\r\nSUMMARY:Cały dzień\r\nDTSTART;VALUE=DATE:20261230\r\nEND:VEVENT\r\nEND:VCALENDAR");
    CHECK(other.size() == 2 && other[0].title == L"Spotkanie, ważne" && other[0].end - other[0].start == 5400 && other[0].alert == 1440 && other[0].until == WallOf(2026, 12, 30, 36000) && other[1].allDay && other[1].end - other[1].start == day);
    CHECK(ReadIcs("nothing").empty() && ReadIcs("").empty());
    // A place is the same after it was written down.
    CHECK(weather::Place({L"Łódź", 51.77058, 19.47395, false}) == weather::Place({L"Lodz", 51.7706, 19.4739, false}) && !(weather::Usual() == weather::Place({L"Łódź", 51.77058, 19.47395, false})));
    // Nonsense in a file doesn't take all of the memory.
    c.all = ReadIcs("BEGIN:VEVENT\r\nDTSTART:20261228T100000\r\nDURATION:P99999999999999999999D\r\nRRULE:FREQ=DAILY;INTERVAL=0;UNTIL=99991231\r\nEND:VEVENT\r\n");
    CHECK(c.all.size() == 1 && c.all[0].end - c.all[0].start <= 3660 * day && c.Between(christmas, christmas + 42 * day).size() < 4000);
    c.Read("event\t1\t-5\t9999999999999999999\t0\t2\t1\t1\t0\t0\t10\tA\tB\n");
    CHECK(c.all.size() == 1 && c.Between(christmas, christmas + 42 * day).size() < 4000);
    int month, d;
    Easter(2027, month, d);
    CHECK(month == 3 && d == 28 && HolidayOf(WallOf(2027, 3, 29)) == L"Poniedziałek Wielkanocny" && HolidayOf(WallOf(2027, 5, 27)) == L"Boże Ciało" && HolidayOf(christmas - day) == L"Wigilia" && HolidayOf(WallOf(2026, 12, 27)).empty());

    if (argc > 1) {
        // With the internet.
        const weather::Report now = weather::Fetch({L"New York", 40.71, -74.01, false});
        printf("New York: %.1f, code %d, %zu hours, %zu days\n", now.temperature, now.code, now.hours.size(), now.days.size());
        for (auto& found : weather::Search(argv[1])) printf("%s | %s | %.2f %.2f\n", Utf8(found.place.name).c_str(), Utf8(found.where).c_str(), found.place.latitude, found.place.longitude);
        for (auto& symbol : stocks::Usual()) { const auto one = stocks::Fetch(symbol); printf("%s %s %.2f %+.2f%% %zu\n", Utf8(one.symbol).c_str(), Utf8(one.name).c_str(), one.price, one.Change(), one.line.size()); }
        printf("update: %d\n", (int)(bool)updates::Latest());
    }
    printf("internet: ok\n");
}
