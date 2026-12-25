// Signs for the weather: in color, or all in one color for the menu bar.
#pragma once
#include "../core/weather.h"
#include "glyphs.h"

namespace weather_art {

inline void Cloud(Pen& pen, float x, float y, float s, Color c) {
    pen.Dot(x - 0.24f * s, y + 0.06f * s, 0.155f * s, c);
    pen.Dot(x - 0.03f * s, y - 0.06f * s, 0.215f * s, c);
    pen.Dot(x + 0.23f * s, y + 0.05f * s, 0.165f * s, c);
    pen.Fill({x - 0.24f * s, y + 0.02f * s, x + 0.23f * s, y + 0.215f * s}, 0.02f * s, c);
}
inline void Sun(Pen& pen, float x, float y, float s, Color c) {
    pen.Dot(x, y, 0.20f * s, c);
    for (int i = 0; i < 8; i++) {
        const float a = i * glyphs::kPi / 4, sin = std::sin(a), cos = std::cos(a);
        pen.Line(x + sin * 0.30f * s, y + cos * 0.30f * s, x + sin * 0.40f * s, y + cos * 0.40f * s, c, 0.065f * s);
    }
}

// `mono` is one color for all of it.
inline void Paint(Pen& pen, int code, bool day, float x, float y, float s, const Color* mono = nullptr) {
    using namespace weather;
    const Kind kind = KindOf(code);
    const Color sun = mono ? *mono : Color{1.0f, 0.80f, 0.16f}, moon = mono ? *mono : Color{0.96f, 0.94f, 0.80f}, cloud = mono ? *mono : Color{0.97f, 0.98f, 1.0f}, dark = mono ? *mono : Color{0.80f, 0.85f, 0.92f},
                water = mono ? *mono : Color{0.36f, 0.72f, 1.0f}, snow = mono ? *mono : Color{0.90f, 0.96f, 1.0f}, bolt = mono ? *mono : Color{1.0f, 0.78f, 0.12f};
    auto heaven = [&](float cx, float cy, float size) { day ? Sun(pen, cx, cy, size, sun) : glyphs::Moon(pen, cx, cy, size * 0.72f, moon); };
    switch (kind) {
        case kClear:
            heaven(x, y, s * 1.06f);
            return;
        case kPartly:
            if (code <= 1) {
                heaven(x - 0.06f * s, y - 0.06f * s, s * 0.98f);
                Cloud(pen, x + 0.16f * s, y + 0.20f * s, s * 0.56f, cloud);
            } else {
                heaven(x + 0.14f * s, y - 0.16f * s, s * 0.76f);
                Cloud(pen, x - 0.05f * s, y + 0.10f * s, s * 0.86f, cloud);
            }
            return;
        case kCloudy:
            if (!mono) {
                Cloud(pen, x + 0.13f * s, y - 0.12f * s, s * 0.70f, dark);
            }
            Cloud(pen, x - 0.02f * s, y + 0.03f * s, s * 0.96f, cloud);
            return;
        case kFog:
            Cloud(pen, x, y - 0.12f * s, s * 0.88f, cloud);
            for (int i = 0; i < 2; i++) {
                pen.Line(x - (0.30f - 0.07f * i) * s, y + (0.20f + 0.13f * i) * s, x + (0.30f - 0.07f * i) * s, y + (0.20f + 0.13f * i) * s, dark, 0.06f * s);
            }
            return;
        default:
            break;
    }
    Cloud(pen, x, y - 0.12f * s, s * 0.92f, kind == kDrizzle ? cloud : dark);
    if (kind == kStorm) {
        pen.Path({{x + 0.05f * s, y + 0.04f * s}, {x - 0.13f * s, y + 0.27f * s}, {x - 0.01f * s, y + 0.27f * s}, {x - 0.06f * s, y + 0.46f * s}, {x + 0.14f * s, y + 0.19f * s}, {x + 0.02f * s, y + 0.19f * s}}, true, bolt, 0);
        return;
    }
    for (int i = -1; i <= 1; i++) {
        const float cx = x + i * 0.19f * s, top = y + (i ? 0.17f : 0.24f) * s;
        if (kind == kSnow) {
            pen.Dot(cx, top + 0.05f * s, 0.045f * s, snow);
            if (i) {
                pen.Dot(cx + 0.09f * s, top + 0.19f * s, 0.045f * s, snow);
            }
        } else {
            const float length = kind == kDrizzle ? 0.07f : 0.15f;
            pen.Line(cx + 0.02f * s, top, cx - 0.02f * s - length * 0.25f * s, top + length * s, water, 0.055f * s);
        }
    }
}

// The colors of the sky, from the top to the bottom.
inline void Sky(int code, bool day, Color& top, Color& bottom) {
    using namespace weather;
    const Kind kind = KindOf(code);
    if (!day) {
        top = {0.04f, 0.06f, 0.16f}, bottom = {0.16f, 0.20f, 0.38f};
        if (kind >= kCloudy) {
            top = {0.08f, 0.10f, 0.16f}, bottom = {0.22f, 0.26f, 0.36f};
        }
    } else if (kind == kClear || kind == kPartly) {
        top = {0.13f, 0.42f, 0.82f}, bottom = {0.44f, 0.71f, 0.94f};
    } else if (kind == kSnow) {
        top = {0.42f, 0.52f, 0.66f}, bottom = {0.66f, 0.74f, 0.84f};
    } else if (kind == kStorm) {
        top = {0.16f, 0.19f, 0.28f}, bottom = {0.36f, 0.40f, 0.50f};
    } else if (kind == kRain || kind == kDrizzle) {
        top = {0.24f, 0.33f, 0.46f}, bottom = {0.44f, 0.54f, 0.65f};
    } else {
        top = {0.34f, 0.44f, 0.56f}, bottom = {0.58f, 0.67f, 0.76f};
    }
}
inline void PaintSky(Pen& pen, const D2D_RECT_F& r, float round, int code, bool day) {
    Color a, b;
    Sky(code, day, a, b);
    ComPtr<ID2D1GradientStopCollection> stops;
    ComPtr<ID2D1LinearGradientBrush> brush;
    const D2D1_GRADIENT_STOP list[] = {{0, {a.r, a.g, a.b, 1}}, {1, {b.r, b.g, b.b, 1}}};
    const D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES line{{r.left, r.top}, {r.left, r.bottom}};
    if (SUCCEEDED(pen.t->CreateGradientStopCollection(list, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &stops)) && SUCCEEDED(pen.t->CreateLinearGradientBrush(&line, nullptr, stops.Get(), &brush))) {
        const D2D1_ROUNDED_RECT shape{r, round, round};
        pen.t->FillRoundedRectangle(&shape, brush.Get());
    }
}

// How the sun goes over the sky, with where it is now.
inline void Arc(Pen& pen, const D2D_RECT_F& r, long long sunrise, long long sunset, long long now, Color ink, float s) {
    const float w = r.right - r.left, h = r.bottom - r.top, horizon = r.top + h * 0.74f;
    std::vector<D2D1_POINT_2F> line, past;
    const double length = std::max(1.0, (double)(sunset - sunrise));
    // Half a wave between the sunrise and the sunset, and the other half below.
    auto high = [&](double t) { return (float)std::sin(t * glyphs::kPi); };
    const double at = std::clamp((now - sunrise) / length, -0.35, 1.35);
    for (int i = 0; i <= 60; i++) {
        const double t = -0.35 + i * 1.70 / 60;
        const float x = r.left + (float)((t + 0.35) / 1.70) * w, y = horizon - high(t) * h * (high(t) > 0 ? 0.66f : 0.24f);
        line.push_back({x, y});
        if (t <= at) {
            past.push_back({x, y});
        }
    }
    pen.Path(line, false, {ink.r, ink.g, ink.b, 0.28f}, 2.2f * s);
    if (past.size() > 1) {
        pen.Path(past, false, {1.0f, 0.82f, 0.30f, 0.95f}, 2.2f * s);
    }
    pen.Line(r.left, horizon, r.right, horizon, {ink.r, ink.g, ink.b, 0.35f}, 1);
    const float x = r.left + (float)((at + 0.35) / 1.70) * w, y = horizon - high(at) * h * (high(at) > 0 ? 0.66f : 0.24f);
    pen.Dot(x, y, 6 * s, {1.0f, 0.82f, 0.30f, 0.35f});
    pen.Dot(x, y, 3.8f * s, at >= 0 && at <= 1 ? Color{1, 0.90f, 0.50f} : Color{0.75f, 0.78f, 0.88f});
}

}  // namespace weather_art
