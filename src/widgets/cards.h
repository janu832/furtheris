// The small widgets: a calendar, notes, reminders and so on. What they look like
// is drawn from `Data`, on any target, so the gallery shows them too.
#pragma once
#include "../core/events.h"
#include "../core/processes.h"
#include "../core/schedule.h"
#include "../shell/glyphs.h"
#include "../shell/status.h"
#include "../core/stocks.h"
#include "../shell/weather_art.h"

namespace cards {

enum Kind { kCalendar, kNote, kReminders, kBattery, kLoad, kTimer, kCountdown, kPhoto, kWorld, kWeather, kStocks, kKinds };
enum Size { kSmall, kMedium, kLarge, kSizes };
enum Theme { kAuto, kLight, kDark, kThemes };
// What can be clicked. The first ones are for each row.
enum Part { kRow = 0, kPreset = 20, kPause = 40, kStop = 41, kRemove = 90, kNothing = -1 };

inline constexpr PCWSTR kKeys[kKinds] = {L"calendar", L"note", L"reminders", L"battery", L"load", L"timer", L"countdown", L"photo", L"world", L"weather", L"stocks"};
inline constexpr PCWSTR kNames[kKinds] = {L"Kalendarz", L"Notatka", L"Przypomnienia", L"Bateria", L"Obciążenie komputera", L"Minutnik", L"Odliczanie", L"Zdjęcie", L"Czas na świecie", L"Pogoda", L"Giełda"};
inline constexpr PCWSTR kAbout[kKinds] = {L"Dzisiejszy dzień i cały miesiąc.", L"Początek notatki. Kliknij, żeby ją otworzyć.", L"To, co jest na dzisiaj. Kółko oznacza jako zrobione.", L"Ile zostało i czy się ładuje.",
                                          L"Procesor i pamięć. Duży pokazuje też najcięższe programy.", L"Startuje jednym kliknięciem.", L"Ile dni zostało do ważnego dnia.", L"Zdjęcie albo cały folder, co godzinę inne.",
                                          L"Godzina w wybranych miastach.", L"Teraz, za kilka godzin i na najbliższe dni, z wschodem słońca.", L"Kursy akcji, walut i kryptowalut z ostatnich minut."};
inline constexpr int kPresets[4] = {1, 5, 10, 25};

inline constexpr float kSide = 160, kGap = 18;
inline D2D1_SIZE_F SizeOf(int size) { return {size == kSmall ? kSide : 2 * kSide + kGap, size == kLarge ? 2 * kSide + kGap : kSide}; }

inline constexpr Color kRed{1.0f, 0.27f, 0.23f}, kOrange{1.0f, 0.58f, 0.04f}, kYellow{1.0f, 0.78f, 0.10f}, kGreen{0.20f, 0.80f, 0.36f}, kRose{0.98f, 0.36f, 0.52f}, kViolet{0.60f, 0.42f, 0.98f}, kTeal{0.16f, 0.70f, 0.80f};
inline constexpr Color kLists[8] = {{0.20f, 0.52f, 0.98f}, {0.98f, 0.58f, 0.15f}, {0.96f, 0.30f, 0.30f}, {0.22f, 0.76f, 0.42f}, {0.62f, 0.40f, 0.95f}, {0.98f, 0.78f, 0.18f}, {0.95f, 0.38f, 0.62f}, {0.20f, 0.70f, 0.80f}};
inline Color With(Color c, float a) { return {c.r, c.g, c.b, c.a * a}; }

struct Picture {
    UINT width = 0, height = 0;
    std::vector<uint32_t> pixels;
};
struct Heavy {
    std::wstring name;
    float cpu = 0;
    long long memory = 0;
};

// What all of them show. The shell keeps it.
struct Data {
    SYSTEMTIME now{};
    Status status;
    const schedule::Clocks* clocks = nullptr;
    const schedule::Reminders* reminders = nullptr;
    processes::Load load;
    std::vector<float> cpu, memory;  // The last ones at the end.
    std::vector<Heavy> heavy;
    unsigned looks = 0;              // How often the load was looked at.
    const events::Calendar* events = nullptr;
    weather::Report weather;
    std::map<std::wstring, stocks::Quote> quotes;
    unsigned weatherLooks = 0, quoteLooks = 0;
};
// And what only one does.
struct Own {
    std::wstring config;
    std::wstring text;                 // Of the note.
    std::shared_ptr<Picture> picture;
};

// ---- Texts ----

inline std::wstring Dated(const SYSTEMTIME& t, PCWSTR format, bool capital = false) {
    WCHAR text[80] = L"";
    GetDateFormatEx(IsPolish() ? L"pl-PL" : L"en-US", 0, &t, format, text, ARRAYSIZE(text), nullptr);
    if (capital) {
        CharUpperBuffW(text, 1);
    }
    return text;
}
inline std::wstring MonthName(const SYSTEMTIME& t) {
    // The months alone, as "grudzień" and not "grudnia".
    SYSTEMTIME first = t;
    first.wDay = 1;
    std::wstring name = Dated(first, L"MMMM yyyy", true);
    return name.substr(0, name.rfind(L' '));
}
inline std::wstring Hours(const SYSTEMTIME& t) {
    WCHAR text[40] = L"";
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &t, nullptr, text, ARRAYSIZE(text));
    return text;
}
inline int FirstOfWeek() {
    DWORD first = 0;
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IFIRSTDAYOFWEEK | LOCALE_RETURN_NUMBER, (PWSTR)&first, sizeof(first) / sizeof(WCHAR));
    return (int)first;
}
// The days of a month, with 0 for what's before its first one.
inline std::vector<int> Month(const SYSTEMTIME& t, int firstOfWeek) {
    const long long start = schedule::Midnight(schedule::Wall(t)) - (t.wDay - 1) * schedule::kDay;
    const int before = (schedule::FromWall(start).wDayOfWeek - (firstOfWeek + 1) % 7 + 7) % 7;
    std::vector<int> all(before, 0);
    for (int i = 1; i <= 31 && schedule::FromWall(start + (i - 1) * schedule::kDay).wMonth == t.wMonth; i++) {
        all.push_back(i);
    }
    return all;
}
inline std::wstring Days(long long n) {
    if (!IsPolish()) {
        return n == 1 ? L"day" : L"days";
    }
    return n == 1 ? L"dzień" : L"dni";
}

// ---- What's to be done ----

struct Todo {
    const schedule::Reminder* what;
    bool late;
};
// For today and what's late, or everything when there's nothing for today.
inline std::vector<Todo> Todos(const Data& d, bool& today) {
    std::vector<Todo> all;
    if (!d.reminders) {
        return all;
    }
    const long long wall = schedule::Wall(d.now), tomorrow = schedule::Midnight(wall) + schedule::kDay;
    for (const bool only : {true, false}) {
        today = only;
        for (auto& r : d.reminders->all) {
            if (!r.done && (!only || (r.due && r.due < tomorrow))) {
                all.push_back({&r, r.due && r.due < (r.timed ? wall : schedule::Midnight(wall))});
            }
        }
        if (!all.empty()) {
            break;
        }
    }
    std::stable_sort(all.begin(), all.end(), [](const Todo& a, const Todo& b) { return (a.what->due ? a.what->due : 1LL << 60) < (b.what->due ? b.what->due : 1LL << 60); });
    return all;
}
inline Color ColorOf(const Data& d, const schedule::Reminder& r) {
    for (auto& list : d.reminders->lists) {
        if (list.id == r.list) {
            return kLists[std::clamp(list.color, 0, 7)];
        }
    }
    return kLists[0];
}
inline std::wstring When(const Data& d, const schedule::Reminder& r) {
    if (!r.due) {
        return L"";
    }
    const SYSTEMTIME at = schedule::FromWall(r.due);
    const long long days = (schedule::Midnight(r.due) - schedule::Midnight(schedule::Wall(d.now))) / schedule::kDay;
    const std::wstring day = days == 0 ? T(L"dzisiaj") : days == 1 ? T(L"jutro") : days == -1 ? T(L"wczoraj") : Dated(at, L"d MMM");
    return r.timed ? (days == 0 ? Hours(at) : day + L", " + Hours(at)) : day;
}

// ---- Countdown: "date|name" ----

struct Goal {
    long long wall = 0;
    std::wstring name;
};
inline Goal GoalOf(const Own& own, const SYSTEMTIME& now) {
    Goal goal;
    const size_t cut = own.config.find(L'|');
    if (cut != std::wstring::npos) {
        goal = {_wtoi64(own.config.c_str()), own.config.substr(cut + 1)};
    }
    if (!goal.wall) {
        SYSTEMTIME first{};
        first.wYear = now.wYear + 1, first.wMonth = 1, first.wDay = 1;
        goal = {schedule::Wall(first), T(L"Nowy Rok")};
    }
    return goal;
}

inline std::vector<const schedule::City*> CitiesOf(const Data& d) {
    std::vector<const schedule::City*> all;
    for (auto& id : d.clocks ? d.clocks->cities : std::vector<std::wstring>{}) {
        if (const schedule::City* city = schedule::CityOf(id)) {
            all.push_back(city);
        }
    }
    for (PCWSTR id : {L"newyork", L"london", L"tokyo", L"sydney"}) {
        const schedule::City* city = schedule::CityOf(id);
        if (all.size() < 4 && std::find(all.begin(), all.end(), city) == all.end()) {
            all.push_back(city);
        }
    }
    return all;
}
inline const schedule::Timer* FirstTimer(const Data& d) {
    const schedule::Timer* first = nullptr;
    const long long now = schedule::Now();
    for (auto& t : d.clocks ? d.clocks->timers : std::vector<schedule::Timer>{}) {
        if (!first || std::pair(!t.Running(), t.Left(now)) < std::pair(!first->Running(), first->Left(now))) {
            first = d.clocks->timers.data() + (&t - d.clocks->timers.data());
        }
    }
    return first;
}

// What the calendar shows: events, and reminders with a date.
struct Coming {
    std::wstring title, when;
    long long start;
    Color color;
};
inline std::vector<Coming> Soon(const Data& d, long long from, long long to) {
    std::vector<Coming> all;
    const long long wall = schedule::Wall(d.now);
    auto day = [&](long long at) {
        const long long away = (schedule::Midnight(at) - schedule::Midnight(wall)) / schedule::kDay;
        return away <= 0 ? T(L"dzisiaj") : away == 1 ? T(L"jutro") : Dated(schedule::FromWall(at), L"d MMM");
    };
    if (d.events) {
        for (const events::Time& t : d.events->Between(from, to)) {
            const long long away = schedule::Midnight(t.start) - schedule::Midnight(wall);
            all.push_back({t.event->title, t.event->allDay ? day(t.start) : (away > 0 ? day(t.start) + L", " : L"") + Hours(schedule::FromWall(t.start)), t.start, kLists[t.event->color]});
        }
    }
    for (auto& r : d.reminders ? d.reminders->all : std::vector<schedule::Reminder>{}) {
        if (!r.done && r.due >= from && r.due < to) {
            all.push_back({r.text, When(d, r), r.due, ColorOf(d, r)});
        }
    }
    std::stable_sort(all.begin(), all.end(), [](const Coming& a, const Coming& b) { return a.start < b.start; });
    return all;
}

// Something else for every other picture, so that it's only painted when it changes.
inline std::wstring Stamp(int kind, int size, const Data& d, const Own& own) {
    const SYSTEMTIME& n = d.now;
    const std::wstring day = Format(L"%d-%d-%d ", n.wYear, n.wMonth, n.wDay), minute = day + Format(L"%d:%d ", n.wHour, n.wMinute);
    switch (kind) {
        case kCalendar:
        case kReminders: {
            if (kind == kCalendar && size == kSmall) {
                return day;
            }
            std::wstring all = minute;
            bool today;
            for (const Todo& t : Todos(d, today)) {
                all += Format(L"%d %d %lld ", t.what->id, t.late, t.what->due) + t.what->text + L"\n";
            }
            if (kind == kCalendar) {
                const long long wall = schedule::Midnight(schedule::Wall(n));
                for (const Coming& c : Soon(d, wall, wall + 40 * schedule::kDay)) {
                    all += Format(L"%lld ", c.start) + c.title;
                }
            }
            return all;
        }
        case kNote: return own.config + L"\n" + own.text;
        case kBattery: return Format(L"%d %d %d", d.status.battery, d.status.charging, d.status.onBattery);
        case kLoad: return Format(L"%u", d.looks);
        case kTimer: {
            const schedule::Timer* t = FirstTimer(d);
            return t ? Format(L"%d %d %lld ", t->id, t->Running(), (t->Left(schedule::Now()) + 999) / 1000) + t->name : std::wstring(L"none");
        }
        case kCountdown: return day + own.config;
        case kPhoto: return Format(L"%p", own.picture.get());
        case kWeather: return Format(L"%u %d", d.weatherLooks, n.wMinute / 10) + day;
        case kStocks: return Format(L"%u ", d.quoteLooks) + own.config;
        case kWorld: {
            std::wstring all = minute;
            for (const schedule::City* city : CitiesOf(d)) {
                all += city->id;
            }
            return all;
        }
    }
    return L"";
}

// ---- Where the buttons are ----

struct Box {
    float x, y, r;
};
inline bool Buttons(int kind, int size, const Data& d, int part, Box& b) {
    if (kind == kTimer) {
        if (FirstTimer(d)) {
            const float step = size == kLarge ? 72 : 46, r = size == kLarge ? 27 : size == kSmall ? 14 : 18;
            const float x = size == kSmall ? 80 : size == kMedium ? 246 : 169, y = size == kSmall ? 137 : size == kMedium ? 112 : 292;
            const float side = size == kSmall ? 34 : step;
            b = {x + (part == kPause ? -side / 2 : side / 2), y, r};
            return part == kPause || part == kStop;
        }
        const int i = part - kPreset;
        if (i < 0 || i >= 4) {
            return false;
        }
        b = size == kSmall ? Box{48 + (i % 2) * 64.0f, 65 + (i / 2) * 57.0f, 24.5f} : size == kMedium ? Box{52 + i * 78.0f, 96, 31} : Box{100 + (i % 2) * 138.0f, 134 + (i / 2) * 128.0f, 54};
        return true;
    }
    if (kind == kReminders && part >= kRow && part < kRow + 12) {
        bool today;
        const int n = (int)Todos(d, today).size(), i = part - kRow, most = size == kLarge ? 8 : 3;
        if (i >= std::min(n, most)) {
            return false;
        }
        b = size == kSmall ? Box{24, 70 + i * 29.0f, 8.5f} : size == kMedium ? Box{134, 38 + i * 42.0f, 9} : Box{30, 78 + i * 31.5f, 9.5f};
        return true;
    }
    return false;
}
inline int PartAt(int kind, int size, const Data& d, float x, float y) {
    for (const int from : {(int)kRow, (int)kPreset, (int)kPause}) {
        for (int i = from; i < from + 12; i++) {
            Box b;
            if (Buttons(kind, size, d, i, b) && std::hypot(x - b.x, y - b.y) < b.r + 3) {
                return i;
            }
        }
    }
    return kNothing;
}

// ---- Drawing ----

class Painter {
   public:
    Painter(Pen& p, bool dark, const Data& data, const Own& mine, int hot, int down) : pen(p), d(data), own(mine), m_dark(dark), m_hot(hot), m_down(down) {}

    // From 0, 0, as big as `SizeOf`.
    void Paint(int kind, int size) {
        m_size = size;
        const D2D1_SIZE_F full = SizeOf(size);
        w = full.width, h = full.height;
        switch (kind) {
            case kCalendar: Calendar(); break;
            case kNote: Note(); break;
            case kReminders: Reminders(); break;
            case kBattery: Battery(); break;
            case kLoad: Load(); break;
            case kTimer: Timer(); break;
            case kCountdown: Countdown(); break;
            case kPhoto: Photo(); break;
            case kWorld: World(); break;
            case kWeather: Weather(); break;
            case kStocks: Stocks(); break;
        }
    }

   private:
    // As text it has to be darker on white.
    Color Rose() const { return m_dark ? theme::Now().vivid : theme::OnWhite(); }
    Color Ink(float a) const { return m_dark ? Color{1, 1, 1, a} : Color{0.05f, 0.055f, 0.07f, a}; }
    void Text(const std::wstring& text, float x0, float y0, float x1, float y1, float size, Color c, bool bold = false, Ui::Align align = Ui::Left, bool wrap = false) { pen.Text(text, {x0, y0, x1, y1}, size, c, bold, align, wrap); }
    void Ring(float x, float y, float r, float width, float part, Color c) {
        pen.Stroke({x - r, y - r, x + r, y + r}, r, With(c, m_dark ? 0.24f : 0.20f), width);
        if (part > 0.003f) {
            pen.Arc(x, y, r, -glyphs::kPi / 2, -glyphs::kPi / 2 + 2 * glyphs::kPi * std::min(part, 0.9999f), c, width);
        }
    }
    float Press(int part) const { return m_down == part ? 0.14f : m_hot == part ? 0.07f : 0; }

    // ---- Calendar ----

    void Grid(float x0, float y0, float step, float row, float text) {
        const int first = FirstOfWeek();
        for (int i = 0; i < 7; i++) {
            WCHAR name[16] = L"";
            GetLocaleInfoEx(IsPolish() ? L"pl-PL" : L"en-US", LOCALE_SSHORTESTDAYNAME1 + (first + i) % 7, name, ARRAYSIZE(name));
            CharUpperBuffW(name, 1);
            const bool weekend = (first + i) % 7 >= 5;
            Text(std::wstring(name).substr(0, text < 10.5f ? 1 : 2), x0 + i * step - step / 2, y0 - 8, x0 + (i + 1) * step - step / 2, y0 + 8, text * 0.94f, Ink(weekend ? 0.38f : 0.55f), true, Ui::Center);
        }
        const std::vector<int> days = Month(d.now, first);
        if (days.size() > 35) {
            row *= 5.1f / 6;
        }
        std::vector<bool> busy(32);
        if (m_size != kSmall) {
            const long long month = schedule::Midnight(schedule::Wall(d.now)) - (d.now.wDay - 1) * schedule::kDay;
            for (const Coming& c : Soon(d, month, month + 31 * schedule::kDay)) {
                const SYSTEMTIME at = schedule::FromWall(c.start);
                busy[at.wDay] = busy[at.wDay] || at.wMonth == d.now.wMonth;
            }
        }
        for (size_t i = 0; i < days.size(); i++) {
            if (!days[i]) {
                continue;
            }
            const float x = x0 + (i % 7) * step, y = y0 + row + (i / 7) * row;
            const bool today = days[i] == d.now.wDay, weekend = (first + i) % 7 >= 5;
            if (today) {
                pen.Dot(x, y, std::min(row, step) * 0.5f, kRed);
            }
            Text(Format(L"%d", days[i]), x - step / 2, y - row / 2 - 0.5f, x + step / 2, y + row / 2 - 0.5f, text, today ? Color{1, 1, 1} : Ink(weekend ? 0.50f : 0.90f), today, Ui::Center);
            if (busy[days[i]] && !today) {
                pen.Dot(x, y + row * 0.40f, text * 0.11f, kRed);
            }
        }
    }
    void Upcoming(float x0, float y0, float x1, int most) {
        const long long wall = schedule::Wall(d.now);
        const std::vector<Coming> next = Soon(d, wall, schedule::Midnight(wall) + 60 * schedule::kDay);
        if (next.empty()) {
            Text(T(L"Nic zaplanowanego"), x0, y0, x1, y0 + 18, 12, Ink(0.50f));
            return;
        }
        for (int i = 0; i < std::min(most, (int)next.size()); i++, y0 += 34) {
            pen.Fill({x0, y0 + 2, x0 + 3, y0 + 29}, 1.5f, next[i].color);
            Text(next[i].title, x0 + 9, y0 - 1, x1, y0 + 15, 12, Ink(0.92f), true);
            Text(next[i].when, x0 + 9, y0 + 14, x1, y0 + 30, 11, Ink(0.55f));
        }
    }
    void Calendar() {
        if (m_size == kSmall) {
            Text(MonthName(d.now), 17, 10, w - 10, 28, 12.5f, kRed, true);
            Grid(24, 40, 18.8f, 18.4f, 10.2f);
            return;
        }
        Text(Dated(d.now, L"dddd", true), 18, 13, 160, 31, 13, kRed, true);
        Text(Format(L"%d", d.now.wDay), 16, 25, 110, 77, 41, Ink(0.95f));
        if (m_size == kMedium) {
            Upcoming(18, 84, 156, 2);
            Text(MonthName(d.now), 180, 10, w - 10, 28, 12.5f, kRed, true);
            Grid(188, 40, 21.6f, 18.4f, 10.6f);
        } else {
            Upcoming(118, 18, w - 18, 2);
            Text(MonthName(d.now) + Format(L" %d", d.now.wYear), 18, 92, w - 10, 112, 15, kRed, true);
            Grid(38, 128, 43.6f, 33.5f, 14.5f);
        }
    }

    // ---- Notes ----

    void Note() {
        pen.Fill({16, 14, 34, 32}, 5, kYellow);
        for (int i = 0; i < 3; i++) {
            pen.Line(20, 19.5f + i * 3.6f, i == 2 ? 26.5f : 30, 19.5f + i * 3.6f, {1, 1, 1, 0.95f}, 1.4f);
        }
        std::wstring name = own.config.empty() ? T(L"Notatka") : own.config.substr(own.config.find_last_of(L'\\') + 1);
        name = name.substr(0, name.rfind(L'.'));
        Text(name, 41, 13, w - 14, 32, 12.5f, Ink(0.60f), true);
        const size_t first = own.text.find_first_not_of(L" \t\r\n"), cut = first == std::wstring::npos ? first : own.text.find_first_of(L"\r\n", first);
        if (first == std::wstring::npos) {
            Text(T(L"Kliknij i napisz coś."), 17, 42, w - 14, h - 14, 13, Ink(0.45f), false, Ui::Left, true);
            return;
        }
        const float size = m_size == kLarge ? 14.5f : 12.8f;
        Text(own.text.substr(first, cut == std::wstring::npos ? cut : cut - first), 17, 39, w - 14, 39 + size * 1.5f, size * 1.08f, Ink(0.95f), true);
        if (cut != std::wstring::npos) {
            const size_t rest = own.text.find_first_not_of(L"\r\n", cut);
            if (rest != std::wstring::npos) {
                TopText(own.text.substr(rest, 1200), 17, 41 + size * 1.5f, w - 14, h - 13, size, Ink(0.72f));
            }
        }
    }
    // Many lines from the top, and only whole ones.
    void TopText(const std::wstring& text, float x0, float y0, float x1, float y1, float size, Color c) {
        ComPtr<IDWriteTextLayout> layout;
        IDWriteTextFormat* font = Ui::Font(size, false, Ui::Left, true);
        if (!font || FAILED(Ui::DWrite()->CreateTextLayout(text.c_str(), (UINT32)text.size(), font, x1 - x0, 4000, &layout))) {
            return;
        }
        layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        UINT32 count = 0;
        layout->GetLineMetrics(nullptr, 0, &count);
        std::vector<DWRITE_LINE_METRICS> lines(count);
        float fits = 0;
        if (count && SUCCEEDED(layout->GetLineMetrics(lines.data(), count, &count))) {
            for (auto& line : lines) {
                if (fits + line.height > y1 - y0 + 1) {
                    break;
                }
                fits += line.height;
            }
        }
        const D2D_RECT_F clip{x0, y0, x1, y0 + fits};
        pen.t->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        pen.t->DrawTextLayout({x0, y0}, layout.Get(), pen.Ink(c), D2D1_DRAW_TEXT_OPTIONS_NONE);
        pen.t->PopAxisAlignedClip();
    }

    // ---- Reminders ----

    void Reminders() {
        bool today = true;
        const std::vector<Todo> all = Todos(d, today);
        const std::wstring title = today || all.empty() ? T(L"Dzisiaj") : T(L"Wszystkie");
        const Color color = today || all.empty() ? Rose() : Ink(0.75f);
        if (m_size == kMedium) {
            pen.Dot(33, 35, 17, kRose);
            Lines(33, 35);
            Text(Format(L"%d", (int)all.size()), 16, 78, 110, 118, 33, Ink(0.95f), true);
            Text(title, 17, 115, 116, 135, 14, color, true);
        } else {
            Text(title, 17, m_size == kLarge ? 17 : 13, w - 50, m_size == kLarge ? 45 : 41, m_size == kLarge ? 20 : 16, color, true);
            Text(Format(L"%d", (int)all.size()), w - 70, m_size == kLarge ? 14 : 10, w - 17, m_size == kLarge ? 46 : 42, m_size == kLarge ? 26 : 22, Ink(0.92f), true, Ui::Right);
        }
        if (all.empty()) {
            m_size == kMedium ? Text(T(L"Wszystko zrobione"), 124, 0, w - 14, h, 13.5f, Ink(0.50f)) : Text(T(L"Wszystko zrobione"), 17, 40, w - 14, h, 13, Ink(0.50f), false, Ui::Left, true);
            return;
        }
        for (int i = 0; i < (int)all.size(); i++) {
            Box b;
            if (!Buttons(kReminders, m_size, d, kRow + i, b)) {
                break;
            }
            const Color c = ColorOf(d, *all[i].what);
            const bool over = m_hot == kRow + i || m_down == kRow + i;
            pen.Stroke({b.x - b.r + 1, b.y - b.r + 1, b.x + b.r - 1, b.y + b.r - 1}, b.r, over ? c : Ink(0.40f), 1.4f);
            if (over) {
                pen.Dot(b.x, b.y, b.r - 3.4f, With(c, m_down == kRow + i ? 1 : 0.6f));
            }
            const std::wstring when = When(d, *all[i].what);
            const float x = b.x + b.r + 9;
            if (m_size == kMedium && !when.empty()) {
                Text(all[i].what->text, x, b.y - 17, w - 12, b.y + 2, 13, Ink(0.93f));
                Text(when, x, b.y, w - 12, b.y + 16, 11, all[i].late ? kRed : Ink(0.52f));
            } else {
                const float side = m_size == kLarge && !when.empty() ? Ui::Width(when, 12) + 10 : 0;
                Text(all[i].what->text, x, b.y - 11, w - 14 - side, b.y + 10, m_size == kLarge ? 13.5f : 12.3f, Ink(0.93f));
                if (side) {
                    Text(when, w - 17 - side, b.y - 11, w - 17, b.y + 10, 12, all[i].late ? kRed : Ink(0.50f), false, Ui::Right);
                }
            }
            if (m_size == kLarge && i) {
                pen.Line(x, b.y - 15.7f, w - 17, b.y - 15.7f, Ink(0.10f), 1);
            }
        }
    }
    void Lines(float x, float y) {
        for (int i = -1; i <= 1; i++) {
            pen.Dot(x - 7, y + i * 6.5f, 1.8f, {1, 1, 1});
            pen.Line(x - 2.5f, y + i * 6.5f, x + 8, y + i * 6.5f, {1, 1, 1}, 1.8f);
        }
    }

    // ---- The battery ----

    static void Computer(Pen& pen, float x, float y, float s, Color c) {
        pen.Stroke({x - 9 * s, y - 8 * s, x + 9 * s, y + 4 * s}, 2 * s, c, 1.7f * s);
        pen.Line(x - 12.5f * s, y + 7.5f * s, x + 12.5f * s, y + 7.5f * s, c, 2 * s);
    }
    static void Bolt(Pen& pen, float x, float y, float s, Color c) {
        pen.Path({{x + 1.6f * s, y - 7 * s}, {x - 4.4f * s, y + 1.1f * s}, {x - 0.4f * s, y + 1.1f * s}, {x - 1.6f * s, y + 7 * s}, {x + 4.4f * s, y - 1.3f * s}, {x + 0.4f * s, y - 1.3f * s}}, true, c, 0);
    }
    void Battery() {
        const int percent = d.status.battery;
        const bool wired = percent < 0;
        const Color c = wired || percent > 20 || d.status.charging ? kGreen : kRed;
        const float x = m_size == kLarge ? w / 2 : m_size == kMedium ? 80 : 62, y = m_size == kLarge ? 136 : m_size == kMedium ? 80 : 62, r = m_size == kLarge ? 88 : m_size == kMedium ? 48 : 42;
        const float thick = r * 0.17f;
        Ring(x, y, r, thick, wired ? 1 : percent / 100.0f, c);
        Computer(pen, x, y, r / 38, Ink(0.92f));
        if (d.status.charging || wired) {
            // Where the ring starts.
            pen.Dot(x, y - r, thick * 0.92f, c);
            Bolt(pen, x, y - r, thick * 0.085f, {1, 1, 1});
        }
        const std::wstring number = wired ? T(L"Zasilanie") : Format(L"%d%%", percent);
        const std::wstring says = wired ? T(L"Z gniazdka, bez baterii") : d.status.charging ? T(L"Ładuje się") : d.status.onBattery ? T(L"Na baterii") : T(L"Podłączony");
        if (m_size == kSmall) {
            Text(number, 17, 116, w - 10, 146, wired ? 17 : 25, Ink(0.95f), !wired);
        } else if (m_size == kMedium) {
            Text(T(L"Ten komputer"), 150, 32, w - 14, 50, 12.5f, Ink(0.55f), true);
            Text(number, 149, 48, w - 14, 88, wired ? 24 : 34, Ink(0.95f), true);
            Text(says, 150, 88, w - 12, 124, 13, Ink(0.62f), false, Ui::Left, true);
        } else {
            Text(number, 0, 244, w, 288, 36, Ink(0.95f), true, Ui::Center);
            Text(says, 0, 286, w, 310, 14.5f, Ink(0.60f), false, Ui::Center);
        }
    }

    // ---- The load ----

    void Graph(const std::vector<float>& values, float x0, float y0, float x1, float y1, Color c) {
        pen.Fill({x0, y0, x1, y1}, 9, Ink(0.07f));
        constexpr int kPoints = 60;
        std::vector<D2D1_POINT_2F> line;
        const int n = std::min((int)values.size(), kPoints);
        for (int i = 0; i < n; i++) {
            line.push_back({x1 - 2 - (n - 1 - i) * (x1 - x0 - 4) / (kPoints - 1), y1 - 3 - std::clamp(values[values.size() - n + i], 0.0f, 1.0f) * (y1 - y0 - 7)});
        }
        if (n < 2) {
            return;
        }
        auto area = line;
        area.push_back({line.back().x, y1 - 2});
        area.push_back({line.front().x, y1 - 2});
        pen.Path(area, true, With(c, 0.26f), 0);
        pen.Path(line, false, c, 1.7f);
    }
    void Load() {
        const float cpu = d.load.cpu, memory = d.load.memory;
        const std::wstring p = Format(L"%d%%", (int)std::lround(cpu * 100)), m = Format(L"%d%%", (int)std::lround(memory * 100));
        if (m_size == kSmall) {
            Ring(80, 66, 46, 9, cpu, kRose);
            Ring(80, 66, 33, 9, memory, kViolet);
            pen.Dot(19, 134, 4, kRose), Text(L"CPU " + p, 27, 124, 84, 143, 11.2f, Ink(0.85f), true);
            pen.Dot(88, 134, 4, kViolet), Text(L"RAM " + m, 96, 124, 156, 143, 11.2f, Ink(0.85f), true);
            return;
        }
        const float bottom = m_size == kLarge ? 146 : h - 16;
        for (int i = 0; i < 2; i++) {
            const float x0 = 17 + i * 158.0f, x1 = x0 + 146;
            const Color c = i ? kViolet : Rose();
            Text(i ? T(L"Pamięć") : T(L"Procesor"), x0, 13, x1, 31, 12.5f, c, true);
            Text(i ? m : p, x0, 29, x1, 61, 25, Ink(0.95f), true);
            if (i) {
                Text(Format(L"%.1f / %.0f GB", d.load.used / 1073741824.0, std::ceil(d.load.total / 1073741824.0)), x0, 38, x1, 58, 11, Ink(0.50f), false, Ui::Right);
            }
            Graph(i ? d.memory : d.cpu, x0, 68, x1, bottom, c);
        }
        if (m_size == kLarge) {
            Text(T(L"Najwięcej pracuje"), 18, 160, w - 16, 180, 12.5f, Ink(0.55f), true);
            for (int i = 0; i < std::min(5, (int)d.heavy.size()); i++) {
                const float y = 198 + i * 27.5f;
                const Heavy& one = d.heavy[i];
                Text(one.name, 18, y - 11, w - 150, y + 11, 13, Ink(0.92f));
                Text(one.memory >= 1LL << 30 ? Format(L"%.1f GB", one.memory / 1073741824.0) : Format(L"%lld MB", one.memory >> 20), w - 150, y - 11, w - 72, y + 11, 12, Ink(0.50f), false, Ui::Right);
                Text(Format(L"%.0f%%", one.cpu), w - 72, y - 11, w - 18, y + 11, 13, Ink(0.90f), true, Ui::Right);
                if (i) {
                    pen.Line(18, y - 13.7f, w - 18, y - 13.7f, Ink(0.10f), 1);
                }
            }
        }
    }

    // ---- The timer ----

    void Timer() {
        const schedule::Timer* t = FirstTimer(d);
        if (!t) {
            Text(T(L"Minutnik"), 17, m_size == kLarge ? 18 : 13, w - 14, m_size == kLarge ? 46 : 33, m_size == kLarge ? 20 : 13.5f, m_dark ? kOrange : Color{0.80f, 0.42f, 0}, true);
            for (int i = 0; i < 4; i++) {
                Box b;
                Buttons(kTimer, m_size, d, kPreset + i, b);
                pen.Dot(b.x, b.y, b.r, With(kOrange, (m_dark ? 0.24f : 0.17f) + Press(kPreset + i)));
                Text(Format(L"%d", kPresets[i]), b.x - b.r, b.y - b.r * 0.86f, b.x + b.r, b.y + b.r * 0.34f, b.r * 0.78f, m_dark ? kOrange : Color{0.80f, 0.42f, 0}, true, Ui::Center);
                Text(L"min", b.x - b.r, b.y + b.r * 0.12f, b.x + b.r, b.y + b.r * 0.72f, std::max(9.0f, b.r * 0.34f), Ink(0.62f), false, Ui::Center);
            }
            return;
        }
        const long long left = t->Left(schedule::Now());
        const float part = t->total ? (float)left / t->total : 0;
        const std::wstring time = schedule::Long(left, true), name = t->name.empty() ? T(L"Minutnik") : t->name;
        const float x = m_size == kLarge ? w / 2 : m_size == kMedium ? 80 : 80, y = m_size == kLarge ? 132 : m_size == kMedium ? 80 : 64, r = m_size == kLarge ? 100 : m_size == kMedium ? 57 : 49;
        Ring(x, y, r, r * 0.12f, part, kOrange);
        const float size = r * (time.size() > 5 ? 0.42f : 0.56f);
        Text(time, x - r, y - size, x + r, y + size * 0.86f, size, Ink(0.95f), true, Ui::Center);
        if (m_size == kMedium) {
            Text(name, 158, 30, w - 14, 52, 15, Ink(0.92f), true);
            Text(t->Running() ? T(L"Zostało") + std::wstring(L" ") + time : T(L"Wstrzymany"), 158, 50, w - 14, 70, 12.5f, Ink(0.55f));
        } else if (m_size == kLarge) {
            Text(name, x - r, y - 46, x + r, y - 26, 13.5f, Ink(0.60f), false, Ui::Center);
        }
        for (const int i : {(int)kPause, (int)kStop}) {
            Box b;
            Buttons(kTimer, m_size, d, i, b);
            pen.Dot(b.x, b.y, b.r, i == kPause ? With(kOrange, (m_dark ? 0.28f : 0.20f) + Press(i)) : Ink(0.13f + Press(i)));
            const float s = b.r / 18;
            const Color c = i == kPause ? (m_dark ? kOrange : Color{0.80f, 0.42f, 0}) : Ink(0.85f);
            if (i == kStop) {
                pen.Line(b.x - 5 * s, b.y - 5 * s, b.x + 5 * s, b.y + 5 * s, c, 2 * s);
                pen.Line(b.x - 5 * s, b.y + 5 * s, b.x + 5 * s, b.y - 5 * s, c, 2 * s);
            } else if (t->Running()) {
                pen.Fill({b.x - 5.4f * s, b.y - 6.4f * s, b.x - 1.7f * s, b.y + 6.4f * s}, s, c);
                pen.Fill({b.x + 1.7f * s, b.y - 6.4f * s, b.x + 5.4f * s, b.y + 6.4f * s}, s, c);
            } else {
                pen.Path({{b.x - 4 * s, b.y - 6.8f * s}, {b.x + 7 * s, b.y}, {b.x - 4 * s, b.y + 6.8f * s}}, true, c, 0);
            }
        }
    }

    // ---- Countdown ----

    void Countdown() {
        const Goal goal = GoalOf(own, d.now);
        const long long days = (schedule::Midnight(goal.wall) - schedule::Midnight(schedule::Wall(d.now))) / schedule::kDay;
        const std::wstring number = Format(L"%lld", std::llabs(days)), date = Dated(schedule::FromWall(goal.wall), L"d MMMM yyyy");
        const std::wstring says = days == 0 ? T(L"To dzisiaj!") : days > 0 ? Days(days) : Days(-days) + L" " + T(L"temu");
        if (m_size == kSmall) {
            Text(goal.name, 17, 13, w - 12, 33, 13.5f, kViolet, true);
            Text(days ? number : L"★", 14, 40, w - 8, 112, days ? Fit(number, 60, w - 28) : 52, Ink(0.95f), true);
            Text(says, 17, 114, w - 12, 134, 14, Ink(0.70f), true);
            return;
        }
        if (m_size == kMedium) {
            Text(days ? number : L"★", 14, 0, 160, h, days ? Fit(number, 72, 132) : 62, Ink(0.95f), true, Ui::Center);
            Text(says, 168, 44, w - 12, 64, 14, Ink(0.62f), true);
            Text(goal.name, 167, 62, w - 12, 90, 19, kViolet, true);
            Text(date, 168, 90, w - 12, 110, 12.5f, Ink(0.52f));
            return;
        }
        Text(goal.name, 10, 34, w - 10, 66, 23, kViolet, true, Ui::Center);
        Text(days ? number : L"★", 10, 74, w - 10, 230, days ? Fit(number, 132, w - 40) : 110, Ink(0.95f), true, Ui::Center);
        Text(says, 10, 232, w - 10, 258, 19, Ink(0.72f), true, Ui::Center);
        Text(date, 10, 266, w - 10, 288, 14, Ink(0.50f), false, Ui::Center);
    }
    static float Fit(const std::wstring& text, float size, float width) { return size * std::min(1.0f, width / std::max(1.0f, Ui::Width(text, size, true))); }

    // ---- A photo ----

    void Photo() {
        const D2D_RECT_F all{0, 0, w, h};
        const Picture* picture = own.picture.get();
        if (!picture || !picture->width || !picture->height) {
            const float x = w / 2, y = h / 2 - 12, s = m_size == kLarge ? 1.7f : 1;
            pen.Stroke({x - 24 * s, y - 18 * s, x + 24 * s, y + 18 * s}, 5 * s, Ink(0.55f), 2.4f * s);
            pen.Dot(x - 11 * s, y - 6 * s, 3.6f * s, Ink(0.55f));
            pen.Path({{x - 19 * s, y + 13 * s}, {x - 6 * s, y + 1 * s}, {x + 1 * s, y + 7 * s}, {x + 9 * s, y - 3 * s}, {x + 20 * s, y + 10 * s}}, false, Ink(0.55f), 2.4f * s);
            Text(own.config.empty() ? T(L"Wybierz zdjęcie") : T(L"Nie da się otworzyć"), 8, y + 24 * s, w - 8, y + 24 * s + 22, 12.5f, Ink(0.60f), true, Ui::Center);
            return;
        }
        ComPtr<ID2D1Bitmap> bitmap;
        ComPtr<ID2D1BitmapBrush> brush;
        D2D1_BITMAP_PROPERTIES props{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE}, 96, 96};
        const D2D1_BITMAP_BRUSH_PROPERTIES tiles{D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR};
        const float k = std::max(w / picture->width, h / picture->height);
        D2D1_BRUSH_PROPERTIES at{1, {}};
        at.transform._11 = at.transform._22 = k;
        at.transform._31 = (w - picture->width * k) / 2, at.transform._32 = (h - picture->height * k) / 2;
        if (SUCCEEDED(pen.t->CreateBitmap({picture->width, picture->height}, picture->pixels.data(), picture->width * 4, &props, &bitmap)) &&
            SUCCEEDED(pen.t->CreateBitmapBrush(bitmap.Get(), &tiles, &at, &brush))) {
            const D2D1_ROUNDED_RECT shape{all, 25, 25};
            pen.t->FillRoundedRectangle(&shape, brush.Get());
            pen.Stroke({0.5f, 0.5f, w - 0.5f, h - 0.5f}, 24.5f, {1, 1, 1, 0.20f}, 1);
        }
    }

    // ---- Other cities ----

    void Dial(float x, float y, float r, const SYSTEMTIME& t) {
        const bool day = t.wHour >= 6 && t.wHour < 18;
        pen.Dot(x, y, r, day ? Color{0.98f, 0.98f, 0.99f} : Color{0.13f, 0.14f, 0.17f});
        if (day != m_dark) {
            pen.Stroke({x - r, y - r, x + r, y + r}, r, Ink(0.16f), std::max(1.0f, r * 0.035f));  // It would be lost on a card of the same color.
        }
        const Color ink = day ? Color{0.08f, 0.09f, 0.11f} : Color{1, 1, 1};
        for (int i = 0; i < 12; i++) {
            const float a = i * glyphs::kPi / 6, from = i % 3 ? 0.86f : 0.80f;
            pen.Line(x + std::sin(a) * r * from, y - std::cos(a) * r * from, x + std::sin(a) * r * 0.90f, y - std::cos(a) * r * 0.90f, With(ink, i % 3 ? 0.35f : 0.75f), r * 0.045f);
        }
        const float hour = (t.wHour % 12 + t.wMinute / 60.0f) * glyphs::kPi / 6, minute = t.wMinute * glyphs::kPi / 30;
        pen.Line(x, y, x + std::sin(hour) * r * 0.48f, y - std::cos(hour) * r * 0.48f, ink, r * 0.095f);
        pen.Line(x, y, x + std::sin(minute) * r * 0.74f, y - std::cos(minute) * r * 0.74f, ink, r * 0.07f);
        pen.Dot(x, y, r * 0.075f, kOrange);
    }
    // "jutro, +8 godz."
    std::wstring Away(const SYSTEMTIME& there) const {
        const long long gap = schedule::Wall(there) - schedule::Wall(d.now), hours = std::lround(gap / 1800.0);
        const long long days = (schedule::Midnight(schedule::Wall(there)) - schedule::Midnight(schedule::Wall(d.now))) / schedule::kDay;
        const std::wstring away = hours % 2 ? Format(L"%+.1f", hours / 2.0) : Format(L"%+lld", hours / 2);
        return std::wstring(days > 0 ? T(L"Jutro") : days < 0 ? T(L"Wczoraj") : T(L"Dzisiaj")) + (hours ? L", " + away + L" h" : L"");
    }
    void World() {
        const auto cities = CitiesOf(d);
        const int most = m_size == kSmall ? 1 : m_size == kMedium ? 4 : 5;
        for (int i = 0; i < std::min(most, (int)cities.size()); i++) {
            SYSTEMTIME t = d.now;
            const bool known = schedule::TimeIn(*cities[i], t);
            const std::wstring name = schedule::NameOf(*cities[i]);
            if (m_size == kSmall) {
                Dial(80, 62, 45, t);
                Text(name, 4, 111, w - 4, 131, 14, Ink(0.95f), true, Ui::Center);
                Text(known ? Away(t) : L"", 4, 130, w - 4, 146, 11, Ink(0.55f), false, Ui::Center);
            } else if (m_size == kMedium) {
                const float x = 48 + i * 80.7f;
                Dial(x, 58, 32, t);
                Text(name, x - 39, 97, x + 39, 114, 11.8f, Ink(0.95f), true, Ui::Center);
                Text(Hours(t), x - 39, 112, x + 39, 128, 11, Ink(0.62f), false, Ui::Center);
                const std::wstring away = known ? Away(t) : L"";
                Text(away.substr(0, away.find(L',')), x - 39, 126, x + 39, 141, 10, Ink(0.45f), false, Ui::Center);
            } else {
                const float y = 40 + i * 64.5f;
                if (i) {
                    pen.Line(20, y - 32.2f, w - 20, y - 32.2f, Ink(0.10f), 1);
                }
                Dial(44, y, 23, t);
                Text(name, 80, y - 20, w - 130, y + 2, 16, Ink(0.95f), true);
                Text(known ? Away(t) : L"", 80, y + 1, w - 130, y + 18, 12, Ink(0.52f));
                Text(Hours(t), w - 150, y - 20, w - 20, y + 19, 27, Ink(0.95f), false, Ui::Right);
            }
        }
    }

    // ---- The weather ----

    void Weather() {
        const weather::Report& r = d.weather;
        const Color white{1, 1, 1, 0.97f}, faint{1, 1, 1, 0.70f}, wet{0.62f, 0.85f, 1.0f};
        weather_art::PaintSky(pen, {0, 0, w, h}, 25, r ? r.code : 1, r ? r.day : true);
        pen.Stroke({0.5f, 0.5f, w - 0.5f, h - 0.5f}, 24.5f, {1, 1, 1, 0.20f}, 1);
        if (!r) {
            Text(T(L"Pogoda"), 17, 13, w - 12, 33, 14, white, true);
            Text(T(L"Czekam na internet..."), 17, 32, w - 12, 72, 12, faint, false, Ui::Left, true);
            return;
        }
        const long long now = r.WallThere();
        const weather::Day* today = nullptr;
        for (auto& day : r.days) {
            today = !today && day.wall + schedule::kDay > now ? &day : today;
        }
        Text(r.place.name, 17, 12, m_size == kSmall ? w - 12 : 200, 32, 14.5f, white, true);
        Text(weather::Degrees(r.temperature), 14, 28, 160, 84, 44, white);
        const std::wstring words = weather::Words(r.code, r.day), range = today ? L"↑" + weather::Degrees(today->high) + L"  ↓" + weather::Degrees(today->low) : L"";
        if (m_size == kSmall) {
            weather_art::Paint(pen, r.code, r.day, 31, 98, 28);
            Text(words, 17, 111, w - 10, 129, 12, white, true);
            Text(range, 17, 127, w - 10, 145, 12, faint);
            return;
        }
        weather_art::Paint(pen, r.code, r.day, w - 32, 29, 30);
        Text(words, 150, 44, w - 17, 62, 12.5f, white, true, Ui::Right);
        Text(range, 150, 61, w - 17, 79, 12.5f, faint, false, Ui::Right);
        size_t first = 0;
        while (first + 1 < r.hours.size() && r.hours[first + 1].wall <= now) {
            first++;
        }
        const float top = m_size == kLarge ? 92 : 86;
        for (int i = 0; i < 6 && first + i < r.hours.size(); i++) {
            const weather::Hour& hour = r.hours[first + i];
            const float x = 34 + i * (w - 68) / 5;
            Text(i ? schedule::HourName(hour.wall) : T(L"Teraz"), x - 26, top, x + 26, top + 16, 11, i ? faint : white, !i, Ui::Center);
            weather_art::Paint(pen, i ? hour.code : r.code, i ? hour.day : r.day, x, top + 29, 23);
            Text(weather::Degrees(i ? hour.temperature : r.temperature), x - 24, top + 42, x + 28, top + 60, 12.5f, white, true, Ui::Center);
        }
        if (m_size != kLarge) {
            return;
        }
        pen.Line(18, 160, w - 18, 160, {1, 1, 1, 0.18f}, 1);
        int n = 0;
        for (auto& day : r.days) {
            if (day.wall + schedule::kDay <= now || n == 4) {
                continue;
            }
            const float y = 176 + n * 25.5f;
            Text(n ? Dated(schedule::FromWall(day.wall), L"dddd", true) : T(L"Dzisiaj"), 18, y - 11, 150, y + 11, 13, white, !n);
            weather_art::Paint(pen, day.code, true, 176, y, 21);
            if (day.rain >= 20) {
                Text(Format(L"%d%%", day.rain), 192, y - 11, 232, y + 11, 10.5f, wet, true);
            }
            Text(weather::Degrees(day.low), 232, y - 11, 278, y + 11, 13, faint, false, Ui::Right);
            Text(weather::Degrees(day.high), 276, y - 11, w - 17, y + 11, 13, white, true, Ui::Right);
            n++;
        }
        if (today && today->sunset > today->sunrise) {
            pen.Line(18, 277, w - 18, 277, {1, 1, 1, 0.18f}, 1);
            weather_art::Arc(pen, {104, 284, w - 104, 330}, today->sunrise, today->sunset, now, white, 1);
            Text(T(L"Wschód"), 18, 286, 110, 303, 11, faint);
            Text(Hours(schedule::FromWall(today->sunrise)), 18, 301, 110, 321, 13.5f, white, true);
            Text(T(L"Zachód"), w - 110, 286, w - 18, 303, 11, faint, false, Ui::Right);
            Text(Hours(schedule::FromWall(today->sunset)), w - 110, 301, w - 18, 321, 13.5f, white, true, Ui::Right);
        }
    }

    // ---- Prices ----

    void Curve(const stocks::Quote& q, const D2D_RECT_F& r, Color c) {
        float low = (float)(q.before ? q.before : q.price), high = low;
        for (float v : q.line) {
            low = std::min(low, v), high = std::max(high, v);
        }
        if (q.line.size() < 2 || high <= low) {
            pen.Line(r.left, (r.top + r.bottom) / 2, r.right, (r.top + r.bottom) / 2, With(c, 0.5f), 1.6f);
            return;
        }
        std::vector<D2D1_POINT_2F> line;
        for (size_t i = 0; i < q.line.size(); i++) {
            line.push_back({r.left + (r.right - r.left) * i / (q.line.size() - 1), r.bottom - (q.line[i] - low) / (high - low) * (r.bottom - r.top)});
        }
        auto area = line;
        area.push_back({r.right, r.bottom + 2});
        area.push_back({r.left, r.bottom + 2});
        pen.Path(area, true, With(c, 0.15f), 0);
        pen.Path(line, false, c, 1.8f);
        if (q.before) {
            // Where it was the day before.
            const float y = r.bottom - ((float)q.before - low) / (high - low) * (r.bottom - r.top);
            for (float x = r.left; x < r.right; x += 6) {
                pen.Line(x, y, std::min(x + 2.4f, r.right), y, Ink(0.28f), 1);
            }
        }
    }
    static std::wstring ShortSymbol(const std::wstring& symbol) {
        static const std::map<std::wstring, PCWSTR> known{{L"^GSPC", L"S&P 500"}, {L"^IXIC", L"NASDAQ"}, {L"^DJI", L"Dow Jones"}, {L"^GDAXI", L"DAX"}, {L"^FTSE", L"FTSE 100"}, {L"^N225", L"Nikkei 225"}, {L"WIG20.WA", L"WIG20"}};
        if (const auto at = known.find(symbol); at != known.end()) {
            return at->second;
        }
        const size_t cut = symbol.find(L"=X");
        return cut != std::wstring::npos ? (cut == 6 ? symbol.substr(0, 3) + L"/" + symbol.substr(3, 3) : symbol.substr(0, cut)) : symbol.starts_with(L"^") ? symbol.substr(1) : symbol;
    }
    static std::wstring Below(const std::wstring& symbol, const stocks::Quote& q) {
        const std::wstring above = ShortSymbol(symbol);
        return q.name != above ? q.name : symbol.starts_with(L"^") ? symbol.substr(1) : symbol.ends_with(L"=X") ? T(L"Waluta") : symbol;
    }
    void Stocks() {
        const std::vector<std::wstring> symbols = stocks::Split(own.config);
        const int rows = std::min(m_size == kSmall ? 1 : m_size == kMedium ? 3 : 7, (int)symbols.size());
        static const stocks::Quote none;
        auto quote = [&](const std::wstring& symbol) -> const stocks::Quote& {
            const auto at = d.quotes.find(symbol);
            return at == d.quotes.end() ? none : at->second;
        };
        auto percent = [](const stocks::Quote& q) { return q.price ? Format(L"%+.2f%%", q.Change()) : std::wstring(L"—"); };
        if (m_size == kSmall) {
            const stocks::Quote& q = quote(symbols[0]);
            const Color c = q.Change() < 0 ? kRed : kGreen;
            Text(ShortSymbol(symbols[0]), 17, 13, w - 12, 33, 15.5f, Ink(0.95f), true);
            Text(Below(symbols[0], q), 17, 31, w - 12, 48, 11.5f, Ink(0.55f));
            Curve(q, {16, 56, w - 16, 96}, c);
            Text(q.price ? stocks::Price(q.price) : L"—", 17, 103, w - 10, 127, 18.5f, Ink(0.95f), true);
            Text(percent(q), 17, 125, w - 10, 143, 12.5f, c, true);
            return;
        }
        const float top = m_size == kLarge ? 46 : 14, row = m_size == kLarge ? 40.5f : 45;
        if (m_size == kLarge) {
            Text(T(L"Giełda"), 18, 13, w - 20, 38, 17, Ink(0.95f), true);
        }
        for (int i = 0; i < rows; i++) {
            const stocks::Quote& q = quote(symbols[i]);
            const Color c = q.Change() < 0 ? kRed : kGreen;
            const float y = top + (i + 0.5f) * row;
            if (i) {
                pen.Line(18, y - row / 2, w - 18, y - row / 2, Ink(0.10f), 1);
            }
            Text(ShortSymbol(symbols[i]), 18, y - 17, 124, y + 1, 14, Ink(0.95f), true);
            Text(Below(symbols[i], q), 18, y - 1, 124, y + 15, 11, Ink(0.52f));
            Curve(q, {132, y - 12, 212, y + 12}, c);
            Text(q.price ? stocks::Price(q.price) : L"—", 216, y - 17, w - 17, y + 1, 14, Ink(0.95f), true, Ui::Right);
            Text(percent(q), 216, y - 1, w - 17, y + 15, 12, c, true, Ui::Right);
        }
    }

    Pen& pen;
    const Data& d;
    const Own& own;
    bool m_dark;
    int m_hot, m_down, m_size = 0;
    float w = 0, h = 0;
};

// Something to look at in the gallery, where a widget has nothing of its own yet.
inline Own Example(int kind) {
    Own own;
    if (kind == kNote) {
        own.text = T(L"Pomysły na weekend\nWycieczka za miasto, a wieczorem film. Kupić bilety i coś dobrego na drogę.");
    } else if (kind == kPhoto) {
        // Hills under an evening sky.
        auto picture = std::make_shared<Picture>();
        constexpr int n = 256;
        picture->width = picture->height = n;
        picture->pixels.resize(n * n);
        for (int y = 0; y < n; y++) {
            for (int x = 0; x < n; x++) {
                const float u = x / (float)n, v = y / (float)n;
                float c[3] = {0.98f - 0.55f * (1 - v) * 1.2f, 0.62f - 0.25f * (1 - v), 0.42f + 0.38f * (1 - v)};
                const float sun = std::hypot(u - 0.66f, v - 0.50f);
                if (sun < 0.085f) {
                    c[0] = 1, c[1] = 0.93f, c[2] = 0.72f;
                } else {
                    const float glow = 0.22f * std::exp(-sun * 5);
                    c[0] += glow, c[1] += glow * 0.8f, c[2] += glow * 0.4f;
                }
                const float hills[3] = {0.60f + 0.07f * std::sin(u * 7 + 0.6f) + 0.02f * std::sin(u * 17), 0.71f + 0.06f * std::sin(u * 5 + 2.6f), 0.84f + 0.05f * std::sin(u * 6 + 4.4f)};
                constexpr float tint[3][3] = {{0.55f, 0.36f, 0.55f}, {0.34f, 0.24f, 0.44f}, {0.15f, 0.13f, 0.28f}};
                for (int i = 0; i < 3; i++) {
                    const float in = std::clamp((v - hills[i]) * n, 0.0f, 1.0f);
                    for (int k = 0; k < 3; k++) {
                        c[k] += (tint[i][k] - c[k]) * in;
                    }
                }
                auto byte = [](float f) { return (uint32_t)std::lround(std::clamp(f, 0.0f, 1.0f) * 255); };
                picture->pixels[y * n + x] = 0xFF000000 | byte(c[0]) << 16 | byte(c[1]) << 8 | byte(c[2]);
            }
        }
        own.picture = picture;
    }
    return own;
}
// What's shown until the internet has said something.
inline Data ExampleData(const Data& real, int kind) {
    Data d = real;
    const long long wall = schedule::Wall(d.now);
    if (kind == kWeather && !d.weather) {
        weather::Report& r = d.weather;
        r.place = weather::Usual(), r.at = schedule::Now(), r.offset = wall - schedule::Now() / 1000;
        r.temperature = 21, r.code = 2, r.day = d.now.wHour > 6 && d.now.wHour < 20;
        for (int i = 0; i < 8; i++) {
            const long long hour = wall / 3600 * 3600 + i * 3600;
            const int h = schedule::FromWall(hour).wHour;
            r.hours.push_back({hour, 21 + 3 * std::sin(i * 0.9), i < 2 ? 2 : i < 4 ? 1 : i < 6 ? 3 : 61, 0, h > 6 && h < 20});
        }
        constexpr int codes[] = {2, 0, 61, 3, 1};
        for (int i = 0; i < 5; i++) {
            const long long day = schedule::Midnight(wall) + i * schedule::kDay;
            r.days.push_back({day, day + 6 * 3600 + 720, day + 20 * 3600 + 540, 13.0 + i % 3, 24.0 - i % 4, 5, codes[i], codes[i] == 61 ? 70 : 0});
        }
    } else if (kind == kStocks) {
        const PCWSTR names[] = {L"S&P 500", L"NASDAQ Composite", L"Apple Inc.", L"EUR/USD", L"Bitcoin USD"};
        const auto symbols = stocks::Usual();
        for (size_t i = 0; i < symbols.size() && d.quotes.size() < symbols.size(); i++) {
            stocks::Quote q;
            constexpr double prices[] = {6120.4, 20310.8, 254.1, 1.0862, 98250};
            q.symbol = symbols[i], q.name = names[i], q.price = prices[i], q.before = q.price * (i == 3 ? 1.004 : 0.99 - 0.002 * (double)i);
            for (int n = 0; n < 40; n++) {
                q.line.push_back((float)(q.before + (q.price - q.before) * n / 39 + q.price * 0.0025 * std::sin(n * 0.7 + (double)i) * (39 - n) / 39));
            }
            d.quotes.emplace(symbols[i], q);
        }
    } else if (kind == kLoad && d.cpu.empty()) {
        for (int i = 0; i < 90; i++) {
            d.cpu.push_back(0.22f + 0.10f * (float)std::sin(i * 0.55) + 0.07f * (float)std::sin(i * 1.7));
            d.memory.push_back(0.46f + 0.02f * (float)std::sin(i * 0.3));
        }
        d.load.cpu = d.cpu.back(), d.load.memory = d.memory.back();
        d.load.total = 16LL << 30, d.load.used = (long long)(d.load.memory * (double)d.load.total);
        d.heavy = {{T(L"Przeglądarka"), 9.0f, 900LL << 20}, {T(L"Muzyka"), 3.0f, 210LL << 20}, {T(L"Poczta"), 1.0f, 160LL << 20}};
    } else if (kind == kReminders && (!d.reminders || std::all_of(d.reminders->all.begin(), d.reminders->all.end(), [](auto& r) { return r.done; }))) {
        static schedule::Reminders some;
        some.lists = {{1, 0, T(L"Przypomnienia")}, {2, 1, T(L"Dom")}}, some.all.clear();
        const PCWSTR texts[] = {T(L"Oddać książki"), T(L"Kupić kwiaty"), T(L"Zadzwonić do Ani")};
        for (int i = 0; i < 3; i++) {
            schedule::Reminder r;
            r.id = i + 1, r.list = i % 2 + 1, r.text = texts[i], r.due = schedule::Midnight(wall);
            some.all.push_back(r);
        }
        d.reminders = &some;
    }
    return d;
}

}  // namespace cards
