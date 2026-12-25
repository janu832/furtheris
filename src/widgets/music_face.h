// What the music on the desktop looks like. It's drawn on any target, so it can
// be tested without a window.
#pragma once
#include "clock_face.h"
#include "cover_art.h"

namespace music_face {

enum Look { kCard, kCover, kDisc, kBar, kSquare, kWide, kPoster, kLooks };
// These are in the colors of the cover, and not of what's behind them.
inline bool IsPainted(int look) { return look >= kSquare; }
enum Part { kPrevious, kPlay, kNext, kTrack, kParts };

}  // namespace music_face

class MusicFace {
   public:
    SIZE Size() const { return {(LONG)std::ceil(m_width + 2 * m_margin), (LONG)std::ceil(m_height + 2 * m_margin)}; }
    D2D_RECT_F Content() const { return {m_margin, m_margin, m_margin + m_width, m_margin + m_height}; }
    bool Moves() const { return false; }

    // Returns 0 if nothing changed, 1 for another picture, 2 for another size.
    int Set(const Music& source, float scale, int hot, int down) {
        const Settings& s = g_settings;
        const float h = std::round(s.musicSize * scale);
        const bool dark = IsDark(), sized = h != m_h || s.musicLook != m_look, first = m_serial == 0;
        const unsigned serial = source.Serial();
        int change = sized ? 2 : 0;
        if (serial != m_serial) {
            m_serial = serial;
            const auto cover = m_song.cover;
            m_song = source.Get();
            m_paint = true;
            m_newCover |= first || cover != m_song.cover;
            change = std::max(change, 1);
        }
        if (sized || dark != m_dark || s.musicTint != m_tint || s.language != m_language) {
            m_h = h, m_look = s.musicLook, m_scale = scale, m_dark = dark, m_tint = s.musicTint, m_language = s.language;
            Measure();
            m_paint = m_newCover = true;
            change = std::max(change, 1);
        }
        // The line only moves when it's another pixel, or another second is shown.
        const double at = m_song.Now(Seconds());
        const float part = m_song.length > 0 ? (float)(at / m_song.length) : 0;
        const D2D_RECT_F track = Track();
        const float length = m_look == music_face::kDisc ? m_width * glyphs::kPi : track.right - track.left;
        const int step = (int)(part * length), second = m_look != music_face::kCover && m_look != music_face::kDisc && m_look != music_face::kBar ? (int)at : 0;
        if (step != m_step || second != m_second || hot != m_hot || down != m_down || change) {
            m_step = step, m_second = second, m_hot = hot, m_down = down;
            m_part = part;
            m_live = true;
            change = std::max(change, 1);
        }
        return change;
    }

    void Lost() {
        m_ink.Reset();
        m_art.Reset();
        m_over.Reset();
        m_mood.Reset();
        m_paint = m_newCover = m_live = true;
    }

    // The part at a point, or -1.
    int PartAt(float x, float y) const {
        using namespace music_face;
        for (int i = kPrevious; i <= kNext; i++) {
            const D2D_RECT_F r = Button(i);
            if (r.right > r.left && std::hypot(x - (r.left + r.right) / 2, y - (r.top + r.bottom) / 2) < (r.right - r.left) / 2 * 1.12f) {
                return i;
            }
        }
        const D2D_RECT_F t = Track();
        const float reach = std::max(7 * m_scale, m_h * 0.05f);
        return m_song.seekable && t.right > t.left && x >= t.left - reach && x <= t.right + reach && y >= t.top - reach && y <= t.bottom + reach ? kTrack : -1;
    }
    // The time in the song at a point of the line.
    double TimeAt(float x) const {
        const D2D_RECT_F t = Track();
        return m_song.length * std::clamp((x - t.left) / std::max(1.0f, t.right - t.left), 0.0f, 1.0f);
    }
    bool OnCorner(float x, float y) const {
        const D2D_RECT_F c = Content();
        return PartAt(x, y) < 0 && std::hypot(x - (c.right - CornerInset()), y - (c.bottom - CornerInset())) < 15 * m_scale;
    }

    // `hover` shows how it can be made bigger, 0..1.
    void Draw(GlassPainter& painter, ID3D11Device* device, ID3D11DeviceContext* context, ID3D11RenderTargetView* target, const RECT& area,
              const Backdrops& back, float hover, float opacity) {
        using namespace music_face;
        const float w = (float)Size().cx, h = (float)Size().cy, s = m_scale;
        const D2D_RECT_F whole{0, 0, w, h}, content = Content();
        if (m_newCover) {
            m_newCover = false;
            m_art.Paint(device, w, h, [&](Pen& pen) { PaintArt(pen); });
            if (IsPainted(m_look)) {
                m_mood.Paint(device, w, h, [&](Pen& pen) {
                    // The middle of it, if it isn't square.
                    const std::vector<uint32_t> colors = music::Mood(m_song.cover.get());
                    const float side = std::max(m_width, m_height), x = (w - side) / 2, y = (h - side) / 2;
                    music::PaintPixels(pen, colors, 48, {x, y, x + side, y + side}, whole, 0);
                });
            } else {
                m_mood.Reset();
            }
        }
        if (m_paint) {
            m_paint = false;
            m_ink.Paint(device, w, h, [&](Pen& pen) { PaintInk(pen); });
        }
        if (m_live) {
            m_live = false;
            m_over.Paint(device, w, h, [&](Pen& pen) { PaintLive(pen); });
        }
        const float bend = g_settings.refraction / 100;
        GlassStyle style = Popup::FrostedGlass(s, m_dark);
        Tint(style);
        style.shadow = 0.38f;

        painter.Begin(context, target, area, m_dark);
        if (m_look == kCover) {
            // The cover is behind the glass, so that's what the glass bends.
            const float r = m_h * 0.17f;
            style.corner = 2;  // As round as the cover.
            style.radius = r, style.bevel = m_h * 0.05f, style.depth = m_h * 0.10f * bend, style.blur = m_h * 0.05f;
            painter.Glass(content, style, back.sharp, m_margin * 0.9f, opacity);
            painter.Picture(whole, m_art.view.Get(), opacity);
            Backdrop art;
            art.view = m_art.view.Get();
            art.uvMatrix[0] = 1 / w, art.uvMatrix[3] = 1 / h;
            const D2D_RECT_F panel = Panel();
            style.corner = GlassStyle().corner;
            style.radius = m_h * 0.12f, style.bevel = m_h * 0.075f, style.depth = m_h * 0.15f * bend, style.blur = m_h * 0.030f;
            style.shadow = 0.22f, style.highlight = 1.15f;
            const float calm[4] = {0.05f, 0.055f, 0.07f, m_song.cover ? 0.34f : 0.12f};
            std::copy(calm, calm + 4, style.tint);
            if (art.view) {
                painter.Glass(panel, style, art, m_h * 0.05f, opacity);
            }
        } else if (IsPainted(m_look)) {
            const float u = Unit();
            Backdrop mood;
            mood.view = m_mood.view.Get();
            mood.uvMatrix[0] = 1 / w, mood.uvMatrix[3] = 1 / h;
            style.radius = 27 * u, style.bevel = 13 * u, style.depth = 20 * u * bend, style.blur = 2 * u;
            style.highlight = 0.85f;
            if (!m_tint) {
                const float calm[4] = {0.05f, 0.055f, 0.07f, 0.10f};
                std::copy(calm, calm + 4, style.tint);
            }
            painter.Glass(content, style, mood, m_margin * 0.9f, opacity);
            painter.Picture(whole, m_art.view.Get(), opacity);
        } else {
            const float across = m_look == kDisc ? m_width : m_height;
            style.radius = m_look == kDisc || m_look == kBar ? m_height / 2 : m_h * 0.20f;
            style.corner = m_look == kDisc || m_look == kBar ? 2 : style.corner;
            style.bevel = across * (m_look == kDisc ? 0.105f : 0.10f);
            style.depth = across * 0.17f * bend;
            style.blur = across * (m_look == kDisc ? 0.022f : 0.05f);
            style.highlight = m_look == kDisc ? 1.25f : 1.0f;
            painter.Glass(content, style, back.sharp, m_margin * 0.9f, opacity);
            painter.Picture(whole, m_art.view.Get(), opacity);
        }
        painter.Picture(whole, m_ink.view.Get(), opacity);
        painter.Picture(whole, m_over.view.Get(), opacity);
        if (hover > 0.01f) {
            const float r = 5.5f * s, x = content.right - CornerInset(), y = content.bottom - CornerInset();
            painter.Solid({x - r - 1.5f * s, y - r - 1.5f * s, x + r + 1.5f * s, y + r + 1.5f * s}, r + 1.5f * s, 0, 0, 0, 0.28f * hover * opacity);
            painter.Solid({x - r, y - r, x + r, y + r}, r, 1, 1, 1, 0.95f * hover * opacity);
        }
        painter.End();
    }

   private:
    // The painted ones are drawn like at 164 pixels of height.
    float Unit() const { return m_look == music_face::kPoster ? m_h * 1.9f / 344 : m_h / 164; }

    void Measure() {
        using namespace music_face;
        if (IsPainted(m_look)) {
            const float u = Unit();
            m_margin = std::ceil(m_h * 0.2f);
            m_width = std::round((m_look == kSquare ? 164 : 344) * u);
            m_height = std::round((m_look == kPoster ? 344 : 164) * u);
            return;
        }
        m_margin = std::ceil(m_h * 0.2f);
        m_width = std::round(m_look == kCard ? m_h * 2.62f : m_look == kBar ? m_h * 2.35f : m_h * 1.45f);
        m_height = std::round(m_look == kCard ? m_h : m_look == kBar ? m_h * 0.46f : m_h * 1.45f);
        if (m_look == kCover) {
            m_h = std::round(m_h);
        }
    }
    float CornerInset() const {
        using namespace music_face;
        return IsPainted(m_look) ? 8.5f * Unit() : m_look == kDisc ? m_width * 0.146f : m_look == kBar ? m_height * 0.146f : m_look == kCard ? m_h * 0.059f : m_h * 0.05f;
    }

    void Tint(GlassStyle& style) const {
        const clock_face::Tint& tint = clock_face::kTints[m_tint];
        if (m_tint) {
            std::copy(&tint.r, &tint.r + 4, style.tint);
            return;
        }
        style.tint[3] *= m_look == music_face::kDisc ? 0.62f : 0.80f;
        if (m_song.cover) {
            // A little of the cover's color.
            for (int i = 0; i < 3; i++) {
                style.tint[i] = style.tint[i] * 0.72f + m_song.cover->color[i] * 0.28f;
            }
        }
    }
    Color Ink(float a) const {
        const bool black = m_look != music_face::kCover && !(music_face::IsPainted(m_look) && !m_tint) && (m_tint == 0 ? !m_dark : clock_face::kTints[m_tint].darkInk);
        return black ? Color{0.05f, 0.055f, 0.07f, a} : Color{1, 1, 1, a};
    }

    // ---- Where everything is ----

    D2D_RECT_F Panel() const {  // The glass on the cover.
        const D2D_RECT_F c = Content();
        const float in = m_h * 0.065f;
        return {c.left + in, c.bottom - in - m_h * 0.59f, c.right - in, c.bottom - in};
    }
    D2D_RECT_F Art() const {
        using namespace music_face;
        const D2D_RECT_F c = Content();
        if (m_look == kCover) {
            return c;
        }
        if (IsPainted(m_look)) {
            const float u = Unit(), side = (m_look == kSquare ? 78 : m_look == kWide ? 132 : 176) * u, in = (m_look == kPoster ? 24 : 16) * u;
            const float x = m_look == kPoster ? (c.left + c.right - side) / 2 : c.left + in;
            return {x, c.top + in, x + side, c.top + in + side};
        }
        const float in = m_look == kCard ? m_h * 0.11f : m_look == kBar ? m_height * 0.13f : m_width * 0.135f;
        return {c.left + in, c.top + in, c.left + (m_look == kDisc ? m_width : m_height) - in, c.bottom - in};
    }
    D2D_RECT_F Track() const {
        using namespace music_face;
        const D2D_RECT_F c = Content();
        if (m_look == kCard) {
            const float y = c.top + m_h * 0.555f, half = m_h * 0.014f;
            return {Art().right + m_h * 0.12f, y - half, c.right - m_h * 0.15f, y + half};
        }
        if (m_look == kCover) {
            const D2D_RECT_F p = Panel();
            const float y = p.top + m_h * 0.330f, half = m_h * 0.0125f;
            return {p.left + m_h * 0.09f, y - half, p.right - m_h * 0.09f, y + half};
        }
        if (m_look == kWide || m_look == kPoster) {
            const float u = Unit(), y = c.top + (m_look == kWide ? 78 : 268) * u;
            return {c.left + (m_look == kWide ? 164 : 24) * u, y - 2.2f * u, c.right - (m_look == kWide ? 20 : 24) * u, y + 2.2f * u};
        }
        return {};
    }
    D2D_RECT_F Button(int i) const {
        using namespace music_face;
        const D2D_RECT_F c = Content(), t = Track();
        if (IsPainted(m_look)) {
            const float u = Unit(), size = (i == kPlay ? 20 : 17) * u;
            if (m_look == kSquare) {
                const float x1 = c.right - 33 * u, y1 = c.top + 33 * u, half = 17 * u;
                return i == kPlay ? D2D_RECT_F{x1 - half, y1 - half, x1 + half, y1 + half} : D2D_RECT_F{};
            }
            const float x1 = (t.left + t.right) / 2 + (i - 1) * (m_look == kWide ? 54 : 64) * u, y1 = c.top + (m_look == kWide ? 127 : 315) * u;
            return {x1 - size, y1 - size, x1 + size, y1 + size};
        }
        float x = (t.left + t.right) / 2, y = 0, r = m_h * (i == kPlay ? 0.125f : 0.10f), step = m_h * 0.30f;
        if (m_look == kCard) {
            y = c.top + m_h * 0.79f;
        } else if (m_look == kCover) {
            y = Panel().top + m_h * 0.465f, r = m_h * (i == kPlay ? 0.10f : 0.085f), step = m_h * 0.27f;
        } else if (m_look == kDisc) {
            x = (c.left + c.right) / 2, y = (c.top + c.bottom) / 2, r = m_width * (i == kPlay ? 0.105f : 0.075f), step = m_width * 0.215f;
        } else {
            y = (c.top + c.bottom) / 2, step = m_height * 0.62f, r = m_height * (i == kPlay ? 0.29f : 0.24f);
            x = c.right - m_height * 0.38f - step;
        }
        x += (i - 1) * step;
        return {x - r, y - r, x + r, y + r};
    }

    // ---- What's on it ----

    void PaintArt(Pen& pen) {
        using namespace music_face;
        const D2D_RECT_F r = Art();
        const float side = r.right - r.left;
        const float round = m_look == kDisc || m_look == kBar ? side / 2 : m_look == kCover ? m_h * 0.17f : IsPainted(m_look) ? (m_look == kPoster ? 18 : 14) * Unit() : m_h * 0.115f;
        if (m_look == kCard || m_look == kBar || IsPainted(m_look)) {
            for (int i = 4; i > 0; i--) {
                const float d = i * side * 0.012f;
                pen.Fill({r.left - d, r.top - d + side * 0.02f, r.right + d, r.bottom + d + side * 0.02f}, round + d, {0, 0, 0, 0.045f});
            }
        }
        const bool there = music::PaintCover(pen, m_song.cover.get(), r, round);
        if (!there) {
            pen.Fill(r, round, m_look == kCover ? Color{0.30f, 0.32f, 0.42f, 0.55f} : Ink(0.13f));
            const float y = m_look == kCover ? r.top + side * 0.29f : m_look == kDisc ? r.top + side * 0.24f : (r.top + r.bottom) / 2;
            music::PaintNote(pen, (r.left + r.right) / 2, y, side * (m_look == kCover ? 0.57f : m_look == kDisc ? 0.48f : 1), Ink(0.55f));
        }
        pen.Stroke({r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f}, round, {1, 1, 1, 0.16f}, 1);
        if (m_look == kDisc && there) {
            pen.Fill(r, round, {0, 0, 0, 0.30f});  // So that the buttons can be seen on any cover.
        }
    }

    // A long title gets smaller, and only then it's cut.
    static float Fitting(const std::wstring& text, float size, float width) {
        return size * std::clamp(width / std::max(1.0f, Ui::Width(text, size, true) * 1.02f), 0.74f, 1.0f);
    }
    void PaintInk(Pen& pen) {
        using namespace music_face;
        const D2D_RECT_F c = Content(), t = Track();
        const std::wstring title = m_song.there ? (m_song.title.empty() ? T(L"Muzyka") : m_song.title) : T(L"Nic nie gra");
        const std::wstring& artist = m_song.artist;
        if (IsPainted(m_look)) {
            const float u = Unit(), left = m_look == kSquare ? c.left + 16 * u : t.left, right = m_look == kSquare ? c.right - 14 * u : t.right;
            const float a = (m_look == kSquare ? 14.5f : m_look == kWide ? 16 : 19) * u, b = (m_look == kPoster ? 14.5f : 13) * u;
            const float top = m_look == kSquare ? c.top + 107 * u : m_look == kWide ? c.top + 18 * u : Art().bottom + 13 * u;
            const auto side = m_look == kPoster ? Ui::Center : Ui::Left;
            const float lower = artist.empty() ? b * 0.6f : 0;
            pen.Text(title, {left, top + lower, right, top + lower + a * 1.4f}, Fitting(title, a, right - left), Ink(0.98f), true, side);
            pen.Text(artist, {left, top + a * 1.34f, right, top + a * 1.34f + b * 1.4f}, b, Ink(0.72f), false, side);
            return;
        }
        if (m_look == kCard) {
            const float a = m_h * 0.15f, b = m_h * 0.115f, top = c.top + m_h * (artist.empty() ? 0.20f : 0.125f);
            pen.Text(title, {t.left, top, t.right, top + a * 1.4f}, Fitting(title, a, t.right - t.left), Ink(0.96f), true);
            pen.Text(artist, {t.left, top + a * 1.32f, t.right, top + a * 1.32f + b * 1.4f}, b, Ink(0.62f));
        } else if (m_look == kCover) {
            const D2D_RECT_F p = Panel();
            const float a = m_h * 0.105f, b = m_h * 0.082f, top = p.top + m_h * (artist.empty() ? 0.085f : 0.035f);
            pen.Text(title, {t.left, top, t.right, top + a * 1.4f}, Fitting(title, a, t.right - t.left), Ink(0.97f), true);
            pen.Text(artist, {t.left, top + a * 1.3f, t.right, top + a * 1.3f + b * 1.4f}, b, Ink(0.70f));
        } else if (m_look == kDisc) {
            const Color ink = m_song.cover ? Color{1, 1, 1, 0.97f} : Ink(0.96f);
            const float x = (c.left + c.right) / 2, y = (c.top + c.bottom) / 2 + m_width * 0.125f, a = m_width * 0.066f, b = m_width * 0.052f;
            pen.Text(title, {x - m_width * 0.32f, y, x + m_width * 0.32f, y + a * 1.4f}, Fitting(title, a, m_width * 0.64f), ink, true, Ui::Center);
            pen.Text(artist, {x - m_width * 0.27f, y + a * 1.32f, x + m_width * 0.27f, y + a * 1.32f + b * 1.4f}, b, {ink.r, ink.g, ink.b, 0.72f}, false, Ui::Center);
        } else {
            const float left = Art().right + m_height * 0.20f, right = Button(kPrevious).left - m_height * 0.08f, y = (c.top + c.bottom) / 2;
            const float a = m_height * 0.235f, b = m_height * 0.195f;
            pen.Text(title, {left, artist.empty() ? y - a * 0.7f : y - a * 1.32f, right, artist.empty() ? y + a * 0.7f : y + a * 0.08f}, Fitting(title, a, right - left), Ink(0.96f), true);
            pen.Text(artist, {left, y + a * 0.02f, right, y + a * 0.02f + b * 1.4f}, b, Ink(0.62f));
        }
    }

    // What changes all the time: the line, the times and the buttons.
    void PaintLive(Pen& pen) {
        using namespace music_face;
        const D2D_RECT_F c = Content(), t = Track();
        const Color on = m_look == kDisc && m_song.cover ? Color{1, 1, 1, 1} : Ink(1);
        const float can = m_song.there ? 1.0f : 0.35f;
        if (m_look == kDisc) {
            const float x = (c.left + c.right) / 2, y = (c.top + c.bottom) / 2, r = m_width * 0.413f, width = m_width * 0.021f, from = -glyphs::kPi / 2;
            pen.Arc(x, y, r, 0, 2 * glyphs::kPi, Ink(0.20f), width);
            if (m_part > 0) {
                pen.Arc(x, y, r, from, from + 2 * glyphs::kPi * m_part, Ink(0.95f), width);
            }
        } else if (t.right > t.left) {
            const float thick = (t.bottom - t.top) * (m_hot == kTrack || m_down == kTrack ? 0.82f : 0.5f), y = (t.top + t.bottom) / 2;
            const float at = t.left + (t.right - t.left) * m_part;
            pen.Fill({t.left, y - thick, t.right, y + thick}, thick, Ink(0.22f));
            if (m_part > 0) {
                pen.Fill({t.left, y - thick, std::max(at, t.left + 2 * thick), y + thick}, thick, Ink(0.92f));
            }
            if ((m_look == kCard || IsPainted(m_look)) && m_song.length > 0) {
                const float size = IsPainted(m_look) ? 11.5f * Unit() : m_h * 0.078f, top = t.bottom + (IsPainted(m_look) ? 4 * Unit() : m_h * 0.025f);
                pen.Text(music::TimeText(m_second), {t.left, top, t.right, top + size * 1.4f}, size, Ink(0.55f));
                pen.Text(music::TimeText(m_song.length), {t.left, top, t.right, top + size * 1.4f}, size, Ink(0.55f), false, Ui::Right);
            }
        }
        for (int i = kPrevious; i <= kNext; i++) {
            const D2D_RECT_F r = Button(i);
            if (r.right <= r.left) {
                continue;
            }
            const float x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2, radius = (r.right - r.left) / 2;
            if (m_look == kSquare) {
                pen.Dot(x, y, radius, Ink(0.22f));
            }
            if (m_song.there && (m_hot == i || m_down == i)) {
                pen.Dot(x, y, radius * 1.1f, {on.r, on.g, on.b, m_down == i ? 0.26f : 0.14f});
            }
            const float size = radius * (m_look == kSquare ? 1.05f : i == kPlay ? 1.55f : 1.45f) * (m_down == i ? 0.90f : 1);
            glyphs::Media(pen, i == kPlay ? (m_song.playing ? 2 : 0) : i - 1, x, y, size, {on.r, on.g, on.b, 0.95f * can});
        }
    }

    MusicState m_song;
    unsigned m_serial = 0;
    int m_look = -1, m_tint = 0, m_language = -1, m_hot = -1, m_down = -1, m_step = -1, m_second = -1;
    bool m_dark = false, m_paint = true, m_newCover = true, m_live = true;
    float m_h = 0, m_scale = 1, m_width = 1, m_height = 1, m_margin = 0, m_part = 0;
    Canvas m_ink, m_art, m_over, m_mood;
};
