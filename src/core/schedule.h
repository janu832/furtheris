// Alarms, timers, the stopwatch, clocks of other cities and reminders. The apps
// change them, and the shell, which always runs, rings. They're kept in two files
// that both read again when they change.
#pragma once
#include "lang.h"

namespace schedule {

// Milliseconds in UTC, and seconds of the clock on the wall.
inline long long Now() {
    FILETIME t;
    GetSystemTimePreciseAsFileTime(&t);
    return ((long long)t.dwHighDateTime << 32 | t.dwLowDateTime) / 10000;
}
inline long long Wall(const SYSTEMTIME& t) {
    FILETIME f{};
    SystemTimeToFileTime(&t, &f);
    return ((long long)f.dwHighDateTime << 32 | f.dwLowDateTime) / 10000000;
}
inline long long WallNow() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    return Wall(t);
}
inline SYSTEMTIME FromWall(long long seconds) {
    const long long ticks = std::clamp(seconds, 0LL, 900000000000LL) * 10000000;  // Until the year 30000.
    FILETIME f{(DWORD)ticks, (DWORD)(ticks >> 32)};
    SYSTEMTIME t{};
    FileTimeToSystemTime(&f, &t);
    return t;
}
inline constexpr long long kDay = 24 * 3600;
// "21", or "9 PM" where they say it that way.
inline std::wstring HourName(long long wall) {
    static const bool twelve = [] {
        WCHAR text[4] = L"";
        GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_ITIME, text, ARRAYSIZE(text));
        return text[0] == L'0';
    }();
    const int hour = FromWall(wall).wHour;
    return twelve ? Format(L"%d %s", (hour + 11) % 12 + 1, hour < 12 ? L"AM" : L"PM") : Format(L"%d", hour);
}
inline long long Midnight(long long wall) { return wall - wall % kDay; }

// So that a file is never left half written.
inline void SaveSafely(const std::wstring& path, const std::string& text) {
    WriteFileText(path + L".new", text, false);
    if (!MoveFileExW((path + L".new").c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        WriteFileText(path, text, false);
    }
}
inline long long ChangedAt(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    return GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) ? (long long)data.ftLastWriteTime.dwHighDateTime << 32 | data.ftLastWriteTime.dwLowDateTime : 0;
}

// Lines of parts with tabs between them.
inline std::vector<std::vector<std::wstring>> Rows(const std::string& text) {
    std::vector<std::vector<std::wstring>> rows;
    for (size_t at = text.starts_with("\xEF\xBB\xBF") ? 3 : 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size());
        std::wstring line = Wide(text.substr(at, end - at));
        std::erase(line, L'\r');
        std::vector<std::wstring> parts;
        for (size_t a = 0; a <= line.size();) {
            const size_t b = std::min(line.find(L'\t', a), line.size());
            parts.push_back(line.substr(a, b - a));
            a = b + 1;
        }
        if (!line.empty()) {
            rows.push_back(std::move(parts));
        }
        at = end + 1;
    }
    return rows;
}
inline std::wstring Clean(std::wstring text) {
    for (wchar_t& c : text) {
        if (c < 32) {
            c = L' ';
        }
    }
    return text;
}
inline long long Number(const std::vector<std::wstring>& row, size_t i) { return i < row.size() ? std::clamp(_wtoi64(row[i].c_str()), -1000000000000000LL, 1000000000000000LL) : 0; }
inline std::wstring Word(const std::vector<std::wstring>& row, size_t i) { return i < row.size() ? row[i] : L""; }

// ---- Clocks ----

struct Alarm {
    int hour = 7, minute = 0;
    unsigned days = 0;  // A bit for each, Monday first. None: only once.
    bool on = true;
    std::wstring name;

    // When it rings next after `wall`.
    long long Next(long long wall) const {
        for (int i = 0; i < 9; i++) {
            const long long day = Midnight(wall) + i * kDay, at = day + hour * 3600 + minute * 60;
            const int weekday = (FromWall(day).wDayOfWeek + 6) % 7;
            if (at > wall && (!days || (days >> weekday & 1))) {
                return at;
            }
        }
        return 0;
    }
};
struct Timer {
    int id = 0;
    std::wstring name;
    long long total = 0;   // Milliseconds.
    long long endsAt = 0;  // While it runs.
    long long left = 0;    // While it's paused.
    bool Running() const { return endsAt != 0; }
    long long Left(long long now) const { return endsAt ? std::max(0LL, endsAt - now) : left; }
};
struct Stopwatch {
    long long startedAt = 0, before = 0;  // Running since, and what was counted earlier.
    std::vector<long long> laps;          // How long each took, the first one first.
    long long Total(long long now) const { return before + (startedAt ? now - startedAt : 0); }
};

struct Clocks {
    std::vector<Alarm> alarms;
    std::vector<Timer> timers;
    Stopwatch watch;
    std::vector<std::wstring> cities;  // What kCities calls them.

    static std::wstring Path() { return DataFolder() + L"\\clocks.txt"; }

    void Read(const std::string& text) {
        *this = {};
        for (auto& row : Rows(text)) {
            if (row[0] == L"alarm") {
                alarms.push_back({std::clamp((int)Number(row, 1), 0, 23), std::clamp((int)Number(row, 2), 0, 59), (unsigned)Number(row, 3) & 127, Number(row, 4) != 0, Word(row, 5)});
            } else if (row[0] == L"timer") {
                timers.push_back({(int)Number(row, 1), Word(row, 5), Number(row, 2), Number(row, 3), Number(row, 4)});
            } else if (row[0] == L"watch") {
                watch.startedAt = Number(row, 1), watch.before = Number(row, 2);
                for (size_t i = 3; i < row.size(); i++) {
                    watch.laps.push_back(Number(row, i));
                }
            } else if (row[0] == L"city" && row.size() > 1) {
                cities.push_back(row[1]);
            }
        }
    }
    std::string Write() const {
        std::wstring text;
        for (auto& a : alarms) {
            text += Format(L"alarm\t%d\t%d\t%u\t%d\t", a.hour, a.minute, a.days, a.on) + Clean(a.name) + L"\n";
        }
        for (auto& t : timers) {
            text += Format(L"timer\t%d\t%lld\t%lld\t%lld\t", t.id, t.total, t.endsAt, t.left) + Clean(t.name) + L"\n";
        }
        text += Format(L"watch\t%lld\t%lld", watch.startedAt, watch.before);
        for (long long lap : watch.laps) {
            text += Format(L"\t%lld", lap);
        }
        text += L"\n";
        for (auto& city : cities) {
            text += L"city\t" + city + L"\n";
        }
        return Utf8(text);
    }
    void Load() { Read(ReadFileText(Path())); }
    void Save() const { SaveSafely(Path(), Write()); }

    int AddTimer(long long total, std::wstring name, long long now) {
        int id = 1;
        for (auto& t : timers) {
            id = std::max(id, t.id + 1);
        }
        timers.push_back({id, std::move(name), total, now + total, 0});
        return id;
    }
    Timer* Find(int id) {
        const auto at = std::find_if(timers.begin(), timers.end(), [&](const Timer& t) { return t.id == id; });
        return at == timers.end() ? nullptr : &*at;
    }
    void Toggle(int id, long long now) {
        if (Timer* t = Find(id)) {
            if (t->endsAt) {
                t->left = t->Left(now), t->endsAt = 0;
            } else {
                t->endsAt = now + t->left, t->left = 0;
            }
        }
    }
    void Remove(int id) {
        std::erase_if(timers, [&](const Timer& t) { return t.id == id; });
    }
};

// "1:05:09", or "05:09".
inline std::wstring Long(long long ms, bool up = false) {
    const long long s = (ms + (up ? 999 : 0)) / 1000;
    return s >= 3600 ? Format(L"%lld:%02lld:%02lld", s / 3600, s / 60 % 60, s % 60) : Format(L"%02lld:%02lld", s / 60, s % 60);
}

struct City {
    PCWSTR id, polish, english, zone;
    float latitude, longitude;
};
inline const std::vector<City>& Cities() {
    static const std::vector<City> all{
        {L"warsaw", L"Warszawa", L"Warsaw", L"Central European Standard Time", 52.23f, 21.01f}, {L"london", L"Londyn", L"London", L"GMT Standard Time", 51.51f, -0.13f},
        {L"newyork", L"Nowy Jork", L"New York", L"Eastern Standard Time", 40.71f, -74.01f}, {L"losangeles", L"Los Angeles", L"Los Angeles", L"Pacific Standard Time", 34.05f, -118.24f},
        {L"tokyo", L"Tokio", L"Tokyo", L"Tokyo Standard Time", 35.68f, 139.69f}, {L"sydney", L"Sydney", L"Sydney", L"AUS Eastern Standard Time", -33.87f, 151.21f},
        {L"berlin", L"Berlin", L"Berlin", L"W. Europe Standard Time", 52.52f, 13.40f}, {L"paris", L"Paryż", L"Paris", L"Romance Standard Time", 48.86f, 2.35f},
        {L"madrid", L"Madryt", L"Madrid", L"Romance Standard Time", 40.42f, -3.70f}, {L"rome", L"Rzym", L"Rome", L"W. Europe Standard Time", 41.90f, 12.50f},
        {L"amsterdam", L"Amsterdam", L"Amsterdam", L"W. Europe Standard Time", 52.37f, 4.90f}, {L"brussels", L"Bruksela", L"Brussels", L"Romance Standard Time", 50.85f, 4.35f},
        {L"prague", L"Praga", L"Prague", L"Central Europe Standard Time", 50.08f, 14.44f}, {L"vienna", L"Wiedeń", L"Vienna", L"W. Europe Standard Time", 48.21f, 16.37f},
        {L"budapest", L"Budapeszt", L"Budapest", L"Central Europe Standard Time", 47.50f, 19.04f}, {L"stockholm", L"Sztokholm", L"Stockholm", L"W. Europe Standard Time", 59.33f, 18.07f},
        {L"oslo", L"Oslo", L"Oslo", L"W. Europe Standard Time", 59.91f, 10.75f}, {L"copenhagen", L"Kopenhaga", L"Copenhagen", L"Romance Standard Time", 55.68f, 12.57f},
        {L"helsinki", L"Helsinki", L"Helsinki", L"FLE Standard Time", 60.17f, 24.94f}, {L"vilnius", L"Wilno", L"Vilnius", L"FLE Standard Time", 54.69f, 25.28f},
        {L"kyiv", L"Kijów", L"Kyiv", L"FLE Standard Time", 50.45f, 30.52f}, {L"athens", L"Ateny", L"Athens", L"GTB Standard Time", 37.98f, 23.73f},
        {L"istanbul", L"Stambuł", L"Istanbul", L"Turkey Standard Time", 41.01f, 28.98f}, {L"lisbon", L"Lizbona", L"Lisbon", L"GMT Standard Time", 38.72f, -9.14f},
        {L"dublin", L"Dublin", L"Dublin", L"GMT Standard Time", 53.35f, -6.26f}, {L"reykjavik", L"Reykjavík", L"Reykjavik", L"Greenwich Standard Time", 64.15f, -21.94f},
        {L"cairo", L"Kair", L"Cairo", L"Egypt Standard Time", 30.04f, 31.24f}, {L"capetown", L"Kapsztad", L"Cape Town", L"South Africa Standard Time", -33.92f, 18.42f},
        {L"lagos", L"Lagos", L"Lagos", L"W. Central Africa Standard Time", 6.52f, 3.38f}, {L"nairobi", L"Nairobi", L"Nairobi", L"E. Africa Standard Time", -1.29f, 36.82f},
        {L"dubai", L"Dubaj", L"Dubai", L"Arabian Standard Time", 25.20f, 55.27f}, {L"delhi", L"Delhi", L"Delhi", L"India Standard Time", 28.61f, 77.21f},
        {L"mumbai", L"Mumbaj", L"Mumbai", L"India Standard Time", 19.08f, 72.88f}, {L"bangkok", L"Bangkok", L"Bangkok", L"SE Asia Standard Time", 13.76f, 100.50f},
        {L"singapore", L"Singapur", L"Singapore", L"Singapore Standard Time", 1.35f, 103.82f}, {L"hongkong", L"Hongkong", L"Hong Kong", L"China Standard Time", 22.32f, 114.17f},
        {L"shanghai", L"Szanghaj", L"Shanghai", L"China Standard Time", 31.23f, 121.47f}, {L"beijing", L"Pekin", L"Beijing", L"China Standard Time", 39.90f, 116.41f},
        {L"seoul", L"Seul", L"Seoul", L"Korea Standard Time", 37.57f, 126.98f}, {L"jakarta", L"Dżakarta", L"Jakarta", L"SE Asia Standard Time", -6.21f, 106.85f},
        {L"melbourne", L"Melbourne", L"Melbourne", L"AUS Eastern Standard Time", -37.81f, 144.96f}, {L"auckland", L"Auckland", L"Auckland", L"New Zealand Standard Time", -36.85f, 174.76f},
        {L"honolulu", L"Honolulu", L"Honolulu", L"Hawaiian Standard Time", 21.31f, -157.86f}, {L"anchorage", L"Anchorage", L"Anchorage", L"Alaskan Standard Time", 61.22f, -149.90f},
        {L"sanfrancisco", L"San Francisco", L"San Francisco", L"Pacific Standard Time", 37.77f, -122.42f}, {L"seattle", L"Seattle", L"Seattle", L"Pacific Standard Time", 47.61f, -122.33f},
        {L"denver", L"Denver", L"Denver", L"Mountain Standard Time", 39.74f, -104.99f}, {L"chicago", L"Chicago", L"Chicago", L"Central Standard Time", 41.88f, -87.63f},
        {L"toronto", L"Toronto", L"Toronto", L"Eastern Standard Time", 43.65f, -79.38f}, {L"miami", L"Miami", L"Miami", L"Eastern Standard Time", 25.76f, -80.19f},
        {L"mexico", L"Meksyk", L"Mexico City", L"Central Standard Time (Mexico)", 19.43f, -99.13f}, {L"bogota", L"Bogota", L"Bogotá", L"SA Pacific Standard Time", 4.71f, -74.07f},
        {L"saopaulo", L"São Paulo", L"São Paulo", L"E. South America Standard Time", -23.55f, -46.63f}, {L"buenosaires", L"Buenos Aires", L"Buenos Aires", L"Argentina Standard Time", -34.60f, -58.38f},
    };
    return all;
}
inline const City* CityOf(const std::wstring& id) {
    for (const City& city : Cities()) {
        if (id == city.id) {
            return &city;
        }
    }
    return nullptr;
}
inline PCWSTR NameOf(const City& city) { return IsPolish() ? city.polish : city.english; }

// The time in a city now. False if Windows doesn't know its zone.
inline bool TimeIn(const City& city, SYSTEMTIME& local) {
    static std::mutex mutex;
    static std::unordered_map<std::wstring, std::pair<bool, DYNAMIC_TIME_ZONE_INFORMATION>> known;
    std::lock_guard lock(mutex);
    auto at = known.find(city.zone);
    if (at == known.end()) {
        std::pair<bool, DYNAMIC_TIME_ZONE_INFORMATION> found{false, {}};
        for (DWORD i = 0; EnumDynamicTimeZoneInformation(i, &found.second) == ERROR_SUCCESS; i++) {
            if (wcscmp(found.second.TimeZoneKeyName, city.zone) == 0) {
                found.first = true;
                break;
            }
        }
        at = known.emplace(city.zone, found).first;
    }
    SYSTEMTIME utc;
    GetSystemTime(&utc);
    TIME_ZONE_INFORMATION zone;
    return at->second.first && GetTimeZoneInformationForYear(utc.wYear, &at->second.second, &zone) && SystemTimeToTzSpecificLocalTime(&zone, &utc, &local);
}

// ---- Reminders ----

struct Reminder {
    int id = 0, list = 0;
    std::wstring text, note;
    long long due = 0;     // On the wall. 0: no date.
    bool timed = false;    // Rings at that time, or only belongs to that day.
    bool done = false, flag = false, rung = false;
    long long doneAt = 0;
};
struct List {
    int id = 0, color = 0;
    std::wstring name;
};
struct Reminders {
    std::vector<List> lists;
    std::vector<Reminder> all;

    static std::wstring Path() { return DataFolder() + L"\\reminders.txt"; }
    void Read(const std::string& text) {
        *this = {};
        for (auto& row : Rows(text)) {
            if (row[0] == L"list") {
                lists.push_back({(int)Number(row, 1), (int)Number(row, 2), Word(row, 3)});
            } else if (row[0] == L"item") {
                Reminder r;
                r.id = (int)Number(row, 1), r.list = (int)Number(row, 2), r.due = Number(row, 3);
                const long long bits = Number(row, 4);
                r.timed = bits & 1, r.done = bits & 2, r.flag = bits & 4, r.rung = bits & 8;
                r.doneAt = Number(row, 5), r.text = Word(row, 6), r.note = Word(row, 7);
                all.push_back(std::move(r));
            }
        }
        if (lists.empty()) {
            lists.push_back({1, 0, T(L"Przypomnienia")});
        }
    }
    std::string Write() const {
        std::wstring text;
        for (auto& list : lists) {
            text += Format(L"list\t%d\t%d\t", list.id, list.color) + Clean(list.name) + L"\n";
        }
        for (auto& r : all) {
            text += Format(L"item\t%d\t%d\t%lld\t%d\t%lld\t", r.id, r.list, r.due, r.timed | r.done << 1 | r.flag << 2 | r.rung << 3, r.doneAt) + Clean(r.text) + L"\t" + Clean(r.note) + L"\n";
        }
        return Utf8(text);
    }
    void Load() { Read(ReadFileText(Path(), 1 << 24)); }
    void Save() const { SaveSafely(Path(), Write()); }

    Reminder* Find(int id) {
        const auto at = std::find_if(all.begin(), all.end(), [&](const Reminder& r) { return r.id == id; });
        return at == all.end() ? nullptr : &*at;
    }
    int NewId() const {
        int id = 1;
        for (auto& r : all) {
            id = std::max(id, r.id + 1);
        }
        return id;
    }
};

// Takes the day and the time out of "jutro 15:00 zadzwonić do mamy".
inline bool TakeDate(std::wstring& text, long long wall, long long& due, bool& timed) {
    auto plain = [](std::wstring s) {
        CharLowerBuffW(s.data(), (DWORD)s.size());
        static constexpr wchar_t from[] = L"ąćęłńóśźż", to[] = L"acelnoszz";
        for (wchar_t& c : s) {
            if (const wchar_t* at = c ? wcschr(from, c) : nullptr) {
                c = to[at - from];
            }
        }
        while (!s.empty() && wcschr(L",.;", s.back())) {
            s.pop_back();
        }
        return s;
    };
    std::vector<std::wstring> words, low;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find(L' ', at), text.size());
        if (end > at) {
            words.push_back(text.substr(at, end - at));
            low.push_back(plain(words.back()));
        }
        at = end + 1;
    }
    const long long today = Midnight(wall);
    long long day = 0;
    int minutes = -1;
    std::vector<bool> used(words.size());
    static const std::pair<PCWSTR, int> days[] = {
        {L"dzis", 0}, {L"dzisiaj", 0}, {L"today", 0}, {L"jutro", 1}, {L"tomorrow", 1}, {L"pojutrze", 2}};
    static const PCWSTR weekdays[7] = {L" poniedzialek monday ", L" wtorek tuesday ", L" sroda srode wednesday ", L" czwartek thursday ", L" piatek friday ", L" sobota sobote saturday ", L" niedziela niedziele sunday "};
    // "1 lipca", "July 1", "1.07.2027", and "1.07" at the start. The next one, if no year is said.
    static const PCWSTR months[12] = {L" stycznia january ", L" lutego february ", L" marca march ", L" kwietnia april ", L" maja may ", L" czerwca june ", L" lipca july ", L" sierpnia august ", L" wrzesnia september ", L" pazdziernika october ", L" listopada november ", L" grudnia december "};
    auto whole = [](const std::wstring& w, bool ending) {
        int n = 0;
        wchar_t rest[4] = L"";
        const int got = w.size() < 6 && !w.empty() && iswdigit(w[0]) ? swscanf_s(w.c_str(), L"%d%3s", &n, rest, 4) : 0;
        const std::wstring_view r = rest;
        return got == 1 || (got == 2 && ending && (r == L"st" || r == L"nd" || r == L"rd" || r == L"th")) ? n : 0;
    };
    auto date = [&](int d, int m, int year) {
        const SYSTEMTIME now = FromWall(today);
        for (int y = year ? year : now.wYear; y < (year ? year + 1 : now.wYear + 9); y++) {
            SYSTEMTIME t{};
            t.wYear = (WORD)y, t.wMonth = (WORD)m, t.wDay = (WORD)d;
            if (const long long at = Wall(t); at && FromWall(at).wMonth == m && (year || at >= today)) {  // Not every year has a 29th of February.
                return at;
            }
        }
        return 0LL;
    };
    for (size_t i = 0; i < low.size() && !day; i++) {
        const std::wstring& w = low[i];
        size_t first = i, last = i;
        int d = 0, m = 0, y = 0;
        for (int k = 0; k < 12; k++) {
            if (w.size() > 2 && std::wstring(months[k]).find(L" " + w + L" ") != std::wstring::npos) {
                m = k + 1;
            }
        }
        if (m) {
            if (i > 0 && (d = whole(low[i - 1], true)) != 0) {
                first = i - 1;
            } else if (i + 1 < low.size() && (d = whole(low[i + 1], true)) != 0) {
                last = i + 1;
            }
            if (d && last + 1 < low.size() && low[last + 1].size() == 4) {
                y = whole(low[last + 1], false);
                y = y >= 1900 && y < 3000 ? y : 0;
                last += y ? 1 : 0;
            }
        } else if (std::count(w.begin(), w.end(), L'.') && w.find_first_not_of(L"0123456789.") == std::wstring::npos) {
            const int got = swscanf_s(w.c_str(), L"%d.%d.%d", &d, &m, &y);
            const size_t dot = w.find(L'.');
            if (got < 2 || (got == 3 && (y < 1900 || y >= 3000)) || (got == 2 && (i > 0 || w.size() != dot + 3))) {
                continue;
            }
        }
        if (d < 1 || d > 31 || m < 1 || m > 12 || !(day = date(d, m, y))) {
            continue;
        }
        std::fill(used.begin() + first, used.begin() + last + 1, true);
        if (first > 0 && (low[first - 1] == L"dnia" || low[first - 1] == L"on")) {
            used[first - 1] = true;
        }
    }
    for (size_t i = 0; i < low.size(); i++) {
        if (used[i]) {
            continue;
        }
        const std::wstring& w = low[i];
        auto before = [&](std::initializer_list<PCWSTR> list) {
            for (PCWSTR one : list) {
                if (i > 0 && low[i - 1] == one) {
                    used[i - 1] = true;
                    return true;
                }
            }
            return false;
        };
        bool took = false;
        for (auto& [name, plus] : days) {
            if (!day && w == name) {
                day = today + plus * kDay, took = true;
            }
        }
        for (int k = 0; k < 7 && !day; k++) {
            if (std::wstring(weekdays[k]).find(L" " + w + L" ") != std::wstring::npos && w.size() > 3) {
                const int now = (FromWall(today).wDayOfWeek + 6) % 7;
                day = today + ((k - now + 6) % 7 + 1) * kDay, took = true;
                before({L"w", L"we", L"on"});
            }
        }
        int h = 0, m = 0;
        wchar_t rest = 0;
        if (!took && minutes < 0) {
            const bool colon = swscanf_s(w.c_str(), L"%d:%d%c", &h, &m, &rest, 1) == 2 && w.size() >= 4;
            // "o 15", "at 5pm".
            wchar_t half[4] = L"";
            bool hour = false;
            if (!colon) {
                m = 0;
                const int n = swscanf_s(w.c_str(), L"%d%3s", &h, half, 4);
                const bool pm = n == 2 && wcscmp(half, L"pm") == 0, am = n == 2 && wcscmp(half, L"am") == 0;
                hour = (n == 1 || pm || am) && (pm || am || (i > 0 && (low[i - 1] == L"o" || low[i - 1] == L"at")));
                if (hour && (pm || am)) {
                    h = h % 12 + (pm ? 12 : 0);
                }
            }
            if ((colon || hour) && h >= 0 && h < 24 && m >= 0 && m < 60) {
                minutes = h * 60 + m, took = true;
                before({L"o", L"at"});
            }
        }
        used[i] = used[i] || took;
    }
    if (!day && minutes < 0) {
        return false;
    }
    std::wstring left;
    for (size_t i = 0; i < words.size(); i++) {
        if (!used[i]) {
            left += (left.empty() ? L"" : L" ") + words[i];
        }
    }
    if (left.empty()) {
        return false;  // There has to be something to do.
    }
    timed = minutes >= 0;
    due = (day ? day : today) + std::max(minutes, 0) * 60;
    if (!day && due <= wall) {
        due += kDay;  // That time has passed today.
    }
    text = left;
    return true;
}

// ---- What rings, for the shell ----

struct Ring {
    enum Kind { kAlarm, kTimer, kReminder, kEvent, kNote, kUpdate } kind;
    int id = 0;
    std::wstring title, text;
};

class Ringer {
   public:
    Clocks clocks;
    Reminders reminders;

    // Often, but not for every frame. Says what has just become due.
    std::vector<Ring> Look() {
        if (const long long changed = ChangedAt(Clocks::Path()); changed != m_clocksAt) {
            m_clocksAt = changed;
            clocks.Load();
        }
        if (const long long changed = ChangedAt(Reminders::Path()); changed != m_remindersAt) {
            m_remindersAt = changed;
            reminders.Load();
        }
        return Due(Now(), WallNow());
    }
    // Also changes what was due, and says so with `changed`.
    std::vector<Ring> Due(long long now, long long wall) {
        std::vector<Ring> rings;
        clocksChanged = remindersChanged = false;
        for (Timer& t : clocks.timers) {
            if (t.endsAt && t.endsAt <= now) {
                rings.push_back({Ring::kTimer, t.id, t.name.empty() ? T(L"Minutnik") : t.name, T(L"Czas minął")});
                clocksChanged = true;
            }
        }
        std::erase_if(clocks.timers, [&](const Timer& t) { return t.endsAt && t.endsAt <= now; });
        // Not those that were due while the PC was off, or asleep for long.
        if (m_wall && wall > m_wall && wall - m_wall < 120) {
            for (size_t i = 0; i < clocks.alarms.size(); i++) {
                Alarm& a = clocks.alarms[i];
                if (const long long next = a.on ? a.Next(m_wall) : 0; next && next <= wall) {
                    rings.push_back({Ring::kAlarm, (int)i, a.name.empty() ? T(L"Budzik") : a.name, Format(L"%d:%02d", a.hour, a.minute)});
                    if (!a.days) {
                        a.on = false;
                        clocksChanged = true;
                    }
                }
            }
        }
        m_wall = wall;
        for (Reminder& r : reminders.all) {
            if (r.timed && !r.done && !r.rung && r.due <= wall) {
                r.rung = remindersChanged = true;
                const SYSTEMTIME t = FromWall(r.due);
                rings.push_back({Ring::kReminder, r.id, r.text, r.note.empty() ? Format(L"%d:%02d", t.wHour, t.wMinute) : r.note});
            }
        }
        return rings;
    }
    void SaveChanges() {
        if (clocksChanged) {
            clocks.Save();
            m_clocksAt = ChangedAt(Clocks::Path());
        }
        if (remindersChanged) {
            reminders.Save();
            m_remindersAt = ChangedAt(Reminders::Path());
        }
    }
    bool clocksChanged = false, remindersChanged = false;

   private:
    long long m_clocksAt = -1, m_remindersAt = -1, m_wall = 0;
};

}  // namespace schedule
