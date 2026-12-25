// The shapes of the glass cursor, from Refractive Glass Cursor by janu832.
//
// Each is a signed distance field around the hotspot, in units of the cursor
// size. It's baked once into a texture that also holds the direction and the
// strength of the glass bevel, so any size can be drawn from it, and two shapes
// can be blended into each other.
#pragma once
#include "../core/base.h"

namespace cursor {

enum class Style { Arrow, Classic, Drop, Lens };

enum class Shape {
    Arrow,
    Classic,
    Drop,
    DropHand,
    Lens,
    Hand,
    IBeam,
    Cross,
    SizeNS,
    SizeWE,
    SizeNWSE,
    SizeNESW,
    SizeAll,
    No,
    Wait,
    AppStarting,
    Help,
    UpArrow,
    Count,
};

constexpr int kShapeTex = 288;     // Texture size.
constexpr float kExtent = 1.5f;    // The texture covers -1.5..1.5 units.
constexpr float kSdfRange = 0.5f;  // Distances are stored up to this one.
constexpr float kPi = 3.14159265f;

inline V2 operator+(V2 a, V2 b) { return {a.x + b.x, a.y + b.y}; }
inline V2 operator-(V2 a, V2 b) { return {a.x - b.x, a.y - b.y}; }
inline V2 operator*(V2 a, float s) { return {a.x * s, a.y * s}; }
inline float Dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
inline float Len(V2 a) { return std::sqrt(Dot(a, a)); }
inline V2 Rotate(V2 p, float a) {
    float c = std::cos(a), s = std::sin(a);
    return {c * p.x - s * p.y, s * p.x + c * p.y};
}

inline float SmoothMin(float a, float b, float k) {
    float h = std::max(k - std::fabs(a - b), 0.0f) / k;
    return std::min(a, b) - h * h * k * 0.25f;
}

inline float SdSegment(V2 p, V2 a, V2 b, float r) {
    V2 pa = p - a, ba = b - a;
    float h = std::clamp(Dot(pa, ba) / Dot(ba, ba), 0.0f, 1.0f);
    return Len(pa - ba * h) - r;
}

inline float SdCircle(V2 p, V2 c, float r) { return Len(p - c) - r; }

inline float SdRing(V2 p, V2 c, float radius, float r) { return std::fabs(Len(p - c) - radius) - r; }

// A polygon grown by `r`, which also rounds its corners.
inline float SdPolygon(V2 p, const std::vector<V2>& v, float r) {
    float d = 1e9f;
    float sign = 1.0f;
    for (size_t i = 0, j = v.size() - 1; i < v.size(); j = i++) {
        V2 e = v[j] - v[i], w = p - v[i];
        V2 b = w - e * std::clamp(Dot(w, e) / Dot(e, e), 0.0f, 1.0f);
        d = std::min(d, Dot(b, b));
        bool c1 = p.y >= v[i].y, c2 = p.y<v[j].y, c3 = e.x * w.y> e.y * w.x;
        if ((c1 && c2 && c3) || (!c1 && !c2 && !c3)) {
            sign = -sign;
        }
    }
    return sign * std::sqrt(d) - r;
}

inline float SdArrow(V2 p) {
    static const std::vector<V2> v = {{0.095f, 0.105f}, {0.79f, 0.41f}, {0.43f, 0.545f}, {0.275f, 0.895f}};
    return SdPolygon(p, v, 0.095f);
}

inline float SdClassicArrow(V2 p) {
    static const std::vector<V2> v = {{0.055f, 0.12f}, {0.055f, 0.78f},  {0.215f, 0.635f}, {0.33f, 0.90f},
                                      {0.425f, 0.86f}, {0.315f, 0.595f}, {0.53f, 0.585f}};
    return SdPolygon(p, v, 0.055f);
}

// A double arrow along x.
inline float SdDoubleArrow(V2 p) {
    p = {std::fabs(p.x), std::fabs(p.y)};
    static const std::vector<V2> head = {{0.50f, 0.0f}, {0.28f, 0.20f}, {0.28f, -0.20f}};
    float d = SdPolygon(p, head, 0.05f);
    return SmoothMin(d, SdSegment(p, {-0.3f, 0}, {0.3f, 0}, 0.075f), 0.06f);
}

inline float SdHand(V2 p) {
    // The index fingertip is the hotspot.
    float index = SdSegment(p, {0.0f, 0.09f}, {0.0f, 0.66f}, 0.088f);
    float middle = SdSegment(p, {0.195f, 0.42f}, {0.19f, 0.70f}, 0.080f);
    float ring = SdSegment(p, {0.372f, 0.46f}, {0.36f, 0.72f}, 0.076f);
    float little = SdSegment(p, {0.535f, 0.53f}, {0.51f, 0.74f}, 0.070f);
    float thumb = SdSegment(p, {-0.215f, 0.56f}, {-0.01f, 0.82f}, 0.082f);
    static const std::vector<V2> palmShape = {{0.03f, 0.72f}, {0.47f, 0.72f}, {0.43f, 0.91f}, {0.11f, 0.91f}};
    float palm = SdPolygon(p, palmShape, 0.11f);
    float d = std::min({index, middle, ring, little});
    d = SmoothMin(d, thumb, 0.04f);
    return SmoothMin(d, palm, 0.05f);
}

inline float SdHelp(V2 p) {
    float d = SdArrow(p);
    V2 c{0.86f, 0.80f};
    static const std::vector<V2> q = [] {
        std::vector<V2> v;
        for (int i = 0; i <= 10; i++) {
            float a = -kPi + i * (kPi * 1.35f / 10);
            v.push_back({0.13f * std::cos(a), 0.13f * std::sin(a)});
        }
        v.push_back({0.0f, 0.23f});
        return v;
    }();
    for (size_t i = 0; i + 1 < q.size(); i++) {
        d = std::min(d, SdSegment(p, c + q[i], c + q[i + 1], 0.052f));
    }
    return std::min(d, SdCircle(p, c + V2{0.0f, 0.40f}, 0.065f));
}

inline float ShapeDistance(Shape shape, V2 p) {
    switch (shape) {
        case Shape::Arrow:
            return SdArrow(p);
        case Shape::Classic:
            return SdClassicArrow(p);
        case Shape::Drop:
            return SdCircle(p, {0, 0}, 0.36f);
        case Shape::DropHand:
            return SdCircle(p, {0, 0}, 0.48f);
        case Shape::Lens:
            return SdCircle(p, {0, 0}, 0.5f);
        case Shape::Hand:
            return SdHand(p);
        case Shape::IBeam: {
            V2 a{std::fabs(p.x), std::fabs(p.y)};
            float d = SdSegment(p, {0, -0.42f}, {0, 0.42f}, 0.06f);
            return SmoothMin(d, SdSegment(a, {0.0f, 0.44f}, {0.12f, 0.47f}, 0.05f), 0.08f);
        }
        case Shape::Cross:
            return SmoothMin(SdSegment(p, {-0.45f, 0}, {0.45f, 0}, 0.06f), SdSegment(p, {0, -0.45f}, {0, 0.45f}, 0.06f), 0.08f);
        case Shape::SizeWE:
            return SdDoubleArrow(p);
        case Shape::SizeNS:
            return SdDoubleArrow({p.y, p.x});
        case Shape::SizeNWSE:
            return SdDoubleArrow(Rotate(p, -kPi / 4));
        case Shape::SizeNESW:
            return SdDoubleArrow(Rotate(p, kPi / 4));
        case Shape::SizeAll: {
            static const std::vector<V2> head = {{0.53f, 0.0f}, {0.38f, 0.12f}, {0.38f, -0.12f}};
            V2 q{std::fabs(p.x), std::fabs(p.y)};
            if (q.y > q.x) {
                std::swap(q.x, q.y);
            }
            return SmoothMin(SdPolygon(q, head, 0.045f), SdSegment(q, {0, 0}, {0.4f, 0}, 0.058f), 0.05f);
        }
        case Shape::No:
            return SmoothMin(SdRing(p, {0, 0}, 0.36f, 0.08f), SdSegment(p, {-0.25f, -0.25f}, {0.25f, 0.25f}, 0.07f), 0.05f);
        case Shape::Wait:
            return SdRing(p, {0, 0}, 0.34f, 0.10f);
        case Shape::AppStarting:
            return std::min(SdArrow(p), SdRing(p, {0.86f, 0.90f}, 0.17f, 0.065f));
        case Shape::Help:
            return SdHelp(p);
        case Shape::UpArrow: {
            static const std::vector<V2> head = {{0.0f, 0.08f}, {0.24f, 0.36f}, {-0.24f, 0.36f}};
            return SmoothMin(SdPolygon(p, head, 0.06f), SdSegment(p, {0, 0.4f}, {0, 0.88f}, 0.085f), 0.06f);
        }
        default:
            return 1.0f;
    }
}

struct ShapeInfo {
    float bevel;       // Width of the curved edge.
    V2 center;         // Center of the magnification.
    V2 busyCenter;     // Center of the spinning ring.
    float busyRadius;  // 0 = no spinning ring.
};

inline ShapeInfo GetShapeInfo(Shape shape) {
    switch (shape) {
        case Shape::Arrow:
        case Shape::Help:
            return {0.17f, {0.38f, 0.48f}, {0, 0}, 0};
        case Shape::AppStarting:
            return {0.17f, {0.38f, 0.48f}, {0.86f, 0.90f}, 0.17f};
        case Shape::Classic:
            return {0.14f, {0.22f, 0.45f}, {0, 0}, 0};
        case Shape::Hand:
            return {0.14f, {0.15f, 0.65f}, {0, 0}, 0};
        case Shape::Drop:
        case Shape::DropHand:
            return {0.22f, {0, 0}, {0, 0}, 0};
        case Shape::Lens:
            return {0.20f, {0, 0}, {0, 0}, 0};
        case Shape::Wait:
            return {0.10f, {0, 0}, {0, 0}, 0.34f};
        case Shape::UpArrow:
            return {0.12f, {0, 0.4f}, {0, 0}, 0};
        case Shape::IBeam:
        case Shape::Cross:
            return {0.07f, {0, 0}, {0, 0}, 0};
        default:
            return {0.10f, {0, 0}, {0, 0}, 0};
    }
}

struct ShapeTexel {
    int16_t distance;
    int16_t bevelX;
    int16_t bevelY;
    int16_t unused;
};

inline std::vector<ShapeTexel> BakeShape(Shape shape) {
    constexpr int n = kShapeTex;
    const float texel = 2 * kExtent / n;
    const float bevel = GetShapeInfo(shape).bevel;

    std::vector<float> d(n * n);
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            d[y * n + x] = ShapeDistance(shape, {(x + 0.5f) * texel - kExtent, (y + 0.5f) * texel - kExtent});
        }
    }

    // Outward direction of the edge, strongest at the rim and gone where the
    // glass is flat.
    std::vector<V2> field(n * n);
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            int x0 = std::max(x - 1, 0), x1 = std::min(x + 1, n - 1);
            int y0 = std::max(y - 1, 0), y1 = std::min(y + 1, n - 1);
            V2 g{d[y * n + x1] - d[y * n + x0], d[y1 * n + x] - d[y0 * n + x]};
            float len = Len(g);
            float t = std::clamp(-d[y * n + x] / bevel, 0.0f, 1.0f);
            float m = (1 - t) * (1 - t);
            field[y * n + x] = len > 1e-6f ? g * (m / len) : V2{0, 0};
        }
    }

    // Blur it, or thin parts would show a crease along their middle.
    const float sigma = std::max(bevel * 0.16f / texel, 1.0f);
    const int radius = (int)std::ceil(sigma * 2.5f);
    std::vector<float> kernel(radius + 1);
    float sum = 0;
    for (int i = 0; i <= radius; i++) {
        kernel[i] = std::exp(-0.5f * i * i / (sigma * sigma));
        sum += i ? 2 * kernel[i] : kernel[i];
    }
    std::vector<V2> tmp(n * n);
    for (int pass = 0; pass < 2; pass++) {
        const auto& src = pass ? tmp : field;
        auto& dst = pass ? field : tmp;
        const int step = pass ? n : 1;
        for (int y = 0; y < n; y++) {
            for (int x = 0; x < n; x++) {
                const int pos = pass ? y : x;
                const int at = y * n + x;
                V2 acc = src[at] * kernel[0];
                for (int i = 1; i <= radius; i++) {
                    int back = std::min(i, pos);
                    int fwd = std::min(i, n - 1 - pos);
                    acc = acc + (src[at - back * step] + src[at + fwd * step]) * kernel[i];
                }
                dst[at] = acc * (1 / sum);
            }
        }
    }

    auto snorm = [](float v) { return (int16_t)std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f); };
    std::vector<ShapeTexel> out(n * n);
    for (int i = 0; i < n * n; i++) {
        out[i] = {snorm(d[i] / kSdfRange), snorm(field[i].x), snorm(field[i].y), 0};
    }
    return out;
}

}  // namespace cursor
