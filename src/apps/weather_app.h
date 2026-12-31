// The weather: now, for the next hours and for ten days, in as many places as one
// likes. The first place is also in the menu bar.
#pragma once
#include "../shell/location.h"
#include "../shell/weather_art.h"
#include "ui_app.h"

class WeatherApp : public UiApp {
   public:
    bool Start(const std::wstring&) {
        if (!Create(L"FurtherisWeather", T(L"Pogoda"), 760, 680, L"Furtheris.Weather")) {
            return false;
        }
        Begin();
        m_search.placeholder = T(L"Szukaj miasta");
        m_places = weather::LoadPlaces();
        m_asking = m_places.empty();
        if (const weather::Report kept = weather::Kept()) {
            if (m_places.empty()) {
                m_shown = kept.place;
            }
            m_reports.push_back(kept);
        }
        if (m_places.empty()) {
            Locate();
        } else {
            m_shown = m_places[0];
        }
        Load();
        Tick(250);
        return true;
    }
    void Again(const std::wstring&) { ToFront(); }

   private:
    enum Id { kList = 1, kFind, kField, kSource, kLocation, kFound = 100 };
    struct Shared {
        std::mutex mutex;
        std::vector<weather::Report> reports;
        std::vector<weather::Found> found;
        std::optional<weather::Place> here;
        unsigned searched = 0;  // The number of the search that `found` is from.
        bool located = false, failed = false;
    };
    static constexpr Color kWhite{1, 1, 1};

    float BarHeight() const override { return 52; }
    bool HasBar() const override { return false; }
    V2 LeastSize() const override { return {480, 460}; }

    // ---- Asking ----

    template <class F>
    void Work(F&& work) {
        std::thread([shared = m_shared, work = std::forward<F>(work)] {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            work(*shared);
            if (SUCCEEDED(com)) {
                CoUninitialize();
            }
        }).detach();
    }
    void Locate() {
        m_locating = true;
        Work([](Shared& shared) {
            const auto here = location::Find();
            std::lock_guard lock(shared.mutex);
            shared.here = here;
            shared.located = true;
        });
    }
    void Load() {
        m_askedAt = Seconds();
        Work([place = m_shown](Shared& shared) {
            const weather::Report report = weather::Fetch(place);
            std::lock_guard lock(shared.mutex);
            report ? shared.reports.push_back(report) : (void)(shared.failed = true);
        });
    }
    void Ticked() override {
        {
            std::lock_guard lock(m_shared->mutex);
            for (auto& report : m_shared->reports) {
                std::erase_if(m_reports, [&](auto& one) { return one.place == report.place; });
                m_reports.push_back(std::move(report));
                m_failed = false;
                Invalidate();
            }
            m_shared->reports.clear();
            if (std::exchange(m_shared->failed, false)) {
                m_failed = true;
                m_askedAt = Seconds() - 19 * 60;  // Again in a minute.
                Invalidate();
            }
            if (m_shared->searched != m_searched) {
                m_searched = m_shared->searched;
                if (m_searched == m_wanted) {
                    m_found = m_shared->found;
                }
                Invalidate();
            }
            if (std::exchange(m_shared->located, false)) {
                m_locating = false;
                m_here = m_shared->here;
                const bool wanted = std::exchange(m_wantHere, false);
                if (m_here && (m_places.empty() || wanted)) {
                    Choose(*m_here, true);
                } else if (wanted) {
                    m_noHere = true;
                    Find();
                }
                Invalidate();
            }
        }
        // Someone went to the settings to allow it.
        if (m_waitHere && Seconds() > m_hereAt) {
            m_hereAt = Seconds() + 1.5;
            if (location::IsAllowed()) {
                m_waitHere = false;
                Here();
            }
        }
        if (m_typedAt && Seconds() > m_typedAt + 0.35) {
            m_typedAt = 0;
            m_wanted++;
            if (m_search.text.size() > 1) {
                Work([name = m_search.text, number = m_wanted](Shared& shared) {
                    auto found = weather::Search(name);
                    std::lock_guard lock(shared.mutex);
                    // An answer to fewer letters can come after the one to more of them.
                    if (number > shared.searched) {
                        shared.found = std::move(found);
                        shared.searched = number;
                    }
                });
            } else {
                m_found.clear();
                Invalidate();
            }
        }
        if (Seconds() - m_askedAt > 20 * 60) {
            Load();
        }
        const long long minute = schedule::Now() / 60000;
        if (minute != m_minute) {
            m_minute = minute;
            Invalidate();
        }
    }
    void Save() {
        weather::SavePlaces(m_places);
        // The shell shows the first one, and looks at it again.
        if (const HWND dock = FindWindowW(L"FurtherisDock", L"Furtheris")) {
            PostMessageW(dock, WM_APP + 32, 0, 0);
        }
    }
    // The one that's chosen is also in the menu bar and on the widgets. Without
    // `keep` it's only looked at.
    void Choose(const weather::Place& place, bool keep) {
        m_shown = place;
        m_noHere = m_waitHere = false;
        m_asking = m_finding = false;
        m_scroll = {}, m_scrollTo = 0;
        Focus(nullptr);
        if (keep) {
            std::erase(m_places, place);
            m_places.insert(m_places.begin(), place);
            Save();
        }
        Load();
        Invalidate();
    }
    void Find() {
        m_finding = true;
        m_wanted++;  // Whatever is still on its way was for something else.
        m_typedAt = 0;
        m_search.Set(L"");
        m_found.clear();
        Focus(&m_search);
        Invalidate();
    }
    // Where this PC is.
    void Here() {
        if (location::IsAllowed()) {
            m_wantHere = true;
            Locate();
        } else {
            m_waitHere = true;
            ShellExecuteW(nullptr, L"open", L"ms-settings:privacy-location", nullptr, nullptr, SW_SHOWNORMAL);
        }
    }
    const weather::Report* Report() const {
        for (auto& one : m_reports) {
            if (one.place == m_shown || (std::fabs(one.place.latitude - m_shown.latitude) < 0.006 && std::fabs(one.place.longitude - m_shown.longitude) < 0.006)) {
                return &one;
            }
        }
        return nullptr;
    }

    // ---- What it looks like ----

    static Color White(float a) { return {1, 1, 1, a}; }
    void Card(Pen& pen, const D2D_RECT_F& r, PCWSTR title) {
        const float s = m_scale;
        pen.Fill(r, 18 * s, {0.04f, 0.08f, 0.16f, 0.20f});
        pen.Stroke({r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f}, 18 * s, White(0.12f), 1);
        if (title && title[0]) {
            pen.Text(title, {r.left + 16 * s, r.top + 9 * s, r.right - 10 * s, r.top + 29 * s}, 12 * s, White(0.62f), true);
        }
    }

    void Top(Pen& pen, const Palette& c, float w) override {
        const float s = m_scale, y = m_barHeight / 2;
        Palette light = c;
        light.ink = kWhite, light.dark = true;
        if (m_finding || m_asking) {
            PaintField(pen, light, m_search, {w / 2 - 150 * s, y - 16 * s, w / 2 + 150 * s, y + 16 * s}, 14 * s, kField);
        } else if (m_scroll.x > 90 * s) {
            const weather::Report* r = Report();
            pen.Text(m_shown.name + (r ? L"  " + weather::Degrees(r->temperature) : L""), {90 * s, 0, w - 90 * s, m_barHeight}, 15 * s, White(std::min(1.0f, (m_scroll.x - 90 * s) / (30 * s))), true, Ui::Center);
        }
        if (!m_asking || !m_places.empty()) {
            RoundButton(pen, light, w - 66 * s, y, 32 * s, kFind, [&](float x, float y0, Color ink) { m_finding ? Cross(pen, x, y0, 5 * s, ink, 1.7f * s) : glyphs::Loupe(pen, x, y0, 15 * s, ink); }, [this] {
                m_finding = !m_finding;
                m_wanted++;
                m_typedAt = 0;
                m_search.Set(L"");
                m_found.clear();
                Focus(m_finding ? &m_search : nullptr);
                Invalidate();
            });
        }
        RoundButton(pen, light, w - 28 * s, y, 32 * s, kList, [&](float x, float y0, Color ink) {
            for (int i = -1; i <= 1; i++) {
                pen.Dot(x - 6 * s, y0 + i * 4.6f * s, 1.2f * s, ink);
                pen.Line(x - 2 * s, y0 + i * 4.6f * s, x + 7 * s, y0 + i * 4.6f * s, ink, 1.6f * s);
            }
        }, [this, w, s] { PlacesMenu(w - 12 * s, m_barHeight); });
    }

    void Page(Pen& pen, const Palette&, float w, float h) override {
        const weather::Report* r = Report();
        weather_art::PaintSky(pen, {0, 0, w, h}, 0, r ? r->code : 1, r ? r->day : true);
        if (m_finding || m_asking) {
            Finding(pen, w);
            return;
        }
        // What scrolls ends where the buttons of the window are.
        const D2D_RECT_F room{0, m_scroll.x > 1 ? m_barHeight : 0, w, h};
        pen.t->PushAxisAlignedClip(&room, D2D1_ANTIALIAS_MODE_ALIASED);
        Body(pen, r, w, h);
        pen.t->PopAxisAlignedClip();
    }
    void Body(Pen& pen, const weather::Report* r, float w, float h) {
        const float s = m_scale;
        float y = m_barHeight - 2 * s - m_scroll.x;
        pen.Text(m_shown.name, {20 * s, y, w - 20 * s, y + 36 * s}, 26 * s, White(0.97f), true, Ui::Center);
        if (!r) {
            pen.Text(m_failed ? T(L"Nie ma internetu") : T(L"Sprawdzam pogodę..."), {20 * s, h / 2 - 20 * s, w - 20 * s, h / 2 + 20 * s}, 16 * s, White(0.75f), false, Ui::Center);
            m_full = 0;
            return;
        }
        const long long now = r->WallThere();
        y += 34 * s;
        pen.Text(weather::Degrees(r->temperature), {14 * s, y, w, y + 104 * s}, 82 * s, White(0.98f), false, Ui::Center);
        y += 100 * s;
        pen.Text(weather::Words(r->code, r->day), {20 * s, y, w - 20 * s, y + 26 * s}, 17 * s, White(0.92f), true, Ui::Center);
        const weather::Day* today = nullptr;
        for (auto& day : r->days) {
            today = !today && day.wall + schedule::kDay > now ? &day : today;
        }
        if (today) {
            pen.Text(Format(T(L"Od %s do %s"), weather::Degrees(today->low).c_str(), weather::Degrees(today->high).c_str()), {20 * s, y + 24 * s, w - 20 * s, y + 48 * s}, 14.5f * s, White(0.78f), false, Ui::Center);
        }
        y += 66 * s;
        const float pad = 24 * s, gap = 12 * s, left = pad, right = w - pad;

        // The next hours.
        {
            const D2D_RECT_F card{left, y, right, y + 128 * s};
            Card(pen, card, T(L"Najbliższe godziny"));
            const int most = std::clamp((int)((right - left - 20 * s) / (58 * s)), 5, 24);
            const float step = (right - left - 20 * s) / most;
            size_t first = 0;
            while (first + 1 < r->hours.size() && r->hours[first + 1].wall <= now) {
                first++;
            }
            for (int i = 0; i < most && first + i < r->hours.size(); i++) {
                const weather::Hour& hour = r->hours[first + i];
                const float x = left + 10 * s + (i + 0.5f) * step;
                pen.Text(i ? schedule::HourName(hour.wall) : T(L"Teraz"), {x - step / 2, y + 32 * s, x + step / 2, y + 50 * s}, 12.5f * s, White(i ? 0.70f : 0.95f), !i, Ui::Center);
                weather_art::Paint(pen, i ? hour.code : r->code, i ? hour.day : r->day, x, y + 69 * s, 28 * s);
                if (hour.rain >= 20) {
                    pen.Text(Format(L"%d%%", hour.rain), {x - step / 2, y + 84 * s, x + step / 2, y + 98 * s}, 10.5f * s, {0.62f, 0.85f, 1.0f}, true, Ui::Center);
                }
                pen.Text(weather::Degrees(i ? hour.temperature : r->temperature), {x - step / 2 + 3 * s, y + 98 * s, x + step / 2, y + 118 * s}, 14.5f * s, White(0.96f), true, Ui::Center);
            }
            y += 128 * s + gap;
        }
        // Ten days.
        if (!r->days.empty()) {
            double low = 1e9, high = -1e9;
            for (auto& day : r->days) {
                low = std::min(low, day.low), high = std::max(high, day.high);
            }
            const float row = 36 * s, height = 38 * s + r->days.size() * row;
            Card(pen, {left, y, right, y + height}, T(L"Najbliższe dni"));
            float top = y + 32 * s;
            for (auto& day : r->days) {
                const float cy = top + row / 2, x0 = right - std::min(320 * s, (right - left) * 0.50f), x1 = right - 58 * s;
                const bool first = &day == today;
                const std::wstring name = first ? T(L"Dzisiaj") : DayName(day.wall);
                pen.Text(name, {left + 16 * s, top, x0 - 130 * s, top + row}, 14.5f * s, White(0.95f), first);
                weather_art::Paint(pen, day.code, true, x0 - 94 * s, cy, 25 * s);
                if (day.rain >= 20) {
                    pen.Text(Format(L"%d%%", day.rain), {x0 - 78 * s, top, x0 - 38 * s, top + row}, 11.5f * s, {0.62f, 0.85f, 1.0f}, true);
                }
                pen.Text(weather::Degrees(day.low), {x0 - 40 * s, top, x0 - 8 * s, top + row}, 14 * s, White(0.62f), false, Ui::Right);
                pen.Fill({x0, cy - 2.4f * s, x1, cy + 2.4f * s}, 2.4f * s, {0, 0, 0, 0.22f});
                const float k = (float)(1 / std::max(0.1, high - low)), a = x0 + (x1 - x0) * (float)(day.low - low) * k, b = std::max(a + 5 * s, x0 + (x1 - x0) * (float)(day.high - low) * k);
                Range(pen, {a, cy - 2.4f * s, b, cy + 2.4f * s}, day.low, day.high, 2.4f * s);
                if (first) {
                    const float at = std::clamp(x0 + (x1 - x0) * (float)(r->temperature - low) * k, a, b);
                    pen.Dot(at, cy, 4.6f * s, {0, 0, 0, 0.30f});
                    pen.Dot(at, cy, 3.6f * s, kWhite);
                }
                pen.Text(weather::Degrees(day.high), {x1 + 8 * s, top, right - 14 * s, top + row}, 14 * s, White(0.96f), true, Ui::Right);
                if (&day != &r->days.back()) {
                    pen.Fill({left + 16 * s, top + row, right - 16 * s, top + row + 1}, 0, White(0.10f));
                }
                top += row;
            }
            y += height + gap;
        }
        // The rest, on tiles.
        const int columns = w > 660 * s ? 3 : 2;
        const float tw = (right - left - gap * (columns - 1)) / columns, th = 118 * s;
        int n = 0;
        auto tile = [&](PCWSTR title, const std::wstring& big, const std::wstring& small, auto&& draw) {
            const float x = left + n % columns * (tw + gap), ty = y + n / columns * (th + gap);
            const D2D_RECT_F t{x, ty, x + tw, ty + th};
            n++;
            Card(pen, t, title);
            pen.Text(big, {x + 15 * s, ty + 30 * s, t.right - 8 * s, ty + 64 * s}, 25 * s, White(0.97f));
            pen.Text(small, {x + 16 * s, t.bottom - 34 * s, t.right - 10 * s, t.bottom - 12 * s}, 12.5f * s, White(0.72f));
            draw(t);
        };
        auto nothing = [](const D2D_RECT_F&) {};
        if (today && today->sunset > today->sunrise) {
            const bool up = now < today->sunrise, down = now > today->sunset;
            tile(up || down ? T(L"Wschód słońca") : T(L"Zachód słońca"), ClockOf(up ? today->sunrise : down ? (today + 1 < r->days.data() + r->days.size() ? (today + 1)->sunrise : today->sunrise) : today->sunset),
                 (up || down ? T(L"Zachód: ") : T(L"Wschód: ")) + ClockOf(up || down ? today->sunset : today->sunrise), [&](const D2D_RECT_F& t) {
                     weather_art::Arc(pen, {t.left + tw * 0.46f, t.top + 34 * s, t.right - 14 * s, t.bottom - 34 * s}, today->sunrise, today->sunset, now, kWhite, s);
                 });
        }
        const double apart = r->feels - r->temperature;
        tile(T(L"Odczuwalna"), weather::Degrees(r->feels), apart < -1.5 ? T(L"Wiatr robi chłodniej") : apart > 1.5 ? T(L"Wilgoć robi cieplej") : T(L"Tyle, ile jest"), nothing);
        tile(T(L"Wiatr"), weather::Speed(r->wind), Format(T(L"Z kierunku: %s"), Compass(r->direction)), [&](const D2D_RECT_F& t) {
            const float x = t.right - 36 * s, cy = t.top + 52 * s, a = (float)(r->direction + 180) * 0.0174533f, q = 17 * s;
            pen.Arc(x, cy, 23 * s, 0, 2 * glyphs::kPi, White(0.25f), 1.5f * s);
            const float sin = std::sin(a), cos = -std::cos(a);
            pen.Line(x - sin * q, cy - cos * q, x + sin * q, cy + cos * q, White(0.95f), 2 * s);
            pen.Path({{x + sin * q, cy + cos * q}, {x + sin * q * 0.45f - cos * q * 0.36f, cy + cos * q * 0.45f + sin * q * 0.36f}, {x + sin * q * 0.45f + cos * q * 0.36f, cy + cos * q * 0.45f - sin * q * 0.36f}}, true, White(0.95f), 0);
        });
        tile(T(L"Wilgotność"), Format(L"%d%%", (int)std::lround(r->humidity)), r->humidity > 70 ? T(L"Wilgotno") : r->humidity < 35 ? T(L"Sucho") : T(L"W sam raz"), nothing);
        if (today) {
            tile(T(L"Indeks UV"), Format(L"%d", (int)std::lround(today->uv)), today->uv < 2.5 ? T(L"Niski") : today->uv < 5.5 ? T(L"Średni, weź krem") : T(L"Wysoki, chroń skórę"), nothing);
        }
        tile(T(L"Ciśnienie"), Format(L"%d hPa", (int)std::lround(r->pressure)), r->pressure > 1020 ? T(L"Wysokie") : r->pressure < 1000 ? T(L"Niskie") : T(L"Normalne"), nothing);
        y += (n + columns - 1) / columns * (th + gap);
        const std::wstring source = T(L"Dane: Open-Meteo.com, CC BY 4.0");
        const float sw = Ui::Width(source, 11.5f * s) / 2 + 8 * s;
        const D2D_RECT_F link{w / 2 - sw, y + 4 * s, w / 2 + sw, y + 26 * s};
        pen.Text(source, link, 11.5f * s, White(IsHot(kSource) ? 0.90f : 0.55f), false, Ui::Center);
        Area(link, kSource, [] { ShellExecuteW(nullptr, L"open", L"https://open-meteo.com/", nullptr, nullptr, SW_SHOWNORMAL); });
        m_full = y + 40 * s + m_scroll.x;
    }

    // From blue for cold to orange for hot.
    static Color Warmth(double t) {
        static const std::pair<double, Color> steps[] = {{-15, {0.42f, 0.44f, 0.96f}}, {0, {0.36f, 0.70f, 1.0f}}, {10, {0.36f, 0.86f, 0.80f}}, {18, {0.62f, 0.88f, 0.42f}}, {25, {1.0f, 0.80f, 0.26f}}, {35, {1.0f, 0.44f, 0.24f}}};
        for (size_t i = 1; i < std::size(steps); i++) {
            if (t < steps[i].first) {
                const float k = (float)std::clamp((t - steps[i - 1].first) / (steps[i].first - steps[i - 1].first), 0.0, 1.0);
                const Color &a = steps[i - 1].second, &b = steps[i].second;
                return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k};
            }
        }
        return steps[std::size(steps) - 1].second;
    }
    static void Range(Pen& pen, const D2D_RECT_F& r, double low, double high, float round) {
        ComPtr<ID2D1GradientStopCollection> stops;
        ComPtr<ID2D1LinearGradientBrush> brush;
        D2D1_GRADIENT_STOP list[3];
        for (int i = 0; i < 3; i++) {
            const Color c = Warmth(low + (high - low) * i / 2);
            list[i] = {i / 2.0f, {c.r, c.g, c.b, 1}};
        }
        const D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES line{{r.left, 0}, {r.right, 0}};
        if (SUCCEEDED(pen.t->CreateGradientStopCollection(list, 3, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &stops)) && SUCCEEDED(pen.t->CreateLinearGradientBrush(&line, nullptr, stops.Get(), &brush))) {
            const D2D1_ROUNDED_RECT shape{r, round, round};
            pen.t->FillRoundedRectangle(&shape, brush.Get());
        }
    }
    static std::wstring DayName(long long wall) {
        const SYSTEMTIME t = schedule::FromWall(wall);
        WCHAR text[64] = L"";
        GetDateFormatEx(IsPolish() ? L"pl-PL" : L"en-US", 0, &t, L"dddd", text, ARRAYSIZE(text), nullptr);
        CharUpperBuffW(text, 1);
        return text;
    }
    static std::wstring ClockOf(long long wall) {
        const SYSTEMTIME t = schedule::FromWall(wall);
        WCHAR text[32] = L"";
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &t, nullptr, text, ARRAYSIZE(text));
        return text;
    }
    static PCWSTR Compass(double degrees) {
        static const PCWSTR polish[] = {L"północ", L"północny wschód", L"wschód", L"południowy wschód", L"południe", L"południowy zachód", L"zachód", L"północny zachód"},
                            english[] = {L"north", L"northeast", L"east", L"southeast", L"south", L"southwest", L"west", L"northwest"};
        const int i = (int)std::lround(degrees / 45) & 7;
        return IsPolish() ? polish[i] : english[i];
    }

    // Looking for a city, also when none was ever chosen.
    void Finding(Pen& pen, float w) {
        const float s = m_scale, half = std::min(230 * s, w / 2 - 24 * s);
        float y = m_barHeight + 14 * s - m_scroll.x;
        if (m_asking && m_search.text.empty()) {
            pen.Text(T(L"Gdzie jesteś?"), {0, y + 26 * s, w, y + 62 * s}, 25 * s, White(0.97f), true, Ui::Center);
            pen.Text(m_locating ? T(L"Pytam Windowsa o położenie...") : T(L"Wpisz swoje miasto. Do tego czasu w pasku jest Nowy Jork."), {20 * s, y + 62 * s, w - 20 * s, y + 88 * s}, 14 * s, White(0.75f), false, Ui::Center);
            PillButtonOnSky(pen, T(L"Zostaw Nowy Jork"), w / 2, y + 122 * s, kFound + 90, [this] { Choose(weather::Usual(), true); });
            PillButtonOnSky(pen, T(L"Włącz położenie w Windowsie"), w / 2, y + 162 * s, kLocation, [this] { Here(); });
            m_full = 0;
            return;
        }
        if (m_noHere && m_search.text.empty()) {
            pen.Text(T(L"Windows nie wie, gdzie jest ten komputer. Wpisz swoje miasto."), {20 * s, y + 30 * s, w - 20 * s, y + 60 * s}, 15 * s, White(0.80f), false, Ui::Center);
        }
        for (int i = 0; i < (int)m_found.size(); i++) {
            const weather::Found& one = m_found[i];
            const D2D_RECT_F r{w / 2 - half, y, w / 2 + half, y + 52 * s};
            pen.Fill(r, 14 * s, IsHot(kFound + i) ? Color{1, 1, 1, 0.20f} : Color{0.04f, 0.08f, 0.16f, 0.20f});
            pen.Text(one.place.name, {r.left + 16 * s, y + 6 * s, r.right - 12 * s, y + 28 * s}, 15 * s, White(0.97f), true);
            pen.Text(one.where, {r.left + 16 * s, y + 27 * s, r.right - 12 * s, y + 46 * s}, 12.5f * s, White(0.68f));
            Area(r, kFound + i, [this, place = one.place] { Choose(place, true); });
            y += 60 * s;
        }
        if (m_found.empty() && m_search.text.size() > 1 && !m_typedAt && m_searched == m_wanted) {
            pen.Text(T(L"Nic nie znaleziono"), {0, y + 30 * s, w, y + 60 * s}, 15 * s, White(0.70f), false, Ui::Center);
        }
        m_full = y + m_scroll.x + 20 * s;
    }
    void PillButtonOnSky(Pen& pen, const std::wstring& text, float x, float y, int id, std::function<void()> action) {
        const float s = m_scale, half = Ui::Width(text, 13.5f * s, true) / 2 + 18 * s;
        const D2D_RECT_F r{x - half, y - 16 * s, x + half, y + 16 * s};
        pen.Fill(r, 16 * s, White(IsHot(id) ? 0.30f : 0.20f));
        pen.Text(text, r, 13.5f * s, White(0.96f), true, Ui::Center);
        Area(r, id, std::move(action));
    }
    void FieldChanged(TextField&) override { m_typedAt = Seconds(); }
    bool FieldKey(TextField&, WPARAM key) override {
        if (key == VK_RETURN && !m_found.empty()) {
            Choose(m_found[0].place, true);
            return true;
        }
        if (key == VK_ESCAPE && m_finding) {
            m_finding = false;
            Focus(nullptr);
            return true;
        }
        return false;
    }
    void PressedKey(WPARAM key) override {
        if (KeyDown(VK_CONTROL) && key == 'F') {
            m_finding = true;
            Focus(&m_search);
            Invalidate();
        } else if (key == VK_F5) {
            Load();
        } else if ((key == VK_LEFT || key == VK_RIGHT) && m_places.size() > 1) {
            const auto at = std::find(m_places.begin(), m_places.end(), m_shown);
            const size_t i = at == m_places.end() ? 0 : at - m_places.begin(), n = m_places.size();
            Choose(m_places[(i + (key == VK_LEFT ? n - 1 : 1)) % n], false);
        }
    }

    static MenuEntry Entry(std::wstring text, std::function<void()> action, bool checked = false) {
        MenuEntry e;
        e.text = std::move(text), e.action = std::move(action), e.checked = checked;
        return e;
    }
    void PlacesMenu(float x, float y) {
        MenuEntries entries;
        for (auto& place : m_places) {
            entries.push_back(Entry(place.name + (place.automatic ? std::wstring(L"  (") + T(L"moje położenie") + L")" : L""), [this, place] { Choose(place, true); }, place == m_shown));
        }
        if (!m_places.empty()) {
            entries.push_back(MenuEntry::Line());
        }
        const auto at = std::find(m_places.begin(), m_places.end(), m_shown);
        entries.push_back(Entry(T(L"Moje położenie"), [this] { Here(); }));
        entries.push_back(Entry(T(L"Dodaj miasto..."), [this] { Find(); }));
        if (at != m_places.end() && m_places.size() > 1) {
            entries.push_back(Entry(Format(T(L"Usuń: %s"), m_shown.name.c_str()), [this] {
                std::erase(m_places, m_shown);
                Save();
                Choose(m_places[0], false);  // The next one takes its place.
            }));
        }
        OpenMenu(std::move(entries), x, y, Ui::Right);
    }

    std::shared_ptr<Shared> m_shared = std::make_shared<Shared>();
    std::vector<weather::Place> m_places;
    std::vector<weather::Report> m_reports;
    std::vector<weather::Found> m_found;
    std::optional<weather::Place> m_here;
    bool m_wantHere = false, m_waitHere = false, m_noHere = false;
    double m_hereAt = 0;
    weather::Place m_shown = weather::Usual();
    TextField m_search;
    double m_askedAt = 0, m_typedAt = 0;
    long long m_minute = 0;
    unsigned m_searched = 0, m_wanted = 0;
    bool m_asking = false, m_finding = false, m_locating = false, m_failed = false;
};
