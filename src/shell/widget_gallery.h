// All widgets to choose from: on the left what there is, on the right how it looks
// in three sizes. While it's open, those on the desktop can be taken away.
#pragma once
#include "../widgets/cards.h"
#include "look_art.h"
#include "panel.h"

class WidgetGallery : public Panel {
   public:
    static constexpr int kBig = 2;  // The clock and the music, of which there is only one.
    static constexpr float kWidth = 800, kHeight = 440;

    const cards::Data* data = nullptr;
    std::function<void(int kind, int size, int theme)> onAdd, onPull;
    // Of the clock (0) and the music (1): put on the desktop with this look, or
    // taken away when that's what is there. `pull`: along with the mouse.
    std::function<void(int which, int look, bool pull)> onBig;
    std::function<void()> onTint;
    std::function<void()> onClosed;

    void Open(const RECT& screen, float bottom, float scale, HWND back) {
        scale *= std::min(Fitting(kWidth * scale, screen.right - screen.left - 24 * scale), Fitting(kHeight * scale, bottom - screen.top - 8 * scale));
        const float w = kWidth * scale, h = kHeight * scale;
        m_hot = m_pressed = kNone;
        Show((screen.left + screen.right - w) / 2, std::max((float)screen.top + 8 * scale, bottom - h), w, h, h, scale, back);
    }
    int Chosen() const { return m_chosen; }
    void Choose(int row) {
        m_chosen = std::clamp(row, 0, kBig + cards::kKinds - 1);
        Repaint();
    }

   protected:
    float Radius() const override { return 28; }
    void Closed() override {
        if (onClosed) {
            onClosed();
        }
    }
    void Tick() override {
        // The time on them goes on.
        if (IsOpen() && data && Seconds() > m_againAt) {
            m_againAt = Seconds() + 2;
            Repaint();
        }
    }

    enum { kNone = -1, kRows = 0, kAdd = 100, kThemes = 110, kDone = 120, kLooks = 130, kTints = 140 };

    static std::wstring NameOf(int row) { return row == 0 ? T(L"Zegar") : row == 1 ? T(L"Muzyka") : T(cards::kNames[row - kBig]); }
    static std::wstring AboutOf(int row) {
        return row == 0 ? T(L"Duży zegar ze szkła, w czterech wyglądach.") : row == 1 ? T(L"To, co teraz gra. Można pauzować i zmieniać utwory.") : T(cards::kAbout[row - kBig]);
    }

    // Everything that can be clicked, and where.
    template <class F>
    void Each(F&& f) const {
        const D2D_RECT_F in = Inside();
        const float s = m_scale, x = in.left, y = in.top;
        for (int i = 0; i < kBig + cards::kKinds; i++) {
            constexpr float kRow = 373.0f / (kBig + cards::kKinds);
            const float top = y + (55 + i * kRow) * s;
            f(kRows + i, D2D_RECT_F{x + 14 * s, top, x + 206 * s, top + (kRow - 1) * s});
        }
        if (m_chosen >= kBig) {
            float left = x + 238 * s;
            const float middle = y + 214 * s;
            for (int size = 0; size < cards::kSizes; size++) {
                const D2D1_SIZE_F full = cards::SizeOf(size);
                const float w = full.width * kShrink * s, h = full.height * kShrink * s;
                f(kAdd + size, D2D_RECT_F{left, middle - h / 2, left + w, middle + h / 2});
                left += w + 18 * s;
            }
            for (int i = 0; i < cards::kThemes; i++) {
                f(kThemes + i, D2D_RECT_F{x + (238 + i * 100) * s, y + 390 * s, x + (338 + i * 100) * s, y + 418 * s});
            }
        } else {
            const int across = m_chosen ? 4 : 2, count = m_chosen ? (int)music_face::kLooks : (int)clock_face::kLooks;
            const float gap = 14 * s, w = (in.right - 24 * s - x - 238 * s - (across - 1) * gap) / across, h = (m_chosen ? 96 : 112) * s;
            for (int i = 0; i < count; i++) {
                const float left = x + 238 * s + i % across * (w + gap), top = y + 88 * s + i / across * (h + 38 * s);
                f(kLooks + i, D2D_RECT_F{left, top, left + w, top + h});
            }
            for (int i = 0; HasTint() && i < clock_face::kTintCount; i++) {
                const float middle = x + (252 + i * 33) * s;
                f(kTints + i, D2D_RECT_F{middle - 16 * s, y + 388 * s, middle + 16 * s, y + 420 * s});
            }
        }
        f(kDone, D2D_RECT_F{in.right - 118 * s, y + 390 * s, in.right - 24 * s, y + 418 * s});
    }
    // Some have the colors of the cover.
    bool HasTint() const { return m_chosen == 0 || !music_face::IsPainted(g_settings.musicLook); }
    bool IsThere(int look) const { return m_chosen ? g_settings.music && g_settings.musicLook == look : g_settings.clock && g_settings.clockLook == look; }
    int At(float x, float y) const {
        int found = kNone;
        Each([&](int part, const D2D_RECT_F& r) {
            if (In(r, x, y)) {
                found = part;
            }
        });
        return found;
    }

    void Paint(Pen& pen, Color ink, bool dark) override {
        const D2D_RECT_F in = Inside();
        const float s = m_scale, x = in.left, y = in.top;
        auto tone = [&](float a) { return Color{ink.r, ink.g, ink.b, a}; };
        pen.Text(T(L"Widżety"), {x + 26 * s, y + 17 * s, x + 200 * s, y + 49 * s}, 19 * s, tone(0.95f), true);
        pen.Line(x + 218 * s, y + 18 * s, x + 218 * s, in.bottom - 18 * s, tone(0.12f), 1);
        pen.Text(NameOf(m_chosen), {x + 238 * s, y + 17 * s, in.right - 20 * s, y + 49 * s}, 19 * s, tone(0.95f), true);
        pen.Text(AboutOf(m_chosen), {x + 238 * s, y + 47 * s, in.right - 20 * s, y + 69 * s}, 13 * s, tone(0.60f));
        const Color accent = theme::Accent();
        Each([&](int part, const D2D_RECT_F& r) {
            const bool hot = part == m_hot, down = part == m_pressed && hot;
            const float my = (r.top + r.bottom) / 2;
            if (part < kAdd) {
                const bool on = part == m_chosen;
                if (on || hot) {
                    pen.Fill(r, 9 * s, on ? accent : tone(0.08f));
                }
                Sign(pen, part, r.left + 18 * s, my, s, on ? Color{1, 1, 1} : tone(0.80f));
                pen.Text(NameOf(part), {r.left + 36 * s, r.top, r.right - 4 * s, r.bottom - s}, 13.3f * s, on ? Color{1, 1, 1} : tone(0.90f), on);
            } else if (part < kThemes) {
                const int size = part - kAdd, kind = m_chosen - kBig;
                Preview(pen, kind, size, r, dark, down ? 0.97f : 1);
                const float by = r.bottom - 1 * s, bx = r.right - 3 * s;
                pen.Dot(bx, r.top + 3 * s, (hot ? 12.5f : 11) * s, {0.20f, 0.76f, 0.35f});
                pen.Line(bx - 5 * s, r.top + 3 * s, bx + 5 * s, r.top + 3 * s, {1, 1, 1}, 2 * s);
                pen.Line(bx, r.top - 2 * s, bx, r.top + 8 * s, {1, 1, 1}, 2 * s);
                pen.Text(size == 0 ? T(L"Mały") : size == 1 ? T(L"Średni") : T(L"Duży"), {r.left, by + 9 * s, r.right, by + 28 * s}, 12 * s, tone(0.60f), false, Ui::Center);
            } else if (part >= kTints) {
                const int i = part - kTints;
                const clock_face::Tint& tint = clock_face::kTints[i];
                const float mx = (r.left + r.right) / 2;
                if (i == 0) {
                    pen.Dot(mx, my, 10.5f * s, tone(0.08f));
                    pen.Line(mx - 5 * s, my + 5 * s, mx + 5 * s, my - 5 * s, tone(0.45f), 1.4f * s);
                } else {
                    pen.Dot(mx, my, 10.5f * s, {tint.r, tint.g, tint.b});
                }
                pen.Arc(mx, my, 10.5f * s, 0, 2 * glyphs::kPi, tone(0.22f), 1);
                if (hot || i == (m_chosen ? g_settings.musicTint : g_settings.clockTint)) {
                    pen.Arc(mx, my, 14 * s, 0, 2 * glyphs::kPi, hot ? tone(0.35f) : accent, 2.2f * s);
                }
            } else if (part >= kLooks) {
                const int look = part - kLooks;
                const bool there = IsThere(look);
                look_art::Wallpaper(pen, r, 14 * s);
                D2D1_MATRIX_3X2_F was{};
                pen.t->GetTransform(&was);
                D2D1_MATRIX_3X2_F at = was;
                const float k = (m_chosen ? 1.18f : 1.55f) * s * (down ? 0.96f : 1), mx = (r.left + r.right) / 2;
                at._11 = at._22 = k, at._31 += mx, at._32 += my;
                pen.t->SetTransform(&at);
                m_chosen ? look_art::Player(pen, look, 0, 0) : look_art::Clock(pen, look, 0, 0);
                pen.t->SetTransform(&was);
                if (there) {
                    pen.Stroke({r.left - 3 * s, r.top - 3 * s, r.right + 3 * s, r.bottom + 3 * s}, 17 * s, accent, 2.2f * s);
                }
                // Take it, or take it away.
                const float bx = r.right - 3 * s, by = r.top + 3 * s;
                pen.Dot(bx, by, (hot ? 12.5f : 11) * s, there ? Color{0.93f, 0.30f, 0.27f} : Color{0.20f, 0.76f, 0.35f});
                pen.Line(bx - 5 * s, by, bx + 5 * s, by, {1, 1, 1}, 2 * s);
                if (!there) {
                    pen.Line(bx, by - 5 * s, bx, by + 5 * s, {1, 1, 1}, 2 * s);
                }
                pen.Text(T(m_chosen ? look_art::kPlayers[look] : look_art::kClocks[look]), {r.left, r.bottom + 6 * s, r.right, r.bottom + 26 * s}, 12 * s, tone(there ? 0.95f : 0.60f), there, Ui::Center);
            } else if (part < kDone) {
                const int i = part - kThemes;
                const bool on = i == m_theme;
                if (i == 0) {
                    pen.Fill({r.left, r.top, r.left + (float)cards::kThemes * (r.right - r.left), r.bottom}, 14 * s, tone(0.09f));
                }
                if (on || hot) {
                    pen.Fill({r.left + 2 * s, r.top + 2 * s, r.right - 2 * s, r.bottom - 2 * s}, 12 * s, on ? (dark ? Color{1, 1, 1, 0.24f} : Color{1, 1, 1, 0.95f}) : tone(0.05f));
                }
                pen.Text(i == 0 ? T(L"Automatyczny") : i == 1 ? T(L"Jasny") : T(L"Ciemny"), {r.left, r.top, r.right, r.bottom - s}, 12 * s, tone(on ? 0.95f : 0.70f), on, Ui::Center);
            } else {
                pen.Fill(r, 14 * s, {accent.r, accent.g, accent.b, down ? 0.75f : hot ? 0.88f : 1});
                pen.Text(T(L"Gotowe"), {r.left, r.top, r.right, r.bottom - s}, 13 * s, {1, 1, 1}, true, Ui::Center);
            }
        });
    }

    void Down(float x, float y) override {
        m_pressed = At(x, y);
        m_from = {x, y};
        Repaint();
    }
    void Move(float x, float y, bool pressed) override {
        if (pressed && m_pressed >= kAdd && m_pressed < kThemes && std::hypot(x - m_from.x, y - m_from.y) > 6 * m_scale) {
            // It goes along with the mouse, to where it's let go.
            const int size = std::exchange(m_pressed, (int)kNone) - kAdd;
            Repaint();
            onPull(m_chosen - kBig, size, m_theme);
            return;
        }
        if (pressed && m_pressed >= kLooks && m_pressed < kTints && std::hypot(x - m_from.x, y - m_from.y) > 6 * m_scale) {
            const int look = std::exchange(m_pressed, (int)kNone) - kLooks;
            onBig(m_chosen, look, true);
            Repaint();
            return;
        }
        const int hot = pressed && At(x, y) != m_pressed ? (int)kNone : At(x, y);
        if (hot != m_hot) {
            m_hot = hot;
            Repaint();
        }
    }
    void Up(float x, float y) override {
        const int part = At(x, y);
        if (part == m_pressed && part != kNone) {
            if (part < kAdd) {
                m_chosen = part;
            } else if (part < kThemes) {
                onAdd(m_chosen - kBig, part - kAdd, m_theme);
            } else if (part < kDone) {
                m_theme = part - kThemes;
            } else if (part == kDone) {
                m_pressed = kNone;
                Close();
                return;
            } else if (part < kTints) {
                onBig(m_chosen, part - kLooks, false);
            } else {
                (m_chosen ? g_settings.musicTint : g_settings.clockTint) = part - kTints;
                onTint();
            }
        }
        m_pressed = kNone;
        Repaint();
    }
    void Key(WPARAM key) override {
        if (key == VK_DOWN || key == VK_UP) {
            Choose(m_chosen + (key == VK_DOWN ? 1 : -1));
        } else if (key == VK_RETURN && m_chosen >= kBig) {
            onAdd(m_chosen - kBig, cards::kSmall, m_theme);
        } else if (key == VK_RETURN) {
            onBig(m_chosen, m_chosen ? g_settings.musicLook : g_settings.clockLook, false);
            Repaint();
        }
    }

   private:
    static constexpr float kShrink = 0.60f;

    void Preview(Pen& pen, int kind, int size, const D2D_RECT_F& r, bool dark, float pressed) {
        if (!data) {
            return;
        }
        if (m_exampleOf != kind) {
            m_exampleOf = kind;
            m_example = cards::Example(kind);
        }
        dark = m_theme == cards::kAuto ? dark : m_theme == cards::kDark;
        const D2D1_SIZE_F full = cards::SizeOf(size);
        const float k = (r.right - r.left) / full.width * pressed;
        D2D1_MATRIX_3X2_F was{}, at{};
        pen.t->GetTransform(&was);
        at = was;
        at._11 = at._22 = k;
        at._31 += (r.left + r.right) / 2 - full.width * k / 2, at._32 += (r.top + r.bottom) / 2 - full.height * k / 2;
        for (int i = 3; i > 0; i--) {
            pen.Fill({r.left - i * m_scale, r.top, r.right + i * m_scale, r.bottom + 2 * i * m_scale}, (15 + i) * m_scale, {0, 0, 0, 0.05f});
        }
        pen.t->SetTransform(&at);
        pen.Fill({0, 0, full.width, full.height}, 25, dark ? Color{0.13f, 0.14f, 0.17f, 0.94f} : Color{0.985f, 0.985f, 0.99f, 0.95f});
        if (kind == cards::kWeather || kind == cards::kStocks || kind == cards::kLoad || kind == cards::kReminders || kind == cards::kDisks) {
            const cards::Data shown = cards::ExampleData(*data, kind);
            cards::Painter(pen, dark, shown, m_example, cards::kNothing, cards::kNothing).Paint(kind, size);
        } else {
            cards::Painter(pen, dark, *data, m_example, cards::kNothing, cards::kNothing).Paint(kind, size);
        }
        pen.t->SetTransform(&was);
    }
    // A small sign for each kind.
    static void Sign(Pen& pen, int row, float x, float y, float s, Color c) {
        const float w = 1.5f * s;
        auto box = [&](float half, float high) { pen.Stroke({x - half * s, y - high * s, x + half * s, y + high * s}, 2.4f * s, c, w); };
        auto dial = [&](float r) {
            pen.Stroke({x - r * s, y - r * s, x + r * s, y + r * s}, r * s, c, w);
        };
        switch (row) {
            case 0: dial(7), pen.Line(x, y, x, y - 4.2f * s, c, w), pen.Line(x, y, x + 3 * s, y + 1.6f * s, c, w); break;
            case 1: music::PaintNote(pen, x, y, 22 * s, c); break;
            case kBig + cards::kCalendar: box(7, 6.5f), pen.Line(x - 7 * s, y - 2.6f * s, x + 7 * s, y - 2.6f * s, c, w), pen.Dot(x + 2.8f * s, y + 2.2f * s, 1.5f * s, c); break;
            case kBig + cards::kNote:
                box(6, 7);
                for (int i = -1; i <= 1; i++) {
                    pen.Line(x - 3 * s, y + i * 3.2f * s, x + (i == 1 ? 0.5f : 3) * s, y + i * 3.2f * s, c, 1.2f * s);
                }
                break;
            case kBig + cards::kReminders:
                for (int i = -1; i <= 1; i++) {
                    pen.Dot(x - 5.5f * s, y + i * 5 * s, 1.5f * s, c), pen.Line(x - 1.5f * s, y + i * 5 * s, x + 7 * s, y + i * 5 * s, c, w);
                }
                break;
            case kBig + cards::kBattery: glyphs::Battery(pen, x, y, 17 * s, c, 80, false); break;
            case kBig + cards::kLoad: pen.Path({{x - 7.5f * s, y + 1 * s}, {x - 4 * s, y + 1 * s}, {x - 1.5f * s, y - 6 * s}, {x + 2 * s, y + 6 * s}, {x + 4 * s, y + 1 * s}, {x + 7.5f * s, y + 1 * s}}, false, c, w); break;
            case kBig + cards::kTimer: pen.Stroke({x - 6 * s, y - 5 * s, x + 6 * s, y + 7 * s}, 6 * s, c, w), pen.Line(x, y + 1 * s, x + 2.2f * s, y - 1.6f * s, c, w), pen.Line(x - 1.8f * s, y - 7.6f * s, x + 1.8f * s, y - 7.6f * s, c, w); break;
            case kBig + cards::kCountdown: pen.Path({{x - 5 * s, y - 7 * s}, {x + 5 * s, y - 7 * s}, {x - 5 * s, y + 7 * s}, {x + 5 * s, y + 7 * s}}, true, c, w); break;
            case kBig + cards::kPhoto: box(7.5f, 6), pen.Path({{x - 5.5f * s, y + 4 * s}, {x - 1.5f * s, y - 0.5f * s}, {x + 1 * s, y + 2 * s}, {x + 3 * s, y}, {x + 5.8f * s, y + 3.4f * s}}, false, c, 1.3f * s); break;
            case kBig + cards::kWorld: glyphs::Globe(pen, x, y, 15 * s, c); break;
            case kBig + cards::kWeather: weather_art::Paint(pen, 2, true, x, y, 21 * s, &c); break;
            case kBig + cards::kStocks: pen.Path({{x - 7 * s, y + 4 * s}, {x - 2.5f * s, y - 1 * s}, {x + 1 * s, y + 2 * s}, {x + 7 * s, y - 5 * s}}, false, c, w), pen.Path({{x + 2.8f * s, y - 5.4f * s}, {x + 7 * s, y - 5 * s}, {x + 6.8f * s, y - 0.8f * s}}, false, c, w); break;
            case kBig + cards::kDisks: box(7.5f, 5), pen.Line(x - 4.5f * s, y + 1.8f * s, x + 0.5f * s, y + 1.8f * s, c, w), pen.Dot(x + 4.2f * s, y + 1.8f * s, 1.3f * s, c); break;
            case kBig + cards::kMoon: weather_art::Paint(pen, 0, false, x, y, 19 * s, &c); break;
            case kBig + cards::kYear: dial(6.5f), pen.Arc(x, y, 3.2f * s, -glyphs::kPi / 2, glyphs::kPi * 0.7f, c, 2.6f * s); break;
        }
    }

    cards::Own m_example;
    int m_exampleOf = -1, m_chosen = kBig, m_theme = 0, m_hot = kNone, m_pressed = kNone;
    V2 m_from{};
    double m_againAt = 0;
};
