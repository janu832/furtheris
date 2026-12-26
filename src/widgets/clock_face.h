// What the clock looks like. It's drawn on any target, so it can be tested
// without a window.
#pragma once
#include <future>

#include "../core/settings.h"
#include "../shell/popup.h"
#include "relief.h"

namespace clock_face {

enum Look { kGlass, kStacked, kDial, kCard, kLooks };

struct Tint {
    float r, g, b, a;
    bool darkInk;
};
// Clear, white, graphite, blue, violet, pink, orange, green.
inline constexpr Tint kTints[] = {
    {1.00f, 1.00f, 1.00f, 0.21f, false}, {1.00f, 1.00f, 1.00f, 0.62f, true},  {0.10f, 0.11f, 0.13f, 0.55f, false},
    {0.20f, 0.50f, 0.98f, 0.50f, false}, {0.50f, 0.36f, 0.96f, 0.50f, false}, {0.96f, 0.36f, 0.58f, 0.50f, false},
    {0.99f, 0.55f, 0.18f, 0.52f, false}, {0.22f, 0.72f, 0.46f, 0.50f, false}};
inline constexpr int kTintCount = ARRAYSIZE(kTints);
inline constexpr Color kSecond{1.0f, 0.58f, 0.16f};

inline std::wstring TimeText(const SYSTEMTIME& t) {
    WCHAR text[32] = L"";
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS | TIME_NOTIMEMARKER, &t, nullptr, text, ARRAYSIZE(text));
    return text;
}
inline std::wstring DateText(const SYSTEMTIME& t, PCWSTR format) {
    WCHAR text[96] = L"";
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &t, format, text, ARRAYSIZE(text), nullptr);
    text[0] = (WCHAR)(ULONG_PTR)CharUpperW((PWSTR)(ULONG_PTR)text[0]);
    return text;
}

}  // namespace clock_face

class ClockFace {
   public:
    // Of the window, with room for the shadow. `Content` is what's in it.
    SIZE Size() const { return {(LONG)std::ceil(m_width + 2 * m_margin), (LONG)std::ceil(m_height + 2 * m_margin)}; }
    D2D_RECT_F Content() const { return {m_margin, m_margin, m_margin + m_width, m_margin + m_height}; }

    // Works out what to show. Returns whether something changed; the size can
    // be another one then.
    bool Set(const SYSTEMTIME& t, float scale) {
        using namespace clock_face;
        const Settings& s = g_settings;
        const float h = s.clockSize * scale;
        const std::wstring time = TimeText(t), date = DateText(t, L"dddd, d MMMM");
        const int seconds = s.clockLook == kDial && s.clockSeconds ? t.wSecond : -1;
        const bool dark = IsDark();
        if (time == m_time && date == m_date && s.clockLook == m_look && s.clockTint == m_tint && s.clockDate == m_showDate &&
            h == m_h && dark == m_dark && seconds == m_seconds) {
            return false;
        }
        m_now = t;
        m_scale = scale;
        if (seconds != m_seconds) {
            m_seconds = seconds;
            m_tickAt = Seconds();
        }
        const bool digits = s.clockLook == kGlass || s.clockLook == kStacked;
        if (digits && (time != m_time || s.clockLook != m_look)) {
            std::vector<std::wstring> lines;
            if (s.clockLook == kStacked) {
                const size_t at = time.find_first_not_of(L"0123456789");
                lines = {time.substr(0, at), at == time.npos ? L"" : time.substr(at + 1)};
                if (lines[0].size() < 2) {
                    lines[0] = L"0" + lines[0];
                }
            } else {
                lines = {time};
            }
            m_next = {};
            if (s.clockLook == m_look && m_to.width) {
                // It takes a moment, and nothing on the screen should wait.
                m_next = std::async(std::launch::async, [lines] {
                    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                    Relief text = Relief::Text(lines);
                    if (SUCCEEDED(com)) {
                        CoUninitialize();
                    }
                    return text;
                });
            } else {
                m_from = {};
                m_to = Relief::Text(lines);
                m_morphAt = -10;
            }
        } else if (!digits) {
            m_from = {}, m_to = {}, m_next = {};
        }
        m_time = time, m_date = date, m_look = s.clockLook, m_tint = s.clockTint, m_showDate = s.clockDate, m_h = h, m_dark = dark;
        Measure();
        m_paint = true;
        return true;
    }

    // Whether new digits are ready, which can have another size.
    bool Ready() {
        if (!m_next.valid() || m_next.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            return false;
        }
        m_from = std::move(m_to);
        m_to = m_next.get();
        // The old digits flow into the new ones.
        const bool flows = m_from.width == m_to.width && m_from.height == m_to.height;
        m_morphAt = flows ? Seconds() : -10;
        if (!flows) {
            m_from = {};
        }
        Measure();
        m_paint = true;
        return true;
    }

    // While something in it moves.
    bool Moves() const { return Seconds() - m_morphAt < kMorph + 0.05 || (m_seconds >= 0 && Seconds() - m_tickAt < kTick + 0.05); }

    // Its colors can change with what's behind it.
    void Lost() {
        m_from = {}, m_to = {}, m_time.clear();
        m_ink.Reset();
        m_hands.Reset();
        m_paint = true;
    }

    // `hover` shows how it can be made bigger, 0..1.
    void Draw(GlassPainter& painter, ID3D11Device* device, ID3D11DeviceContext* context, ID3D11RenderTargetView* target, const RECT& area,
              const Backdrops& back, float hover, float opacity) {
        using namespace clock_face;
        const float w = (float)Size().cx, h = (float)Size().cy, s = m_scale;
        const D2D_RECT_F whole{0, 0, w, h}, content = Content();
        if (m_paint) {
            m_paint = false;
            m_ink.Paint(device, w, h, [&](Pen& pen) { PaintInk(pen); });
        }
        const bool moving = m_look == kDial && (m_seconds >= 0 || m_handsFor != m_now.wHour * 60 + m_now.wMinute || !m_hands.view);
        if (moving) {
            m_handsFor = m_now.wHour * 60 + m_now.wMinute;
            m_hands.Paint(device, w, h, [&](Pen& pen) { PaintHands(pen); });
        }
        const Tint& tint = kTints[m_tint];
        const float bend = g_settings.refraction / 100;
        GlassStyle style;
        std::copy(&tint.r, &tint.r + 4, style.tint);

        painter.Begin(context, target, area, m_dark);
        if (m_look == kGlass || m_look == kStacked) {
            const float k = m_h / Relief::kDigits;
            style.bevel = Relief::kBevel * k;
            style.depth = 38 * k * bend;
            style.dispersion = 0.16f;
            style.blur = 2.2f * k;
            style.highlight = 1.0f;
            style.shadow = 0.36f;
            const float left = (w - m_to.width * k) / 2, top = h - m_margin - m_h * (m_look == kStacked ? 2.17f : 1) - Relief::kMargin * k;
            const float t = std::clamp((float)(Seconds() - m_morphAt) / kMorph, 0.0f, 1.0f);
            ID3D11ShaderResourceView* to = m_to.View(device);
            ID3D11ShaderResourceView* from = t < 1 ? m_from.View(device) : nullptr;
            if (to) {
                painter.Relief({left, top, left + m_to.width * k, top + m_to.height * k}, style, back.sharp, from ? from : to, to,
                               from ? t * t * (3 - 2 * t) : 1, Relief::kMargin * k, opacity);
            }
            if (t >= 1 && m_from.width) {
                m_from = {};
            }
        } else if (m_look == kDial) {
            style.radius = m_width / 2;
            style.corner = 2;
            style.bevel = m_width * 0.105f;
            style.depth = m_width * 0.17f * bend;
            style.dispersion = 0.12f;
            style.blur = m_width * 0.022f;
            style.shadow = 0.42f;
            style.highlight = 1.25f;
            if (m_tint == 0) {
                const float calm[2][4] = {{0.99f, 0.99f, 1, 0.34f}, {0.05f, 0.055f, 0.07f, 0.34f}};
                std::copy(calm[m_dark], calm[m_dark] + 4, style.tint);
            }
            painter.Glass(content, style, back.sharp, m_margin * 0.9f, opacity);
        } else {
            style = Popup::FrostedGlass(s, m_dark);
            if (m_tint != 0) {
                std::copy(&tint.r, &tint.r + 4, style.tint);
            } else {
                style.tint[3] *= 0.62f;
            }
            style.radius = m_h * 0.30f;
            style.bevel = m_h * 0.13f;
            style.depth = m_h * 0.20f * bend;
            style.blur = m_h * 0.05f;
            style.shadow = 0.38f;
            painter.Glass(content, style, back.sharp, m_margin * 0.9f, opacity);
        }
        if (m_ink.view) {
            painter.Picture(whole, m_ink.view.Get(), opacity);
        }
        if (m_look == kDial && m_hands.view) {
            painter.Picture(whole, m_hands.view.Get(), opacity);
        }
        if (hover > 0.01f) {
            // A corner to pull at.
            const float r = 5.5f * s, x = content.right - CornerInset(), y = content.bottom - CornerInset();
            painter.Solid({x - r - 1.5f * s, y - r - 1.5f * s, x + r + 1.5f * s, y + r + 1.5f * s}, r + 1.5f * s, 0, 0, 0, 0.28f * hover * opacity);
            painter.Solid({x - r, y - r, x + r, y + r}, r, 1, 1, 1, 0.95f * hover * opacity);
        }
        painter.End();
    }

    // Where the corner is that makes it bigger.
    bool OnCorner(float x, float y) const {
        const D2D_RECT_F c = Content();
        return std::hypot(x - (c.right - CornerInset()), y - (c.bottom - CornerInset())) < 15 * m_scale;
    }

   private:
    // On the edge of the glass, which is round there.
    float CornerInset() const {
        return m_look == clock_face::kDial ? m_width * 0.146f : m_look == clock_face::kCard ? m_h * 0.088f : 0;
    }

    static constexpr float kMorph = 0.7f, kTick = 0.22f;

    void Measure() {
        using namespace clock_face;
        const float s = m_scale;
        m_margin = m_h * 0.24f;
        if (m_look == kGlass || m_look == kStacked) {
            m_dateSize = std::max(13 * s, m_h * (m_look == kStacked ? 0.18f : 0.165f));
            m_dateRoom = m_showDate ? m_dateSize * 1.9f : 0;
            const float k = m_h / Relief::kDigits;
            m_width = std::max(m_h, (m_to.width - 2 * Relief::kMargin) * k);
            if (m_showDate) {
                m_width = std::max(m_width, Ui::Width(m_date, m_dateSize, true) + 8 * s);
            }
            m_height = m_h * (m_look == kStacked ? 2.17f : 1) + m_dateRoom;
        } else if (m_look == kDial) {
            m_width = m_height = std::round(m_h * 1.9f);
        } else {
            m_dateSize = std::max(12 * s, m_h * 0.17f);
            const float digits = Ui::Width(m_time, m_h * 0.98f, true);
            m_width = std::max(digits, m_showDate ? Ui::Width(m_date, m_dateSize, true) : 0) + m_h * 0.62f;
            m_height = m_h * (m_showDate ? 1.52f : 1.22f);
        }
        m_width = std::ceil(m_width);
        m_height = std::ceil(m_height);
    }

    // For what's on the glass.
    Color InkOnGlass() const {
        using namespace clock_face;
        const bool black = m_tint == 0 ? !m_dark : kTints[m_tint].darkInk;
        return black ? Color{0.06f, 0.065f, 0.08f, 0.92f} : Color{1, 1, 1, 0.96f};
    }

    void PaintInk(Pen& pen) {
        using namespace clock_face;
        const D2D_RECT_F c = Content();
        const float s = m_scale;
        if (m_look == kGlass || m_look == kStacked) {
            if (m_showDate) {
                const D2D_RECT_F r{0, c.top, (float)Size().cx, c.top + m_dateSize * 1.4f};
                // It's right on the wallpaper, so it brings a shadow along.
                for (int i = 0; i < 24; i++) {
                    const float a = i * 2.39996f, d = std::sqrt((i + 0.5f) / 24) * m_dateSize * 0.20f;
                    const float x = d * std::cos(a), y = d * std::sin(a) + m_dateSize * 0.05f;
                    pen.Text(m_date, {r.left + x, r.top + y, r.right + x, r.bottom + y}, m_dateSize, {0, 0, 0, 0.035f}, true, Ui::Center);
                }
                pen.Text(m_date, r, m_dateSize, {1, 1, 1, 0.96f}, true, Ui::Center);
            }
            return;
        }
        const Color ink = InkOnGlass();
        if (m_look == kCard) {
            const float line = m_dateSize * 1.35f, top = c.top + m_h * 0.17f;
            if (m_showDate) {
                pen.Text(m_date, {c.left, top, c.right, top + line}, m_dateSize, {ink.r, ink.g, ink.b, ink.a * 0.72f}, true, Ui::Center);
            }
            const float from = m_showDate ? top + line - m_h * 0.05f : c.top;
            const float middle = m_showDate ? from + m_h * 0.55f : (c.top + c.bottom) / 2;
            if (IDWriteTextFormat* font = Ui::Font(m_h * 0.98f, true, Ui::Center, false, Relief::Family())) {
                const D2D_RECT_F r{c.left - m_h, middle - m_h, c.right + m_h, middle + m_h};
                pen.t->DrawText(m_time.c_str(), (UINT32)m_time.size(), font, &r, pen.Ink(ink), D2D1_DRAW_TEXT_OPTIONS_NONE,
                                DWRITE_MEASURING_MODE_NATURAL);
            }
            return;
        }
        // The dial: minutes, hours, and four numbers.
        const float x = (c.left + c.right) / 2, y = (c.top + c.bottom) / 2, r = m_width / 2;
        for (int i = 0; i < 60; i++) {
            const float a = i * glyphs::kPi / 30, cx = std::sin(a), cy = -std::cos(a);
            const bool hour = i % 5 == 0;
            const float out = r * 0.86f, in = r * (hour ? 0.79f : 0.835f);
            pen.Line(x + cx * out, y + cy * out, x + cx * in, y + cy * in, {ink.r, ink.g, ink.b, ink.a * (hour ? 0.95f : 0.38f)},
                     r * (hour ? 0.026f : 0.012f));
        }
        for (int i = 1; i <= 12; i++) {
            const float a = i * glyphs::kPi / 6, d = r * 0.645f, size = r * 0.205f;
            const float cx = x + std::sin(a) * d, cy = y - std::cos(a) * d;
            pen.Text(Format(L"%d", i), {cx - r * 0.3f, cy - size, cx + r * 0.3f, cy + size}, size, ink, true, Ui::Center);
        }
        if (m_showDate) {
            const float size = std::max(9 * s, r * 0.098f);
            pen.Text(DateText(m_now, L"ddd d"), {x - r * 0.5f, y + r * 0.27f, x + r * 0.5f, y + r * 0.27f + size * 1.5f}, size,
                     {kSecond.r, kSecond.g, kSecond.b}, true, Ui::Center);
        }
    }

    void PaintHands(Pen& pen) {
        using namespace clock_face;
        const D2D_RECT_F c = Content();
        const float x = (c.left + c.right) / 2, y = (c.top + c.bottom) / 2, r = m_width / 2;
        const Color ink = InkOnGlass();
        const float minute = m_now.wMinute + (m_seconds >= 0 ? m_now.wSecond / 60.0f : 0);
        const float hour = (m_now.wHour % 12) + m_now.wMinute / 60.0f;
        auto hand = [&](float turn, float from, float to, float width, Color color) {
            const float a = turn * 2 * glyphs::kPi, dx = std::sin(a), dy = -std::cos(a);
            for (int i = 3; i > 0; i--) {
                pen.Line(x + dx * from * r, y + dy * from * r + r * 0.022f, x + dx * to * r, y + dy * to * r + r * 0.022f, {0, 0, 0, 0.075f},
                         (width + 0.014f * i) * r);
            }
            pen.Line(x + dx * from * r, y + dy * from * r, x + dx * to * r, y + dy * to * r, color, width * r);
        };
        const Color solid{ink.r, ink.g, ink.b, 1};
        hand(hour / 12, 0, 0.17f, 0.034f, solid);
        hand(hour / 12, 0.17f, 0.46f, 0.078f, solid);
        hand(minute / 60, 0, 0.17f, 0.034f, solid);
        hand(minute / 60, 0.17f, 0.76f, 0.078f, solid);
        if (m_seconds >= 0) {
            // It swings a little past each second.
            const float t = std::clamp((float)(Seconds() - m_tickAt) / kTick, 0.0f, 1.0f), u = t - 1;
            const float at = m_seconds - 1 + (1 + 2.7f * u * u * u + 1.7f * u * u);
            hand(at / 60, -0.17f, 0.82f, 0.021f, kSecond);
            pen.Dot(x, y, r * 0.052f, kSecond);
            pen.Dot(x, y, r * 0.024f, {ink.r > 0.5f ? 0.1f : 1.0f, ink.r > 0.5f ? 0.1f : 1.0f, ink.r > 0.5f ? 0.12f : 1.0f});
        } else {
            pen.Dot(x, y, r * 0.050f, solid);
        }
    }

    SYSTEMTIME m_now{};
    std::wstring m_time, m_date;
    int m_look = -1, m_tint = 0, m_seconds = -1, m_handsFor = -1;
    bool m_showDate = true, m_dark = false, m_paint = true;
    float m_h = 0, m_scale = 1, m_width = 1, m_height = 1, m_margin = 0, m_dateSize = 0, m_dateRoom = 0;
    double m_morphAt = -10, m_tickAt = -10;
    Relief m_from, m_to;
    std::future<Relief> m_next;
    Canvas m_ink, m_hands;
};
