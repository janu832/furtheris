// The calendar: events in a file on this PC, without any account. Reads and writes
// .ics files too, which every other calendar has.
#pragma once
#include "schedule.h"

namespace events {

enum Repeat { kOnce, kDaily, kWeekly, kMonthly, kYearly, kRepeats };

struct Event {
    int id = 0;
    std::wstring title, place;
    long long start = 0, end = 0;  // On the wall, in seconds. All days end at the midnight after the last one.
    bool allDay = false;
    int color = 0;
    int repeat = kOnce, every = 1;
    unsigned days = 0;             // For weeks: a bit for each day, Monday first. None: the day of `start`.
    long long until = 0;           // The last moment at which it may start again.
    int alert = -1;                // Minutes before, or -1.
};
struct Time {
    const Event* event;
    long long start, end;
};

inline int DaysIn(int year, int month) { return month == 2 ? (year % 4 == 0 && (year % 100 || year % 400 == 0) ? 29 : 28) : month == 4 || month == 6 || month == 9 || month == 11 ? 30 : 31; }
inline long long WallOf(int year, int month, int day, int second = 0) {
    SYSTEMTIME t{};
    t.wYear = (WORD)year, t.wMonth = (WORD)month, t.wDay = (WORD)day;
    return schedule::Wall(t) + second;
}
// Whatever a file says: before the year 9000, and not longer than ten years.
inline void Limit(Event& e) {
    e.start = std::clamp(e.start, 0LL, 233000000000LL);
    e.end = std::clamp(e.end, e.start, e.start + 3660 * schedule::kDay);
    e.until = std::clamp(e.until, 0LL, 233000000000LL);
    e.alert = std::clamp(e.alert, -1, 40000);
}
inline int Weekday(long long wall) { return (schedule::FromWall(wall).wDayOfWeek + 6) % 7; }  // Monday first.

// Calls `f` with every start in [from, to), in order.
template <class F>
inline void Starts(const Event& e, long long from, long long to, F&& f) {
    const long long length = std::max(0LL, e.end - e.start), last = e.until ? std::min(to, e.until + 1) : to;
    const int every = std::max(1, e.every);
    auto give = [&](long long start) {
        if (start >= e.start && start < last && start + std::max(length, 1LL) > from) {
            f(start);
        }
    };
    if (e.repeat == kOnce) {
        if (e.start < to && e.start + std::max(length, 1LL) > from) {
            f(e.start);
        }
        return;
    }
    const long long clock = e.start % schedule::kDay, first = schedule::Midnight(e.start);
    if (e.repeat == kDaily || e.repeat == kWeekly) {
        const long long week = first - Weekday(first) * schedule::kDay;
        // Not from the very first one, if that's long ago.
        long long day = std::max(first, schedule::Midnight(std::max(from - length, first)) - schedule::kDay);
        for (; day < last; day += schedule::kDay) {
            if (e.repeat == kDaily) {
                if ((day - first) / schedule::kDay % every == 0) {
                    give(day + clock);
                }
            } else if ((day - week) / (7 * schedule::kDay) % every == 0 && ((e.days ? e.days : 1u << Weekday(first)) >> Weekday(day) & 1)) {
                give(day + clock);
            }
        }
        return;
    }
    const SYSTEMTIME t = schedule::FromWall(e.start), low = schedule::FromWall(std::max(from - length, e.start));
    const int step = e.repeat == kYearly ? 12 * every : every, origin = t.wYear * 12 + t.wMonth - 1;
    int month = std::max(0, (low.wYear * 12 + low.wMonth - 1 - origin) / step) * step + origin;
    for (int i = 0; i < 2000; i++, month += step) {
        const int year = month / 12, m = month % 12 + 1;
        if (year > 9000 || WallOf(year, m, 1) >= last) {
            break;
        }
        if (t.wDay <= DaysIn(year, m)) {  // No 31st of April.
            give(WallOf(year, m, t.wDay) + clock);
        }
    }
}

struct Calendar {
    std::vector<Event> all;

    static std::wstring Path() { return DataFolder() + L"\\events.txt"; }
    void Read(const std::string& text) {
        all.clear();
        for (auto& row : schedule::Rows(text)) {
            if (row[0] == L"event" && row.size() >= 13) {
                Event e;
                e.id = (int)schedule::Number(row, 1), e.start = schedule::Number(row, 2), e.end = schedule::Number(row, 3), e.allDay = schedule::Number(row, 4) != 0;
                e.color = std::clamp((int)schedule::Number(row, 5), 0, 7), e.repeat = std::clamp((int)schedule::Number(row, 6), 0, kRepeats - 1), e.every = std::clamp((int)schedule::Number(row, 7), 1, 1000);
                e.days = (unsigned)schedule::Number(row, 8) & 127, e.until = schedule::Number(row, 9), e.alert = (int)schedule::Number(row, 10);
                e.title = row[11], e.place = row[12];
                Limit(e);
                all.push_back(std::move(e));
            }
        }
    }
    std::string Write() const {
        std::wstring text;
        for (auto& e : all) {
            text += Format(L"event\t%d\t%lld\t%lld\t%d\t%d\t%d\t%d\t%u\t%lld\t%d\t", e.id, e.start, e.end, e.allDay, e.color, e.repeat, e.every, e.days, e.until, e.alert) + schedule::Clean(e.title) + L"\t" + schedule::Clean(e.place) + L"\n";
        }
        return Utf8(text);
    }
    void Load() { Read(ReadFileText(Path(), 1 << 24)); }
    void Save() const { schedule::SaveSafely(Path(), Write()); }
    Event* Find(int id) {
        for (Event& e : all) {
            if (e.id == id) {
                return &e;
            }
        }
        return nullptr;
    }
    int NewId() const {
        int id = 0;
        for (auto& e : all) {
            id = std::max(id, e.id);
        }
        return id + 1;
    }
    // Everything in [from, to), the first one first, and all days before the rest.
    std::vector<Time> Between(long long from, long long to) const {
        std::vector<Time> times;
        for (const Event& e : all) {
            Starts(e, from, to, [&](long long start) { times.push_back({&e, start, start + std::max(0LL, e.end - e.start)}); });
        }
        std::stable_sort(times.begin(), times.end(), [](const Time& a, const Time& b) { return std::tuple(schedule::Midnight(a.start), !a.event->allDay, a.start) < std::tuple(schedule::Midnight(b.start), !b.event->allDay, b.start); });
        return times;
    }
    // What has to be told about in (was, now].
    std::vector<Time> Alerts(long long was, long long now) const {
        std::vector<Time> times;
        for (const Event& e : all) {
            if (e.alert >= 0) {
                const long long before = e.alert * 60LL;
                Starts(e, was + before, now + before + 1, [&](long long start) {
                    if (start - before > was && start - before <= now) {
                        times.push_back({&e, start, start + e.end - e.start});
                    }
                });
            }
        }
        return times;
    }
};

// ---- Holidays ----

struct Holiday {
    int month, day;
    PCWSTR name;
};
inline void Easter(int year, int& month, int& day) {
    const int a = year % 19, b = year / 100, c = year % 100, d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3, h = (19 * a + b - d - g + 15) % 30, i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7,
              m = (a + 11 * h + 22 * l) / 451;
    month = (h + l - 7 * m + 114) / 31, day = (h + l - 7 * m + 114) % 31 + 1;
}
// Those on which Poland is closed. Empty for a day that isn't one.
inline std::wstring HolidayOf(long long wall) {
    static const Holiday fixed[] = {{1, 1, L"Nowy Rok"}, {1, 6, L"Trzech Króli"}, {5, 1, L"Święto Pracy"}, {5, 3, L"Święto Konstytucji 3 Maja"}, {8, 15, L"Wniebowzięcie NMP"}, {11, 1, L"Wszystkich Świętych"},
                                    {11, 11, L"Święto Niepodległości"}, {12, 24, L"Wigilia"}, {12, 25, L"Boże Narodzenie"}, {12, 26, L"Drugi dzień świąt"}};
    const SYSTEMTIME t = schedule::FromWall(wall);
    for (const Holiday& h : fixed) {
        if (h.month == t.wMonth && h.day == t.wDay && (h.month != 12 || h.day != 24 || t.wYear >= 2025)) {
            return h.name;
        }
    }
    int month, day;
    Easter(t.wYear, month, day);
    const long long after = (schedule::Midnight(wall) - WallOf(t.wYear, month, day)) / schedule::kDay;
    return after == 0 ? L"Wielkanoc" : after == 1 ? L"Poniedziałek Wielkanocny" : after == 49 ? L"Zielone Świątki" : after == 60 ? L"Boże Ciało" : L"";
}
inline bool InPoland() {
    static const bool in = [] {
        WCHAR where[16] = L"";
        GetUserDefaultGeoName(where, ARRAYSIZE(where));
        return wcscmp(where, L"PL") == 0;
    }();
    return in;
}

// ---- Files of other calendars ----

// "20261225", "20261225T180000", "20261225T170000Z".
inline long long IcsTime(const std::string& text, bool& day) {
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
    const int n = sscanf(text.c_str(), "%4d%2d%2dT%2d%2d%2d", &y, &mo, &d, &h, &mi, &s);
    if (n < 3 || y < 1601 || mo < 1 || mo > 12 || d < 1 || d > DaysIn(y, mo) || h < 0 || mi < 0 || s < 0) {
        return 0;
    }
    day = n < 5;
    const long long wall = WallOf(y, mo, d, h * 3600 + mi * 60 + s);
    if (day || !text.ends_with("Z")) {
        return wall;
    }
    // To the clock here.
    SYSTEMTIME utc = schedule::FromWall(wall), local;
    return SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local) ? schedule::Wall(local) : wall;
}
inline std::vector<Event> ReadIcs(const std::string& all) {
    // Long lines go on after a line break and a space.
    std::vector<std::string> lines;
    for (size_t at = all.starts_with("\xEF\xBB\xBF") ? 3 : 0; at < all.size();) {
        const size_t end = std::min(all.find('\n', at), all.size());
        std::string line = all.substr(at, end - at);
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (!line.empty() && (line[0] == ' ' || line[0] == '\t') && !lines.empty()) {
            lines.back() += line.substr(1);
        } else {
            lines.push_back(std::move(line));
        }
        at = end + 1;
    }
    auto text = [](const std::string& s) {
        std::string out;
        for (size_t i = 0; i < s.size(); i++) {
            if (s[i] == '\\' && i + 1 < s.size()) {
                i++;
                out += s[i] == 'n' || s[i] == 'N' ? ' ' : s[i];
            } else {
                out += s[i];
            }
        }
        return Wide(out);
    };
    // "-PT1H30M" in seconds.
    auto duration = [](const std::string& s) {
        long long sum = 0, n = 0;
        for (char c : s) {
            if (c >= '0' && c <= '9') {
                n = std::min(n * 10 + c - '0', 100000LL);
            } else {
                sum = std::min(sum, 1000000000LL);
                sum += c == 'W' ? n * 604800 : c == 'D' ? n * 86400 : c == 'H' ? n * 3600 : c == 'M' ? n * 60 : c == 'S' ? n : 0;
                n = c == 'P' || c == 'T' || c == '-' || c == '+' || isalpha((unsigned char)c) ? 0 : n;
            }
        }
        return s.starts_with("-") ? -sum : sum;
    };
    std::vector<Event> found;
    Event e;
    bool in = false, alarm = false, cancelled = false;
    int count = 0;
    long long length = -1;
    for (const std::string& line : lines) {
        const size_t colon = [&] {
            bool quoted = false;
            for (size_t i = 0; i < line.size(); i++) {
                quoted ^= line[i] == '"';
                if (line[i] == ':' && !quoted) {
                    return i;
                }
            }
            return std::string::npos;
        }();
        if (colon == std::string::npos) {
            continue;
        }
        const std::string name = line.substr(0, std::min(line.find(';'), colon)), value = line.substr(colon + 1);
        if (name == "BEGIN") {
            if (value == "VEVENT") {
                e = {}, in = true, alarm = cancelled = false, count = 0, length = -1;
            }
            alarm |= value == "VALARM";
            continue;
        }
        if (name == "END") {
            if (value == "VALARM") {
                alarm = false;
            } else if (value == "VEVENT" && in) {
                in = false;
                if (!e.start || cancelled) {
                    continue;
                }
                if (length >= 0) {
                    e.end = e.start + length;
                }
                e.end = std::max(e.end, e.allDay ? e.start + schedule::kDay : e.start);
                Limit(e);
                if (count > 0 && e.repeat != kOnce) {
                    // So many times: the last one is looked for.
                    int left = count;
                    Event all = e;
                    all.until = 0;
                    Starts(all, e.start, e.start + 200LL * 366 * schedule::kDay, [&](long long start) {
                        if (left-- == 1) {
                            e.until = start;
                        }
                    });
                }
                found.push_back(e);
            }
            continue;
        }
        if (!in) {
            continue;
        }
        if (alarm) {
            if (name == "TRIGGER" && value.find('P') != std::string::npos) {
                e.alert = (int)std::clamp(-duration(value) / 60, 0LL, 40000LL);
            }
        } else if (name == "SUMMARY") {
            e.title = text(value);
        } else if (name == "LOCATION") {
            e.place = text(value);
        } else if (name == "STATUS") {
            cancelled = value == "CANCELLED";
        } else if (name == "DTSTART") {
            e.start = IcsTime(value, e.allDay);
        } else if (name == "DTEND") {
            bool day;
            e.end = IcsTime(value, day);
        } else if (name == "DURATION") {
            length = duration(value);
        } else if (name == "RRULE") {
            for (size_t at = 0; at < value.size();) {
                const size_t end = std::min(value.find(';', at), value.size()), is = value.find('=', at);
                if (is < end) {
                    const std::string key = value.substr(at, is - at), what = value.substr(is + 1, end - is - 1);
                    if (key == "FREQ") {
                        e.repeat = what == "DAILY" ? kDaily : what == "WEEKLY" ? kWeekly : what == "MONTHLY" ? kMonthly : what == "YEARLY" ? kYearly : kOnce;
                    } else if (key == "INTERVAL") {
                        e.every = std::clamp(atoi(what.c_str()), 1, 1000);
                    } else if (key == "COUNT") {
                        count = atoi(what.c_str());
                    } else if (key == "UNTIL") {
                        bool day = false;
                        e.until = IcsTime(what, day);
                        e.until += day ? schedule::kDay - 1 : 0;
                    } else if (key == "BYDAY") {
                        static const char* const names[] = {"MO", "TU", "WE", "TH", "FR", "SA", "SU"};
                        for (int i = 0; i < 7; i++) {
                            e.days |= what.find(names[i]) != std::string::npos ? 1u << i : 0;
                        }
                    }
                }
                at = end + 1;
            }
            if (e.repeat != kWeekly) {
                e.days = 0;
            }
        }
    }
    return found;
}
inline std::string WriteIcs(const std::vector<Event>& all) {
    auto text = [](const std::wstring& s) {
        std::string out;
        for (char c : Utf8(s)) {
            if (c == ',' || c == ';' || c == '\\') {
                out += '\\';
            }
            out += c;
        }
        return out;
    };
    auto time = [](long long wall, bool day) {
        const SYSTEMTIME t = schedule::FromWall(wall);
        return Utf8(day ? Format(L"%04d%02d%02d", t.wYear, t.wMonth, t.wDay) : Format(L"%04d%02d%02dT%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond));
    };
    std::string out = "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//Furtheris//Calendar//EN\r\n";
    static const char* const often[] = {"", "DAILY", "WEEKLY", "MONTHLY", "YEARLY"};
    static const char* const names[] = {"MO", "TU", "WE", "TH", "FR", "SA", "SU"};
    SYSTEMTIME now;
    GetSystemTime(&now);
    for (const Event& e : all) {
        const std::string kind = e.allDay ? ";VALUE=DATE:" : ":";
        out += "BEGIN:VEVENT\r\nUID:furtheris-" + std::to_string(e.id) + "-" + std::to_string(e.start) + "\r\nDTSTAMP:" + time(schedule::Wall(now), false) + "Z\r\nDTSTART" + kind + time(e.start, e.allDay) + "\r\nDTEND" + kind + time(e.end, e.allDay) +
               "\r\nSUMMARY:" + text(e.title) + "\r\n";
        if (!e.place.empty()) {
            out += "LOCATION:" + text(e.place) + "\r\n";
        }
        if (e.repeat != kOnce) {
            out += std::string("RRULE:FREQ=") + often[e.repeat] + (e.every > 1 ? ";INTERVAL=" + std::to_string(e.every) : "") + (e.until ? ";UNTIL=" + time(e.until, false) : "");
            if (e.days) {
                out += ";BYDAY=";
                bool first = true;
                for (int i = 0; i < 7; i++) {
                    if (e.days >> i & 1) {
                        out += std::string(first ? "" : ",") + names[i];
                        first = false;
                    }
                }
            }
            out += "\r\n";
        }
        if (e.alert >= 0) {
            out += "BEGIN:VALARM\r\nACTION:DISPLAY\r\nDESCRIPTION:" + text(e.title) + "\r\nTRIGGER:-PT" + std::to_string(e.alert) + "M\r\nEND:VALARM\r\n";
        }
        out += "END:VEVENT\r\n";
    }
    return out + "END:VCALENDAR\r\n";
}

}  // namespace events
