// Clocks of other cities, alarms, the stopwatch and timers. The shell rings, so
// this can be closed.
#pragma once
#include "../core/schedule.h"
#include "ui_app.h"

class ClockApp : public UiApp {
   public:
    enum Tab { kWorld, kAlarms, kWatch, kTimers, kTabs };

    bool Start(const std::wstring& tab) {
        if (!Create(L"FurtherisClock", T(L"Zegar"), 760, 560, L"Furtheris.Clock")) {
            return false;
        }
        Begin();
        m_data.Load();
        m_changedAt = schedule::ChangedAt(schedule::Clocks::Path());
        if (m_data.cities.empty()) {
            m_data.cities = {L"warsaw", L"london", L"newyork", L"tokyo"};
        }
        m_tab = tab.empty() ? kWorld : (Tab)std::clamp(_wtoi(tab.c_str()), 0, kTabs - 1);
        m_name.placeholder = T(L"Nazwa");
        SetSpeed();
        return true;
    }
    void Again(const std::wstring& tab) {
        if (!tab.empty()) {
            Go((Tab)std::clamp(_wtoi(tab.c_str()), 0, kTabs - 1));
        }
        ToFront();
    }

   private:
    static constexpr Color kOrange{1.0f, 0.58f, 0.10f}, kGreen{0.20f, 0.78f, 0.40f}, kRed{0.96f, 0.30f, 0.27f};
    enum Id { kTab = 1, kAdd = 10, kDone, kCancel, kStartWatch, kLap, kNameField, kStartTimer, kPreset = 40, kSpin = 60, kDays = 70, kCityRow = 100, kAlarmRow = 300, kAlarmSwitch = 500, kTimerRow = 700, kTimerStop = 900 };

    float BarHeight() const override { return 56; }
    V2 LeastSize() const override { return {560, 420}; }

    void Go(Tab tab) {
        m_tab = tab;
        m_editing = -1;
        m_scroll = {}, m_scrollTo = 0;
        Focus(nullptr);
        SetSpeed();
        Invalidate();
    }
    void Save() {
        m_data.Save();
        m_changedAt = schedule::ChangedAt(schedule::Clocks::Path());
        SetSpeed();
        Invalidate();
    }
    // Only as often as something changes.
    void SetSpeed() { Tick(m_tab == kWatch && m_data.watch.startedAt ? 33 : 200); }
    void Ticked() override {
        if (const long long changed = schedule::ChangedAt(schedule::Clocks::Path()); changed != m_changedAt && m_editing < 0) {
            m_changedAt = changed;  // One of them rang.
            const auto cities = m_data.cities;
            m_data.Load();
            if (m_data.cities.empty()) {
                m_data.cities = cities;
            }
            Invalidate();
        }
        const long long now = schedule::Now() / 1000;
        if (now != m_second || (m_tab == kWatch && m_data.watch.startedAt)) {
            m_second = now;
            Invalidate();
        }
    }

    // ---- What it looks like ----

    void Top(Pen& pen, const Palette& c, float w) override {
        const float s = m_scale, y = m_barHeight / 2;
        Segments(pen, c, {T(L"Świat"), T(L"Budziki"), T(L"Stoper"), T(L"Minutniki")}, m_tab, w / 2 + 14 * s, y, kTab, [this](int i) { Go((Tab)i); }, 92 * s);
        if (m_tab == kWorld || m_tab == kAlarms) {
            RoundButton(pen, c, w - 30 * s, y, 32 * s, kAdd, [&](float x, float y0, Color ink) { Plus(pen, x, y0, 6.5f * s, ink, 1.7f * s); }, [this] { m_tab == kWorld ? AddCity() : EditAlarm((int)m_data.alarms.size()); });
        }
    }

    void Page(Pen& pen, const Palette& c, float w, float h) override {
        if (m_tab == kWorld) {
            World(pen, c, w);
        } else if (m_tab == kAlarms) {
            m_editing >= 0 ? AlarmForm(pen, c, w) : Alarms(pen, c, w, h);
        } else if (m_tab == kWatch) {
            Watch(pen, c, w, h);
        } else {
            Timers(pen, c, w, h);
        }
    }

    void Empty(Pen& pen, const Palette& c, float w, float h, PCWSTR title, PCWSTR text) {
        const float s = m_scale, y = (m_barHeight + h) / 2;
        pen.Text(title, {0, y - 34 * s, w, y - 4 * s}, 20 * s, c.Ink(0.80f), true, Ui::Center);
        pen.Text(text, {20 * s, y - 2 * s, w - 20 * s, y + 24 * s}, 13.5f * s, c.Ink(0.50f), false, Ui::Center);
        m_full = 0;
    }

    // Day or night, on a dial.
    void Dial(Pen& pen, float x, float y, float r, const SYSTEMTIME& t) {
        const bool day = t.wHour >= 6 && t.wHour < 18;
        const Color face = day ? Color{0.98f, 0.98f, 0.99f} : Color{0.13f, 0.14f, 0.18f}, ink = day ? Color{0.10f, 0.11f, 0.14f} : Color{0.96f, 0.96f, 0.98f};
        pen.Dot(x, y, r + m_scale, {0, 0, 0, 0.14f});
        pen.Dot(x, y, r, face);
        for (int i = 0; i < 12; i++) {
            const float a = i * glyphs::kPi / 6, sin = std::sin(a), cos = -std::cos(a);
            if (r > 40 * m_scale) {
                const float k = r * 0.80f, size = r * 0.21f;
                pen.Text(Format(L"%d", i ? i : 12), {x + sin * k - size * 2, y + cos * k - size, x + sin * k + size * 2, y + cos * k + size}, size, {ink.r, ink.g, ink.b, 0.85f}, false, Ui::Center);
            } else {
                pen.Line(x + sin * r * 0.84f, y + cos * r * 0.84f, x + sin * r * 0.92f, y + cos * r * 0.92f, {ink.r, ink.g, ink.b, 0.6f}, r * 0.05f);
            }
        }
        auto hand = [&](float turn, float length, float width, Color color) {
            const float a = turn * 2 * glyphs::kPi;
            pen.Line(x - std::sin(a) * r * 0.10f, y + std::cos(a) * r * 0.10f, x + std::sin(a) * r * length, y - std::cos(a) * r * length, color, width);
        };
        hand((t.wHour % 12 + t.wMinute / 60.0f) / 12, 0.48f, r * 0.075f, ink);
        hand((t.wMinute + t.wSecond / 60.0f) / 60, 0.72f, r * 0.055f, ink);
        hand(t.wSecond / 60.0f, 0.78f, r * 0.022f, kOrange);
        pen.Dot(x, y, r * 0.05f, kOrange);
    }
    static std::wstring Clock(const SYSTEMTIME& t) {
        WCHAR text[32] = L"";
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &t, nullptr, text, ARRAYSIZE(text));
        return text;
    }

    void World(Pen& pen, const Palette& c, float w) {
        const float s = m_scale, pad = 24 * s, gap = 14 * s;
        const int columns = std::max(1, (int)((w - 2 * pad + gap) / (164 * s)));
        const float cw = (w - 2 * pad - gap * (columns - 1)) / columns, ch = 206 * s, top = m_barHeight + 14 * s - m_scroll.x;
        SYSTEMTIME here;
        GetLocalTime(&here);
        for (int i = 0; i < (int)m_data.cities.size(); i++) {
            const schedule::City* city = schedule::CityOf(m_data.cities[i]);
            const float x = pad + i % columns * (cw + gap), y = top + i / columns * (ch + gap);
            const D2D_RECT_F r{x, y, x + cw, y + ch};
            SYSTEMTIME t = here;
            if (!city) {
                continue;
            }
            schedule::TimeIn(*city, t);
            pen.Fill(r, 16 * s, c.Ink(IsHot(kCityRow + i) ? 0.075f : 0.05f));
            Dial(pen, x + cw / 2, y + 68 * s, 50 * s, t);
            pen.Text(schedule::NameOf(*city), {x + 8 * s, y + 126 * s, x + cw - 8 * s, y + 148 * s}, 14.5f * s, c.Ink(0.95f), true, Ui::Center);
            const long long apart = schedule::Wall(t) - schedule::Wall(here), days = (schedule::Midnight(schedule::Wall(t)) - schedule::Midnight(schedule::Wall(here))) / schedule::kDay;
            const int half = (int)std::lround(apart / 1800.0);
            const std::wstring hours = half == 0 ? T(L"ten sam czas") : Format(half % 2 ? L"%+.1f" : L"%+.0f", half / 2.0) + T(L" godz.");
            pen.Text((days < 0 ? T(L"Wczoraj") : days > 0 ? T(L"Jutro") : T(L"Dziś")) + std::wstring(L", ") + hours, {x + 6 * s, y + 146 * s, x + cw - 6 * s, y + 166 * s}, 11.5f * s, c.Ink(0.52f), false, Ui::Center);
            pen.Text(Clock(t), {x + 8 * s, y + 166 * s, x + cw - 8 * s, y + 196 * s}, 20 * s, c.Ink(0.95f), false, Ui::Center);
            Area(r, kCityRow + i, nullptr, [this, i] {
                MenuEntries entries;
                auto add = [&](PCWSTR name, bool enabled, std::function<void()> action) {
                    MenuEntry e;
                    e.text = name, e.enabled = enabled, e.action = std::move(action);
                    entries.push_back(std::move(e));
                };
                add(T(L"Przesuń w lewo"), i > 0, [this, i] { std::swap(m_data.cities[i], m_data.cities[i - 1]), Save(); });
                add(T(L"Przesuń w prawo"), i + 1 < (int)m_data.cities.size(), [this, i] { std::swap(m_data.cities[i], m_data.cities[i + 1]), Save(); });
                entries.push_back(MenuEntry::Line());
                add(T(L"Usuń"), true, [this, i] { m_data.cities.erase(m_data.cities.begin() + i), Save(); });
                OpenMenu(std::move(entries), m_mouse.x, m_mouse.y, Ui::Left);
            });
        }
        const int rows = ((int)m_data.cities.size() + columns - 1) / columns;
        m_full = m_barHeight + 28 * s + rows * (ch + gap);
    }
    void AddCity() {
        MenuEntries entries;
        std::vector<const schedule::City*> all;
        for (auto& city : schedule::Cities()) {
            if (std::find(m_data.cities.begin(), m_data.cities.end(), city.id) == m_data.cities.end()) {
                all.push_back(&city);
            }
        }
        std::sort(all.begin(), all.end(), [](auto* a, auto* b) {
            return CompareStringEx(LOCALE_NAME_USER_DEFAULT, 0, schedule::NameOf(*a), -1, schedule::NameOf(*b), -1, nullptr, nullptr, 0) == CSTR_LESS_THAN;
        });
        for (auto* city : all) {
            MenuEntry e;
            e.text = schedule::NameOf(*city);
            SYSTEMTIME t;
            if (schedule::TimeIn(*city, t)) {
                e.hint = Clock(t);
            }
            e.action = [this, id = std::wstring(city->id)] {
                m_data.cities.push_back(id);
                Save();
            };
            entries.push_back(std::move(e));
        }
        OpenMenu(std::move(entries), Width() - 14 * m_scale, m_barHeight - 4 * m_scale, Ui::Right);
    }

    // ---- Alarms ----

    static std::wstring DaysOf(unsigned days) {
        if (!days) {
            return T(L"Raz");
        }
        if (days == 127) {
            return T(L"Codziennie");
        }
        if (days == 31) {
            return T(L"Dni robocze");
        }
        if (days == 96) {
            return T(L"Weekendy");
        }
        std::wstring text;
        for (int i = 0; i < 7; i++) {
            if (days >> i & 1) {
                text += (text.empty() ? L"" : L", ") + DayName(i);
            }
        }
        return text;
    }
    static std::wstring DayName(int day) {
        WCHAR name[32] = L"";
        GetLocaleInfoEx(IsPolish() ? L"pl-PL" : L"en-US", LOCALE_SABBREVDAYNAME1 + day, name, ARRAYSIZE(name));
        return name;
    }

    void Alarms(Pen& pen, const Palette& c, float w, float h) {
        const float s = m_scale;
        if (m_data.alarms.empty()) {
            Empty(pen, c, w, h, T(L"Brak budzików"), T(L"Dodaj pierwszy znakiem + w rogu okna"));
            return;
        }
        const float left = std::max(24 * s, (w - 620 * s) / 2), right = w - left;
        float y = m_barHeight + 14 * s - m_scroll.x;
        for (int i = 0; i < (int)m_data.alarms.size(); i++) {
            const schedule::Alarm& a = m_data.alarms[i];
            const D2D_RECT_F r{left, y, right, y + 78 * s};
            const float use = a.on ? 1 : 0.45f;
            pen.Fill(r, 16 * s, c.Ink(IsHot(kAlarmRow + i) ? 0.075f : 0.05f));
            pen.Text(Clock(schedule::FromWall(schedule::kDay + a.hour * 3600LL + a.minute * 60)), {left + 18 * s, y + 4 * s, right - 80 * s, y + 52 * s}, 34 * s, c.Ink(0.95f * use));
            pen.Text((a.name.empty() ? T(L"Budzik") : a.name) + L",  " + DaysOf(a.days), {left + 20 * s, y + 48 * s, right - 80 * s, y + 70 * s}, 12.5f * s, c.Ink(0.60f * use));
            PaintSwitch(pen, c, right - 18 * s, (r.top + r.bottom) / 2, a.on ? 1.0f : 0.0f, s);
            Area(r, kAlarmRow + i, [this, i] { EditAlarm(i); }, [this, i] {
                MenuEntries entries;
                MenuEntry e;
                e.text = T(L"Zmień..."), e.action = [this, i] { EditAlarm(i); };
                entries.push_back(e);
                e.text = T(L"Usuń"), e.action = [this, i] { m_data.alarms.erase(m_data.alarms.begin() + i), Save(); };
                entries.push_back(e);
                OpenMenu(std::move(entries), m_mouse.x, m_mouse.y, Ui::Left);
            });
            Area({right - 74 * s, y, right, r.bottom}, kAlarmSwitch + i, [this, i] { m_data.alarms[i].on ^= true, Save(); });
            y += 90 * s;
        }
        m_full = y + m_scroll.x + 14 * s;
    }
    void EditAlarm(int i) {
        m_editing = i;
        m_new = i < (int)m_data.alarms.size() ? m_data.alarms[i] : schedule::Alarm{};
        if (i == (int)m_data.alarms.size()) {
            SYSTEMTIME t;
            GetLocalTime(&t);
            m_new.hour = (t.wHour + 1) % 24;
        }
        m_name.Set(m_new.name);
        m_scroll = {}, m_scrollTo = 0;
        Invalidate();
    }
    // A number with an arrow above and below it. Also turned with the wheel.
    void Spin(Pen& pen, const Palette& c, int value, float x, float y, int id, std::function<void(int)> turn) {
        const float s = m_scale;
        pen.Text(Format(L"%02d", value), {x - 60 * s, y - 40 * s, x + 60 * s, y + 40 * s}, 60 * s, c.Ink(0.95f), false, Ui::Center);
        for (int k = 0; k < 2; k++) {
            const float at = y + (k ? 56 : -56) * s, dy = (k ? 3 : -3) * s;
            const D2D_RECT_F r{x - 28 * s, at - 14 * s, x + 28 * s, at + 14 * s};
            if (IsHot(id + k)) {
                pen.Fill(r, 14 * s, c.Ink(0.08f));
            }
            pen.Path({{x - 7 * s, at - dy}, {x, at + dy}, {x + 7 * s, at - dy}}, false, c.Ink(0.7f), 2 * s);
            Area(r, id + k, [turn, k] { turn(k ? -1 : 1); });
        }
        m_wheels.push_back({{x - 46 * s, y - 40 * s, x + 46 * s, y + 40 * s}, turn});
    }
    void AlarmForm(Pen& pen, const Palette& c, float w) {
        const float s = m_scale, x = w / 2;
        float y = m_barHeight + 104 * s;
        m_wheels.clear();
        Spin(pen, c, m_new.hour, x - 66 * s, y, kSpin, [this](int by) { m_new.hour = (m_new.hour + by + 24) % 24, Invalidate(); });
        pen.Text(L":", {x - 20 * s, y - 44 * s, x + 20 * s, y + 34 * s}, 54 * s, c.Ink(0.6f), false, Ui::Center);
        Spin(pen, c, m_new.minute, x + 66 * s, y, kSpin + 2, [this](int by) { m_new.minute = (m_new.minute + by + 60) % 60, Invalidate(); });
        y += 112 * s;
        for (int i = 0; i < 7; i++) {
            const float at = x + (i - 3) * 50 * s;
            const D2D_RECT_F r{at - 21 * s, y - 17 * s, at + 21 * s, y + 17 * s};
            const bool on = m_new.days >> i & 1;
            pen.Fill(r, 17 * s, on ? c.accent : c.Ink(IsHot(kDays + i) ? 0.12f : 0.07f));
            pen.Text(DayName(i), r, 12.5f * s, on ? Color{1, 1, 1} : c.Ink(0.85f), false, Ui::Center);
            Area(r, kDays + i, [this, i] { m_new.days ^= 1u << i, Invalidate(); });
        }
        y += 48 * s;
        pen.Text(m_new.days ? DaysOf(m_new.days) : T(L"Zadzwoni raz"), {0, y - 26 * s, w, y - 4 * s}, 12.5f * s, c.Ink(0.5f), false, Ui::Center);
        PaintField(pen, c, m_name, {x - 150 * s, y + 6 * s, x + 150 * s, y + 38 * s}, 14 * s, kNameField);
        y += 74 * s;
        const bool old = m_editing < (int)m_data.alarms.size();
        PillButton(pen, c, T(L"Anuluj"), x - 8 * s, y, kCancel, [this] { Go(kAlarms); }, false, 120 * s, Ui::Right);
        PillButton(pen, c, old ? T(L"Zapisz") : T(L"Dodaj"), x + 8 * s, y, kDone, [this] { KeepAlarm(); }, true, 120 * s);
        m_full = y + 40 * s;
    }
    void KeepAlarm() {
        m_new.name = m_name.text;
        m_new.on = true;
        if (schedule::ChangedAt(schedule::Clocks::Path()) != m_changedAt) {
            const auto cities = m_data.cities;
            m_data.Load();  // A timer has rung meanwhile, and would do it again.
            m_data.cities = m_data.cities.empty() ? cities : m_data.cities;
        }
        if (m_editing < (int)m_data.alarms.size()) {
            m_data.alarms[m_editing] = m_new;
        } else {
            m_data.alarms.push_back(m_new);
        }
        std::stable_sort(m_data.alarms.begin(), m_data.alarms.end(), [](auto& a, auto& b) { return a.hour * 60 + a.minute < b.hour * 60 + b.minute; });
        Go(kAlarms);
        Save();
    }

    // ---- The stopwatch ----

    static std::wstring Precise(long long ms) { return schedule::Long(ms) + Format(L",%02lld", ms / 10 % 100); }
    // All with the same width, so that the numbers stay where they are.
    void Digits(Pen& pen, const std::wstring& text, float x, float y, float size, Color ink) {
        const float each = Ui::Width(L"0", size);
        float total = 0;
        for (wchar_t ch : text) {
            total += iswdigit(ch) ? each : Ui::Width(std::wstring(1, ch), size) + size * 0.04f;
        }
        float at = x - total / 2;
        for (wchar_t ch : text) {
            const float w = iswdigit(ch) ? each : Ui::Width(std::wstring(1, ch), size) + size * 0.04f;
            pen.Text(std::wstring(1, ch), {at - size, y - size, at + w + size, y + size}, size, ink, false, Ui::Center);
            at += w;
        }
    }
    void BigButton(Pen& pen, const Palette& c, const std::wstring& text, float x, float y, Color color, int id, bool enabled, std::function<void()> action) {
        const float s = m_scale, r = 37 * s;
        pen.Dot(x, y, r, {color.r, color.g, color.b, (c.dark ? 0.24f : 0.16f) + (IsDown(id) ? 0.12f : IsHot(id) ? 0.06f : 0)});
        pen.Arc(x, y, r + 2.6f * s, 0, 2 * glyphs::kPi, {color.r, color.g, color.b, c.dark ? 0.24f : 0.16f}, 1.4f * s);
        pen.Text(text, {x - r, y - r, x + r, y + r}, 13.5f * s, enabled ? color : Color{color.r, color.g, color.b, 0.4f}, false, Ui::Center);
        if (enabled) {
            Area({x - r, y - r, x + r, y + r}, id, std::move(action));
        }
    }
    void Watch(Pen& pen, const Palette& c, float w, float h) {
        const float s = m_scale, x = w / 2, top = m_barHeight;
        schedule::Stopwatch& watch = m_data.watch;
        const long long now = schedule::Now(), total = watch.Total(now);
        long long before = 0;
        for (long long lap : watch.laps) {
            before += lap;
        }
        Digits(pen, Precise(total), x, top + 78 * s, 74 * s, c.Ink(0.96f));
        const Color grey = c.dark ? Color{0.75f, 0.76f, 0.80f} : Color{0.35f, 0.37f, 0.42f};
        const bool runs = watch.startedAt != 0;
        BigButton(pen, c, runs || !total ? T(L"Okrążenie") : T(L"Wyzeruj"), x - 70 * s, top + 184 * s, grey, kLap, runs || total, [this, runs] { runs ? Lap() : Reset(); });
        BigButton(pen, c, runs ? L"Stop" : L"Start", x + 70 * s, top + 184 * s, runs ? kRed : kGreen, kStartWatch, true, [this] { StartWatch(); });
        // The newest lap first.
        const float left = std::max(24 * s, x - 230 * s), right = w - left, list = top + 246 * s;
        m_full = list + ((float)watch.laps.size() + 1) * 34 * s + 16 * s;
        if (!total) {
            m_full = 0;
            return;
        }
        long long best = 1LL << 60, worst = 0;
        for (long long lap : watch.laps) {
            best = std::min(best, lap), worst = std::max(worst, lap);
        }
        const D2D_RECT_F clip{0, list - 4 * s, w, h};
        pen.t->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_ALIASED);
        for (int i = (int)watch.laps.size(), row = 0; i >= 0; i--, row++) {
            const float y = list + row * 34 * s - m_scroll.x;
            const long long lap = i == (int)watch.laps.size() ? total - before : watch.laps[i];
            const Color ink = watch.laps.size() > 1 && i < (int)watch.laps.size() ? (lap == best ? kGreen : lap == worst ? kRed : c.Ink(0.9f)) : c.Ink(0.9f);
            pen.Fill({left, y, right, y + 1}, 0, c.Ink(0.10f));
            pen.Text(Format(L"%s %d", T(L"Okrążenie"), i + 1), {left + 4 * s, y, right, y + 34 * s}, 14 * s, ink);
            pen.Text(Precise(lap), {left, y, right - 4 * s, y + 34 * s}, 14 * s, ink, false, Ui::Right);
        }
        pen.t->PopAxisAlignedClip();
    }
    void StartWatch() {
        schedule::Stopwatch& watch = m_data.watch;
        const long long now = schedule::Now();
        if (watch.startedAt) {
            watch.before = watch.Total(now), watch.startedAt = 0;
        } else {
            watch.startedAt = now;
        }
        Save();
    }
    void Lap() {
        schedule::Stopwatch& watch = m_data.watch;
        long long before = 0;
        for (long long lap : watch.laps) {
            before += lap;
        }
        watch.laps.push_back(watch.Total(schedule::Now()) - before);
        Save();
    }
    void Reset() {
        m_data.watch = {};
        m_scroll = {}, m_scrollTo = 0;
        Save();
    }

    // ---- Timers ----

    void Timers(Pen& pen, const Palette& c, float w, float h) {
        (void)h;
        const float s = m_scale, left = std::max(24 * s, (w - 640 * s) / 2), right = w - left;
        float y = m_barHeight + 14 * s - m_scroll.x;
        const long long now = schedule::Now();
        m_wheels.clear();
        // The ones that run, with what's left of each around its button.
        for (const schedule::Timer& t : m_data.timers) {
            const D2D_RECT_F r{left, y, right, y + 76 * s};
            const long long rest = t.Left(now);
            pen.Fill(r, 16 * s, c.Ink(0.05f));
            const float cx = left + 42 * s, cy = (r.top + r.bottom) / 2, part = t.total ? (float)rest / t.total : 0;
            pen.Arc(cx, cy, 24 * s, 0, 2 * glyphs::kPi, {kOrange.r, kOrange.g, kOrange.b, 0.22f}, 3.4f * s);
            if (part > 0.001f) {
                pen.Arc(cx, cy, 24 * s, -glyphs::kPi / 2, -glyphs::kPi / 2 + 2 * glyphs::kPi * std::min(part, 0.9999f), kOrange, 3.4f * s);
            }
            const int id = t.id;
            if (IsHot(kTimerRow + id)) {
                pen.Dot(cx, cy, 20 * s, {kOrange.r, kOrange.g, kOrange.b, 0.16f});
            }
            if (t.Running()) {
                pen.Fill({cx - 6 * s, cy - 7 * s, cx - 2 * s, cy + 7 * s}, 1.2f * s, kOrange);
                pen.Fill({cx + 2 * s, cy - 7 * s, cx + 6 * s, cy + 7 * s}, 1.2f * s, kOrange);
            } else {
                pen.Path({{cx - 4.5f * s, cy - 7 * s}, {cx + 7.5f * s, cy}, {cx - 4.5f * s, cy + 7 * s}}, true, kOrange, 0);
            }
            Area({cx - 26 * s, cy - 26 * s, cx + 26 * s, cy + 26 * s}, kTimerRow + id, [this, id] { m_data.Toggle(id, schedule::Now()), Save(); });
            pen.Text(schedule::Long(rest, true), {left + 84 * s, y + 6 * s, right - 60 * s, y + 48 * s}, 30 * s, t.Running() ? kOrange : c.Ink(0.55f));
            std::wstring under = t.name.empty() ? T(L"Minutnik") : t.name;
            under += L",  " + (t.Running() ? T(L"koniec o ") + EndOf(t) : std::wstring(T(L"wstrzymany")));
            pen.Text(under, {left + 86 * s, y + 46 * s, right - 60 * s, y + 68 * s}, 12.5f * s, c.Ink(0.55f));
            RoundButton(pen, c, right - 32 * s, cy, 34 * s, kTimerStop + id, [&](float x, float y0, Color ink) { Cross(pen, x, y0, 5 * s, ink, 1.7f * s); }, [this, id] { m_data.Remove(id), Save(); });
            y += 88 * s;
        }
        // A new one.
        const float x = w / 2;
        y += 74 * s;
        const int parts[3] = {m_seconds / 3600, m_seconds / 60 % 60, m_seconds % 60};
        const PCWSTR names[3] = {T(L"godz."), T(L"min"), T(L"sek.")};
        for (int i = 0; i < 3; i++) {
            const int unit = i == 0 ? 3600 : i == 1 ? 60 : 1;
            Spin(pen, c, parts[i], x + (i - 1) * 124 * s, y, kSpin + 2 * i, [this, unit](int by) { m_seconds = std::clamp(m_seconds + by * unit, 0, 24 * 3600 - 1), Invalidate(); });
            pen.Text(names[i], {x + (i - 1) * 124 * s - 60 * s, y + 70 * s, x + (i - 1) * 124 * s + 60 * s, y + 92 * s}, 12 * s, c.Ink(0.5f), false, Ui::Center);
        }
        y += 122 * s;
        static constexpr int kMinutes[] = {1, 3, 5, 10, 15, 30, 60};
        for (int i = 0; i < 7; i++) {
            const float at = x + (i - 3) * 66 * s;
            const D2D_RECT_F r{at - 29 * s, y - 16 * s, at + 29 * s, y + 16 * s};
            const bool on = m_seconds == kMinutes[i] * 60;
            pen.Fill(r, 16 * s, on ? Color{kOrange.r, kOrange.g, kOrange.b, 0.24f} : c.Ink(IsHot(kPreset + i) ? 0.12f : 0.07f));
            pen.Text(i == 6 ? T(L"1 godz.") : Format(L"%d min", kMinutes[i]), r, 12.5f * s, on ? kOrange : c.Ink(0.85f), false, Ui::Center);
            Area(r, kPreset + i, [this, i] { m_seconds = kMinutes[i] * 60, Invalidate(); });
        }
        y += 34 * s;
        PaintField(pen, c, m_name, {x - 150 * s, y, x + 150 * s, y + 32 * s}, 14 * s, kNameField);
        y += 60 * s;
        PillButton(pen, c, L"Start", x, y, kStartTimer, [this] { StartTimer(); }, true, 160 * s, Ui::Center);
        m_full = y + 34 * s + m_scroll.x;
    }
    static std::wstring EndOf(const schedule::Timer& t) { return Clock(schedule::FromWall(schedule::WallNow() + (t.Left(schedule::Now()) + 500) / 1000)); }
    void StartTimer() {
        if (m_seconds > 0) {
            m_data.AddTimer(m_seconds * 1000LL, m_name.text, schedule::Now());
            m_name.Set(L"");
            m_scrollTo = 0;
            Focus(nullptr);
            Save();
        }
    }

    // ---- Keys and the wheel ----

    void Wheel(float steps, bool sideways) override {
        for (auto& [r, turn] : m_wheels) {
            if ((m_tab == kTimers || m_editing >= 0) && In(r, m_mouse.x, m_mouse.y)) {
                // Turned fast, several come at once, and some wheels turn in small parts.
                m_turned = m_turned * steps < 0 ? steps : m_turned + steps;
                if (const int by = (int)m_turned) {
                    m_turned -= by;
                    turn(by);
                }
                return;
            }
        }
        UiApp::Wheel(steps, sideways);
    }
    bool FieldKey(TextField&, WPARAM key) override {
        if (key == VK_RETURN) {
            m_tab == kTimers ? StartTimer() : KeepAlarm();
            return true;
        }
        if (key == VK_ESCAPE) {
            Focus(nullptr);
            return true;
        }
        return false;
    }
    void PressedKey(WPARAM key) override {
        if (KeyDown(VK_CONTROL) && key >= '1' && key < '1' + kTabs) {
            Go((Tab)(key - '1'));
        } else if (key == VK_ESCAPE && m_editing >= 0) {
            Go(kAlarms);
        } else if (key == VK_RETURN && m_editing >= 0) {
            KeepAlarm();
        } else if (key == VK_SPACE && m_tab == kWatch) {
            StartWatch();
        } else if (key == VK_RETURN && m_tab == kTimers) {
            StartTimer();
        } else if (key == 'L' && m_tab == kWatch && m_data.watch.startedAt) {
            Lap();
        }
    }
    void Relabel() override {
        SetTitle(T(L"Zegar"));
        m_name.placeholder = T(L"Nazwa");
    }

    schedule::Clocks m_data;
    long long m_changedAt = 0, m_second = 0;
    Tab m_tab = kWorld;
    int m_editing = -1, m_seconds = 5 * 60;
    schedule::Alarm m_new;
    TextField m_name;
    std::vector<std::pair<D2D_RECT_F, std::function<void(int)>>> m_wheels;
    float m_turned = 0;
};
