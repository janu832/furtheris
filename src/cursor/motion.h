// How the glass cursor moves: springs, and motion blur.
//
// The fading of the blur is the one of Pointer Afterimage Motion Blur by
// sidlikesgrapess: nearly full strength behind the pointer, down to nothing at
// the end of the trail, and just as strong at any speed and cursor size.
#pragma once
#include "../core/settings.h"
#include "glass.h"

namespace cursor {

struct Look {
    float size = 56;
    Style style = Style::Arrow;
    float refraction = 1;
    float magnification = 1.12f;
    float blur = 0.08f;
    float dispersion = 0.25f;
    float highlight = 1;
    float contrast = 0.6f;
    float tint[3] = {1, 1, 1};
    float tintOpacity = 0.06f;
    float shadow = 0.4f;
    float wobble = 1;
    bool clickEffect = true;
    bool motionBlur = true;
    float trailOpacity = 0.6f;
    float trailSeconds = 0.04f;
    float drawSpeed = 12;  // cm/s
    bool hideWhenFast = true;
    float hideSpeed = 60;  // cm/s
    bool pauseInFullscreen = true;
};

// From what's chosen in Furtheris's settings.
inline Look LookFromSettings() {
    Look look;
    look.size = g_settings.cursorSize;
    look.style = (Style)g_settings.cursorStyle;
    look.motionBlur = g_settings.cursorBlur > 0;
    look.trailOpacity = std::max(0.01f, g_settings.cursorBlur / 100);
    return look;
}

struct GlassMotion {
    Spring size;                // Pixels per shape unit.
    Spring stretchA, stretchB;  // Stretch as a traceless symmetric matrix.
    Spring press;
    float opacity = 0;
    Shape from = Shape::Arrow;
    Shape to = Shape::Arrow;
    float morph = 1;

    void SetShape(Shape shape) {
        if (shape != to) {
            // If it's still changing, go on from what it looks more like.
            if (morph > 0.5f) {
                from = to;
            }
            to = shape;
            morph = from == to ? 1.0f : 0.0f;
        }
    }

    // `velocity` is in shape units per second.
    void Step(float dt, float sizeTarget, V2 velocity, float wobble, bool pressed, bool visible) {
        float speed = Len(velocity);
        float a = 0, b = 0;
        if (speed > 0.5f && wobble > 0) {
            float amount = 0.24f * wobble * (1 - std::exp(-speed / 45.0f));
            V2 u = velocity * (1 / speed);
            a = amount * (u.x * u.x - u.y * u.y);
            b = amount * 2 * u.x * u.y;
        }

        int steps = std::max(1, (int)std::ceil(dt / 0.004f));
        float h = dt / steps;
        for (int i = 0; i < steps; i++) {
            size.Step(sizeTarget, 260, 30, h);
            stretchA.Step(a, 420, 17, h);
            stretchB.Step(b, 420, 17, h);
            press.Step(pressed ? 1.0f : 0.0f, 700, 26, h);
        }
        morph = std::min(1.0f, morph + dt / 0.17f);
        opacity = std::clamp(opacity + (visible ? dt : -dt) / 0.07f, 0.0f, 1.0f);
    }

    bool IsResting(float sizeTarget, bool pressed, bool visible) const {
        return size.IsAt(sizeTarget, 0.05f) && stretchA.IsAt(0, 0.0008f) && stretchB.IsAt(0, 0.0008f) &&
               press.IsAt(pressed ? 1.0f : 0.0f, 0.002f) && morph >= 1 && opacity == (visible ? 1.0f : 0.0f);
    }

    void Rest(float sizeTarget) {
        size = {sizeTarget, 0};
        stretchA = stretchB = press = {};
        morph = 1;
    }

    float Scale() const { return std::max(size.x * (1 - 0.13f * press.x), 4.0f); }

    void GetInverse(float m[4]) const {
        float a = std::clamp(stretchA.x, -0.5f, 0.5f);
        float b = std::clamp(stretchB.x, -0.5f, 0.5f);
        float k = 1 / ((1 - a * a - b * b) * Scale());
        m[0] = (1 - a) * k;
        m[1] = m[2] = -b * k;
        m[3] = (1 + a) * k;
    }
};

inline void FillConstants(GlassConstants& c, const Look& s, const GlassMotion& motion, float time) {
    float t = motion.morph;
    t = t * t * (3 - 2 * t);
    ShapeInfo from = GetShapeInfo(motion.from), to = GetShapeInfo(motion.to);
    V2 center = from.center * (1 - t) + to.center * t;
    const ShapeInfo& ring = to.busyRadius > 0 ? to : from;

    motion.GetInverse(c.inverse);
    c.scale = motion.Scale();
    c.opacity = motion.opacity;
    // Thin shapes can't bend as much, or they'd show things from outside.
    float bevel = from.bevel * (1 - t) + to.bevel * t;
    c.refraction = s.refraction * c.scale * bevel * 1.7f;
    c.zoom = s.magnification;
    c.blur = s.blur * c.scale * 0.16f;
    c.dispersion = s.dispersion;
    memcpy(c.tint, s.tint, sizeof(s.tint));
    c.tint[3] = s.tintOpacity;
    c.contrast = s.contrast;
    c.highlight = s.highlight;
    c.shadow = s.shadow;
    c.morph = t;
    c.center[0] = center.x;
    c.center[1] = center.y;
    c.busyCenter[0] = ring.busyCenter.x;
    c.busyCenter[1] = ring.busyCenter.y;
    c.busyRadius = ring.busyRadius;
    c.busy = (from.busyRadius > 0 ? 1 - t : 0) + (to.busyRadius > 0 ? t : 0);
    c.time = time;
}

class Trail {
   public:
    void Clear() { m_points.clear(); }

    // `strength` is 0-1, how much of a blur this moment leaves.
    void Add(POINT cursor, double now, float strength, float seconds) {
        V2 p{(float)cursor.x, (float)cursor.y};
        if (!m_points.empty()) {
            // A jump rather than a hand movement, e.g. SetCursorPos.
            V2 d = p - m_points.back().pos;
            if (std::fabs(d.x) * 5 > GetSystemMetrics(SM_CXVIRTUALSCREEN) * 2 ||
                std::fabs(d.y) * 5 > GetSystemMetrics(SM_CYVIRTUALSCREEN) * 2) {
                Clear();
            }
        }
        m_points.push_back({p, now, strength});
        // Keep one point which is too old, as the trail ends on the way to it.
        size_t old = 0;
        while (old + 1 < m_points.size() && now - m_points[old + 1].time > seconds) {
            old++;
        }
        m_points.erase(m_points.begin(), m_points.begin() + old);
    }

    // Sets the path in `c`, and returns the area it covers around the hotspot.
    // `c.scale` has to be set.
    RECT Fill(GlassConstants& c, double now, float opacity, float seconds) {
        c.pathCount = 0;
        RECT bounds{};
        const int n = (int)m_points.size();
        if (n < 2) {
            return bounds;
        }

        // A smooth curve through the points, from now back in time.
        m_curve.clear();
        const V2 origin = m_points.back().pos;
        m_curve.push_back({{0, 0}, 0, m_points.back().strength, 0});
        for (int i = n - 1; i > 0; i--) {
            const Point &a = m_points[i], &b = m_points[i - 1];
            V2 before = m_points[std::min(i + 1, n - 1)].pos;
            V2 after = m_points[std::max(i - 2, 0)].pos;
            if (Len(b.pos - a.pos) < 0.5f) {
                continue;
            }
            for (int k = 1; k <= kCurveSteps; k++) {
                float t = (float)k / kCurveSteps;
                V2 p = CatmullRom(before, a.pos, b.pos, after, t) - origin;
                float age = (float)(now - (a.time + (b.time - a.time) * t)) / seconds;
                float length = m_curve.back().length + Len(p - m_curve.back().pos);
                if (age >= 1 || length > kMaxLength) {
                    i = 0;
                    break;
                }
                m_curve.push_back({p, age, a.strength + (b.strength - a.strength) * t, length});
            }
        }
        const float total = m_curve.back().length;
        if (total < 1) {
            return bounds;
        }

        // The same curve in even steps.
        const int count = std::clamp((int)std::ceil(total / std::max(1.0f, c.scale * 0.03f)), 1, kPathMax);
        const float step = total / count;
        const float cover = c.scale * (10.0f / 32);
        size_t at = 1;
        for (int k = 0; k <= count; k++) {
            float length = std::min(step * k, total);
            while (at + 1 < m_curve.size() && m_curve[at].length < length) {
                at++;
            }
            const CurvePoint &a = m_curve[at - 1], &b = m_curve[at];
            float t = std::clamp((length - a.length) / std::max(b.length - a.length, 1e-4f), 0.0f, 1.0f);
            V2 p = a.pos + (b.pos - a.pos) * t;
            float age = a.age + (b.age - a.age) * t;
            float strength = a.strength + (b.strength - a.strength) * t;
            float target = std::min(opacity * strength * (1 - age * age), 0.985f);
            c.path[k][0] = p.x;
            c.path[k][1] = p.y;
            // The steps that overlap at a pixel add up to the target.
            c.path[k][2] = -std::log(1 - target) * step / cover;
            bounds.left = std::min(bounds.left, (LONG)std::floor(p.x));
            bounds.top = std::min(bounds.top, (LONG)std::floor(p.y));
            bounds.right = std::max(bounds.right, (LONG)std::ceil(p.x));
            bounds.bottom = std::max(bounds.bottom, (LONG)std::ceil(p.y));
        }
        c.pathCount = (float)count;
        return bounds;
    }

   private:
    static constexpr int kCurveSteps = 8;
    static constexpr float kMaxLength = 1400;

    struct Point {
        V2 pos;
        double time;
        float strength;
    };
    struct CurvePoint {
        V2 pos;
        float age;  // 0 = now, 1 = the end of the trail.
        float strength;
        float length;
    };

    static V2 CatmullRom(V2 p0, V2 p1, V2 p2, V2 p3, float t) {
        return (p1 * 2 + (p2 - p0) * t + (p0 * 2 - p1 * 5 + p2 * 4 - p3) * (t * t) + (p1 * 3 - p0 - p2 * 3 + p3) * (t * t * t)) *
               0.5f;
    }

    std::vector<Point> m_points;
    std::vector<CurvePoint> m_curve;
};

inline float SmoothStep(float lo, float hi, float x) {
    float t = std::clamp((x - lo) / std::max(hi - lo, 1e-4f), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// How dense the pixels of a monitor are, from the size Windows reports for it,
// or from its DPI if that looks wrong.
inline float PixelsPerCm(HMONITOR monitor) {
    UINT dpi = 96, dpiY;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &dpiY);
    float result = std::max(dpi / 2.54f, 20.0f);
    MONITORINFOEXW mi;
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(monitor, (MONITORINFO*)&mi)) {
        if (HDC dc = CreateDCW(L"DISPLAY", mi.szDevice, nullptr, nullptr)) {
            int mm = GetDeviceCaps(dc, HORZSIZE);
            int px = GetDeviceCaps(dc, HORZRES);
            if (mm >= 150 && mm <= 2500 && px >= 320) {
                result = px * 10.0f / mm;
            }
            DeleteDC(dc);
        }
    }
    return result;
}

}  // namespace cursor
