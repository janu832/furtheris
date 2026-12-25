// The calendar: a month or a week, and events that are kept on this PC. The shell
// tells about them in time.
#pragma once
#include "../core/events.h"
#include "ui_app.h"

class CalendarApp : public UiApp {
   public:
    // `what`: nothing, a day (seconds on the wall), or the path of an .ics file.
    bool Start(const std::wstring& what) {
        if (!Create(L"FurtherisCalendar", T(L"Kalendarz"), 1040, 700, L"Furtheris.Calendar")) {
            return false;
        }
        Begin();
        m_new.placeholder = T(L"Nowe, np. „dentysta jutro 15:00”");
        m_title.placeholder = T(L"Tytuł"), m_place.placeholder = T(L"Miejsce");
        m_day = schedule::Midnight(schedule::WallNow());
        Reload();
        Take(what);
        Tick(1000);
        return true;
    }
    void Again(const std::wstring& what) {
        Take(what);
        ToFront();
    }

   private:
    enum Id { kAdd = 1, kPrevious, kNext, kToday, kMore, kNewField, kTitleField, kPlaceField, kAllDay, kStartDay, kStartTime, kEndDay, kEndTime, kRepeatPill, kAlertPill, kDelete, kDone, kView = 30, kColor = 40, kMini = 100, kDays = 200, kUpcoming = 300, kEvents = 1000, kCopies = 100000 };
    static constexpr Color kColors[] = {{0.20f, 0.52f, 0.98f}, {0.98f, 0.58f, 0.15f}, {0.96f, 0.30f, 0.30f}, {0.22f, 0.76f, 0.42f}, {0.62f, 0.40f, 0.95f}, {0.98f, 0.78f, 0.18f}, {0.95f, 0.38f, 0.62f}, {0.20f, 0.70f, 0.80f}};
    static constexpr float kSideWidth = 236, kFormWidth = 276, kHour = 46;

    float Side() const override { return kSideWidth; }
    V2 LeastSize() const override { return {720, 500}; }

    void Take(const std::wstring& what) {
        if (what.size() > 4 && what.find(L'\\') != std::wstring::npos) {
            Import(what);
        } else if (const long long day = _wtoi64(what.c_str())) {
            Go(schedule::Midnight(day));
        }
    }
    void Reload() {
        m_changedAt = schedule::ChangedAt(events::Calendar::Path());
        m_data.Load();
        if (m_editing && !m_data.Find(m_editing)) {
            m_editing = 0;
        }
        Invalidate();
    }
    void Save() {
        m_data.Save();
        m_changedAt = schedule::ChangedAt(events::Calendar::Path());
        Invalidate();
    }
    void Ticked() override {
        if (schedule::ChangedAt(events::Calendar::Path()) != m_changedAt) {
            Reload();
        }
        if (const long long minute = schedule::WallNow() / 60; minute != m_minute) {
            m_minute = minute;
            Invalidate();
        }
    }
    void Go(long long day) {
        m_day = day;
        Invalidate();
    }

    // ---- Words ----

    static std::wstring Dated(long long wall, PCWSTR format, bool capital = true) {
        const SYSTEMTIME t = schedule::FromWall(wall);
        WCHAR text[96] = L"";
        GetDateFormatEx(IsPolish() ? L"pl-PL" : L"en-US", 0, &t, format, text, ARRAYSIZE(text), nullptr);
        if (capital) {
            CharUpperBuffW(text, 1);
        }
        return text;
    }
    static std::wstring ClockOf(long long wall) {
        const SYSTEMTIME t = schedule::FromWall(wall);
        WCHAR text[32] = L"";
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &t, nullptr, text, ARRAYSIZE(text));
        return text;
    }
    static std::wstring HourOf(long long wall) {
        const SYSTEMTIME t = schedule::FromWall(wall);
        WCHAR text[32] = L"";
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOMINUTESORSECONDS, &t, nullptr, text, ARRAYSIZE(text));
        return wcslen(text) < 3 ? std::wstring(text) + L":00" : text;
    }
    static std::wstring MonthOf(long long wall) { return Dated(wall, L"MMMM yyyy"); }
    static int FirstOfWeek() {
        DWORD first = 0;
        GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IFIRSTDAYOFWEEK | LOCALE_RETURN_NUMBER, (PWSTR)&first, sizeof(first) / sizeof(WCHAR));
        return (int)first;
    }
    static long long WeekStart(long long day) { return day - (events::Weekday(day) - FirstOfWeek() + 7) % 7 * schedule::kDay; }
    static long long MonthStart(long long day) { return schedule::Midnight(day) - (schedule::FromWall(day).wDay - 1) * schedule::kDay; }
    static long long MonthsAway(long long day, int months) {
        const SYSTEMTIME t = schedule::FromWall(day);
        const int m = t.wYear * 12 + t.wMonth - 1 + months, year = m / 12, month = m % 12 + 1;
        return events::WallOf(year, month, std::min<int>(t.wDay, events::DaysIn(year, month)));
    }
    static std::wstring WeekdayName(int i, bool shorter) {
        WCHAR name[32] = L"";
        GetLocaleInfoEx(IsPolish() ? L"pl-PL" : L"en-US", (shorter ? LOCALE_SSHORTESTDAYNAME1 : LOCALE_SABBREVDAYNAME1) + i, name, ARRAYSIZE(name));
        CharUpperBuffW(name, 1);
        return name;
    }

    // ---- The side ----

    void Top(Pen& pen, const Palette& c, float w) override {
        const float s = m_scale, left = kSideWidth * s, y = m_barHeight / 2, h = Height();
        MiniMonth(pen, c, 14 * s, m_barHeight + 4 * s, left - 28 * s);
        float top = m_barHeight + 236 * s;
        PaintField(pen, c, m_new, {14 * s, top, left - 14 * s, top + 34 * s}, 13 * s, kNewField);
        top += 48 * s;
        pen.Text(T(L"Nadchodzące"), {18 * s, top, left, top + 22 * s}, 11.5f * s, c.Ink(0.50f), true);
        top += 26 * s;
        const long long now = schedule::WallNow();
        long long day = 0;
        int n = 0;
        for (const events::Time& t : m_data.Between(now, now + 60 * schedule::kDay)) {
            if (top > h - 40 * s || n > 40) {
                break;
            }
            if (schedule::Midnight(t.start) != day) {
                day = schedule::Midnight(t.start);
                const long long away = (day - schedule::Midnight(now)) / schedule::kDay;
                pen.Text(away <= 0 ? T(L"Dzisiaj") : away == 1 ? T(L"Jutro") : Dated(day, IsPolish() ? L"dddd, d MMM" : L"dddd, MMM d"), {18 * s, top, left - 8 * s, top + 20 * s}, 12 * s, away <= 0 ? Color{c.accent.r, c.accent.g, c.accent.b} : c.Ink(0.62f), true);
                top += 22 * s;
            }
            const D2D_RECT_F r{12 * s, top, left - 12 * s, top + 34 * s};
            if (IsHot(kUpcoming + n)) {
                pen.Fill(r, 8 * s, c.Ink(0.06f));
            }
            const Color color = kColors[t.event->color];
            pen.Fill({r.left + 6 * s, top + 4 * s, r.left + 9.5f * s, top + 30 * s}, 2 * s, color);
            pen.Text(t.event->title, {r.left + 16 * s, top + 1 * s, r.right - 4 * s, top + 18 * s}, 13 * s, c.Ink(0.93f), true);
            pen.Text(t.event->allDay ? T(L"Cały dzień") : ClockOf(t.start) + L" – " + ClockOf(t.end), {r.left + 16 * s, top + 16 * s, r.right - 4 * s, top + 32 * s}, 11.5f * s, c.Ink(0.52f));
            Area(r, kUpcoming + n, [this, id = t.event->id, start = t.start] { Go(schedule::Midnight(start)), Edit(id); });
            n++;
            top += 38 * s;
        }
        if (!n) {
            pen.Text(T(L"Nic zaplanowanego"), {18 * s, top, left, top + 24 * s}, 13 * s, c.Ink(0.45f));
        }

        // The bar.
        const float right = w - (m_editing ? kFormWidth * s : 0);
        pen.Text(m_week ? WeekTitle() : MonthOf(m_day), {left + 22 * s, 0, right, m_barHeight}, 18 * s, c.Ink(0.95f), true);
        float x = right - 26 * s;
        RoundButton(pen, c, x, y, 32 * s, kAdd, [&](float bx, float by, Color ink) { Plus(pen, bx, by, 6.5f * s, ink, 1.7f * s); }, [this] { Add(m_day); });
        x -= 36 * s;
        RoundButton(pen, c, x, y, 32 * s, kMore, [&](float bx, float by, Color ink) {
            for (int i = -1; i <= 1; i++) {
                pen.Dot(bx + i * 5 * s, by, 1.6f * s, ink);
            }
        }, [this, x, s] { MoreMenu(x + 16 * s, m_barHeight); });
        x -= 34 * s;
        RoundButton(pen, c, x, y, 30 * s, kNext, [&](float bx, float by, Color ink) { glyphs::Chevron(pen, bx, by, 12 * s, ink, false); }, [this] { Step(1); });
        const float tw = Ui::Width(T(L"Dzisiaj"), 13.5f * s) + 30 * s;
        x -= 20 * s + tw;
        PillButton(pen, c, T(L"Dzisiaj"), x, y, kToday, [this] { Go(schedule::Midnight(schedule::WallNow())); });
        x -= 20 * s;
        RoundButton(pen, c, x, y, 30 * s, kPrevious, [&](float bx, float by, Color ink) { glyphs::Chevron(pen, bx, by, 12 * s, ink, true); }, [this] { Step(-1); });
        const float each = 76 * s;
        if (x - 28 * s - 2 * each > left + 190 * s) {
            Segments(pen, c, {T(L"Miesiąc"), T(L"Tydzień")}, m_week, x - 28 * s - each, y, kView, [this](int i) { ChooseView(i == 1); }, each);
        }
        if (m_editing) {
            Form(pen, c, right, w, h);
        }
    }
    void ChooseView(bool week) {
        m_week = week;
        m_full = 24 * kHour * m_scale + 2 * Height();  // Until it's painted.
        m_scroll = {}, m_scrollTo = week ? 7 * kHour * m_scale : 0;
        m_scroll.x = m_scrollTo;
        Invalidate();
    }
    std::wstring WeekTitle() const {
        const long long a = WeekStart(m_day), b = a + 6 * schedule::kDay;
        const SYSTEMTIME x = schedule::FromWall(a), y = schedule::FromWall(b);
        return x.wMonth == y.wMonth ? MonthOf(a) : Dated(a, L"MMM") + L" – " + Dated(b, L"MMM yyyy");
    }
    void Step(int by) { Go(m_week ? m_day + by * 7 * schedule::kDay : MonthsAway(m_day, by)); }

    void MiniMonth(Pen& pen, const Palette& c, float x0, float y0, float w) {
        const float s = m_scale, step = w / 7, row = 27 * s;
        const long long month = MonthStart(m_day), first = WeekStart(month), today = schedule::Midnight(schedule::WallNow());
        pen.Text(MonthOf(m_day), {x0 + 6 * s, y0, x0 + w, y0 + 26 * s}, 13.5f * s, c.Ink(0.92f), true);
        const int from = FirstOfWeek();
        for (int i = 0; i < 7; i++) {
            pen.Text(WeekdayName((from + i) % 7, true), {x0 + i * step, y0 + 28 * s, x0 + (i + 1) * step, y0 + 46 * s}, 10.5f * s, c.Ink(0.45f), true, Ui::Center);
        }
        std::vector<bool> busy(42);
        for (const events::Time& t : m_data.Between(first, first + 42 * schedule::kDay)) {
            for (long long day = std::max(schedule::Midnight(t.start), first); day < std::max(t.end, t.start + 1) && day < first + 42 * schedule::kDay; day += schedule::kDay) {
                busy[(size_t)((day - first) / schedule::kDay)] = true;
            }
        }
        for (int i = 0; i < 42; i++) {
            const long long day = first + i * schedule::kDay;
            const float x = x0 + (i % 7 + 0.5f) * step, y = y0 + 60 * s + i / 7 * row;
            const bool in = MonthStart(day) == month, now = day == today, on = day == m_day;
            if (now || on) {
                pen.Dot(x, y, 12.5f * s, now ? Color{0.98f, 0.27f, 0.23f} : c.Ink(0.13f));
            } else if (IsHot(kMini + i)) {
                pen.Dot(x, y, 12.5f * s, c.Ink(0.06f));
            }
            pen.Text(Format(L"%d", schedule::FromWall(day).wDay), {x - step / 2, y - row / 2, x + step / 2, y + row / 2 - s}, 12 * s, now ? Color{1, 1, 1} : c.Ink(in ? 0.90f : 0.32f), now || on, Ui::Center);
            if (busy[i] && !now) {
                pen.Dot(x, y + 10 * s, 1.5f * s, {c.accent.r, c.accent.g, c.accent.b, in ? 0.9f : 0.4f});
            }
            Area({x - step / 2, y - row / 2, x + step / 2, y + row / 2}, kMini + i, [this, day] {
                if (auto* e = m_editing ? m_data.Find(m_editing) : nullptr) {
                    MoveTo(*e, day);  // While an event is open, this says when it is.
                }
                Go(day);
            });
        }
    }

    // ---- The month ----

    void Page(Pen& pen, const Palette& c, float w, float h) override {
        const float right = w - (m_editing ? kFormWidth * m_scale : 0);
        m_week ? Week(pen, c, right, h) : Month(pen, c, right, h);
    }
    void Month(Pen& pen, const Palette& c, float w, float h) {
        const float s = m_scale, left = kSideWidth * s, top = m_barHeight + 26 * s, cw = (w - left) / 7;
        const long long month = MonthStart(m_day), first = WeekStart(month), today = schedule::Midnight(schedule::WallNow());
        const int rows = (int)((month - first) / schedule::kDay + events::DaysIn(schedule::FromWall(month).wYear, schedule::FromWall(month).wMonth) + 6) / 7;
        const float ch = (h - top) / rows;
        const int from = FirstOfWeek();
        m_full = 0;
        for (int i = 0; i < 7; i++) {
            pen.Text(WeekdayName((from + i) % 7, false), {left + i * cw, m_barHeight, left + (i + 1) * cw - 9 * s, top}, 12 * s, c.Ink((from + i) % 7 >= 5 ? 0.42f : 0.58f), true, Ui::Right);
        }
        std::vector<std::vector<events::Time>> days(rows * 7);
        for (const events::Time& t : m_data.Between(first, first + rows * 7 * schedule::kDay)) {
            for (long long day = std::max(schedule::Midnight(t.start), first); day < std::max(t.end, t.start + 1) && day < first + rows * 7 * schedule::kDay; day += schedule::kDay) {
                days[(size_t)((day - first) / schedule::kDay)].push_back(t);
            }
        }
        const float chip = 20 * s;
        for (int i = 0; i < rows * 7; i++) {
            const long long day = first + i * schedule::kDay;
            const D2D_RECT_F r{left + i % 7 * cw, top + i / 7 * ch, left + (i % 7 + 1) * cw, top + (i / 7 + 1) * ch};
            const bool in = MonthStart(day) == month, now = day == today, weekend = (from + i) % 7 >= 5;
            if (weekend) {
                pen.Fill(r, 0, c.Ink(c.dark ? 0.022f : 0.020f));
            }
            if (day == m_day) {
                pen.Fill({r.left + 1, r.top + 1, r.right, r.bottom}, 0, {c.accent.r, c.accent.g, c.accent.b, 0.08f});
            }
            pen.Fill({r.left, r.top, r.right, r.top + 1}, 0, c.Ink(0.09f));
            if (i % 7) {
                pen.Fill({r.left, r.top, r.left + 1, r.bottom}, 0, c.Ink(0.07f));
            }
            Area(r, kDays + i, [this, day] { DayPressed(day); }, [this, day] { DayMenu(day); });
            const float dx = r.right - 17 * s, dy = r.top + 17 * s;
            if (now) {
                pen.Dot(dx, dy, 12 * s, {0.98f, 0.27f, 0.23f});
            }
            pen.Text(Format(L"%d", schedule::FromWall(day).wDay), {dx - 16 * s, dy - 12 * s, dx + 16 * s, dy + 11 * s}, 13 * s, now ? Color{1, 1, 1} : c.Ink(in ? 0.92f : 0.32f), now, Ui::Center);
            float y = r.top + 31 * s;
            const std::wstring holiday = Holiday(day);
            if (!holiday.empty()) {
                pen.Text(holiday, {r.left + 8 * s, r.top + 7 * s, r.right - 32 * s, r.top + 26 * s}, 11 * s, {0.90f, 0.33f, 0.30f, in ? 0.95f : 0.45f}, true);
            }
            const int fits = std::max(0, (int)((r.bottom - y - 2 * s) / chip)), n = (int)days[i].size(), shown = n > fits ? std::max(0, fits - 1) : n;
            for (int k = 0; k < shown; k++) {
                Chip(pen, c, days[i][k], {r.left + 4 * s, y, r.right - 4 * s, y + chip - 2 * s}, i, k, in);
                y += chip;
            }
            if (n > shown) {
                pen.Text(Format(L"+%d", n - shown), {r.left + 8 * s, y, r.right - 4 * s, y + chip - 2 * s}, 11.5f * s, c.Ink(0.55f), true);
            }
        }
    }
    std::wstring Holiday(long long day) const { return IsPolish() && events::InPoland() ? events::HolidayOf(day) : L""; }
    void Chip(Pen& pen, const Palette& c, const events::Time& t, const D2D_RECT_F& r, int day, int k, bool in) {
        const float s = m_scale;
        const Color color = kColors[t.event->color];
        const bool on = t.event->id == m_editing;
        const int id = kCopies + day * 64 + k;
        const float a = in ? 1 : 0.5f;
        if (t.event->allDay) {
            pen.Fill(r, 5 * s, {color.r, color.g, color.b, (on ? 1 : IsHot(id) ? 0.95f : 0.82f) * a});
            pen.Text(t.event->title, {r.left + 7 * s, r.top, r.right - 3 * s, r.bottom - s}, 11.8f * s, {1, 1, 1, 0.98f}, true);
        } else {
            if (on || IsHot(id)) {
                pen.Fill(r, 5 * s, {color.r, color.g, color.b, on ? 0.9f : 0.16f});
            }
            pen.Dot(r.left + 7 * s, (r.top + r.bottom) / 2, 3 * s, on ? Color{1, 1, 1} : Color{color.r, color.g, color.b, a});
            const std::wstring time = ClockOf(t.start);
            const float tw = Ui::Width(time, 11 * s) + 4 * s;
            const bool room = r.right - r.left > tw + 70 * s;
            pen.Text(t.event->title, {r.left + 14 * s, r.top, r.right - (room ? tw + 2 * s : 0), r.bottom - s}, 11.8f * s, on ? Color{1, 1, 1} : c.Ink(0.92f * a));
            if (room) {
                pen.Text(time, {r.left, r.top, r.right - 4 * s, r.bottom - s}, 11 * s, on ? Color{1, 1, 1, 0.8f} : c.Ink(0.48f * a), false, Ui::Right);
            }
        }
        Area(r, id, [this, event = t.event->id, start = t.start] { m_day = schedule::Midnight(start), Edit(event); }, [this, event = t.event->id] { EventMenu(event); });
    }
    void DayPressed(long long day) {
        const double now = Seconds();
        const bool twice = day == m_pressedDay && now - m_pressedAt < 0.45;
        m_pressedDay = day, m_pressedAt = now;
        if (m_editing && !twice) {
            StopEditing();
        }
        m_day = day;
        if (twice) {
            m_pressedAt = 0;
            Add(day);
        }
        Invalidate();
    }

    // ---- The week ----

    void Week(Pen& pen, const Palette& c, float w, float h) {
        const float s = m_scale, left = kSideWidth * s, gutter = 50 * s, cw = (w - left - gutter) / 7, hour = kHour * s;
        const long long first = WeekStart(m_day), today = schedule::Midnight(schedule::WallNow()), now = schedule::WallNow();
        std::vector<events::Time> whole, timed[7];
        for (const events::Time& t : m_data.Between(first, first + 7 * schedule::kDay)) {
            if (t.event->allDay || t.end - t.start >= schedule::kDay) {
                whole.push_back(t);
            } else {
                timed[std::clamp((schedule::Midnight(t.start) - first) / schedule::kDay, 0LL, 6LL)].push_back(t);
            }
        }
        // How many of those for all day are above each other.
        int most = 0, count[7]{};
        for (const events::Time& t : whole) {
            for (int d = 0; d < 7; d++) {
                const long long day = first + d * schedule::kDay;
                count[d] += t.start < day + schedule::kDay && std::max(t.end, t.start + 1) > day;
                most = std::max(most, count[d]);
            }
        }
        most = std::min(most, 4);
        const float head = m_barHeight + 34 * s, body = head + most * 21 * s + (most ? 6 * s : 0), y0 = body - m_scroll.x + 8 * s;
        m_full = 24 * hour + body + 16 * s;
        // The hours.
        const D2D_RECT_F clip{left, body, w, h};
        pen.t->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_ALIASED);
        for (int i = 0; i <= 24; i++) {
            const float y = y0 + i * hour;
            pen.Fill({left + gutter, y, w, y + 1}, 0, c.Ink(0.08f));
            pen.Text(i < 24 ? HourOf(first + i * 3600) : L"", {left, y - 9 * s, left + gutter - 7 * s, y + 9 * s}, 11 * s, c.Ink(0.45f), false, Ui::Right);
        }
        for (int d = 0; d < 7; d++) {
            const float x = left + gutter + d * cw;
            const long long day = first + d * schedule::kDay;
            pen.Fill({x, body, x + 1, h}, 0, c.Ink(0.07f));
            Area({x, y0, x + cw, y0 + 24 * hour}, kDays + d, [this, day, y0, hour] { HourPressed(day, (m_mouse.y - y0) / hour); });
            // Those at the same time are next to each other.
            const auto& all = timed[d];
            std::vector<int> column(all.size());
            for (size_t i = 0; i < all.size();) {
                size_t end = i;
                long long until = 0;
                std::vector<long long> ends;
                for (; end < all.size() && (end == i || all[end].start < until); end++) {
                    size_t k = 0;
                    while (k < ends.size() && ends[k] > all[end].start) {
                        k++;
                    }
                    if (k == ends.size()) {
                        ends.push_back(0);
                    }
                    ends[k] = std::max(all[end].end, all[end].start + 1500), column[end] = (int)k;
                    until = std::max(until, ends[k]);
                }
                for (; i < end; i++) {
                    const float each = (cw - 5 * s) / ends.size(), bx = x + 2 * s + column[i] * each, a = y0 + (all[i].start - day) / 3600.0f * hour, b = std::max(a + 20 * s, y0 + (all[i].end - day) / 3600.0f * hour);
                    Block(pen, c, all[i], {bx, a + 1, bx + each - 2 * s, b - 1}, d, (int)i);
                }
            }
        }
        if (today >= first && today < first + 7 * schedule::kDay) {
            const float y = y0 + (now - today) / 3600.0f * hour, x = left + gutter + (today - first) / schedule::kDay * cw;
            pen.Fill({left + gutter, y, w, y + 1}, 0, {0.98f, 0.27f, 0.23f, 0.35f});
            pen.Fill({x, y - 0.5f * s, x + cw, y + 1.2f * s}, 0, {0.98f, 0.27f, 0.23f});
            pen.Dot(x, y, 4 * s, {0.98f, 0.27f, 0.23f});
        }
        pen.t->PopAxisAlignedClip();
        // The days, and what takes all of them.
        for (int d = 0; d < 7; d++) {
            const long long day = first + d * schedule::kDay;
            const float x = left + gutter + d * cw;
            const std::wstring name = WeekdayName(events::Weekday(day), false), number = Format(L"%d", schedule::FromWall(day).wDay);
            const float nw = Ui::Width(name, 12.5f * s, true), middle = x + cw / 2, a = middle - (nw + 28 * s) / 2;
            pen.Text(name, {a, m_barHeight, x + cw, head}, 12.5f * s, c.Ink(0.55f), true);
            if (day == today) {
                pen.Dot(a + nw + 17 * s, m_barHeight + 17.5f * s, 12 * s, {0.98f, 0.27f, 0.23f});
            }
            pen.Text(number, {a + nw + 3 * s, m_barHeight, a + nw + 31 * s, head}, 14 * s, day == today ? Color{1, 1, 1} : c.Ink(0.92f), day == today, Ui::Center);
        }
        std::vector<long long> lanes;
        for (size_t i = 0; i < whole.size(); i++) {
            const events::Time& t = whole[i];
            size_t lane = 0;
            while (lane < lanes.size() && lanes[lane] > t.start) {
                lane++;
            }
            if (lane == lanes.size()) {
                lanes.push_back(0);
            }
            lanes[lane] = std::max(t.end, t.start + 1);
            if ((int)lane >= most) {
                continue;
            }
            const float a = left + gutter + std::max(0LL, (schedule::Midnight(t.start) - first) / schedule::kDay) * cw, b = left + gutter + std::min(7LL, (std::max(t.end, t.start + 1) - first + schedule::kDay - 1) / schedule::kDay) * cw;
            Chip(pen, c, t, {a + 2 * s, head + lane * 21 * s, b - 3 * s, head + lane * 21 * s + 19 * s}, 60, (int)i, true);
        }
        pen.Fill({left, body, w, body + 1}, 0, c.Ink(0.10f));
    }
    void Block(Pen& pen, const Palette& c, const events::Time& t, const D2D_RECT_F& r, int day, int k) {
        const float s = m_scale;
        const Color color = kColors[t.event->color];
        const int id = kCopies + (10 + day) * 64 + k;
        const bool on = t.event->id == m_editing;
        pen.Fill(r, 6 * s, {color.r, color.g, color.b, on ? 0.95f : IsHot(id) ? 0.34f : c.dark ? 0.28f : 0.20f});
        pen.Fill({r.left, r.top, r.left + 3.5f * s, r.bottom}, 2 * s, color);
        const Color ink = on ? Color{1, 1, 1} : c.Ink(0.94f);
        pen.t->PushAxisAlignedClip(&r, D2D1_ANTIALIAS_MODE_ALIASED);
        pen.Text(t.event->title, {r.left + 9 * s, r.top + 2 * s, r.right - 3 * s, r.top + 19 * s}, 12 * s, ink, true);
        if (r.bottom - r.top > 34 * s) {
            pen.Text(ClockOf(t.start) + L" – " + ClockOf(t.end), {r.left + 9 * s, r.top + 18 * s, r.right - 3 * s, r.top + 34 * s}, 11 * s, {ink.r, ink.g, ink.b, ink.a * 0.70f});
        }
        pen.t->PopAxisAlignedClip();
        Area(r, id, [this, event = t.event->id, start = t.start] { m_day = schedule::Midnight(start), Edit(event); }, [this, event = t.event->id] { EventMenu(event); });
    }
    void HourPressed(long long day, float hour) {
        const double now = Seconds();
        const bool twice = day == m_pressedDay && now - m_pressedAt < 0.45;
        m_pressedDay = day, m_pressedAt = now;
        if (!twice) {
            StopEditing();
            m_day = day;
        } else {
            m_pressedAt = 0;
            const long long start = day + std::clamp((long long)(hour * 2), 0LL, 47LL) * 1800;
            Create_(start, start + 3600, false);
        }
        Invalidate();
    }

    // ---- One event ----

    void Form(Pen& pen, const Palette& c, float x0, float w, float h) {
        events::Event* e = m_data.Find(m_editing);
        if (!e) {
            return;
        }
        const float s = m_scale, left = x0 + 16 * s, right = w - 16 * s;
        pen.Fill({x0, 0, w, h}, 0, {c.side.r, c.side.g, c.side.b, 1});
        pen.Fill({x0, 0, x0 + 1, h}, 0, c.Ink(0.10f));
        float y = m_barHeight - 2 * s;
        PaintField(pen, c, m_title, {left, y, right, y + 36 * s}, 15.5f * s, kTitleField);
        y += 44 * s;
        PaintField(pen, c, m_place, {left, y, right, y + 32 * s}, 13 * s, kPlaceField);
        y += 48 * s;
        const int id = e->id;
        auto row = [&](PCWSTR name) {
            pen.Text(name, {left + 2 * s, y - 15 * s, left + 90 * s, y + 15 * s}, 13 * s, c.Ink(0.62f));
        };
        row(T(L"Cały dzień"));
        PaintSwitch(pen, c, right, y, e->allDay ? 1.0f : 0.0f, s);
        Area({right - 60 * s, y - 15 * s, right, y + 15 * s}, kAllDay, [this, id] {
            if (auto* one = m_data.Find(id)) {
                one->allDay = !one->allDay;
                const long long day = schedule::Midnight(one->start);
                one->start = one->allDay ? day : day + 12 * 3600;
                one->end = one->allDay ? std::max(day + schedule::kDay, schedule::Midnight(one->end)) : one->start + 3600;
                one->alert = one->allDay ? -1 : one->alert < 0 ? 10 : one->alert;
                Save();
            }
        });
        y += 38 * s;
        for (const bool end : {false, true}) {
            row(end ? T(L"Koniec") : T(L"Początek"));
            const long long at = end && e->allDay ? e->end - schedule::kDay : end ? e->end : e->start;
            float x = right;
            if (!e->allDay) {
                x -= PillButton(pen, c, ClockOf(at), x, y, end ? kEndTime : kStartTime, [this, id, end, x, y, s] { TimeMenu(id, end, x, y + 18 * s); }, false, 0, Ui::Right) + 6 * s;
            }
            PillButton(pen, c, Dated(at, L"d MMM yyyy", false), x, y, end ? kEndDay : kStartDay, [this, id, end, x, y, s] { DayChoice(id, end, x, y + 18 * s); }, false, 0, Ui::Right);
            y += 38 * s;
        }
        row(T(L"Powtarzaj"));
        PillButton(pen, c, RepeatName(*e), right, y, kRepeatPill, [this, id, right, y, s] { RepeatMenu(id, right, y + 18 * s); }, false, 0, Ui::Right);
        y += 38 * s;
        row(T(L"Przypomnij"));
        PillButton(pen, c, AlertName(e->alert), right, y, kAlertPill, [this, id, right, y, s] { AlertMenu(id, right, y + 18 * s); }, false, 0, Ui::Right);
        y += 44 * s;
        for (int i = 0; i < 8; i++) {
            const float cx = left + 13 * s + i * (right - left - 26 * s) / 7;
            pen.Dot(cx, y, (i == e->color ? 8 : IsHot(kColor + i) ? 10 : 9) * s, kColors[i]);
            if (i == e->color) {
                pen.Arc(cx, y, 11.5f * s, 0, 2 * glyphs::kPi, kColors[i], 2 * s);
            }
            Area({cx - 14 * s, y - 14 * s, cx + 14 * s, y + 14 * s}, kColor + i, [this, id, i] {
                if (auto* one = m_data.Find(id)) {
                    one->color = i;
                    Save();
                }
            });
        }
        y += 44 * s;
        PillButton(pen, c, T(L"Usuń"), left, y, kDelete, [this, id] { Delete(id); });
        PillButton(pen, c, T(L"Gotowe"), right, y, kDone, [this] { StopEditing(); }, true, 0, Ui::Right);
        pen.Text(T(L"Dzień można też wybrać w małym miesiącu po lewej."), {left, y + 24 * s, right, y + 62 * s}, 11.5f * s, c.Ink(0.42f), false, Ui::Left, true);
    }
    static std::wstring RepeatName(const events::Event& e) {
        const PCWSTR names[] = {T(L"Nigdy"), T(L"Codziennie"), T(L"Co tydzień"), T(L"Co miesiąc"), T(L"Co rok")};
        if (e.repeat == events::kWeekly && e.days == 31 && e.every == 1) {
            return T(L"W dni robocze");
        }
        return std::wstring(names[e.repeat]) + (e.every > 1 && e.repeat ? Format(L" (%d)", e.every) : L"");
    }
    static std::wstring AlertName(int minutes) {
        return minutes < 0 ? T(L"Nie") : minutes == 0 ? T(L"O czasie") : minutes % 1440 == 0 ? Format(T(L"%d dni wcześniej"), minutes / 1440) : minutes % 60 == 0 ? Format(T(L"%d godz. wcześniej"), minutes / 60) : Format(T(L"%d min wcześniej"), minutes);
    }
    static MenuEntry Entry(std::wstring text, std::function<void()> action, bool checked = false) {
        MenuEntry e;
        e.text = std::move(text), e.action = std::move(action), e.checked = checked;
        return e;
    }
    void MoveTo(events::Event& e, long long day) {
        const long long length = e.end - e.start;
        e.start = day + e.start % schedule::kDay, e.end = e.start + length;
        Save();
    }
    void SetTime(int id, bool end, long long at) {
        if (auto* e = m_data.Find(id)) {
            const long long length = e->end - e->start;
            if (end) {
                e->end = std::max(at, e->start + (e->allDay ? schedule::kDay : 0));
            } else {
                e->start = at, e->end = at + length;
                m_day = schedule::Midnight(at);
            }
            Save();
        }
    }
    void DayChoice(int id, bool end, float x, float y) {
        const auto* e = m_data.Find(id);
        if (!e) {
            return;
        }
        const long long at = end ? e->end - (e->allDay ? schedule::kDay : 0) : e->start, clock = at % schedule::kDay, from = end ? schedule::Midnight(e->start) : schedule::Midnight(at) - 3 * schedule::kDay;
        MenuEntries entries;
        for (int i = 0; i < 14; i++) {
            const long long day = from + i * schedule::kDay;
            entries.push_back(Entry(Dated(day, IsPolish() ? L"dddd, d MMM" : L"dddd, MMM d"), [this, id, end, to = day + clock + (end && e->allDay ? schedule::kDay : 0)] { SetTime(id, end, to); }, day == schedule::Midnight(at)));
        }
        OpenMenu(std::move(entries), x, y, Ui::Right);
    }
    void TimeMenu(int id, bool end, float x, float y) {
        const auto* e = m_data.Find(id);
        if (!e) {
            return;
        }
        MenuEntries entries;
        if (end) {
            for (const int minutes : {15, 30, 45, 60, 90, 120, 180, 240, 360, 480}) {
                const long long to = e->start + minutes * 60;
                entries.push_back(Entry(ClockOf(to), [this, id, to] { SetTime(id, true, to); }, to == e->end));
                entries.back().hint = minutes < 60 ? Format(L"%d min", minutes) : minutes % 60 ? Format(L"%d h %d min", minutes / 60, minutes % 60) : Format(L"%d h", minutes / 60);
            }
        } else {
            const long long day = schedule::Midnight(e->start);
            for (int half = 12; half < 48; half++) {
                const long long to = day + half * 1800;
                entries.push_back(Entry(ClockOf(to), [this, id, to] { SetTime(id, false, to); }, to == e->start));
            }
        }
        OpenMenu(std::move(entries), x, y, Ui::Right);
    }
    void RepeatMenu(int id, float x, float y) {
        const auto* e = m_data.Find(id);
        if (!e) {
            return;
        }
        MenuEntries entries;
        auto add = [&](PCWSTR name, int repeat, int every, unsigned days) {
            entries.push_back(Entry(name, [this, id, repeat, every, days] {
                if (auto* one = m_data.Find(id)) {
                    one->repeat = repeat, one->every = every, one->days = days, one->until = 0;
                    Save();
                }
            }, e->repeat == repeat && e->every == every && e->days == days));
        };
        add(T(L"Nigdy"), events::kOnce, 1, 0);
        add(T(L"Codziennie"), events::kDaily, 1, 0);
        add(T(L"W dni robocze"), events::kWeekly, 1, 31);
        add(T(L"Co tydzień"), events::kWeekly, 1, 0);
        add(T(L"Co dwa tygodnie"), events::kWeekly, 2, 0);
        add(T(L"Co miesiąc"), events::kMonthly, 1, 0);
        add(T(L"Co rok"), events::kYearly, 1, 0);
        OpenMenu(std::move(entries), x, y, Ui::Right);
    }
    void AlertMenu(int id, float x, float y) {
        const auto* e = m_data.Find(id);
        if (!e) {
            return;
        }
        MenuEntries entries;
        for (const int minutes : {-1, 0, 5, 10, 15, 30, 60, 120, 1440, 2880}) {
            entries.push_back(Entry(AlertName(minutes), [this, id, minutes] {
                if (auto* one = m_data.Find(id)) {
                    one->alert = minutes;
                    Save();
                }
            }, e->alert == minutes));
        }
        OpenMenu(std::move(entries), x, y, Ui::Right);
    }

    // ---- What can be done ----

    void Create_(long long start, long long end, bool allDay) {
        StopEditing();
        events::Event e;
        e.id = m_data.NewId();
        e.title = T(L"Nowe wydarzenie");
        e.start = start, e.end = end, e.allDay = allDay, e.alert = allDay ? -1 : 10;
        m_data.all.push_back(e);
        Save();
        Edit(e.id);
        m_title.SelectAll();
    }
    void Add(long long day) {
        // The next full hour, or noon of another day.
        const long long now = schedule::WallNow(), start = day == schedule::Midnight(now) ? std::min((now / 3600 + 1) * 3600, day + 23 * 3600) : day + 12 * 3600;
        Create_(start, start + 3600, false);
    }
    void AddTyped() {
        std::wstring text = m_new.text;
        if (text.find_first_not_of(L' ') == std::wstring::npos) {
            return;
        }
        events::Event e;
        e.id = m_data.NewId();
        bool timed = false;
        if (!schedule::TakeDate(text, schedule::WallNow(), e.start, timed)) {
            e.start = m_day;
        }
        e.allDay = !timed;
        e.end = e.start + (timed ? 3600 : schedule::kDay);
        e.alert = timed ? 10 : -1;
        e.title = text;
        m_data.all.push_back(e);
        m_new.Set(L"");
        m_day = schedule::Midnight(e.start);
        Save();
    }
    void Edit(int id) {
        StopEditing();
        if (const auto* e = m_data.Find(id)) {
            m_editing = id;
            m_title.Set(e->title), m_place.Set(e->place);
            Focus(&m_title);
            Invalidate();
        }
    }
    void TakeFields() {
        if (auto* e = m_editing ? m_data.Find(m_editing) : nullptr; e && (e->title != m_title.text || e->place != m_place.text)) {
            e->title = m_title.text.empty() ? T(L"Nowe wydarzenie") : m_title.text, e->place = m_place.text;
            Save();
        }
    }
    void StopEditing() {
        TakeFields();
        m_editing = 0;
        Focus(nullptr);
        Invalidate();
    }
    void Delete(int id) {
        m_editing = 0;
        Focus(nullptr);
        std::erase_if(m_data.all, [&](auto& e) { return e.id == id; });
        Save();
    }
    void LeftField(TextField&) override { TakeFields(); }
    bool FieldKey(TextField& field, WPARAM key) override {
        if (key == VK_RETURN) {
            &field == &m_new ? AddTyped() : StopEditing();
            return true;
        }
        if (key == VK_ESCAPE) {
            &field == &m_new ? Focus(nullptr) : StopEditing();
            return true;
        }
        if (key == VK_TAB && &field != &m_new) {
            TextField* next = &field == &m_title ? &m_place : &m_title;
            Focus(next);
            next->SelectAll();
            return true;
        }
        return false;
    }
    void PressedKey(WPARAM key) override {
        const bool ctrl = KeyDown(VK_CONTROL);
        if (key == VK_LEFT || key == VK_RIGHT) {
            Go(m_day + (key == VK_LEFT ? -1 : 1) * schedule::kDay);
        } else if (key == VK_UP || key == VK_DOWN) {
            Go(m_day + (key == VK_UP ? -7 : 7) * schedule::kDay);
        } else if (key == VK_PRIOR || key == VK_NEXT) {
            Step(key == VK_PRIOR ? -1 : 1);
        } else if (ctrl && key == 'N') {
            Add(m_day);
        } else if (ctrl && (key == '1' || key == '2')) {
            ChooseView(key == '2');
        } else if (key == 'T' || key == VK_HOME) {
            Go(schedule::Midnight(schedule::WallNow()));
        } else if (key == VK_DELETE && m_editing) {
            Delete(m_editing);
        } else if (key == VK_ESCAPE && m_editing) {
            StopEditing();
        }
    }
    void Pressed(float, float, int) override { StopEditing(); }

    void DayMenu(long long day) {
        MenuEntries entries;
        entries.push_back(Entry(T(L"Nowe wydarzenie"), [this, day] { m_day = day, Add(day); }));
        entries.push_back(Entry(T(L"Na cały dzień"), [this, day] { m_day = day, Create_(day, day + schedule::kDay, true); }));
        OpenMenu(std::move(entries), m_mouse.x, m_mouse.y, Ui::Left);
    }
    void EventMenu(int id) {
        MenuEntries entries;
        entries.push_back(Entry(T(L"Edytuj"), [this, id] { Edit(id); }));
        entries.push_back(Entry(T(L"Powiel"), [this, id] {
            if (const auto* e = m_data.Find(id)) {
                events::Event copy = *e;
                copy.id = m_data.NewId();
                m_data.all.push_back(copy);
                Save();
                Edit(copy.id);
            }
        }));
        entries.push_back(MenuEntry::Line());
        entries.push_back(Entry(T(L"Usuń"), [this, id] { Delete(id); }));
        OpenMenu(std::move(entries), m_mouse.x, m_mouse.y, Ui::Left);
    }
    void MoreMenu(float x, float y) {
        MenuEntries entries;
        entries.push_back(Entry(T(L"Miesiąc"), [this] { ChooseView(false); }, !m_week));
        entries.push_back(Entry(T(L"Tydzień"), [this] { ChooseView(true); }, m_week));
        entries.push_back(MenuEntry::Line());
        entries.push_back(Entry(T(L"Wczytaj plik .ics..."), [this] { AskImport(); }));
        entries.push_back(Entry(T(L"Zapisz jako .ics..."), [this] { AskExport(); }));
        OpenMenu(std::move(entries), x, y, Ui::Right);
    }
    void Import(const std::wstring& path) {
        const std::vector<events::Event> found = events::ReadIcs(ReadFileText(path, 1 << 24));
        int added = 0;
        for (events::Event e : found) {
            // Not a second time.
            if (std::none_of(m_data.all.begin(), m_data.all.end(), [&](auto& one) { return one.title == e.title && one.start == e.start && one.end == e.end; })) {
                e.id = m_data.NewId();
                m_data.all.push_back(e);
                added++;
            }
        }
        if (added) {
            Save();
        }
        MessageBoxW(m_window, found.empty() ? T(L"W tym pliku nie ma wydarzeń.") : Format(T(L"Dodane wydarzenia: %d."), added).c_str(), T(L"Kalendarz"), found.empty() ? MB_ICONWARNING : MB_OK);
    }
    template <class Dialog>
    std::wstring Result(Dialog* dialog) {
        ComPtr<IShellItem> item;
        PWSTR path = nullptr;
        std::wstring result;
        const DuringDialog alive;
        if (SUCCEEDED(dialog->Show(m_window)) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            result = path;
        }
        CoTaskMemFree(path);
        return result;
    }
    void AskImport() {
        ComPtr<IFileOpenDialog> dialog;
        const COMDLG_FILTERSPEC types[] = {{T(L"Kalendarze"), L"*.ics"}};
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
            dialog->SetFileTypes(1, types);
            if (const std::wstring path = Result(dialog.Get()); !path.empty()) {
                Import(path);
            }
        }
    }
    void AskExport() {
        ComPtr<IFileSaveDialog> dialog;
        const COMDLG_FILTERSPEC types[] = {{T(L"Kalendarze"), L"*.ics"}};
        if (SUCCEEDED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
            dialog->SetFileTypes(1, types);
            dialog->SetDefaultExtension(L"ics");
            dialog->SetFileName((std::wstring(T(L"Kalendarz")) + L".ics").c_str());
            if (const std::wstring path = Result(dialog.Get()); !path.empty()) {
                WriteFileText(path, events::WriteIcs(m_data.all), false);
            }
        }
    }

    events::Calendar m_data;
    TextField m_new, m_title, m_place;
    long long m_changedAt = 0, m_day = 0, m_minute = 0, m_pressedDay = 0;
    double m_pressedAt = 0;
    int m_editing = 0;
    bool m_week = false;
};
