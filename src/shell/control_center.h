// The control center: radios, light, sound, music and tools, each on a piece of
// glass of its own.
#pragma once
#include "../core/focus.h"
#include "../core/night_light.h"
#include "../widgets/cover_art.h"
#include "controls.h"
#include "panel.h"
#include "quick_panel.h"
#include "windows.h"

class ControlCenter : public Panel {
   public:
    StatusWatcher* status = nullptr;
    std::function<void()> openSettings, openOverview;
    std::function<void()> openBluetooth;
    std::function<void(quick::Page)> openQuick;  // Takes the place of this one.

    // Its right edge is at `x`.
    void Open(float x, float y, const RECT& screen, float scale, HMONITOR monitor, HWND back) {
        if (IsOpen()) {
            Close();
            return;
        }
        if (g_testDraw || g_film) {
            m_controls.Pretend();
            m_music.Pretend(nullptr);
        } else {
            m_controls.Start(monitor);
            m_music.Start();
        }
        m_state = m_controls.Get();
        m_sound = Sound();
        m_song = m_music.Get();
        m_serial = m_music.Serial();
        m_scale = scale;
        m_hot = m_down = 0;
        m_editing = false;
        m_moving = kNone;
        LookAtNight(true);
        m_order = ReadOrder(ReadFileText(OrderFile()));
        m_after = nullptr;
        // All of it fits, also on a low screen.
        scale *= Fitting(Arrange(), screen.bottom - y - 8 * scale);
        m_scale = scale;
        const float width = kWidth * scale, right = std::min(x, screen.right - 12 * scale);
        Show(std::max(right - width, screen.left + 12 * scale), y, width, Arrange(), 860 * scale, scale, back);
        Arrange();
        Settle(true);
    }

   private:
    // Squares with gaps between them, that everything else is made of.
    static constexpr float kCell = 64, kGap = 12, kWidth = 4 * kCell + 3 * kGap;
    enum Part {
        kNone, kListens, kNetwork, kRadio, kSong, kDark, kNight, kOverview, kScreens, kShot, kRecord, kFocus, kLight, kVolume, kSettings, kEnergy, kEdit, kReset,
        kGlasses,  // Those before have a glass, those after are on one.
        kMute = kGlasses, kDevices, kPrevious, kPlay, kNext, kTrack, kParts
    };

    // Those that can be put in another order, and how many squares they take.
    static bool IsTile(int part) { return part == kSong || (part >= kNetwork && part <= kVolume); }
    SIZE SizeOf(int part) const {
        return part == kSong ? (g_settings.bigPlayer ? SIZE{4, 3} : SIZE{2, 2}) : part == kLight || part == kVolume ? SIZE{4, 1} : part == kNetwork || part == kRadio || part == kFocus ? SIZE{2, 1} : SIZE{1, 1};
    }
    bool IsThere(int part) const { return part == kLight ? m_state.brightness >= 0 : part == kVolume ? m_sound.volume >= 0 : true; }

   public:
    static std::vector<int> DefaultOrder() { return {kNetwork, kSong, kRadio, kDark, kNight, kOverview, kScreens, kShot, kRecord, kFocus, kLight, kVolume}; }
    // From a file. What isn't in it, or isn't known, doesn't matter.
    static std::vector<int> ReadOrder(const std::string& text) {
        std::vector<int> order;
        for (size_t at = 0; at < text.size();) {
            const size_t end = std::min(text.find(' ', at), text.size());
            const int part = atoi(text.substr(at, end - at).c_str());
            if (IsTile(part) && std::find(order.begin(), order.end(), part) == order.end()) {
                order.push_back(part);
            }
            at = end + 1;
        }
        for (int part : DefaultOrder()) {
            if (std::find(order.begin(), order.end(), part) == order.end()) {
                order.push_back(part);
            }
        }
        return order;
    }
    // Where each of them goes: the first place from the top where it fits.
    static std::vector<POINT> Pack(const std::vector<SIZE>& sizes, int& rows) {
        std::vector<unsigned> taken;  // A bit for each square of a row.
        std::vector<POINT> all;
        rows = 0;
        for (const SIZE& size : sizes) {
            const unsigned bits = (1u << size.cx) - 1;
            for (int y = 0;; y++) {
                taken.resize(std::max<size_t>(taken.size(), y + size.cy));
                int found = -1;
                for (int x = 0; x + size.cx <= 4 && found < 0; x++) {
                    bool free = true;
                    for (int i = 0; i < size.cy; i++) {
                        free &= !(taken[y + i] & bits << x);
                    }
                    found = free ? x : -1;
                }
                if (found >= 0) {
                    for (int i = 0; i < size.cy; i++) {
                        taken[y + i] |= bits << found;
                    }
                    all.push_back({found, y});
                    rows = std::max(rows, y + (int)size.cy);
                    break;
                }
            }
        }
        return all;
    }

   private:
    static std::wstring OrderFile() { return DataFolder() + L"\\controls.txt"; }

    // Returns the height, which depends on what this PC has.
    float Arrange() {
        const float s = m_scale, cell = kCell * s, gap = kGap * s, step = cell + gap;
        const D2D_RECT_F in = Inside();
        std::fill(std::begin(m_goals), std::end(m_goals), D2D_RECT_F{});
        float y = in.top;
        if (!m_sound.microphone.empty()) {
            const float wide = std::min(Ui::Width(m_sound.microphone, 12.5f * s, true) * 1.03f + 46 * s, in.right - in.left), x = (in.left + in.right - wide) / 2;
            m_goals[kListens] = {x, y, x + wide, y + 28 * s};
            y += 28 * s + gap;
        }
        std::vector<SIZE> sizes;
        std::vector<int> parts;
        for (int part : m_order) {
            if (IsThere(part)) {
                parts.push_back(part);
                sizes.push_back(SizeOf(part));
            }
        }
        int rows = 0;
        const std::vector<POINT> at = Pack(sizes, rows);
        for (size_t i = 0; i < parts.size(); i++) {
            const float x = in.left + at[i].x * step, top = y + at[i].y * step;
            m_goals[parts[i]] = {x, top, x + sizes[i].cx * step - gap, top + sizes[i].cy * step - gap};
        }
        y += rows * step;
        // The small ones below, in the middle.
        const float line = 28 * s;
        const std::wstring energy = m_editing ? L"" : Energy();
        const std::pair<Part, float> small[] = {{kEnergy, energy.empty() ? 0 : Ui::Width(energy, 12.5f * s) + 56 * s}, {kSettings, m_editing ? 0 : Ui::Width(T(L"Ustawienia"), 12.5f * s) + 28 * s},
                                                {kReset, m_editing ? Ui::Width(T(L"Przywróć układ"), 12.5f * s) + 28 * s : 0}, {kEdit, Ui::Width(m_editing ? T(L"Gotowe") : T(L"Ułóż"), 12.5f * s) + 28 * s}};
        float wide = -gap;
        for (auto& [part, width] : small) {
            wide += width ? width + gap : 0;
        }
        float x = (in.left + in.right - wide) / 2;
        for (auto& [part, width] : small) {
            if (width) {
                m_goals[part] = {x, y, x + width, y + line};
                x += width + gap;
            }
        }
        return y + line - in.top;
    }
    // What's on a tile goes where the tile is now.
    void Inner() {
        const float s = m_scale;
        std::fill(m_parts + kGlasses, m_parts + kParts, D2D_RECT_F{});
        const D2D_RECT_F& song = m_parts[kSong];
        const bool big = song.right - song.left > 3 * kCell * s;
        for (int i = 0; i < 3; i++) {
            const float x = (song.left + song.right) / 2 + (i - 1) * (big ? 58 : 41) * s, r = (big ? 21 : 17) * s, y = song.bottom - (big ? 32 : 27) * s;
            m_parts[kPrevious + i] = {x - r, y - r, x + r, y + r};
        }
        if (big) {
            m_parts[kTrack] = {song.left + 20 * s, song.bottom - 88 * s, song.right - 20 * s, song.bottom - 70 * s};
        }
        if (const D2D_RECT_F& r = m_parts[kVolume]; r.right > r.left) {
            m_parts[kMute] = {r.left + 4 * s, r.top + 26 * s, r.left + 38 * s, r.bottom};
            m_parts[kDevices] = {r.right - 44 * s, r.top + 25 * s, r.right - 10 * s, r.bottom - 5 * s};
        }
    }
    // Moves them to their places. At once, or a bit more with every picture.
    void Settle(bool atOnce) {
        const double now = Seconds();
        const float k = atOnce ? 1 : 1 - std::exp(-(float)std::min(now - m_settledAt, 0.05) * 17);
        m_settledAt = now;
        bool moved = false;
        for (int i = 0; i < kGlasses; i++) {
            D2D_RECT_F& r = m_parts[i];
            D2D_RECT_F to = m_goals[i];
            if (i == m_moving) {
                const float w = to.right - to.left, h = to.bottom - to.top;
                to = {m_dragX - w / 2, m_dragY - h / 2, m_dragX + w / 2, m_dragY + h / 2};
            }
            // Small ones, and what's new, don't fly in from somewhere.
            const bool jump = atOnce || !IsTile(i) || r.right <= r.left || to.right <= to.left;
            float *a = &r.left, *b = &to.left;
            for (int j = 0; j < 4; j++) {
                const float next = jump || std::fabs(b[j] - a[j]) < 0.3f ? b[j] : a[j] + (b[j] - a[j]) * (i == m_moving ? std::min(1.0f, k * 2.4f) : k);
                moved |= next != a[j];
                a[j] = next;
            }
        }
        if (moved || atOnce) {
            Inner();
            Repaint();
        }
    }
    void Rearrange() {
        Grow(Arrange());
        Repaint();
    }
    std::wstring Energy() const {
        return m_sound.battery < 0 ? L"" : Format(L"%d%%", m_sound.battery) + (m_sound.charging ? T(L", ładuje się") : L"");
    }

    // Do not disturb is asked for here too, as the other thread only looks now and then.
    Status Sound() {
        Status s = status->Get();
        if (!g_testDraw && !g_film) {
            if (Seconds() >= m_focusAt) {
                m_focusAt = Seconds() + 0.25;
                m_focus = focus::Now();
                m_until = m_focus == 1 ? focus::Until() : 0;
            }
            s.focus = m_focus;
        }
        return s;
    }
    void Tick() override {
        const ControlsState state = m_controls.Get();
        const Status sound = Sound();
        const unsigned serial = m_music.Serial();
        LookAtNight();
        if (state != m_state || sound != m_sound || serial != m_serial) {
            m_state = state;
            m_sound = sound;
            m_serial = serial;
            m_song = m_music.Get();
            Rearrange();
        }
        if (IsOpen()) {
            Settle(false);
        }
        // The line of the song goes on.
        if (g_settings.bigPlayer && m_song.playing && Seconds() > m_trackAt) {
            m_trackAt = Seconds() + 0.5;
            Repaint();
        }
    }
    void KeepOrder() const {
        std::string text;
        for (int tile : m_order) {
            text += std::to_string(tile) + " ";
        }
        WriteFileText(OrderFile(), text, false);
    }
    void Closed() override {
        if (std::exchange(m_editing, false)) {
            KeepOrder();  // Also with a click next to it.
        }
        m_controls.Stop();
        m_music.Stop();
    }
    void Hidden() override {
        m_song = {};
        // Only now, or the control center would be in the picture.
        if (auto after = std::move(m_after)) {
            m_after = nullptr;
            after();
        }
    }

    bool OnGlass(float x, float y) const override {
        const int part = At(x, y);
        return part != kNone;
    }

    // Lit up, like a switch that's on.
    bool IsOn(int part) const { return (part == kDark && DarkTheme()) || (part == kNight && m_night); }
    void LookAtNight(bool now = false) {
        if (!g_testDraw && !g_film && (now || Seconds() >= m_nightAt)) {
            m_nightAt = Seconds() + 1;
            if (const bool on = night_light::Get().on; on != m_night) {
                m_night = on;
                Repaint();
            }
        }
    }
    // The round sign of a long one is a switch, and the rest of it opens more.
    bool OnSign(int part, float x) const { return x < m_parts[part].left + 54 * m_scale; }

    void Glasses(GlassPainter& painter, const Backdrops& back, const D2D_RECT_F&, bool dark, float slide, float opacity) override {
        const float s = m_scale, clear = g_settings.clearness / 100;
        for (int i = kNone + 1; i < kGlasses; i++) {
            D2D_RECT_F r = m_parts[i];
            if (r.right <= r.left) {
                continue;
            }
            // The lower ones come from further away.
            const float later = slide * (1 + (r.top - Inside().top) / (300 * s));
            r.top += later, r.bottom += later;
            const float h = r.bottom - r.top, round = i == kSong ? 30 * s : i == kLight || i == kVolume ? 26 * s : h / 2;
            GlassStyle glass = Popup::FrostedGlass(s, dark, 1);
            glass.radius = round;
            glass.corner = i == kSong || i == kLight || i == kVolume ? 2.5f : 2;
            glass.bevel = std::min(h * 0.32f, 17 * s);
            glass.depth = std::min(h * 0.45f, 27 * s) * g_settings.refraction / 100;
            glass.blur = (7 - 5.2f * clear) * s;
            glass.shadow = 0.24f;
            glass.highlight = 1 + 0.25f * clear;
            if (i == m_moving) {
                glass.shadow = 0.5f;
            }
            if (IsOn(i)) {
                painter.Glass(r, glass, back.sharp, 14 * s, opacity);
                painter.Solid(r, round, 1, 1, 1, opacity);
                continue;
            }
            if (m_hot == i && i != kSong && i != kLight && i != kVolume) {
                for (int k = 0; k < 3; k++) {
                    glass.tint[k] = glass.tint[k] * 0.6f + 0.4f;
                }
            }
            painter.Glass(r, glass, i == kListens || i == kSettings || i == kEnergy || i == kEdit || i == kReset ? back.soft : back.sharp, 14 * s, opacity);
        }
    }

    void Paint(Pen& pen, Color ink, bool dark) override {
        const float s = m_scale;
        const Color rose = theme::OnWhite(), black{0.08f, 0.09f, 0.11f};
        auto faint = [&](float a) { return Color{ink.r, ink.g, ink.b, ink.a * a}; };
        auto there = [&](Part part) { return m_parts[part].right > m_parts[part].left; };

        // A long one: a round sign, a name and what it's doing.
        auto pill = [&](Part part, const std::wstring& name, const std::wstring& state, bool on, auto&& icon) {
            const D2D_RECT_F& r = m_parts[part];
            const float y = (r.top + r.bottom) / 2, x = r.left + 32 * s, left = r.left + 57 * s, right = r.right - 12 * s;
            pen.Dot(x, y, 18 * s, !on ? faint(0.16f) : dark ? Color{1, 1, 1} : rose);
            icon(x, y, !on ? faint(0.95f) : dark ? rose : Color{1, 1, 1});
            const float size = 13 * s * std::clamp((right - left) / std::max(1.0f, Ui::Width(name, 13 * s, true) * 1.02f), 0.8f, 1.0f);
            if (state.empty()) {
                pen.Text(name, {left, y - 10 * s, right, y + 10 * s}, size, ink, true);
            } else {
                pen.Text(name, {left, y - 17 * s, right, y + 1 * s}, size, ink, true);
                pen.Text(state, {left, y, right, y + 16 * s}, 11.5f * s, faint(0.78f));
            }
        };
        const std::wstring on = T(L"Włączone"), off = T(L"Wyłączone");
        if (m_state.wifi >= 0) {
            pill(kNetwork, L"Wi-Fi", m_state.wifi ? on : off, m_state.wifi, [&](float x, float y, Color c) { glyphs::Wifi(pen, x, y, 19 * s, c, false); });
        } else {
            const bool online = m_sound.net != Status::Offline;
            pill(kNetwork, T(L"Sieć"), online ? T(L"Połączono") : T(L"Brak sieci"), online,
                 [&](float x, float y, Color c) { glyphs::Ethernet(pen, x, y, 18 * s, c); });
        }
        if (m_state.bluetooth >= 0) {
            pill(kRadio, L"Bluetooth", m_state.bluetooth ? on : off, m_state.bluetooth, [&](float x, float y, Color c) { glyphs::Bluetooth(pen, x, y, 19 * s, c); });
        } else {
            // Without it there's a place for where the sound goes.
            pill(kRadio, T(L"Dźwięk"), m_sound.volume < 0 ? T(L"Brak") : m_sound.speakers, false,
                 [&](float x, float y, Color c) { glyphs::Speaker(pen, x, y, 18 * s, c, m_sound.volume, m_sound.muted); });
        }
        pill(kFocus, T(L"Skupienie"), m_sound.focus < 0 ? L"" : !m_sound.focus ? off : m_until ? Format(T(L"Do %s"), quick::ClockText(m_until).c_str()) : on, m_sound.focus == 1, [&](float x, float y, Color c) { glyphs::Moon(pen, x, y, 18 * s, c); });

        auto round = [&](Part part, auto&& icon) {
            const D2D_RECT_F& r = m_parts[part];
            icon((r.left + r.right) / 2, (r.top + r.bottom) / 2, IsOn(part) ? black : ink);
        };
        round(kDark, [&](float x, float y, Color c) { glyphs::Contrast(pen, x, y, 25 * s, c); });
        round(kNight, [&](float x, float y, Color c) { glyphs::NightLight(pen, x, y, 25 * s, c); });
        round(kOverview, [&](float x, float y, Color c) { glyphs::Overview(pen, x, y, 25 * s, c); });
        round(kScreens, [&](float x, float y, Color c) { glyphs::Screens(pen, x, y, 25 * s, c); });
        round(kShot, [&](float x, float y, Color c) { glyphs::Screenshot(pen, x, y, 24 * s, c); });
        round(kRecord, [&](float x, float y, Color c) { glyphs::Record(pen, x, y, 25 * s, c); });

        auto track = [&](Part part, PCWSTR name, float value, float from, float to) {
            const D2D_RECT_F& r = m_parts[part];
            const float y = r.top + 42 * s, h = (m_hot == part || m_slide == part ? 3.2f : 2.2f) * s, left = r.left + from * s, right = r.right - to * s;
            pen.Text(name, {r.left + 18 * s, r.top + 8 * s, r.right - 18 * s, r.top + 27 * s}, 13 * s, ink, true);
            pen.Fill({left, y - h, right, y + h}, h, faint(0.24f));
            if (value > 0) {
                pen.Fill({left, y - h, std::max(left + 2 * h, left + (right - left) * std::min(value, 1.0f)), y + h}, h, ink);
            }
        };
        if (there(kLight)) {
            const D2D_RECT_F& r = m_parts[kLight];
            track(kLight, T(L"Jasność"), m_state.brightness, kFrom, kFrom);
            glyphs::Sun(pen, r.left + 23 * s, r.top + 42 * s, 13 * s, ink, 0.6f);
            glyphs::Sun(pen, r.right - 23 * s, r.top + 42 * s, 18 * s, ink);
        }
        if (there(kVolume)) {
            const D2D_RECT_F& r = m_parts[kVolume];
            const D2D_RECT_F& d = m_parts[kDevices];
            track(kVolume, T(L"Dźwięk"), m_sound.muted ? 0 : m_sound.volume, kFrom, kTo);
            glyphs::Speaker(pen, r.left + 23 * s, r.top + 42 * s, 17 * s, ink, m_sound.volume, m_sound.muted);
            const float x = (d.left + d.right) / 2, y = (d.top + d.bottom) / 2;
            pen.Dot(x, y, 14 * s, m_hot == kDevices ? Color{1, 1, 1} : Color{1, 1, 1, 0.92f});
            // Sound around a triangle.
            for (int i = 0; i < 2; i++) {
                pen.Arc(x, y + 1 * s, (4.3f + 3.6f * i) * s, 0.78f * glyphs::kPi, 2.22f * glyphs::kPi, rose, 1.5f * s);
            }
            pen.Path({{x - 4 * s, y + 7.5f * s}, {x, y + 2 * s}, {x + 4 * s, y + 7.5f * s}}, true, rose, 0);
        }
        PaintSong(pen, ink);

        auto small = [&](Part part, const std::wstring& text, float left) {
            const D2D_RECT_F& r = m_parts[part];
            pen.Text(text, {r.left + left * s, r.top, r.right - 12 * s, r.bottom - 1 * s}, 12.5f * s, ink, part == kListens, left > 14 ? Ui::Left : Ui::Center);
        };
        if (there(kSettings)) small(kSettings, T(L"Ustawienia"), 12);
        small(kEdit, m_editing ? T(L"Gotowe") : T(L"Ułóż"), 12);
        if (there(kReset)) small(kReset, T(L"Przywróć układ"), 12);
        if (m_editing) {
            for (int i = 0; i < kGlasses; i++) {
                if (IsTile(i) && there((Part)i)) {
                    const D2D_RECT_F& r = m_parts[i];
                    const float h = r.bottom - r.top;
                    pen.Stroke({r.left + 1.5f * s, r.top + 1.5f * s, r.right - 1.5f * s, r.bottom - 1.5f * s}, i == kSong ? 29 * s : i == kLight || i == kVolume ? 25 * s : h / 2, i == m_moving ? rose : faint(0.45f), 1.6f * s);
                }
            }
        }
        if (there(kEnergy)) {
            const D2D_RECT_F& r = m_parts[kEnergy];
            glyphs::Battery(pen, r.left + 26 * s, (r.top + r.bottom) / 2, 16 * s, ink, m_sound.battery, m_sound.charging);
            small(kEnergy, Energy(), 44);
        }
        if (there(kListens)) {
            const D2D_RECT_F& r = m_parts[kListens];
            const float y = (r.top + r.bottom) / 2;
            pen.Dot(r.left + 17 * s, y, 8.5f * s, {1.0f, 0.58f, 0.0f});
            glyphs::Microphone(pen, r.left + 17 * s, y, 11 * s, {1, 1, 1});
            small(kListens, m_sound.microphone, 31);
        }
    }

    void PaintBigSong(Pen& pen, Color ink) {
        const float s = m_scale;
        const D2D_RECT_F& r = m_parts[kSong];
        const D2D_RECT_F& t = m_parts[kTrack];
        const D2D_RECT_F art{r.left + 20 * s, r.top + 20 * s, r.left + 116 * s, r.top + 116 * s};
        auto faint = [&](float a) { return Color{ink.r, ink.g, ink.b, ink.a * a}; };
        const bool plays = m_song.there;
        if (!plays || !music::PaintCover(pen, m_song.cover.get(), art, 15 * s)) {
            pen.Fill(art, 15 * s, faint(0.16f));
            music::PaintNote(pen, (art.left + art.right) / 2 - 2 * s, (art.top + art.bottom) / 2, 92 * s, faint(0.8f));
        }
        const float left = art.right + 16 * s, right = r.right - 18 * s;
        const std::wstring title = !plays ? T(L"Nic nie gra") : m_song.title.empty() ? T(L"Muzyka") : m_song.title;
        const bool artist = plays && !m_song.artist.empty();
        pen.Text(title, {left, r.top + (artist ? 38 : 50) * s, right, r.top + (artist ? 64 : 76) * s}, 17 * s, ink, true);
        if (artist) {
            pen.Text(m_song.artist, {left, r.top + 63 * s, right, r.top + 85 * s}, 14 * s, faint(0.72f));
        }
        const double at = m_pulled >= 0 ? m_pulled : m_song.Now(Seconds());
        const float y = (t.top + t.bottom) / 2, thick = (m_hot == kTrack || m_down == kTrack ? 3.4f : 2.3f) * s, part = m_song.length > 0 ? std::clamp((float)(at / m_song.length), 0.0f, 1.0f) : 0;
        pen.Fill({t.left, y - thick, t.right, y + thick}, thick, faint(0.24f));
        if (part > 0) {
            pen.Fill({t.left, y - thick, std::max(t.left + 2 * thick, t.left + (t.right - t.left) * part), y + thick}, thick, ink);
        }
        if (m_song.length > 0) {
            pen.Text(music::TimeText((int)at), {t.left, y + 5 * s, t.right, y + 22 * s}, 11 * s, faint(0.62f));
            pen.Text(L"-" + music::TimeText((int)std::max(0.0, m_song.length - at)), {t.left, y + 5 * s, t.right, y + 22 * s}, 11 * s, faint(0.62f), false, Ui::Right);
        }
        for (int i = 0; i < 3; i++) {
            const D2D_RECT_F& b = m_parts[kPrevious + i];
            const float x = (b.left + b.right) / 2, by = (b.top + b.bottom) / 2;
            if (plays && m_hot == kPrevious + i) {
                pen.Dot(x, by, 20 * s, faint(0.16f));
            }
            glyphs::Media(pen, i == 1 ? (m_song.playing ? 2 : 0) : i - 1, x, by, (i == 1 ? 27 : 22) * s, faint(plays ? 1 : 0.4f));
        }
    }
    double TrackTime(float x) const {
        const D2D_RECT_F& t = m_parts[kTrack];
        return m_song.length * std::clamp((x - t.left) / std::max(1.0f, t.right - t.left), 0.0f, 1.0f);
    }

    void PaintSong(Pen& pen, Color ink) {
        const float s = m_scale;
        const D2D_RECT_F& r = m_parts[kSong];
        if (m_parts[kTrack].right > 0) {
            PaintBigSong(pen, ink);
            return;
        }
        const D2D_RECT_F art{r.left + 14 * s, r.top + 14 * s, r.left + 54 * s, r.top + 54 * s};
        auto faint = [&](float a) { return Color{ink.r, ink.g, ink.b, ink.a * a}; };
        const bool plays = m_song.there;
        if (!plays || !music::PaintCover(pen, m_song.cover.get(), art, 9 * s)) {
            pen.Fill(art, 9 * s, faint(0.16f));
            music::PaintNote(pen, (art.left + art.right) / 2 - 1 * s, (art.top + art.bottom) / 2, 40 * s, faint(0.8f));
        }
        const float left = r.left + 14 * s, right = r.right - 12 * s;
        const std::wstring title = !plays ? T(L"Nic nie gra") : m_song.title.empty() ? T(L"Muzyka") : m_song.title;
        const bool artist = plays && !m_song.artist.empty();
        pen.Text(title, {left, r.top + (artist ? 60 : 68) * s, right, r.top + (artist ? 78 : 86) * s}, 13 * s, ink, true);
        if (artist) {
            pen.Text(m_song.artist, {left, r.top + 77 * s, right, r.top + 93 * s}, 11.5f * s, faint(0.75f));
        }
        for (int i = 0; i < 3; i++) {
            const D2D_RECT_F& b = m_parts[kPrevious + i];
            const float x = (b.left + b.right) / 2, y = (b.top + b.bottom) / 2;
            if (plays && m_hot == kPrevious + i) {
                pen.Dot(x, y, 16 * s, faint(0.16f));
            }
            glyphs::Media(pen, i == 1 ? (m_song.playing ? 2 : 0) : i - 1, x, y, (i == 1 ? 21 : 18) * s, faint(plays ? 1 : 0.4f));
        }
    }

    // ---- The mouse and the keyboard ----

    static constexpr float kFrom = 42, kTo = 54;  // Around the track of a slider.

    int At(float x, float y) const {
        for (int i = kParts - 1; i > 0; i--) {
            if (In(m_parts[i], x, y)) {
                return i;
            }
        }
        return kNone;
    }
    void Slide(float x) {
        const D2D_RECT_F& r = m_parts[m_slide];
        const float left = r.left + kFrom * m_scale, right = r.right - (m_slide == kLight ? kFrom : kTo) * m_scale;
        const float value = std::clamp((x - left) / (right - left), 0.0f, 1.0f);
        if (m_slide == kLight) {
            m_controls.SetBrightness(value);
        } else {
            status->SetVolume(value);
        }
        Tick();
    }
    void Down(float x, float y) override {
        m_down = At(x, y);
        m_pressX = x;
        if (m_editing) {
            int tile = kNone;
            for (int i = 1; i < kGlasses; i++) {
                tile = IsTile(i) && In(m_parts[i], x, y) ? i : tile;
            }
            if (tile) {
                m_moving = m_down = tile;
                m_dragX = x, m_dragY = y;
                Repaint();
            }
            return;
        }
        if (m_down == kTrack) {
            m_pulled = m_song.seekable ? TrackTime(x) : -1;
            Repaint();
        }
        if ((m_down == kLight || m_down == kVolume) && y > m_parts[m_down].top + 26 * m_scale) {
            m_slide = m_down;
            Slide(x);
        }
    }
    void Move(float x, float y, bool pressed) override {
        if (pressed && m_moving) {
            m_dragX = x, m_dragY = y;
            for (int i = 1; i < kGlasses; i++) {
                const D2D_RECT_F& r = m_goals[i];
                const float inX = (r.right - r.left) * 0.18f, inY = (r.bottom - r.top) * 0.18f;
                if (i != m_moving && IsTile(i) && In({r.left + inX, r.top + inY, r.right - inX, r.bottom - inY}, x, y)) {
                    const auto from = std::find(m_order.begin(), m_order.end(), m_moving), to = std::find(m_order.begin(), m_order.end(), i);
                    from < to ? std::rotate(from, from + 1, to + 1) : std::rotate(to, from, from + 1);
                    Rearrange();
                    break;
                }
            }
            Repaint();
            return;
        }
        if (pressed && m_down == kTrack && m_pulled >= 0) {
            m_pulled = TrackTime(x);
            Repaint();
            return;
        }
        if (pressed && m_slide) {
            Slide(x);
            return;
        }
        if (pressed && m_down == kMute && std::fabs(x - m_pressX) > 5 * m_scale) {
            m_slide = m_down = kVolume;  // It's the lower end of the slider too.
            Slide(x);
            return;
        }
        const int hot = At(x, y);
        if (hot != m_hot) {
            m_hot = hot;
            Repaint();
        }
    }
    // Closes, and does it once nothing of this is on the screen.
    void Then(std::function<void()> action) {
        m_after = std::move(action);
        Close();
    }
    void ThenOpen(PCWSTR what) {
        Then([what] { windows::Open(what); });
    }
    void Up(float x, float y) override {
        const int part = m_down;
        m_down = kNone;
        if (std::exchange(m_moving, (int)kNone)) {
            Repaint();
            return;
        }
        if (part == kTrack) {
            if (m_pulled >= 0) {
                m_music.Seek(m_pulled);
            }
            m_pulled = -1;
            Repaint();
            return;
        }
        if (m_slide) {
            m_slide = kNone;
            Repaint();
            return;
        }
        if (part != At(x, y)) {
            return;
        }
        switch (part) {
            case kNetwork:
                if (m_state.wifi >= 0 && OnSign(part, x)) {
                    m_controls.Do(Controls::kWifi);
                } else {
                    openQuick(quick::kWifi);
                    return;
                }
                break;
            case kRadio:
                if (m_state.bluetooth >= 0 && openBluetooth && !OnSign(part, x)) {
                    openBluetooth();
                    return;
                }
                if (m_state.bluetooth >= 0) {
                    m_controls.Do(Controls::kBluetooth);
                    break;
                }
                [[fallthrough]];
            case kDevices: ThenOpen(L"ms-settings:sound"); break;
            case kPrevious: m_music.Do(Music::kPrevious); break;
            case kPlay: m_music.Do(Music::kPlay); break;
            case kNext: m_music.Do(Music::kNext); break;
            case kMute: status->ToggleMute(); break;
            case kDark: SwitchTheme(); break;
            case kNight: openQuick(quick::kNight); return;
            case kOverview: Then([this] { openOverview ? openOverview() : windows::Keys({VK_LWIN, VK_TAB}); }); break;
            case kScreens: openQuick(quick::kScreens); return;
            case kShot: Then([] { windows::Keys({VK_LWIN, VK_SHIFT, 'S'}); }); break;
            case kRecord: Then([] { windows::Keys({VK_LWIN, VK_SHIFT, 'R'}); }); break;
            case kFocus:
                if (m_sound.focus < 0 || !OnSign(part, x)) {
                    openQuick(quick::kFocus);
                    return;
                }
                if (!g_testDraw && !g_film) {
                    focus::Set(!m_sound.focus);
                    m_focusAt = 0;
                }
                break;
            case kListens: ThenOpen(L"ms-settings:privacy-microphone"); break;
            case kEnergy: ThenOpen(L"ms-settings:powersleep"); break;
            case kSettings: ThenOpen(L"ms-settings:"); break;
            case kSong:
                g_settings.bigPlayer = !g_settings.bigPlayer;
                g_settings.Save();
                Rearrange();
                break;
            case kReset:
                m_order = DefaultOrder();
                Rearrange();
                break;
            case kEdit: {
                m_editing = !m_editing;
                if (!m_editing) {
                    KeepOrder();
                }
                Rearrange();
                break;
            }
        }
        Tick();
        Repaint();
    }
    void Wheel(float x, float y, float steps) override {
        const int part = At(x, y);
        if (part == kLight) {
            m_controls.SetBrightness(m_state.brightness + steps * 0.05f);
        } else if (m_sound.volume >= 0) {
            status->SetVolume(m_sound.volume + steps * 0.04f);
        }
    }
    void Key(WPARAM key) override {
        if (key == VK_UP || key == VK_DOWN) {
            status->SetVolume(m_sound.volume + (key == VK_UP ? 0.04f : -0.04f));
        } else if (key == VK_SPACE && m_song.there) {
            m_music.Do(Music::kPlay);
        }
    }

    // Light or dark for all of Windows, like its own settings do it.
    static void SwitchTheme() {
        const DWORD light = DarkTheme() ? 1 : 0;
        if (FilmClock* film = g_film ? FilmClock::Get() : nullptr) {
            film->light = (int)light;
            SendNotifyMessageW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet");
            return;
        }
        constexpr PCWSTR key = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
        RegSetKeyValueW(HKEY_CURRENT_USER, key, L"AppsUseLightTheme", REG_DWORD, &light, sizeof(light));
        RegSetKeyValueW(HKEY_CURRENT_USER, key, L"SystemUsesLightTheme", REG_DWORD, &light, sizeof(light));
        SendNotifyMessageW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet");
    }

    Controls m_controls;
    Music m_music;
    ControlsState m_state;
    MusicState m_song;
    unsigned m_serial = 0;
    Status m_sound;
    D2D_RECT_F m_parts[kParts]{}, m_goals[kParts]{};  // Where they are, and where they go.
    std::vector<int> m_order = DefaultOrder();
    int m_moving = kNone;
    bool m_editing = false;
    float m_dragX = 0, m_dragY = 0;
    double m_settledAt = 0, m_pulled = -1, m_trackAt = 0;
    int m_hot = kNone, m_down = kNone, m_slide = kNone;
    float m_pressX = 0;
    bool m_night = false;
    int m_focus = -1;
    time_t m_until = 0;
    double m_nightAt = 0, m_focusAt = 0;
    std::function<void()> m_after;
};
