// What's behind the clock: this month, and the notifications of all apps.
#pragma once
#include "icon_art.h"
#include "notifications.h"
#include "panel.h"
#include "../core/events.h"
#include "taskbar.h"

class NotificationCenter : public Panel {
   public:
    ~NotificationCenter() override { m_watcher.Stop(); }

    void Start() {
        m_hidden.Load();
        if (g_testDraw || g_film) {
            Pretend();
        } else {
            m_watcher.Start();
        }
        m_taken = notifications::Now();  // What's older is no news.
    }
    void Stop() { m_watcher.Stop(); }
    bool CanRead() const { return m_watcher.Serial() != 0; }
    // Those that came since the last call, for the island.
    std::vector<notifications::Note> TakeNew() {
        std::vector<notifications::Note> all;
        if (m_watcher.Serial() == m_takenSerial) {
            return all;
        }
        m_takenSerial = m_watcher.Serial();
        const long long before = m_taken;
        for (auto& note : m_watcher.Get()) {
            m_taken = std::max(m_taken, note.time);
            if (note.time > before && !m_hidden.Has(note)) {
                all.push_back(std::move(note));
            }
        }
        return all;
    }
    // It was seen somewhere else.
    void Put(long long order) {
        m_hidden.Add({order});
        m_newSerial = ~0u;
    }
    const events::Calendar* events = nullptr;
    // Whether something came that wasn't seen yet.
    bool HasNew() {
        if (m_watcher.Serial() != m_newSerial) {
            m_newSerial = m_watcher.Serial();
            m_new = false;
            for (auto& note : m_watcher.Get()) {
                m_new |= note.time > m_seen && !m_hidden.Has(note);
            }
        }
        return m_new;
    }

    void Open(const RECT& screen, float top, float below, float scale, HWND back) {
        if (IsOpen()) {
            Close();
            return;
        }
        m_scale = scale;
        m_open.clear();
        m_scroll = {}, m_scrollTo = 0;
        m_hot = m_down = {};
        SYSTEMTIME today;
        GetLocalTime(&today);
        m_year = today.wYear, m_month = today.wMonth;
        const float width = kWidth * scale, height = screen.bottom - below - top;
        Take();
        Show(screen.right - 12 * scale - width, top, width, height, height, scale, back);
        m_seen = notifications::Now();
        m_new = false;
        Arrange();
    }

   private:
    static constexpr float kWidth = 352, kGap = 10, kIcon = 34;

    enum What { kNothing, kCard, kPut, kButton, kMore, kLess, kPutAll, kEarlier, kLater, kToday };
    struct Spot {
        What what = kNothing;
        int group = -1, note = -1, button = -1;
        bool operator==(const Spot&) const = default;
    };
    struct Group {
        std::wstring app, name;
        std::shared_ptr<IconImage> icon;
        std::vector<notifications::Note> notes;
    };
    struct Card {
        D2D_RECT_F r{};
        Spot spot;
        int under = 0;  // How many more peek out below it.
        bool strong = false;
    };
    struct Place {
        D2D_RECT_F r{};
        Spot spot;
    };

    // ---- What there is ----

    void Pretend() {
        using notifications::Note;
        const long long now = notifications::Now(), minute = 600000000LL;
        std::vector<Note> notes;
        auto add = [&](PCWSTR app, PCWSTR title, PCWSTR body, long long ago, std::vector<notifications::Button> buttons = {}) {
            Note note;
            note.order = (long long)notes.size() + 1, note.time = now - ago * minute, note.app = note.name = app;
            note.title = title, note.body = body, note.buttons = std::move(buttons);
            notes.push_back(std::move(note));
        };
        add(L"Chat", L"Anna", L"Are you coming tonight? We start at eight, and there will be cake.", 0, {{L"Reply", L"", L""}, {L"Mark as read", L"", L""}});
        add(L"Chat", L"Tomek", L"I sent you the pictures.", 4);
        add(L"Chat", L"Anna", L"See you!", 9);
        add(L"Mail", L"Your order is on its way", L"The parcel will arrive tomorrow between 10 and 12.", 26);
        add(L"Calendar", L"Standup", L"In 15 minutes", 75);
        add(L"Photos", L"One year ago", L"Lofoten, 24 pictures", 1500);
        m_watcher.Pretend(std::move(notes));
    }

    // By app, with the one that wrote last on top.
    void Take() {
        m_serial = m_watcher.Serial();
        std::vector<Group> groups;
        for (auto& note : m_watcher.Get()) {
            if (m_hidden.Has(note)) {
                continue;
            }
            auto at = std::find_if(groups.begin(), groups.end(), [&](auto& g) { return g.app == note.app; });
            if (at == groups.end()) {
                Group group;
                group.app = note.app;
                Describe(group, note);
                groups.push_back(std::move(group));
                at = groups.end() - 1;
            }
            at->notes.push_back(std::move(note));
        }
        m_groups = std::move(groups);
    }
    void Describe(Group& group, const notifications::Note& note) {
        auto& known = m_known[group.app];
        if (!known.first && known.second.empty()) {
            ComPtr<IShellItem> item;
            if (g_testDraw || g_film) {
                known.first = LoadStudio(group.app);
            } else if (SUCCEEDED(SHCreateItemFromParsingName((L"shell:AppsFolder\\" + group.app).c_str(), nullptr, IID_PPV_ARGS(&item)))) {
                known.first = LoadIconOf(item.Get(), 96);
                known.second = NameOf(item.Get());
            }
            if (known.second.empty() || known.second == group.app) {
                known.second = !note.name.empty() && !note.name.starts_with(L"ms-resource") ? note.name : microphone::NameOfPackage(group.app);
            }
        }
        group.icon = known.first, group.name = known.second;
    }
    static std::shared_ptr<IconImage> LoadStudio(const std::wstring& name) {
        const std::string data = ReadFileText(DataFolder() + L"\\" + name + L".raw", 1 << 20);
        std::vector<uint32_t> pixels(256 * 256);
        if (data.size() < pixels.size() * 4) {
            return nullptr;
        }
        memcpy(pixels.data(), data.data(), pixels.size() * 4);
        return PrepareIcon(256, 256, std::move(pixels));
    }

    // ---- Where everything is ----

    float TextWidth() const { return (kWidth - 14 - kIcon - 12 - 16) * m_scale; }
    static float HeightOf(const std::wstring& text, float size, float width, int lines) {
        ComPtr<IDWriteTextLayout> layout;
        DWRITE_TEXT_METRICS metrics{};
        IDWriteTextFormat* font = Ui::Font(size, false, Ui::Left, true);
        if (text.empty() || !font || FAILED(Ui::DWrite()->CreateTextLayout(text.c_str(), (UINT32)text.size(), font, width, 10000, &layout)) || FAILED(layout->GetMetrics(&metrics))) {
            return 0;
        }
        return metrics.height * std::min(1.0f, lines / std::max(1.0f, (float)metrics.lineCount));
    }
    float HeightOf(const notifications::Note& note, bool open) const {
        const float s = m_scale;
        const float body = HeightOf(note.body, 12.5f * s, TextWidth(), open ? 6 : 2);
        return std::max(60 * s, 12 * s + 18 * s + body + 13 * s) + (open && !note.buttons.empty() ? 38 * s : 0);
    }

    void Arrange() {
        const float s = m_scale;
        const D2D_RECT_F in = Inside();
        m_cards.clear();
        m_areas.clear();
        m_heads.clear();
        float y = in.top;
        auto area = [&](D2D_RECT_F r, Spot spot) { m_areas.push_back({r, spot}); };

        // The month.
        const int weeks = Weeks();
        m_calendar = {in.left, y, in.right, y + (74 + weeks * 30) * s};
        m_cards.push_back({m_calendar, {}});
        area({in.right - 74 * s, y + 10 * s, in.right - 44 * s, y + 40 * s}, {kEarlier});
        area({in.right - 42 * s, y + 10 * s, in.right - 12 * s, y + 40 * s}, {kLater});
        area({in.left + 8 * s, y + 10 * s, in.right - 80 * s, y + 40 * s}, {kToday});
        y = m_calendar.bottom + 14 * s;

        const float line = 28 * s;
        m_title = {in.left + 8 * s, y, in.right, y + line};
        if (!m_groups.empty()) {
            const float wide = Ui::Width(T(L"Wyczyść"), 12.5f * s) + 26 * s;
            m_cards.push_back({{in.right - wide, y, in.right, y + line}, {kPutAll}});
            area(m_cards.back().r, {kPutAll});
        }
        y += line + kGap * s;
        for (int g = 0; g < (int)m_groups.size(); g++) {
            const Group& group = m_groups[g];
            const bool open = m_open.contains(group.app), several = group.notes.size() > 1;
            if (open && several) {
                m_heads.push_back({{in.left + 8 * s, y, in.right, y + 24 * s}, {kNothing, g}});
                const float wide = Ui::Width(T(L"Pokaż mniej"), 12 * s) + 24 * s;
                m_cards.push_back({{in.right - wide, y, in.right, y + 24 * s}, {kLess, g}});
                area(m_cards.back().r, {kLess, g});
                y += 32 * s;
            }
            for (int n = 0; n < (int)group.notes.size() && (open || n == 0); n++) {
                const bool full = open || !several;
                const float h = HeightOf(group.notes[n], full);
                Card card{{in.left, y, in.right, y + h}, {kCard, g, n}, open ? 0 : std::min(2, (int)group.notes.size() - 1)};
                m_cards.push_back(card);
                area(card.r, !full ? Spot{kMore, g, n} : card.spot);
                if (full) {
                    const auto& buttons = group.notes[n].buttons;
                    const int count = std::min(3, (int)buttons.size());
                    const float left = in.left + (14 + kIcon + 12) * s, w = (in.right - 14 * s - left - (count - 1) * 6 * s) / std::max(1, count);
                    for (int b = 0; b < count; b++) {
                        const float x = left + b * (w + 6 * s);
                        area({x, y + h - 38 * s, x + w, y + h - 11 * s}, {kButton, g, n, b});
                    }
                }
                area({in.left + 1 * s, y - 1 * s, in.left + 23 * s, y + 21 * s}, {kPut, g, n});
                y += h + card.under * 7 * s + kGap * s;
            }
        }
        m_full = y - in.top;
        m_scrollTo = std::clamp(m_scrollTo, 0.0f, std::max(0.0f, m_full - Room()));
        Repaint();
    }
    float Room() const { return Inside().bottom - Inside().top; }
    D2D_RECT_F Moved(D2D_RECT_F r) const {
        r.top -= m_scroll.x, r.bottom -= m_scroll.x;
        return r;
    }
    // 1 in the middle, and less where cards leave the screen.
    float Edge(const D2D_RECT_F& r) const {
        const D2D_RECT_F in = Inside();
        const float away = std::max(in.top - 8 * m_scale - r.top, 0.0f);
        return std::clamp(1 - away / (46 * m_scale), 0.0f, 1.0f) * std::clamp((in.bottom - r.top) / (30 * m_scale), 0.0f, 1.0f);
    }

    int FirstDay() const {  // 0 = the first day of the week here.
        SYSTEMTIME st{};
        st.wYear = (WORD)m_year, st.wMonth = (WORD)m_month, st.wDay = 1;
        FILETIME ft;
        SystemTimeToFileTime(&st, &ft);
        FileTimeToSystemTime(&ft, &st);
        return (st.wDayOfWeek + 7 - (WeekStart() + 1) % 7) % 7;
    }
    static int WeekStart() {  // 0 = Monday.
        DWORD day = 0;
        GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IFIRSTDAYOFWEEK | LOCALE_RETURN_NUMBER, (PWSTR)&day, sizeof(day) / sizeof(WCHAR));
        return (int)std::min<DWORD>(day, 6);
    }
    int Days() const {
        static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        return days[m_month - 1] + (m_month == 2 && ((m_year % 4 == 0 && m_year % 100 != 0) || m_year % 400 == 0));
    }
    int Weeks() const { return (FirstDay() + Days() + 6) / 7; }

    // ---- How it looks ----

    void Glasses(GlassPainter& painter, const Backdrops& back, const D2D_RECT_F&, bool dark, float, float opacity) override {
        const float s = m_scale, away = (1 - Shown()) * 60 * s;
        for (auto& card : m_cards) {
            D2D_RECT_F r = Moved(card.r);
            const float edge = Edge(r);
            if (edge <= 0 || r.top > Inside().bottom + 20 * s || r.bottom < 0) {
                continue;
            }
            // From the side of the screen, the lower ones later.
            const float x = away * (1 + (r.top - Inside().top) / (500 * s));
            r.left += x, r.right += x;
            const float h = r.bottom - r.top;
            GlassStyle glass = Popup::FrostedGlass(s, dark, 0.8f);
            glass.radius = std::min(h / 2, 21 * s), glass.corner = h < 40 * s ? 2 : 2.5f;
            glass.bevel = std::min(h * 0.32f, 12 * s), glass.depth = std::min(h * 0.4f, 19 * s) * g_settings.refraction / 100;
            glass.shadow = 0.20f;
            const bool pill = h < 40 * s;
            for (int i = card.under; i > 0; i--) {
                GlassStyle lower = glass;
                lower.tint[3] *= 0.8f, lower.shadow = 0.12f;
                painter.Glass({r.left + i * 11 * s, r.bottom - 30 * s, r.right - i * 11 * s, r.bottom + i * 7 * s}, lower, back.soft, 10 * s, opacity * edge * (1 - 0.25f * i));
            }
            if (m_hot.group == card.spot.group && m_hot.note == card.spot.note && (pill ? m_hot.what == card.spot.what : m_hot.what == kCard || m_hot.what == kMore) && m_hot.what) {
                for (int k = 0; k < 3; k++) {
                    glass.tint[k] = glass.tint[k] * 0.82f + 0.18f;
                }
            }
            painter.Glass(r, glass, back.soft, 14 * s, opacity * edge);
        }
        m_shift = away;
    }

    void Paint(Pen& pen, Color ink, bool dark) override {
        const float s = m_scale;
        auto faint = [&](float a) { return Color{ink.r, ink.g, ink.b, ink.a * a}; };
        m_icons.clear();
        PaintMonth(pen, ink);
        const D2D_RECT_F title = Moved(m_title);
        const float shown = Edge(title);
        pen.Text(m_groups.empty() ? T(L"Brak powiadomień") : T(L"Powiadomienia"), title, 15 * s, faint((m_groups.empty() ? 0.6f : 0.95f) * shown), true);
        for (auto& card : m_cards) {
            const D2D_RECT_F r = Moved(card.r);
            const float a = Edge(r);
            if (a <= 0 || card.spot.what == kNothing || r.top > Inside().bottom) {
                continue;
            }
            if (card.spot.what != kCard) {
                pen.Text(card.spot.what == kPutAll ? T(L"Wyczyść") : T(L"Pokaż mniej"), {r.left, r.top, r.right, r.bottom - s}, (card.spot.what == kPutAll ? 12.5f : 12) * s, faint(0.95f * a), false, Ui::Center);
                continue;
            }
            const Group& group = m_groups[card.spot.group];
            const auto& note = group.notes[card.spot.note];
            const bool full = m_open.contains(group.app) || group.notes.size() < 2;
            const float left = r.left + (14 + kIcon + 12) * s, right = r.right - 14 * s;
            const std::wstring when = (full ? L"" : Format(L"%d  ·  ", (int)group.notes.size())) + notifications::When(note.time, m_now);
            const float w = Ui::Width(when, 11.5f * s) + 8 * s;
            const D2D_RECT_F icon{r.left + 14 * s, r.top + 13 * s, r.left + (14 + kIcon) * s, r.top + (13 + kIcon) * s};
            if (group.icon) {
                m_icons.push_back({icon, group.icon, a});
            } else {
                pen.Fill(icon, 10 * s, faint(0.16f * a));
            }
            pen.Text(when, {right - w, r.top + 11 * s, right, r.top + 29 * s}, 11.5f * s, faint(0.6f * a), false, Ui::Right);
            pen.Text(note.title, {left, r.top + 10 * s, right - w - 4 * s, r.top + 30 * s}, 13.5f * s, faint(a), true);
            const float bottom = r.bottom - (full && !note.buttons.empty() ? 42 * s : 9 * s);
            pen.Text(note.body, {left, r.top + 30 * s, right, bottom}, 12.5f * s, faint(0.82f * a), false, Ui::Left, true);
        }
        for (auto& head : m_heads) {
            const D2D_RECT_F r = Moved(head.r);
            pen.Text(m_groups[head.spot.group].name, r, 13 * s, faint(0.9f * Edge(r)), true);
        }
        for (auto& area : m_areas) {
            const D2D_RECT_F r = Moved(area.r);
            const float a = Edge(r), x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
            const bool hot = m_hot == area.spot;
            if (area.spot.what == kButton) {
                pen.Fill(r, 9 * s, faint((hot ? 0.24f : 0.13f) * a));
                pen.Text(m_groups[area.spot.group].notes[area.spot.note].buttons[area.spot.button].text, {r.left + 6 * s, r.top, r.right - 6 * s, r.bottom - s}, 12 * s, faint(0.95f * a), false, Ui::Center);
            } else if (area.spot.what == kPut && m_hot.group == area.spot.group && m_hot.note == area.spot.note && a > 0) {
                pen.Dot(x, y, 10 * s, dark ? Color{0.32f, 0.33f, 0.37f, a} : Color{1, 1, 1, a});
                const float d = 3.4f * s;
                pen.Line(x - d, y - d, x + d, y + d, faint((hot ? 1 : 0.75f) * a), 1.5f * s);
                pen.Line(x - d, y + d, x + d, y - d, faint((hot ? 1 : 0.75f) * a), 1.5f * s);
            } else if (area.spot.what == kEarlier || area.spot.what == kLater) {
                if (hot) {
                    pen.Dot(x, y, 14 * s, faint(0.14f * a));
                }
                glyphs::Chevron(pen, x, y, 15 * s, faint(0.85f * a), area.spot.what == kEarlier);
            }
        }
    }

    void PaintMonth(Pen& pen, Color ink) {
        const float s = m_scale;
        const D2D_RECT_F r = Moved(m_calendar);
        const float a = Edge(r);
        if (a <= 0) {
            return;
        }
        auto faint = [&](float f) { return Color{ink.r, ink.g, ink.b, ink.a * f * a}; };
        SYSTEMTIME today, first{};
        GetLocalTime(&today);
        first.wYear = (WORD)m_year, first.wMonth = (WORD)m_month, first.wDay = 1;
        WCHAR name[64] = L"";
        GetDateFormatEx(IsPolish() ? L"pl-PL" : L"en-US", 0, &first, L"MMMM yyyy", name, ARRAYSIZE(name), nullptr);
        name[0] = (wchar_t)towupper(name[0]);
        pen.Text(name, {r.left + 18 * s, r.top + 10 * s, r.right - 80 * s, r.top + 40 * s}, 15 * s, faint(1), true);
        const float left = r.left + 14 * s, w = (r.right - r.left - 28 * s) / 7, top = r.top + 44 * s;
        for (int i = 0; i < 7; i++) {
            const int day = (WeekStart() + i) % 7;
            WCHAR text[16] = L"";
            GetLocaleInfoEx(IsPolish() ? L"pl-PL" : L"en-US", LOCALE_SSHORTESTDAYNAME1 + day, text, ARRAYSIZE(text));
            pen.Text(text, {left + i * w, top, left + (i + 1) * w, top + 20 * s}, 11 * s, faint(0.5f), false, Ui::Center);
        }
        for (int d = 1; d <= Days(); d++) {
            const int at = FirstDay() + d - 1;
            const float x = left + (at % 7 + 0.5f) * w, y = top + (35 + at / 7 * 30) * s;
            const bool now = today.wDay == d && today.wMonth == m_month && today.wYear == m_year, weekend = (WeekStart() + at) % 7 > 4;
            const long long wall = events::WallOf(m_year, m_month, d);
            if (events && !now && !events->Between(wall, wall + schedule::kDay).empty()) {
                pen.Dot(x, y + 13 * s, 1.7f * s, {0.93f, 0.30f, 0.30f, a});
            }
            if (now) {
                pen.Dot(x, y, 13.5f * s, {0.93f, 0.30f, 0.30f, a});
            }
            pen.Text(std::to_wstring(d), {x - w / 2, y - 12 * s, x + w / 2, y + 11 * s}, 13 * s, now ? Color{1, 1, 1, a} : faint(weekend ? 0.55f : 0.92f), now, Ui::Center);
        }
    }

    void Prepare(Compositor& c) override {
        if (!m_art || m_artDevice != c.Device()) {
            m_artDevice = c.Device();
            m_art = std::make_unique<IconArt>(c.Device(), c.painter);
        }
        for (auto& icon : m_icons) {
            icon.texture = m_art->Get(c.Context(), icon.image, icon_styles::kColor);
        }
    }
    void Behind(const Backdrops& back) override { m_back = back.soft; }
    // The writing comes along with the cards.
    float Aside() const override { return m_shift; }
    void Pictures(GlassPainter&, float, float opacity) override {
        IconLook look;
        look.dark = IsDark();
        for (auto& icon : m_icons) {
            if (icon.texture) {
                D2D_RECT_F r = icon.r;
                r.left += m_shift, r.right += m_shift;
                m_art->Draw(r, look, m_back, *icon.texture, *icon.image, 0, opacity * icon.opacity);
            }
        }
    }
    void PicturesLost() override {
        m_icons.clear();
        m_art = nullptr;
    }
    void Hidden() override {
        PicturesLost();
        m_groups.clear();
        m_known.clear();
    }

    // ---- Time and the mouse ----

    void Tick() override {
        const double now = Seconds();
        const float dt = std::clamp((float)(now - m_tickAt), 0.0005f, 0.05f);
        m_tickAt = now;
        if (IsOpen() && now > m_minuteAt) {
            m_minuteAt = now + 10;
            m_now = notifications::Now();
            Repaint();
        }
        if (IsOpen() && m_watcher.Serial() != m_serial) {
            Take();
            m_hot = m_down = {};  // What was pressed can have another place now.
            m_seen = notifications::Now();
            Arrange();
        }
        if (!m_scroll.IsAt(m_scrollTo, 0.3f)) {
            m_scroll.Step(m_scrollTo, 520, 46, dt);
            Repaint();
        } else if (m_scroll.x != m_scrollTo) {
            m_scroll = {m_scrollTo, 0};
            Repaint();
        }
    }
    Spot At(float x, float y) const {
        for (size_t i = m_areas.size(); i-- > 0;) {
            const D2D_RECT_F r = Moved(m_areas[i].r);
            if (In(r, x, y) && Edge(r) > 0.3f) {
                return m_areas[i].spot;
            }
        }
        return {};
    }
    bool OnGlass(float x, float y) const override {
        for (auto& card : m_cards) {
            if (In(Moved(card.r), x, y)) {
                return true;
            }
        }
        return At(x, y).what != kNothing;
    }
    void Down(float x, float y) override { m_down = At(x, y); }
    void Move(float x, float y, bool pressed) override {
        const Spot hot = pressed ? m_hot : At(x, y);
        if (!(hot == m_hot)) {
            m_hot = hot;
            Repaint();
        }
    }
    void Up(float x, float y) override {
        const Spot spot = std::exchange(m_down, {});
        if (!(spot == At(x, y))) {
            return;
        }
        if (spot.what == kPutAll) {
            m_hidden.All(notifications::Now());
            Take();
        } else if (spot.what == kEarlier || spot.what == kLater) {
            m_month += spot.what == kLater ? 1 : -1;
            m_year += m_month > 12 ? 1 : m_month < 1 ? -1 : 0;
            m_month = (m_month + 11) % 12 + 1;
        } else if (spot.what == kToday) {
            SYSTEMTIME today;
            GetLocalTime(&today);
            if (m_year == today.wYear && m_month == today.wMonth && !g_testDraw) {
                Close(false);
                taskbar::Start(L"--calendar");  // It's there already: all of the calendar.
                return;
            }
            m_year = today.wYear, m_month = today.wMonth;
        } else if (spot.group >= 0 && spot.group < (int)m_groups.size()) {
            const Group& group = m_groups[spot.group];
            if (spot.what == kMore) {
                m_open.insert(group.app);
            } else if (spot.what == kLess) {
                m_open.erase(group.app);
            } else if (spot.what == kPut) {
                // A closed pile goes away as a whole.
                std::vector<long long> orders;
                const bool all = !m_open.contains(group.app);
                for (int n = 0; n < (int)group.notes.size(); n++) {
                    if (all || n == spot.note) {
                        orders.push_back(group.notes[n].order);
                    }
                }
                m_hidden.Add(orders);
                Take();
            } else if (spot.what == kCard || spot.what == kButton) {
                const auto note = group.notes[spot.note];
                m_hidden.Add({note.order});
                Close(false);
                if (!g_testDraw && !g_film) {
                    if (spot.what == kButton) {
                        notifications::Open(note.app, note.buttons[spot.button].type, note.buttons[spot.button].arguments);
                    } else {
                        notifications::Open(note.app, note.type, note.launch);
                    }
                }
                return;
            }
        }
        m_hot = {};
        Arrange();
    }
    void Wheel(float, float, float steps) override {
        m_scrollTo = std::clamp(m_scrollTo - steps * 100 * m_scale, 0.0f, std::max(0.0f, m_full - Room()));
    }

    struct Icon {
        D2D_RECT_F r;
        std::shared_ptr<IconImage> image;
        float opacity;
        IconArt::Texture* texture = nullptr;
    };
    notifications::Watcher m_watcher;
    long long m_taken = 0;
    unsigned m_takenSerial = 0;
    notifications::Hidden m_hidden;
    std::vector<Group> m_groups;
    std::map<std::wstring, std::pair<std::shared_ptr<IconImage>, std::wstring>> m_known;
    std::set<std::wstring> m_open;
    std::vector<Card> m_cards, m_heads;
    std::vector<Place> m_areas;
    std::vector<Icon> m_icons;
    std::unique_ptr<IconArt> m_art;
    ID3D11Device* m_artDevice = nullptr;
    Backdrop m_back;
    D2D_RECT_F m_calendar{}, m_title{};
    Spot m_hot, m_down;
    Spring m_scroll;
    unsigned m_serial = 0, m_newSerial = 0;
    long long m_seen = notifications::Now(), m_now = notifications::Now();
    bool m_new = false;
    int m_year = 2000, m_month = 1;
    float m_scrollTo = 0, m_full = 0, m_shift = 0;
    double m_tickAt = 0, m_minuteAt = 0;
};
