// The island at the top of the screen: its shape, what's on it, and how it moves
// from one to the other. It's black and hangs from the edge, like the notch of a
// laptop, and grows out of it. This part only draws; the windows are in island.h.
#pragma once
#include "../core/schedule.h"
#include "../widgets/cover_art.h"
#include "glass_icons.h"
#include "glyphs.h"
#include "island_cards.h"
#include "mixer.h"

class IslandFace {
   public:
    enum Mode { kIdle, kSong, kVolume, kPower, kDevice, kFocus, kTimer, kSmallCard, kOpenSong, kOpenDay, kOpenTimer, kOpenMixer, kCard, kModes };
    // The first ones are like in Music. The last ones are for each row of the mixer, and each button of a card.
    enum Part { kPrevious, kPlay, kNext, kTrack, kBody, kMixer, kPause, kStop, kBubble, kCardBubble, kCardClose, kRowMute = 100, kRowTrack = 200, kCardButton = 300, kNone = -1 };

    static constexpr float kWidth = 900, kHeight = 372;  // Room for the largest one with its shadow.
    static constexpr float kSongWidth = 262;             // The bar keeps this much free.

    struct Size {
        float w, h;
    };
    Size SizeOf(Mode mode) const {
        switch (mode) {
            case kSong: return {kSongWidth, bar};
            case kVolume: return {348, bar};
            case kPower: return {312, bar};
            case kDevice: return {348, bar};
            case kFocus: return {270, bar};
            case kTimer: return {216, bar};
            case kSmallCard: return {kSongWidth, bar};
            case kCard: return {m_layout.w, m_layout.h};
            case kOpenTimer: return {388, 104};
            case kOpenMixer: return {388, 38 + 36.0f * std::clamp((int)apps.size(), 1, 8)};
            case kOpenSong: return {388, 170};
            case kOpenDay: return {388, 172};
            default: return {184, bar};
        }
    }
    static bool IsOpen(Mode mode) { return mode >= kOpenSong; }

    // What it shows.
    float bar = 30;  // As high as the menu bar.
    MusicState song;
    Status status;
    std::wstring device;
    bool lowPower = false;
    float loud = 0.8f;  // Of the music, 0 to 1.
    int hot = kNone, down = kNone;
    bool hovered = false;
    double dragged = -1;  // Where the song is pulled to, in seconds.
    bool pill = false;    // Not hanging from the edge, but floating below it.
    bool focusOn = false;
    double deviceSince = 0;
    schedule::Timer timer;  // The one that ends first. Without an id there's none.
    int timers = 0;
    std::vector<MixerApp> apps;  // The first one is for everything.
    std::vector<std::shared_ptr<IconImage>> icons;
    bool bubbleHovered = false;

    bool cardBubble = false, cardHovered = false;

    // The card for kCard, for kSmallCard and for its bubble. It's kept while it fades.
    void SetCard(const IslandCard& next) {
        const bool other = next.id != card.id;
        card = next;
        m_layout = island_cards::Layout::Of(card);
        if (other) {
            m_alpha[kCard] = m_alpha[kSmallCard] = 0;
            m_since = 0;
            m_progress = card.progress;
        } else if (m_progress < 0 || card.progress < m_progress) {
            m_progress = card.progress;  // Never backwards slowly.
        }
    }
    const IslandCard& Card() const { return card; }
    // For the test.
    const island_cards::Layout& CardLayout() const { return m_layout; }

    void Lost() { m_icons.Lost(), m_cardIcons.Lost(); }
    Mode Now() const { return m_mode; }
    void Go(Mode mode) {
        if (mode != m_mode) {
            m_mode = mode;
            m_since = 0;
        }
    }
    // Without moving there.
    void Jump(Mode mode) {
        m_mode = mode;
        const Size to = SizeOf(mode);
        m_w = {to.w, 0}, m_h = {to.h, 0}, m_open = {IsOpen(mode) ? 1.0f : 0.0f, 0}, m_wide = {mode == kOpenSong ? 1.0f : 0.0f, 0};
        for (int i = 0; i < kModes; i++) {
            m_alpha[i] = i == mode ? 1.0f : 0.0f;
        }
        m_art = HasArt() ? 1.0f : 0.0f;
        m_since = 1;
        m_bump = {};
    }

    // Returns whether anything moved.
    bool Step(float dt) {
        const Size to = SizeOf(m_mode);
        const bool grows = to.h > m_h.x + 1 || (to.h > m_h.x - 1 && to.w > m_w.x);
        // It overshoots a bit when it grows, and settles more calmly.
        const float stiffness = grows || IsOpen(m_mode) ? 236.0f : 300.0f, damping = grows || IsOpen(m_mode) ? 23.5f : 31.0f;
        bool moves = false;
        auto step = [&](Spring& spring, float target, float tolerance) {
            if (spring.IsAt(target, tolerance)) {
                moves |= spring.x != target;
                spring = {target, 0};
            } else {
                spring.Step(target, stiffness, damping, dt);
                moves = true;
            }
        };
        step(m_w, to.w, 0.05f);
        step(m_h, to.h, 0.05f);
        step(m_open, IsOpen(m_mode) ? 1.0f : 0.0f, 0.002f);
        step(m_wide, m_mode == kOpenSong ? 1.0f : 0.0f, 0.002f);
        step(m_bump, hovered && !IsOpen(m_mode) ? 1.0f : 0.0f, 0.004f);
        // The timer has a bubble of its own while something else is shown.
        const bool bubble = timer.id && m_mode != kTimer && m_mode != kOpenTimer && m_mode != kIdle;
        if (bubble) {
            m_bubbleTimer = timer;
        }
        step(m_cardBubble, cardBubble && m_mode != kCard && m_mode != kSmallCard ? 1.0f : 0.0f, 0.004f);
        if (m_progress != card.progress) {
            m_progress += (card.progress - m_progress) * std::min(1.0f, dt * 9);
            if (std::fabs(m_progress - card.progress) < 0.0015f) {
                m_progress = card.progress;
            }
            moves |= m_mode == kCard || m_mode == kSmallCard || cardBubble;
        }
        step(m_bubble, bubble ? 1.0f : 0.0f, 0.004f);
        step(m_bubbleWide, bubble && bubbleHovered ? 1.0f : 0.0f, 0.004f);
        m_since += dt;
        auto fade = [&](float& alpha, bool on, float wait) {
            const float was = alpha;
            if (!on) {
                alpha = std::max(0.0f, alpha - dt / 0.11f);
            } else if (m_since > wait) {
                alpha = std::min(1.0f, alpha + dt / 0.24f);
            }
            moves |= alpha != was || (on && alpha < 1);
        };
        for (int i = 0; i < kModes; i++) {
            fade(m_alpha[i], i == m_mode, IsOpen((Mode)i) ? 0.10f : 0.07f);
        }
        fade(m_art, HasArt(), 0.05f);
        return moves;
    }

    float Width() const { return std::max(60.0f, m_w.x + m_bump.x * 8 + (HasDots() && !IsOpen(m_mode) ? 14 : 0)); }
    float Height() const { return std::max(bar, m_h.x + m_bump.x * 2.5f); }
    // How far it is below the edge.
    float Lift() const { return pill ? 2.5f + 6.5f * std::clamp(m_open.x, 0.0f, 1.0f) : 0; }
    bool HasDots() const { return !status.microphone.empty() || !status.camera.empty(); }
    // Where the bubble is, from the middle at the top. Nothing while there's none.
    D2D_RECT_F Bubble() const {
        const float b = std::clamp(m_bubble.x, 0.0f, 1.2f);
        if (b < 0.02f) {
            return {};
        }
        const D2D_RECT_F card = CardBubble();
        const float left = (card.right > 0 ? card.right + (pill ? 7 : 19) : Width() / 2 + (pill ? 7 : 7 + 2 * Shoulder())) - 26 * (1 - b), w = (62 + 118 * std::max(0.0f, m_bubbleWide.x)) * b;
        return {left, 0, left + w, bar + 8 * std::clamp(m_bubbleWide.x, 0.0f, 1.2f)};
    }

    // The one of a card, while there's a song too. It's nearer than the timer.
    D2D_RECT_F CardBubble() const {
        const float b = std::clamp(m_cardBubble.x, 0.0f, 1.2f);
        if (b < 0.02f) {
            return {};
        }
        const float left = Width() / 2 + (pill ? 7 : 7 + 2 * Shoulder()) - 26 * (1 - b);
        return {left, 0, left + 38 * b, bar};
    }

    // From its middle at the top, in the same units as all of this. The sides
    // flow into the edge of the screen, and the corners below are even curves.
    static std::vector<D2D1_POINT_2F> Outline(float w, float h, float shoulder, float corner) {
        std::vector<D2D1_POINT_2F> left;
        constexpr int kSteps = 18;
        const float half = w / 2, turn = 3.14159265f / 2;
        corner = std::min({corner, half, h - shoulder});
        for (int i = 0; i <= kSteps; i++) {
            const float a = turn * i / kSteps;
            left.push_back({-half - shoulder + shoulder * std::sin(a), shoulder - shoulder * std::cos(a)});
        }
        for (int i = 0; i <= kSteps; i++) {
            const float a = turn * i / kSteps, power = 2 / 2.5f;
            left.push_back({-half + corner - corner * std::pow(std::cos(a) < 0 ? 0 : std::cos(a), power), h - corner + corner * std::pow(std::sin(a), power)});
        }
        std::vector<D2D1_POINT_2F> all = left;
        for (size_t i = left.size(); i-- > 0;) {
            all.push_back({-left[i].x, left[i].y});
        }
        return all;
    }
    float Corner() const { return 12 + 22 * std::clamp(m_open.x, 0.0f, 1.0f); }
    float Shoulder() const { return 6 + 8 * std::clamp(m_open.x, 0.0f, 1.0f); }

    // `x` is from the middle.
    int PartAt(float x, float y) const {
        const D2D_RECT_F b = Bubble(), c = CardBubble();
        if (c.right > 0 && x >= c.left - 5 && x < c.right + 5 && y >= 0 && y < c.bottom + (pill ? 3 : 0)) {
            return kCardBubble;
        }
        if (b.right > 0 && x >= b.left - 3 && x < b.right + 3 && y >= 0 && y < b.bottom + (pill ? 3 : 0)) {
            if (m_bubbleWide.x > 0.5f) {
                const float cy = b.bottom / 2;
                return std::hypot(x - (b.left + 21), y - cy) < 14 ? kPause : std::hypot(x - (b.left + 51), y - cy) < 14 ? kStop : kBubble;
            }
            return kBubble;
        }
        y -= Lift();
        if (std::fabs(x) > Width() / 2 || y > Height() || y < 0) {
            return kNone;
        }
        if (m_mode == kCard) {
            if (card.onClose && island_cards::Layout::In(m_layout.Cross(), x, y)) {
                return kCardClose;
            }
            if (card.paint) {
                const int own = card.hit ? card.hit(x, y) : -1;
                return own >= 0 ? kCardButton + own : (int)kBody;
            }
            for (size_t i = 0; i < m_layout.buttons.size(); i++) {
                if (island_cards::Layout::In(m_layout.buttons[i], x, y)) {
                    return kCardButton + (int)i;
                }
            }
            return kBody;
        }
        if (m_mode == kOpenTimer) {
            return std::hypot(x - 110, y - 52) < 23 ? kPause : std::hypot(x - 158, y - 52) < 23 ? kStop : kBody;
        }
        if (m_mode == kOpenMixer) {
            for (int i = 0; i < (int)apps.size() && i < 8; i++) {
                const float cy = RowY(i);
                if (std::fabs(y - cy) < 17) {
                    return x < -132 ? kRowMute + i : x >= kRowLeft - 8 && x < kRowRight + 10 ? kRowTrack + i : kBody;
                }
            }
        }
        if ((m_mode == kOpenSong && std::hypot(x - kMixerX, y - kButtons) < 18) || (m_mode == kOpenDay && std::hypot(x - kMixerX, y - 148) < 17)) {
            return kMixer;
        }
        if (m_mode == kOpenSong) {
            for (int i = 0; i < 3; i++) {
                const float dx = x - ButtonX(i), dy = y - kButtons;
                if (dx * dx + dy * dy < 20 * 20) {
                    return (Part)i;
                }
            }
            if (song.seekable && song.length > 0 && std::fabs(y - kLine) < 9 && std::fabs(x) < kLineHalf + 6) {
                return kTrack;
            }
        }
        return kBody;
    }
    static constexpr float kMixerX = 158, kRowLeft = 14, kRowRight = 134;
    static float RowY(int i) { return 28 + 36.0f * i + 8; }
    static float VolumeAt(float x) { return std::clamp((x - kRowLeft) / (kRowRight - kRowLeft), 0.0f, 1.0f); }
    double TimeAt(float x) const { return std::clamp((x + kLineHalf) / (2 * kLineHalf), 0.0f, 1.0f) * song.length; }

    // Everything is in units of a 100% screen; the pen has the scale.
    void Paint(Pen& pen, float s, double now) {
        const float middle = kWidth / 2;
        D2D1_MATRIX_3X2_F was{}, at{};
        pen.t->GetTransform(&was);
        at._11 = at._22 = s, at._31 = was._31 + middle * s, at._32 = was._32;
        pen.t->SetTransform(&at);
        const float w = Width(), h = Height(), open = std::clamp(m_open.x, 0.0f, 1.0f);
        PaintBubble(pen, now, at, s);
        PaintCardBubble(pen, at, s);
        at._32 += Lift() * s;
        pen.t->SetTransform(&at);
        for (int i = 9; open > 0.01f && i > 0; i--) {  // A soft shadow.
            pen.Fill({-w / 2 - i * 1.7f, pill ? -i * 0.8f : -40, w / 2 + i * 1.7f, h + 2 + i * 2.0f}, Corner() + i * 1.8f, {0, 0, 0, 0.034f * open});
        }
        auto shape = pill ? Rounded(-w / 2, 0, w / 2, h, std::min(h / 2, 34.0f)) : Outline(w, h, Shoulder(), Corner());
        for (auto& p : shape) {  // Nothing to see between it and the edge.
            p.y = p.y <= 0.01f && !pill ? -2 : p.y;
        }
        pen.Path(shape, true, {0, 0, 0}, 0);
        if (open > 0.01f) {
            pen.Path(shape, false, {1, 1, 1, 0.075f * open}, 0.8f);  // On a dark wallpaper it would have no edge.
        }
        // While it opens or closes, nothing may stick out of it.
        const D2D_RECT_F inside{-w / 2, -2, w / 2, h - 1};
        pen.t->PushAxisAlignedClip(&inside, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        auto part = [&](Mode mode, auto paint) {
            const float a = m_alpha[mode] * m_alpha[mode] * (3 - 2 * m_alpha[mode]);
            if (a <= 0.004f) {
                return;
            }
            // It comes a bit closer while it appears.
            const float k = 0.94f + 0.06f * a;
            D2D1_MATRIX_3X2_F closer = at;
            closer._11 = closer._22 = s * k;
            pen.t->SetTransform(&closer);
            paint(a);
            pen.t->SetTransform(&at);
        };
        part(kVolume, [&](float a) { PaintVolume(pen, a); });
        part(kPower, [&](float a) { PaintPower(pen, a); });
        part(kDevice, [&](float a) { PaintDevice(pen, a, now); });
        part(kFocus, [&](float a) { PaintFocus(pen, a); });
        part(kTimer, [&](float a) { PaintTimer(pen, a); });
        part(kSmallCard, [&](float a) { PaintSmallCard(pen, a, now); });
        part(kCard, [&](float a) { PaintCard(pen, a, now); });
        part(kOpenTimer, [&](float a) { PaintOpenTimer(pen, a); });
        part(kOpenMixer, [&](float a) { PaintMixer(pen, a); });
        part(kOpenDay, [&](float a) { PaintDay(pen, a); });
        part(kOpenSong, [&](float a) { PaintSong(pen, a, now); });
        if (m_art > 0.004f) {
            PaintArt(pen, m_art, now, s);
        }
        if (HasDots()) {
            // Someone listens, or looks.
            // On a card it's above the buttons, and next to the cross.
            const bool carded = m_mode == kCard;
            const float x = w / 2 - 11 - (carded ? (card.onClose ? 25.0f : 9.0f) : 13.0f) * open, y = Mix(bar / 2, carded ? 10.0f : 17.0f, open);
            const bool both = !status.microphone.empty() && !status.camera.empty();
            if (!status.camera.empty()) {
                pen.Dot(x, y - (both ? 4 : 0), 3, {0.20f, 0.84f, 0.35f});
            }
            if (!status.microphone.empty()) {
                pen.Dot(x, y + (both ? 4 : 0), 3, {1.0f, 0.62f, 0.04f});
            }
        }
        pen.t->PopAxisAlignedClip();
        pen.t->SetTransform(&was);
    }

   private:
    static constexpr Color kOrange{1.0f, 0.62f, 0.04f};
    static constexpr float kPad = 22, kArt = 70, kLine = 110, kLineHalf = 128, kButtons = 141;
    static float ButtonX(int i) { return (i - 1) * 58.0f; }
    bool HasArt() const { return m_mode == kSong || m_mode == kOpenSong; }
    static Color White(float a) { return {1, 1, 1, a}; }
    static float Mix(float a, float b, float k) { return a + (b - a) * k; }

    // The color of the cover, bright enough for black.
    Color Tone() const {
        if (!song.cover) {
            return {1, 1, 1};
        }
        const float* c = song.cover->color;
        const float top = std::max({c[0], c[1], c[2], 0.05f}), up = std::max(1.0f, 0.92f / top);
        return {std::min(1.0f, c[0] * up * 0.86f + 0.14f), std::min(1.0f, c[1] * up * 0.86f + 0.14f), std::min(1.0f, c[2] * up * 0.86f + 0.14f)};
    }

    // The cover and the bars stay the same ones while it opens, so they travel.
    void PaintArt(Pen& pen, float alpha, double now, float s) {
        const float k = m_wide.x, half = Width() / 2;
        const float small = 20, side = std::max(4.0f, Mix(small, kArt, k)), left = -half + Mix(9, kPad, k), top = Mix((bar - small) / 2, kPad, k);
        const D2D_RECT_F r{left, top, left + side, top + side};
        const float round = Mix(5.5f, 15, std::clamp(k, 0.0f, 1.0f));
        const bool plays = song.playing;
        if (song.cover && song.cover->size) {
            if (m_coverOf != song.cover) {
                m_coverOf = song.cover;
                m_large = {};
                m_large.first = music::Halved(*song.cover, kArt * s, m_large.second);
                m_small = {};
                m_small.first = music::Halved(*song.cover, small * s * 1.5f, m_small.second);
            }
            const auto& use = side > small * 1.5f ? m_large : m_small;
            music::PaintPixels(pen, use.second, use.first, r, r, round, alpha);
        } else {
            pen.Fill(r, round, White(0.16f * alpha));
            music::PaintNote(pen, (r.left + r.right) / 2, (r.top + r.bottom) / 2, side * 0.92f, White(0.85f * alpha));
        }
        const Color tone = Tone();
        const float width = Mix(2.2f, 3.0f, k), gap = Mix(1.7f, 2.4f, k), most = Mix(14, 24, k), y = Mix(bar / 2, kPad + kArt / 2, k);
        constexpr int kBars = 5;
        float x = half - (HasDots() ? 14 * (1 - k) : 0) - Mix(12, kPad, k) - kBars * width - (kBars - 1) * gap;
        for (int i = 0; i < kBars; i++, x += width + gap) {
            const float high = std::max(width, most * BarHeight(i, now, plays ? loud : 0));
            pen.Fill({x, y - high / 2, x + width, y + high / 2}, width / 2, {tone.r, tone.g, tone.b, (plays ? 1.0f : 0.55f) * alpha});
        }
    }

   public:
    // Three waves of its own for each bar, so that they never repeat.
    static float BarHeight(int i, double now, float loud) {
        static const float speed[] = {7.3f, 9.7f, 6.1f, 11.2f, 8.4f}, most[] = {0.70f, 0.92f, 1.0f, 0.86f, 0.64f};
        const double t = std::fmod(now, 3600.0);
        const double wave = 0.60 + 0.30 * std::sin(t * speed[i] + i * 1.9) + 0.16 * std::sin(t * speed[(i + 2) % 5] * 1.7 + i) + 0.10 * std::sin(t * 2.3 + i * 0.7);
        return std::clamp((float)wave, 0.20f, 1.0f) * most[i] * std::clamp(loud, 0.0f, 1.0f);
    }

   private:
    void PaintSong(Pen& pen, float a, double now) {
        const float half = SizeOf(kOpenSong).w / 2, left = -half + kPad + kArt + 14, right = half - kPad - 36;
        const std::wstring title = song.title.empty() ? T(L"Muzyka") : song.title;
        const float lower = song.artist.empty() ? 11.0f : 0.0f;
        pen.Text(title, {left, kPad + 13 + lower, right, kPad + 35 + lower}, 15.5f, White(0.98f * a), true);
        pen.Text(song.artist, {left, kPad + 34, right, kPad + 54}, 13.5f, White(0.58f * a));

        const double at = dragged >= 0 ? dragged : song.Now(now);
        const bool pulled = hot == kTrack || dragged >= 0;
        const float thick = pulled ? 4.0f : 3.0f;
        pen.Fill({-kLineHalf, kLine - thick, kLineHalf, kLine + thick}, thick, White(0.22f * a));
        if (song.length > 0) {
            const float to = -kLineHalf + (float)(at / song.length) * 2 * kLineHalf;
            pen.Fill({-kLineHalf, kLine - thick, std::max(to, -kLineHalf + thick * 2), kLine + thick}, thick, White((pulled ? 1.0f : 0.88f) * a));
            pen.Text(music::TimeText(at), {-half + 12, kLine - 9, -kLineHalf - 9, kLine + 9}, 11, White(0.55f * a), false, Ui::Right);
            pen.Text(L"-" + music::TimeText(song.length - at), {kLineHalf + 9, kLine - 9, half - 8, kLine + 9}, 11, White(0.55f * a));
        }
        for (int i = 0; i < 3; i++) {
            const float x = ButtonX(i), size = (i == kPlay ? 31.0f : 28.0f) * (down == i ? 0.88f : 1.0f);
            if (hot == i || down == i) {
                pen.Dot(x, kButtons, 19, White((down == i ? 0.20f : 0.12f) * a));
            }
            glyphs::Media(pen, i == kPrevious ? -1 : i == kNext ? 1 : song.playing ? 2 : 0, x, kButtons, size, {0.97f * a, 0.97f * a, 0.97f * a});  // On black it's the same, and nothing overlaps.
        }
        MixerButton(pen, a, kButtons);
    }
    void MixerButton(Pen& pen, float a, float y) {
        if (hot == kMixer || down == kMixer) {
            pen.Dot(kMixerX, y, 16, White((down == kMixer ? 0.20f : 0.12f) * a));
        }
        const Color ink = White(0.72f * a);
        for (int i = -1; i <= 1; i++) {
            const float x = kMixerX + i * 6.0f, knob = y + (i == 0 ? 3.0f : -2.5f);
            pen.Line(x, y - 7, x, y + 7, ink, 1.5f);
            pen.Dot(x, knob, 2.7f, {0.86f * a, 0.86f * a, 0.86f * a});
        }
    }

    // ---- Timers ----

    static std::wstring TimerText(const schedule::Timer& t) { return schedule::Long(t.Left(schedule::Now()), true); }
    static void Ring(Pen& pen, const schedule::Timer& t, float x, float y, float r, float width, float a) {
        const float part = t.total ? (float)t.Left(schedule::Now()) / t.total : 0;
        pen.Arc(x, y, r, 0, 2 * glyphs::kPi, {kOrange.r, kOrange.g, kOrange.b, 0.26f * a}, width);
        if (part > 0.002f) {
            pen.Arc(x, y, r, -glyphs::kPi / 2, -glyphs::kPi / 2 + 2 * glyphs::kPi * std::min(part, 0.9999f), {kOrange.r, kOrange.g, kOrange.b, a}, width);
        }
    }
    void PaintTimer(Pen& pen, float a) {
        const float half = SizeOf(kTimer).w / 2, y = bar / 2;
        Ring(pen, timer, -half + 20, y, 7, 2.2f, a);
        pen.Text(TimerText(timer), {0, 0, half - 14, bar - 1}, 13.5f, {kOrange.r, kOrange.g, kOrange.b, a}, true, Ui::Right);
        if (timers > 1) {
            pen.Text(Format(L"+%d", timers - 1), {-half + 34, 0, 0, bar - 1}, 12, White(0.55f * a));
        }
    }
    static void PauseSign(Pen& pen, bool runs, float x, float y, float s, Color ink) {
        if (runs) {
            pen.Fill({x - 4.6f * s, y - 5.6f * s, x - 1.4f * s, y + 5.6f * s}, 1 * s, ink);
            pen.Fill({x + 1.4f * s, y - 5.6f * s, x + 4.6f * s, y + 5.6f * s}, 1 * s, ink);
        } else {
            pen.Path({{x - 3.6f * s, y - 5.8f * s}, {x + 6 * s, y}, {x - 3.6f * s, y + 5.8f * s}}, true, ink, 0);
        }
    }
    static void StopSign(Pen& pen, float x, float y, float s, Color ink) {
        pen.Line(x - 4.4f * s, y - 4.4f * s, x + 4.4f * s, y + 4.4f * s, ink, 1.8f * s);
        pen.Line(x - 4.4f * s, y + 4.4f * s, x + 4.4f * s, y - 4.4f * s, ink, 1.8f * s);
    }
    void PaintOpenTimer(Pen& pen, float a) {
        const float half = SizeOf(kOpenTimer).w / 2, left = -half + 26;
        pen.Text(timer.name.empty() ? T(L"Minutnik") : timer.name, {left, 16, 80, 36}, 13.5f, White(0.60f * a));
        pen.Text(TimerText(timer), {left - 1, 34, 90, 88}, 42, {kOrange.r, kOrange.g, kOrange.b, a});
        for (int i = 0; i < 2; i++) {
            const float x = i ? 158 : 110, more = (down == kPause + i ? 0.14f : hot == kPause + i ? 0.07f : 0);
            pen.Dot(x, 52, 21, i ? White((0.17f + more) * a) : Color{kOrange.r, kOrange.g, kOrange.b, (0.24f + more) * a});
            i ? StopSign(pen, x, 52, 1.25f, White(0.95f * a)) : PauseSign(pen, timer.Running(), x, 52, 1.35f, {kOrange.r, kOrange.g, kOrange.b, a});
        }
    }
    void PaintBubble(Pen& pen, double, const D2D1_MATRIX_3X2_F& at, float s) {
        const D2D_RECT_F b = Bubble();
        const float a = std::clamp((m_bubble.x - 0.4f) / 0.6f, 0.0f, 1.0f);
        if (b.right <= b.left) {
            return;
        }
        const float w = b.right - b.left, h = b.bottom;
        D2D1_MATRIX_3X2_F own = at;
        own._31 += (b.left + w / 2) * s;
        own._32 += (pill ? 2.5f : 0) * s;
        pen.t->SetTransform(&own);
        auto shape = pill ? Rounded(-w / 2, 0, w / 2, h, h / 2) : Outline(w, h, 6, 13);
        for (auto& p : shape) {
            p.y = p.y <= 0.01f && !pill ? -2 : p.y;
        }
        pen.Path(shape, true, {0, 0, 0}, 0);
        const D2D_RECT_F inside{-w / 2, 0, w / 2, h};
        pen.t->PushAxisAlignedClip(&inside, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        const float wide = std::clamp(m_bubbleWide.x, 0.0f, 1.0f), y = h / 2;
        const Color orange{kOrange.r, kOrange.g, kOrange.b, a};
        if (wide > 0.01f) {
            for (int i = 0; i < 2; i++) {
                const float x = -w / 2 + 21 + i * 30.0f, more = (down == kPause + i ? 0.16f : hot == kPause + i ? 0.08f : 0);
                pen.Dot(x, y, 12, i ? White((0.18f + more) * wide * a) : Color{kOrange.r, kOrange.g, kOrange.b, (0.26f + more) * wide * a});
                i ? StopSign(pen, x, y, 0.80f, White(0.95f * wide * a)) : PauseSign(pen, m_bubbleTimer.Running(), x, y, 0.85f, {kOrange.r, kOrange.g, kOrange.b, wide * a});
            }
        }
        const float size = 13 + 4 * wide;
        pen.Text(TimerText(m_bubbleTimer), {-w / 2 + 66 * wide, 0, w / 2 - 12 * wide, h - 1}, size, orange, true, wide > 0.5f ? Ui::Right : Ui::Center);
        pen.t->PopAxisAlignedClip();
        pen.t->SetTransform(&at);
    }

    // ---- Cards ----

    static constexpr Color kGreen{0.20f, 0.84f, 0.35f};
    void PaintPicture(Pen& pen, const D2D_RECT_F& r, float a) {
        if (card.art) {
            card.art(pen, r, a);
            return;
        }
        if (!card.picture) {
            return;
        }
        // Only as a whole, so it comes in with what's around it.
        ComPtr<ID2D1Layer> layer;
        const bool fades = a < 0.996f && SUCCEEDED(pen.t->CreateLayer(nullptr, &layer));
        if (fades) {
            D2D1_LAYER_PARAMETERS how{};
            how.contentBounds = {-1e6f, -1e6f, 1e6f, 1e6f};
            how.maskTransform = {{{1, 0, 0, 1, 0, 0}}};
            how.opacity = a;
            pen.t->PushLayer(&how, layer.Get());
        }
        if (m_cardPicture != card.picture) {
            m_cardPicture = card.picture;
            m_cardIcons.Clear();
        }
        m_cardIcons.Begin();
        m_cardIcons.Paint(pen, card.picture, r, Look());
        if (fades) {
            pen.t->PopLayer();
        }
    }
    // Icons look like they do in the dock. What's behind them here is always black.
    GlassLook Look() {
        GlassLook look = GlassLook::Now();
        look.dark = true;
        if (look.style != m_look.style || look.tint.r != m_look.tint.r || look.tint.g != m_look.tint.g || look.tint.b != m_look.tint.b) {
            m_look = look;
            m_icons.Clear(), m_cardIcons.Clear();
        }
        return look;
    }
    static void RingOf(Pen& pen, float x, float y, float r, float width, float part, Color c, float a) {
        pen.Arc(x, y, r, 0, 2 * glyphs::kPi, {c.r, c.g, c.b, 0.26f * a}, width);
        if (part > 0.004f) {
            pen.Arc(x, y, r, -glyphs::kPi / 2, -glyphs::kPi / 2 + 2 * glyphs::kPi * std::min(part, 0.9999f), {c.r, c.g, c.b, a}, width);
        }
    }
    static Color Blue() { return {0.17f, 0.44f, 0.96f}; }
    void PaintCard(Pen& pen, float a, double now) {
        const auto& l = m_layout;
        if (card.paint) {
            card.paint(pen, l.w, l.h, a, now);
        } else {
            PaintPicture(pen, l.picture, a);
            const float under = card.onClose && hovered && l.buttons.empty() ? 12.0f : 0.0f;
            pen.Text(card.title, {l.title.left, l.title.top, l.title.right - under, l.title.bottom}, 15.5f, White(0.98f * a), true);
            std::wstring text = l.shown;
            if (card.since != 0) {
                text += (text.empty() ? L"" : L", ") + island_cards::Clock(now - card.since);
            }
            pen.Text(text, l.text, 13, White(0.62f * a), false, Ui::Left, l.wraps);
            if (card.ring >= 0) {
                const float x = (l.ring.left + l.ring.right) / 2, y = (l.ring.top + l.ring.bottom) / 2;
                RingOf(pen, x, y, 14.5f, 3, card.ring / 100.0f, card.ring <= 20 ? Color{1.0f, 0.27f, 0.23f} : kGreen, a);
                pen.Text(Format(L"%d", card.ring), {x - 16, y - 9, x + 16, y + 8.5f}, card.ring > 99 ? 9.5f : 11.0f, White(0.96f * a), true, Ui::Center);
            }
            if (card.progress >= 0) {
                pen.Fill(l.bar, 2.5f, White(0.20f * a));
                const float to = l.bar.left + (l.bar.right - l.bar.left) * std::clamp(m_progress, 0.0f, 1.0f);
                if (m_progress > 0.002f) {
                    pen.Fill({l.bar.left, l.bar.top, std::max(to, l.bar.left + 5), l.bar.bottom}, 2.5f, {Blue().r, Blue().g, Blue().b, a});
                }
                pen.Text(card.note, l.note, 13, White(0.80f * a), false, Ui::Right);
            }
            for (size_t i = 0; i < l.buttons.size() && i < card.buttons.size(); i++) {
                const auto& b = card.buttons[i];
                const int part = kCardButton + (int)i;
                const D2D_RECT_F& r = l.buttons[i];
                const float more = down == part ? 0.14f : hot == part ? 0.07f : 0, x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
                const Color blue = Blue(), full = b.red ? Color{0.92f, 0.23f, 0.21f, a} : Color{blue.r + more, blue.g + more, blue.b, a};
                pen.Fill(r, kCardRound, b.accent || b.red ? full : White((0.20f + more) * a));
                const float text = b.sign && !b.text.empty() ? 9.0f : 0.0f;
                if (b.sign) {
                    // Signs are of parts that overlap, so they can't be seen through.
                    const float v = 0.96f * a;
                    const Color ink = b.accent || b.red ? White(a) : b.sign == IslandCard::kMicrophoneOff ? Color{1.0f * a, 0.36f * a, 0.33f * a} : Color{v, v, v};
                    island_cards::PaintSign(pen, b.sign, b.text.empty() ? x : r.left + 20, y, ink);
                }
                pen.Text(b.text, {r.left + 6 + 2 * text, r.top, r.right - 6, r.bottom - 1.5f}, 14, White(0.96f * a), true, Ui::Center);
            }
        }
        if (card.onClose && hovered) {
            const D2D_RECT_F r = l.Cross();
            const float x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
            pen.Dot(x, y, 8.5f, White((down == kCardClose ? 0.34f : hot == kCardClose ? 0.26f : 0.16f) * a));
            pen.Line(x - 2.8f, y - 2.8f, x + 2.8f, y + 2.8f, White(0.85f * a), 1.4f);
            pen.Line(x - 2.8f, y + 2.8f, x + 2.8f, y - 2.8f, White(0.85f * a), 1.4f);
        }
    }
    static constexpr float kCardRound = 17;
    void PaintSmallCard(Pen& pen, float a, double now) {
        const float half = SizeOf(kSmallCard).w / 2, y = bar / 2;
        float left = -half + 14;
        if (card.picture || card.art) {
            const float wide = card.art ? 20 * card.artWidth / island_cards::kPicture : 20;
            PaintPicture(pen, {-half + 10, y - 10, -half + 10 + wide, y + 10}, a);
            left = -half + 10 + wide + 8;
        }
        float right = half - 13;
        if (card.progress >= 0) {
            RingOf(pen, right - 7, y, 7, 2.4f, m_progress, Blue(), a);
            right -= 22;
        } else if (const std::wstring says = card.since != 0 ? island_cards::Clock(now - card.since) : card.ring >= 0 ? Format(L"%d%%", card.ring) : card.note; !says.empty()) {
            const float room = Ui::Width(says, 13, true) + 4;
            pen.Text(says, {right - room - 20, 0, right, bar - 1}, 13, {kGreen.r, kGreen.g, kGreen.b, a}, true, Ui::Right);
            right -= room + 6;
        }
        pen.Text(card.brief.empty() ? card.title : card.brief, {left, 0, right, bar - 1}, 13, White(0.96f * a), true);
    }
    void PaintCardBubble(Pen& pen, const D2D1_MATRIX_3X2_F& at, float s) {
        const D2D_RECT_F b = CardBubble();
        const float a = std::clamp((m_cardBubble.x - 0.4f) / 0.6f, 0.0f, 1.0f), w = b.right - b.left, h = b.bottom;
        if (w <= 0) {
            return;
        }
        D2D1_MATRIX_3X2_F own = at;
        own._31 += (b.left + w / 2) * s;
        own._32 += (pill ? 2.5f : 0) * s;
        pen.t->SetTransform(&own);
        auto shape = pill ? Rounded(-w / 2, 0, w / 2, h, std::min(w, h) / 2) : Outline(w, h, 6, 13);
        for (auto& p : shape) {
            p.y = p.y <= 0.01f && !pill ? -2 : p.y;
        }
        pen.Path(shape, true, {0, 0, 0}, 0);
        const float y = h / 2, r = cardHovered ? 11.0f : 10.0f;
        if (a > 0.01f) {
            if (card.progress >= 0) {
                RingOf(pen, 0, y, 7, 2.4f, m_progress, Blue(), a);
            } else if (card.picture || (card.art && card.artWidth <= island_cards::kPicture)) {
                PaintPicture(pen, {-r, y - r, r, y + r}, a);
            } else {
                pen.Dot(0, y, 4.5f, {kGreen.r, kGreen.g, kGreen.b, a});
            }
        }
        pen.t->SetTransform(&at);
    }

    // ---- Focus and the mixer ----

    void PaintFocus(Pen& pen, float a) {
        const float half = SizeOf(kFocus).w / 2, y = bar / 2;
        const Color violet{0.62f, 0.52f, 1.0f, a};
        glyphs::Moon(pen, -half + 21, y, 16, focusOn ? violet : White(0.7f * a));
        pen.Text(T(L"Skupienie"), {-half + 38, 0, half, bar - 1}, 13, White(0.96f * a), true);
        pen.Text(focusOn ? T(L"Włączone") : T(L"Wyłączone"), {0, 0, half - 14, bar - 1}, 13, focusOn ? violet : White(0.55f * a), true, Ui::Right);
    }
    void PaintMixer(Pen& pen, float a) {
        const float half = SizeOf(kOpenMixer).w / 2;
        const GlassLook look = Look();
        m_icons.Begin();
        for (int i = 0; i < (int)apps.size() && i < 8; i++) {
            const MixerApp& app = apps[i];
            const float y = RowY(i), x = -half + 32;
            if (hot == kRowMute + i) {
                pen.Fill({x - 16, y - 15, x + 16, y + 15}, 9, White(0.12f * a));
            }
            if (i == 0 || app.key.empty() || i >= (int)icons.size() || !icons[i] || !m_icons.Paint(pen, icons[i], {x - 12, y - 12, x + 12, y + 12}, look)) {
                glyphs::Speaker(pen, x, y, 17, White((app.muted ? 0.45f : 0.92f) * a), app.volume, app.muted);
            }
            pen.Text(app.name, {-half + 54, y - 15, kRowLeft - 12, y + 14}, 13, White((app.muted ? 0.45f : 0.95f) * a), i == 0);
            const float to = kRowLeft + (kRowRight - kRowLeft) * std::clamp(app.volume, 0.0f, 1.0f), thick = hot == kRowTrack + i || down == kRowTrack + i ? 4.2f : 3.0f;
            pen.Fill({kRowLeft, y - thick, kRowRight, y + thick}, thick, White(0.22f * a));
            if (app.volume > 0.004f) {
                pen.Fill({kRowLeft, y - thick, std::max(to, kRowLeft + 2 * thick), y + thick}, thick, White((app.muted ? 0.35f : 0.95f) * a));
            }
            pen.Text(app.muted ? std::wstring(L"—") : Format(L"%d%%", (int)std::lround(app.volume * 100)), {kRowRight + 6, y - 14, half - 16, y + 14}, 12, White(0.60f * a), false, Ui::Right);
        }
    }
    static std::vector<D2D1_POINT_2F> Rounded(float l, float t, float r, float b, float round) {
        std::vector<D2D1_POINT_2F> all;
        const float x[4] = {l + round, r - round, r - round, l + round}, y[4] = {t + round, t + round, b - round, b - round};
        for (int c = 0; c < 4; c++) {
            for (int i = 0; i <= 14; i++) {
                const float turn = glyphs::kPi + c * glyphs::kPi / 2 + i * glyphs::kPi / 28;
                all.push_back({x[c] + round * std::cos(turn), y[c] + round * std::sin(turn)});
            }
        }
        return all;
    }

    void PaintVolume(Pen& pen, float a) {
        const float half = SizeOf(kVolume).w / 2, y = bar / 2;
        const bool quiet = status.muted || status.volume <= 0;
        glyphs::Speaker(pen, -half + 21, y, 17, White(0.96f * a), status.volume, status.muted);
        pen.Text(status.muted ? T(L"Wyciszone") : T(L"Głośność"), {-half + 38, 0, 10, bar - 1}, 13, White(0.96f * a), true);
        const float left = half - 14 - 108, right = half - 14, to = left + (right - left) * std::clamp(status.volume, 0.0f, 1.0f);
        pen.Fill({left, y - 2.6f, right, y + 2.6f}, 2.6f, White(0.24f * a));
        if (!quiet) {
            pen.Fill({left, y - 2.6f, std::max(to, left + 5.2f), y + 2.6f}, 2.6f, White(a));
        }
    }

    void PaintPower(Pen& pen, float a) {
        const float half = SizeOf(kPower).w / 2, y = bar / 2;
        const Color tone = lowPower ? Color{1.0f, 0.27f, 0.23f, a} : Color{0.20f, 0.84f, 0.35f, a};
        pen.Text(lowPower ? T(L"Słaba bateria") : T(L"Ładowanie"), {-half + 16, 0, 40, bar - 1}, 13, White(0.96f * a), true);
        pen.Text(Format(L"%d%%", std::max(0, status.battery)), {20, 0, half - 46, bar - 1}, 13, tone, true, Ui::Right);
        // Its own battery, filled with the color.
        const float left = half - 40, right = half - 16;
        pen.Fill({left, y - 6, right, y + 6}, 4, {tone.r, tone.g, tone.b, 0.35f * a});
        pen.Fill({left, y - 6, left + std::max(6.0f, (right - left) * std::clamp(status.battery / 100.0f, 0.0f, 1.0f)), y + 6}, 4, tone);
        pen.Fill({right + 1.4f, y - 2.4f, right + 3.2f, y + 2.4f}, 1, {tone.r, tone.g, tone.b, 0.6f * a});
        if (!lowPower) {
            const float x = (left + right) / 2;
            pen.Path({{x + 1.6f, y - 4.4f}, {x - 2.9f, y + 0.7f}, {x - 0.3f, y + 0.7f}, {x - 1.6f, y + 4.4f}, {x + 2.9f, y - 0.7f}, {x + 0.3f, y - 0.7f}}, true, White(a), 0);
        }
    }

   public:
    static bool IsHeadphones(const std::wstring& name) {
        for (PCWSTR part : {L"headphone", L"headset", L"earphone", L"słuchawk", L"zestaw słuch", L"buds", L"airpods", L"hands-free", L"wh-1000", L"wf-1000", L"arctis", L"hyperx cloud"}) {
            if (StrStrIW(name.c_str(), part)) {
                return true;
            }
        }
        return false;
    }
    // "Słuchawki (WH-1000XM5)" to what's in there, as the picture tells the rest.
    static std::wstring ShortName(const std::wstring& name) {
        const size_t from = name.find(L'('), to = name.rfind(L')');
        return from != std::wstring::npos && to != std::wstring::npos && to > from + 2 ? name.substr(from + 1, to - from - 1) : name;
    }

    // Six weeks at most: the days of a month, with 0 for what's before its first one.
    static std::vector<int> Month(int year, int month, int firstOfWeek) {
        SYSTEMTIME t{};
        t.wYear = (WORD)year, t.wMonth = (WORD)month, t.wDay = 1;
        FILETIME f;
        SystemTimeToFileTime(&t, &f);
        FileTimeToSystemTime(&f, &t);
        const int before = (t.wDayOfWeek - (firstOfWeek + 1) % 7 + 7) % 7;  // Windows counts from Monday here, and from Sunday there.
        const int days = month == 2 ? (year % 4 == 0 && (year % 100 || year % 400 == 0) ? 29 : 28) : month == 4 || month == 6 || month == 9 || month == 11 ? 30 : 31;
        std::vector<int> all(before, 0);
        for (int i = 1; i <= days; i++) {
            all.push_back(i);
        }
        return all;
    }

   private:
    void PaintDevice(Pen& pen, float a, double now) {
        const float half = SizeOf(kDevice).w / 2, x = -half + 21, y = bar / 2;
        const Color ink = White(0.96f * a);
        if (IsHeadphones(device)) {
            pen.Arc(x, y + 0.5f, 6.4f, -3.14159265f, 0, ink, 1.6f);
            pen.Fill({x - 7.6f, y + 0.2f, x - 3.9f, y + 6.8f}, 1.8f, ink);
            pen.Fill({x + 3.9f, y + 0.2f, x + 7.6f, y + 6.8f}, 1.8f, ink);
        } else {
            glyphs::Speaker(pen, x, y, 17, ink, 1, false);
        }
        pen.Text(ShortName(device), {-half + 38, 0, half - 40, bar - 1}, 13, ink, true);
        // It looks for them for a moment, and then they're there.
        const float t = (float)(now - deviceSince), done = std::clamp((t - 1.1f) / 0.18f, 0.0f, 1.0f);
        if (done < 1) {
            for (int i = 0; i < 8; i++) {
                const float turn = i * glyphs::kPi / 4, late = std::fmod(t * 1.1f * 8 - i + 80, 8.0f) / 8;
                pen.Line(half - 22 + std::sin(turn) * 3.6f, y - std::cos(turn) * 3.6f, half - 22 + std::sin(turn) * 6.8f, y - std::cos(turn) * 6.8f, White((0.18f + 0.72f * (1 - late)) * a * (1 - done)), 1.6f);
            }
        }
        if (done > 0) {
            const float k = 0.6f + 0.4f * done;
            pen.Dot(half - 22, y, 8 * k, {0.20f, 0.84f, 0.35f, a * done});
            pen.Path({{half - 22 - 3.6f * k, y + 0.2f * k}, {half - 22 - 1.1f * k, y + 2.8f * k}, {half - 22 + 3.6f * k, y - 2.8f * k}}, false, White(a * done), 1.7f);
        }
    }

    void PaintDay(Pen& pen, float a) {
        const float half = SizeOf(kOpenDay).w / 2, left = -half + 26;
        SYSTEMTIME t;
        GetLocalTime(&t);
        WCHAR time[32] = L"", day[64] = L"", date[64] = L"", month[64] = L"";
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &t, nullptr, time, ARRAYSIZE(time));
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &t, L"dddd", day, ARRAYSIZE(day), nullptr);
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &t, L"d MMMM", date, ARRAYSIZE(date), nullptr);
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &t, L"LLLL", month, ARRAYSIZE(month), nullptr);
        if (!month[0] || month[0] == L'L') {
            GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &t, L"MMMM", month, ARRAYSIZE(month), nullptr);
        }
        CharUpperBuffW(day, 1), CharUpperBuffW(month, 1);
        const Color red{1.0f, 0.30f, 0.27f, a};
        const float size = std::min(38.0f, 38 * 146 / std::max(146.0f, Ui::Width(time, 38, true)));
        pen.Text(day, {left, 28, left + 160, 48}, 13.5f, red, true);
        pen.Text(time, {left - 2, 47, left + 160, 95}, size, White(0.98f * a), true);
        pen.Text(date, {left, 95, left + 160, 115}, 14, White(0.62f * a));
        music::PaintNote(pen, left + 7, 135, 15, White(0.38f * a));
        pen.Text(T(L"Nic nie gra"), {left + 20, 125, left + 160, 144}, 12.5f, White(0.38f * a));
        MixerButton(pen, a, 148);

        DWORD first = 0;
        GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IFIRSTDAYOFWEEK | LOCALE_RETURN_NUMBER, (PWSTR)&first, sizeof(first) / sizeof(WCHAR));
        const float step = 24, x0 = half - 24 - 7 * step + step / 2;
        pen.Text(month, {x0 - 8, 16, x0 + 7 * step, 34}, 12.5f, red, true);
        for (int i = 0; i < 7; i++) {
            WCHAR name[16] = L"";
            GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SSHORTESTDAYNAME1 + (first + i) % 7, name, ARRAYSIZE(name));
            CharUpperBuffW(name, 1);
            pen.Text(name, {x0 + i * step - 12, 34, x0 + i * step + 12, 50}, 10, White(0.42f * a), true, Ui::Center);
        }
        const auto days = Month(t.wYear, t.wMonth, (int)first);
        const float row = days.size() > 35 ? 16.6f : 19;
        for (size_t i = 0; i < days.size(); i++) {
            const float x = x0 + (i % 7) * step, y = 59 + (i / 7) * row;
            if (!days[i]) {
                continue;
            }
            const bool today = days[i] == t.wDay;
            if (today) {
                pen.Dot(x, y, 9.2f, red);
            }
            pen.Text(Format(L"%d", days[i]), {x - 12, y - 9, x + 12, y + 8.4f}, 11, White((today ? 1.0f : 0.84f) * a), today, Ui::Center);
        }
    }

    Mode m_mode = kIdle;
    Spring m_w{184}, m_h{30}, m_open, m_wide, m_bump, m_bubble, m_bubbleWide;
    schedule::Timer m_bubbleTimer;
    GlassIcons m_icons, m_cardIcons;
    GlassLook m_look;
    IslandCard card;  // What it shows.
    island_cards::Layout m_layout;
    std::shared_ptr<IconImage> m_cardPicture;
    Spring m_cardBubble;
    float m_progress = -1;
    float m_alpha[kModes] = {1}, m_art = 0, m_since = 1;
    std::shared_ptr<const Cover> m_coverOf;
    std::pair<UINT, std::vector<uint32_t>> m_large, m_small;
};
