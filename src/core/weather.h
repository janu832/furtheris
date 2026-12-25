// The weather of a place, from open-meteo.com, which is free and asks for no account.
// It gets the place rounded to about a kilometer, and nothing else.
#pragma once
#include "json.h"
#include "net.h"
#include "schedule.h"

namespace weather {

struct Place {
    std::wstring name;
    double latitude = 40.71, longitude = -74.01;
    bool automatic = false;  // Where this PC is.
    // The same place, also after it was written down with four digits.
    bool operator==(const Place& p) const { return automatic == p.automatic && std::fabs(latitude - p.latitude) < 0.006 && std::fabs(longitude - p.longitude) < 0.006; }
};
inline Place Usual() { return {T(L"Nowy Jork"), 40.71, -74.01, false}; }

struct Hour {
    long long wall = 0;
    double temperature = 0;
    int code = 0, rain = 0;  // Percent.
    bool day = true;
};
struct Day {
    long long wall = 0, sunrise = 0, sunset = 0;
    double low = 0, high = 0, uv = 0;
    int code = 0, rain = 0;
};
struct Report {
    Place place;
    long long at = 0;      // When it was asked for, in milliseconds.
    long long offset = 0;  // Of the clock there, in seconds.
    double temperature = 0, feels = 0, humidity = 0, wind = 0, direction = 0, pressure = 0, rain = 0;
    int code = 0;
    bool day = true;
    std::vector<Hour> hours;
    std::vector<Day> days;
    explicit operator bool() const { return at != 0; }
    long long WallThere() const { return schedule::Now() / 1000 + offset; }  // Seconds, like the ones above.
};

// "2026-12-25T07:21", or only the day.
inline long long WallOf(const std::string& text) {
    int y = 0, mo = 0, d = 0, h = 0, mi = 0;
    if (sscanf(text.c_str(), "%d-%d-%dT%d:%d", &y, &mo, &d, &h, &mi) < 3) {
        return 0;
    }
    SYSTEMTIME t{};
    t.wYear = (WORD)y, t.wMonth = (WORD)mo, t.wDay = (WORD)d, t.wHour = (WORD)h, t.wMinute = (WORD)mi;
    return schedule::Wall(t);
}

inline std::wstring Address(const Place& place) {
    return Format(L"https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f", place.latitude, place.longitude) +
           L"&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,precipitation,weather_code,wind_speed_10m,wind_direction_10m,pressure_msl"
           L"&hourly=temperature_2m,weather_code,precipitation_probability,is_day"
           L"&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset,uv_index_max,precipitation_probability_max&timezone=auto&forecast_days=10";
}
inline Report Read(const std::string& text, const Place& place, long long at) {
    const Json json = Json::Read(text);
    const Json &now = json["current"], &hourly = json["hourly"], &daily = json["daily"];
    Report r;
    if (!now["temperature_2m"] || !hourly["time"].Size() || !daily["time"].Size()) {
        return r;
    }
    r.place = place, r.at = at;
    r.offset = std::clamp(json["utc_offset_seconds"].Whole(), -86400, 86400);
    // Windows counts from 1601, and the reports are on the same clock as here.
    r.temperature = now["temperature_2m"].Number(), r.feels = now["apparent_temperature"].Number(r.temperature), r.humidity = now["relative_humidity_2m"].Number();
    r.wind = now["wind_speed_10m"].Number(), r.direction = now["wind_direction_10m"].Number(), r.pressure = now["pressure_msl"].Number(), r.rain = now["precipitation"].Number();
    r.code = now["weather_code"].Whole(), r.day = now["is_day"].Is();
    for (size_t i = 0; i < hourly["time"].Size(); i++) {
        r.hours.push_back({WallOf(hourly["time"][i].text), hourly["temperature_2m"][i].Number(), hourly["weather_code"][i].Whole(), hourly["precipitation_probability"][i].Whole(), hourly["is_day"][i].Is()});
    }
    for (size_t i = 0; i < daily["time"].Size(); i++) {
        r.days.push_back({WallOf(daily["time"][i].text), WallOf(daily["sunrise"][i].text), WallOf(daily["sunset"][i].text), daily["temperature_2m_min"][i].Number(), daily["temperature_2m_max"][i].Number(),
                          daily["uv_index_max"][i].Number(), daily["weather_code"][i].Whole(), daily["precipitation_probability_max"][i].Whole()});
    }
    return r;
}

// ---- What it says ----

enum Kind { kClear, kPartly, kCloudy, kFog, kDrizzle, kRain, kSnow, kStorm };
inline Kind KindOf(int code) {
    return code <= 0 ? kClear : code <= 2 ? kPartly : code == 3 ? kCloudy : code <= 48 ? kFog : code <= 57 ? kDrizzle : code <= 67 ? kRain : code <= 77 ? kSnow : code <= 82 ? kRain : code <= 86 ? kSnow : kStorm;
}
inline std::wstring Words(int code, bool day) {
    switch (code) {
        case 0: return day ? T(L"Słonecznie") : T(L"Bezchmurnie");
        case 1: return T(L"Prawie bezchmurnie");
        case 2: return T(L"Częściowe zachmurzenie");
        case 3: return T(L"Pochmurno");
        case 45:
        case 48: return T(L"Mgła");
        case 51:
        case 53:
        case 55: return T(L"Mżawka");
        case 56:
        case 57:
        case 66:
        case 67: return T(L"Marznący deszcz");
        case 61:
        case 80: return T(L"Lekki deszcz");
        case 63:
        case 81: return T(L"Deszcz");
        case 65:
        case 82: return T(L"Ulewa");
        case 71:
        case 85: return T(L"Lekki śnieg");
        case 73: return T(L"Śnieg");
        case 75:
        case 86: return T(L"Śnieżyca");
        case 77: return T(L"Krupa śnieżna");
        case 95: return T(L"Burza");
        case 96:
        case 99: return T(L"Burza z gradem");
    }
    return T(L"Pochmurno");
}
inline bool UsesFahrenheit() {
    DWORD us = 0;
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IMEASURE | LOCALE_RETURN_NUMBER, (PWSTR)&us, sizeof(us) / sizeof(WCHAR));
    return us == 1;
}
inline std::wstring Degrees(double celsius) {
    celsius = std::clamp(celsius, -999.0, 999.0);
    static const bool other = UsesFahrenheit();
    return Format(L"%d°", (int)std::lround(other ? celsius * 9 / 5 + 32 : celsius));
}
inline std::wstring Speed(double kmh) {
    kmh = std::clamp(kmh, 0.0, 9999.0);
    static const bool other = UsesFahrenheit();
    return other ? Format(L"%d mph", (int)std::lround(kmh / 1.609344)) : Format(L"%d km/h", (int)std::lround(kmh));
}

// ---- Places ----

inline std::wstring PlacesFile() { return DataFolder() + L"\\places.txt"; }
// The first one is shown in the menu bar.
inline std::vector<Place> LoadPlaces() {
    std::vector<Place> all;
    for (auto& row : schedule::Rows(ReadFileText(PlacesFile()))) {
        if (row.size() >= 3) {
            const double a = _wtof(row[1].c_str()), b = _wtof(row[2].c_str());
            if (std::fabs(a) <= 90 && std::fabs(b) <= 180) {
                const Place one{row[0], a, b, schedule::Number(row, 3) != 0};
                if (std::find(all.begin(), all.end(), one) == all.end()) {
                    all.push_back(one);
                }
            }
        }
    }
    return all;
}
inline void SavePlaces(const std::vector<Place>& all) {
    std::wstring text;
    for (auto& p : all) {
        text += schedule::Clean(p.name) + Format(L"\t%.4f\t%.4f\t%d\n", p.latitude, p.longitude, p.automatic);
    }
    schedule::SaveSafely(PlacesFile(), Utf8(text));
}
struct Found {
    Place place;
    std::wstring where;  // "Województwo małopolskie, Polska"
};
inline std::vector<Found> Search(const std::wstring& name) {
    std::vector<Found> all;
    const net::Answer answer = net::Get(L"https://geocoding-api.open-meteo.com/v1/search?count=8&format=json&language=" + std::wstring(IsPolish() ? L"pl" : L"en") + L"&name=" + net::Escape(name));
    const Json json = Json::Read(answer.body), &results = json["results"];
    for (size_t i = 0; i < results.Size(); i++) {
        const Json& r = results[i];
        const std::wstring region = r["admin1"].Text(), country = r["country"].Text();
        all.push_back({{r["name"].Text(), r["latitude"].Number(), r["longitude"].Number(), false}, region + (region.empty() || country.empty() ? L"" : L", ") + country});
    }
    return all;
}
// The name of a big city nearby, or none.
inline std::wstring NameNear(double latitude, double longitude) {
    const schedule::City* best = nullptr;
    double least = 45;  // Kilometers.
    for (const schedule::City& city : schedule::Cities()) {
        const double y = (city.latitude - latitude) * 111.2, x = (city.longitude - longitude) * 111.2 * std::cos(latitude * 0.0174533), away = std::hypot(x, y);
        if (away < least) {
            least = away, best = &city;
        }
    }
    return best ? schedule::NameOf(*best) : T(L"Moje miejsce");
}

inline std::wstring CacheFile() { return DataFolder() + L"\\weather.json"; }
// The last one that was fetched, for when there's no internet, and for our apps.
inline void Keep(const Report& r, const std::string& text) {
    schedule::SaveSafely(CacheFile(), Utf8(schedule::Clean(r.place.name) + Format(L"\t%.4f\t%.4f\t%d\t%lld\n", r.place.latitude, r.place.longitude, r.place.automatic, r.at)) + text);
}
inline Report Kept() {
    const std::string all = ReadFileText(CacheFile(), 1 << 22);
    const size_t end = all.find('\n');
    const auto rows = schedule::Rows(all.substr(0, end));
    if (end == std::string::npos || rows.empty() || rows[0].size() < 5) {
        return {};
    }
    return Read(all.substr(end + 1), {rows[0][0], _wtof(rows[0][1].c_str()), _wtof(rows[0][2].c_str()), schedule::Number(rows[0], 3) != 0}, schedule::Number(rows[0], 4));
}
inline Report Fetch(const Place& place, bool keep = false) {
    const net::Answer answer = net::Get(Address(place));
    Report r = answer.Ok() ? Read(answer.body, place, schedule::Now()) : Report{};
    if (!r) {
        Log(Format(L"Weather: %d, %zu bytes", answer.status, answer.body.size()));
    } else if (keep) {
        Keep(r, answer.body);
    }
    return r;
}

}  // namespace weather
