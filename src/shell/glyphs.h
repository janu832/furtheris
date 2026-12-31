// Our own icons, drawn as lines so that they're sharp at every size.
#pragma once
#include "../glass/canvas.h"
#include "status.h"

namespace glyphs {

inline constexpr float kPi = 3.14159265f;

// All are centered at x, y and about `s` wide.
// An F that leans forward, with its shorter arm on its own. Also in art/logo.py.
inline void Logo(Pen& p, float x, float y, float s, Color c) {
    auto at = [&](float u, float v) { return D2D1_POINT_2F{x + (u - v * 0.17f) * s, y + v * s}; };
    // Filled, and rounded by a line around it.
    auto shape = [&](std::vector<D2D1_POINT_2F> points, Color color) {
        p.Path(points, true, color, 0);
        p.Path(points, true, color, s * 0.10f);
    };
    shape({at(-0.40f, -0.43f), at(0.42f, -0.43f), at(0.42f, -0.29f), at(-0.26f, -0.29f), at(-0.26f, 0.45f), at(-0.40f, 0.45f)}, c);
    shape({at(0.02f, 0.00f), at(0.24f, 0.00f), at(0.24f, 0.13f), at(0.02f, 0.13f)}, c);
}

inline void Speaker(Pen& p, float x, float y, float s, Color c, float volume, bool muted) {
    const float u = s / 16, w = 1.35f * u;
    const float l = x - 7.2f * u;
    p.Path({{l, y - 2.2f * u}, {l + 2.6f * u, y - 2.2f * u}, {l + 6.2f * u, y - 5.2f * u}, {l + 6.2f * u, y + 5.2f * u},
            {l + 2.6f * u, y + 2.2f * u}, {l, y + 2.2f * u}}, true, c, 0);
    p.Path({{l, y - 2.2f * u}, {l + 2.6f * u, y - 2.2f * u}, {l + 6.2f * u, y - 5.2f * u}, {l + 6.2f * u, y + 5.2f * u},
            {l + 2.6f * u, y + 2.2f * u}, {l, y + 2.2f * u}}, true, c, u);
    const float ox = l + 6.4f * u;
    if (muted || volume < 0) {
        p.Line(ox + 3 * u, y - 2.2f * u, ox + 7.4f * u, y + 2.2f * u, c, w);
        p.Line(ox + 3 * u, y + 2.2f * u, ox + 7.4f * u, y - 2.2f * u, c, w);
        return;
    }
    const float radius[] = {2.8f, 5.4f, 8.0f}, from[] = {0.005f, 0.34f, 0.67f};
    for (int i = 0; i < 3; i++) {
        Color part = c;
        part.a *= volume > from[i] ? 1.0f : 0.28f;
        p.Arc(ox, y, radius[i] * u, -0.85f, 0.85f, part, w);
    }
}

inline void Headphones(Pen& p, float x, float y, float s, Color c, bool muted) {
    s /= 17;
    p.Arc(x, y + 0.5f * s, 6.6f * s, -kPi, 0, c, 1.6f * s);
    p.Fill({x - 7.9f * s, y + 0.2f * s, x - 4.0f * s, y + 7.0f * s}, 1.8f * s, c);
    p.Fill({x + 4.0f * s, y + 0.2f * s, x + 7.9f * s, y + 7.0f * s}, 1.8f * s, c);
    if (muted) {
        p.Line(x - 7 * s, y + 7.5f * s, x + 7 * s, y - 7.5f * s, c, 1.6f * s);
    }
}

inline void Wifi(Pen& p, float x, float y, float s, Color c, bool offline) {
    const float u = s / 16, base = y + 5.0f * u;
    if (offline) {
        c.a *= 0.40f;
    }
    p.Dot(x, base, 1.35f * u, c);
    for (float r : {4.2f, 7.4f, 10.6f}) {
        p.Arc(x, base, r * u, -kPi * 0.75f, -kPi * 0.25f, c, 1.5f * u);
    }
    if (offline) {
        c.a /= 0.40f;
        p.Line(x - 6 * u, y - 5.5f * u, x + 6 * u, y + 5.5f * u, c, 1.4f * u);
    }
}

// A cable: dots between two brackets, like on the Mac.
inline void Ethernet(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16, w = 1.4f * u;
    for (float d : {-1.0f, 1.0f}) {
        p.Path({{x + d * 4.4f * u, y - 4.4f * u}, {x + d * 7.4f * u, y}, {x + d * 4.4f * u, y + 4.4f * u}}, false, c, w);
        p.Dot(x + d * 3.2f * u, y, 1.05f * u, c);
    }
    p.Dot(x, y, 1.05f * u, c);
}

inline void Battery(Pen& p, float x, float y, float s, Color c, int percent, bool charging) {
    const float u = s / 16, l = x - 9 * u, r = x + 7.6f * u, h = 4.4f * u;
    Color edge = c;
    edge.a *= 0.55f;
    p.Stroke({l, y - h, r, y + h}, 2.6f * u, edge, 1.2f * u);
    p.Fill({r + 1.1f * u, y - 1.6f * u, r + 2.4f * u, y + 1.6f * u}, 0.7f * u, edge);
    Color fill = charging ? Color{0.25f, 0.78f, 0.45f, c.a} : percent <= 15 ? Color{0.93f, 0.30f, 0.32f, c.a} : c;
    const float in = 1.7f * u;
    p.Fill({l + in, y - h + in, l + in + std::max(1.5f * u, (r - l - 2 * in) * percent / 100), y + h - in}, 1.2f * u, fill);
    if (charging) {
        const float m = (l + r) / 2;
        p.Path({{m + 1.2f * u, y - 6 * u}, {m - 3 * u, y + 0.8f * u}, {m - 0.2f * u, y + 0.8f * u},
                {m - 1.2f * u, y + 6 * u}, {m + 3 * u, y - 0.8f * u}, {m + 0.2f * u, y - 0.8f * u}}, true, c, 0);
    }
}

// Shows what's hidden in the tray of Windows.
inline void Tray(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    for (float dx : {-2.6f, 2.6f}) {
        p.Path({{x + (dx + 1.6f) * u, y - 3.4f * u}, {x + (dx - 1.8f) * u, y}, {x + (dx + 1.6f) * u, y + 3.4f * u}}, false, c,
               1.4f * u);
    }
}

inline void Check(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Path({{x - 4.2f * u, y + 0.2f * u}, {x - 1.2f * u, y + 3.4f * u}, {x + 4.6f * u, y - 3.6f * u}}, false, c, 1.7f * u);
}

inline void Chevron(Pen& p, float x, float y, float s, Color c, bool left) {
    const float u = s / 16, d = left ? -1.0f : 1.0f;
    p.Path({{x - 1.7f * d * u, y - 3.6f * u}, {x + 1.9f * d * u, y}, {x - 1.7f * d * u, y + 3.6f * u}}, false, c, 1.5f * u);
}

// Turned on by `k`. Its knob is wider than high.
inline void Switch(Pen& p, float right, float y, float k, float s, Color off, Color on, bool dark, float alpha = 1) {
    const float w = 40, h = 19, knob = 24, x0 = right - w * s, half = h / 2 * s, in = (h / 2 - 2) * s;
    p.Fill({x0, y - half, right, y + half}, half, off);
    p.Fill({x0, y - half, right, y + half}, half, {on.r, on.g, on.b, k * alpha});
    const float x = x0 + (2 + (w - knob - 4) * k) * s;
    p.Fill({x, y - in, x + knob * s, y + in}, in, {1 - 0.12f * k, 1 - 0.06f * k, 1, (dark ? 0.82f + 0.18f * k : 1.0f) * alpha});
}

inline void Loupe(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Arc(x - 1 * u, y - 1 * u, 4.4f * u, 0, 6.2832f, c, 1.4f * u);
    p.Line(x + 2.3f * u, y + 2.3f * u, x + 5.6f * u, y + 5.6f * u, c, 1.6f * u);
}

inline void Gear(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Arc(x, y, 2.3f * u, 0, 2 * kPi, c, 1.4f * u);
    p.Arc(x, y, 4.9f * u, 0, 2 * kPi, c, 1.5f * u);
    for (int i = 0; i < 8; i++) {
        const float a = i * kPi / 4;
        p.Line(x + 5.6f * u * std::cos(a), y + 5.6f * u * std::sin(a), x + 6.9f * u * std::cos(a), y + 6.9f * u * std::sin(a), c, 2 * u);
    }
}

inline void Globe(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16, w = 1.3f * u;
    p.Arc(x, y, 6.4f * u, 0, 2 * kPi, c, w);
    p.Line(x - 6.2f * u, y, x + 6.2f * u, y, c, w);
    D2D1_ELLIPSE e{{x, y}, 2.9f * u, 6.4f * u};
    p.t->DrawEllipse(&e, p.Ink(c), w);
}

inline void Lock(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Fill({x - 4.8f * u, y - 0.8f * u, x + 4.8f * u, y + 6.2f * u}, 1.8f * u, c);
    p.Arc(x, y - 2.4f * u, 3 * u, -kPi, 0, c, 1.5f * u);
    p.Line(x - 3 * u, y - 2.4f * u, x - 3 * u, y - 0.8f * u, c, 1.5f * u);
    p.Line(x + 3 * u, y - 2.4f * u, x + 3 * u, y - 0.8f * u, c, 1.5f * u);
}

inline void Bluetooth(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Path({{x - 3.6f * u, y - 3.2f * u}, {x + 3.6f * u, y + 3.2f * u}, {x, y + 6.6f * u}, {x, y - 6.6f * u}, {x + 3.6f * u, y - 3.2f * u}, {x - 3.6f * u, y + 3.2f * u}},
           false, c, 1.4f * u);
}

inline void Moon(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    std::vector<D2D1_POINT_2F> points;
    for (int i = 0; i <= 24; i++) {
        const float a = 0.75f + i * (4.95f / 24);
        points.push_back({x + 6 * u * std::cos(a), y + 6 * u * std::sin(a)});
    }
    const D2D1_POINT_2F from = points.back(), to = points.front();
    const float cx = x + 3.4f * u, cy = y - 1.2f * u, r0 = std::hypot(from.x - cx, from.y - cy), r1 = std::hypot(to.x - cx, to.y - cy);
    const float a0 = std::atan2(from.y - cy, from.x - cx) + (from.y < cy ? 2 * kPi : 0), a1 = std::atan2(to.y - cy, to.x - cx) + (to.y < cy ? 2 * kPi : 0);
    for (int i = 1; i < 16; i++) {
        const float k = i / 16.0f, a = a0 + (a1 - a0) * k, r = r0 + (r1 - r0) * k;
        points.push_back({cx + r * std::cos(a), cy + r * std::sin(a)});
    }
    p.Path(points, true, c, 0);
}

inline void Sun(Pen& p, float x, float y, float s, Color c, float rays = 1) {
    const float u = s / 16;
    p.Dot(x, y, 2.8f * u, c);
    for (int i = 0; i < 8; i++) {
        const float a = i * kPi / 4;
        p.Line(x + 4.7f * u * std::cos(a), y + 4.7f * u * std::sin(a), x + (4.9f + 1.7f * rays) * u * std::cos(a),
               y + (4.9f + 1.7f * rays) * u * std::sin(a), c, 1.4f * u);
    }
}

inline void Contrast(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Arc(x, y, 5.8f * u, 0, 2 * kPi, c, 1.4f * u);
    std::vector<D2D1_POINT_2F> half;
    for (int i = 0; i <= 16; i++) {
        const float a = -kPi / 2 + i * kPi / 16;
        half.push_back({x + 5.8f * u * std::cos(a), y + 5.8f * u * std::sin(a)});
    }
    p.Path(half, true, c, 0);
}

// Two switches: the control center.
inline void Controls(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16, w = 1.3f * u;
    p.Stroke({x - 6.6f * u, y - 5.6f * u, x + 6.6f * u, y - 0.7f * u}, 2.4f * u, c, w);
    p.Dot(x + 4 * u, y - 3.15f * u, 1.5f * u, c);
    p.Fill({x - 6.6f * u, y + 0.9f * u, x + 6.6f * u, y + 5.8f * u}, 2.4f * u, {c.r, c.g, c.b, c.a * 0.35f});
    p.Dot(x - 4 * u, y + 3.35f * u, 1.7f * u, c);
}

// A sun going down: the night light.
inline void NightLight(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Arc(x, y, 3.0f * u, 0, 2 * kPi, c, 1.3f * u);
    std::vector<D2D1_POINT_2F> half;
    for (int i = 0; i <= 16; i++) {
        const float a = kPi / 4 + i * kPi / 16;
        half.push_back({x + 3.0f * u * std::cos(a), y + 3.0f * u * std::sin(a)});
    }
    p.Path(half, true, c, 0);
    for (int i = 0; i < 8; i++) {
        const float a = i * kPi / 4;
        p.Line(x + 5.4f * u * std::cos(a), y + 5.4f * u * std::sin(a), x + 6.7f * u * std::cos(a), y + 6.7f * u * std::sin(a), c, 1.3f * u);
    }
}

// Two windows: what's open.
inline void Overview(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Path({{x - 6.6f * u, y + 1.6f * u}, {x - 6.6f * u, y - 5.4f * u}, {x + 3.4f * u, y - 5.4f * u}}, false, c, 1.4f * u);
    p.Stroke({x - 4.0f * u, y - 2.8f * u, x + 6.8f * u, y + 5.4f * u}, 2 * u, c, 1.4f * u);
}

// A screen and another one: where the picture goes.
inline void Screens(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Stroke({x - 7 * u, y - 5.2f * u, x + 4.2f * u, y + 2.6f * u}, 1.8f * u, c, 1.4f * u);
    p.Fill({x - 0.4f * u, y - 1.4f * u, x + 7.4f * u, y + 4.4f * u}, 1.6f * u, c);
    p.Line(x + 1.6f * u, y + 6.2f * u, x + 5.4f * u, y + 6.2f * u, c, 1.4f * u);
}

// The corners of a frame with a camera in it.
inline void Screenshot(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16, r = 6.8f * u, l = 3.2f * u;
    for (int i = 0; i < 4; i++) {
        const float dx = i & 1 ? 1.0f : -1.0f, dy = i & 2 ? 1.0f : -1.0f;
        p.Path({{x + dx * r, y + dy * (r - l)}, {x + dx * r, y + dy * (r - 1.2f * u)}, {x + dx * (r - 1.2f * u), y + dy * r}, {x + dx * (r - l), y + dy * r}}, false, c, 1.4f * u);
    }
    p.Fill({x - 4.0f * u, y - 2.2f * u, x + 4.0f * u, y + 3.2f * u}, 1.4f * u, c);
    p.Fill({x - 1.8f * u, y - 3.6f * u, x + 1.8f * u, y - 1.0f * u}, 1.0f * u, c);
    p.Dot(x, y + 0.4f * u, 1.5f * u, {0, 0, 0, 0.55f});
}

inline void Record(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Arc(x, y, 6.4f * u, 0, 2 * kPi, c, 1.4f * u);
    p.Dot(x, y, 3.2f * u, c);
}

inline void Microphone(Pen& p, float x, float y, float s, Color c) {
    const float u = s / 16;
    p.Fill({x - 2.4f * u, y - 6.6f * u, x + 2.4f * u, y + 1.6f * u}, 2.4f * u, c);
    p.Arc(x, y - 0.6f * u, 4.4f * u, 0.1f, kPi - 0.1f, c, 1.3f * u);
    p.Line(x, y + 4.0f * u, x, y + 6.4f * u, c, 1.3f * u);
}

// -1 = back, 0 = play, 1 = forward, 2 = pause.
inline void Media(Pen& p, int what, float x, float y, float s, Color c) {
    const float u = s / 16;
    auto arrow = [&](float at, float d) {
        p.Path({{at - 2.6f * d * u, y - 3.9f * u}, {at + 3 * d * u, y}, {at - 2.6f * d * u, y + 3.9f * u}}, true, c, 0);
        p.Path({{at - 2.6f * d * u, y - 3.9f * u}, {at + 3 * d * u, y}, {at - 2.6f * d * u, y + 3.9f * u}}, true, c, 1.2f * u);
    };
    if (what == 0) {
        p.Path({{x - 3.6f * u, y - 5.4f * u}, {x + 5.4f * u, y}, {x - 3.6f * u, y + 5.4f * u}}, true, c, 0);
        p.Path({{x - 3.6f * u, y - 5.4f * u}, {x + 5.4f * u, y}, {x - 3.6f * u, y + 5.4f * u}}, true, c, 1.6f * u);
    } else if (what == 2) {
        p.Fill({x - 4.8f * u, y - 5.8f * u, x - 1.2f * u, y + 5.8f * u}, 1.2f * u, c);
        p.Fill({x + 1.2f * u, y - 5.8f * u, x + 4.8f * u, y + 5.8f * u}, 1.2f * u, c);
    } else {
        arrow(x - 3.3f * u, (float)what);
        arrow(x + 3.3f * u, (float)what);
    }
}

// A pin, filled when it holds something.
inline void Pin(Pen& pen, float x, float y, float size, Color ink, bool on) {
    const float u = size / 16;
    const V2 at[] = {{-3, -6}, {3, -6}, {2.2f, -1.2f}, {4.6f, 1.6f}, {-4.6f, 1.6f}, {-2.2f, -1.2f}};
    for (int i = 0; i < 6; i++) {
        const V2 a = at[i], b = at[(i + 1) % 6];
        pen.Line(x + a.x * u, y + a.y * u, x + b.x * u, y + b.y * u, ink, 1.4f * u);
    }
    if (on) {
        pen.Fill({x - 2.7f * u, y - 5.7f * u, x + 2.7f * u, y + 1.3f * u}, 0.5f * u, ink);
        pen.Fill({x - 3.8f * u, y - 0.1f * u, x + 3.8f * u, y + 1.4f * u}, 0.5f * u, ink);
    }
    pen.Line(x, y + 1.8f * u, x, y + 6.6f * u, ink, 1.4f * u);
}

}  // namespace glyphs
