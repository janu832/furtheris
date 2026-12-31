// Pictures of AirPods and their case, for the card and the island. They're of our own
// making: shapes from a few formulas, lit and drawn. Once and off the thread that draws,
// by the processor, or for every frame by the graphics card while they turn.
// Needs nothing of Windows.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "../core/airpods.h"

namespace airpods_art {

enum class What { kPods, kCase };

struct Image {
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;  // Like Direct2D wants them: BGRA, already multiplied.
};

// What the shapes below need, with the names that it has on the graphics card.
struct float3 {
    float x = 0, y = 0, z = 0;
    float3() = default;
    float3(float a, float b, float c) : x(a), y(b), z(c) {}
    float3 operator+(float3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    float3 operator-(float3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    float3 operator*(float3 o) const { return {x * o.x, y * o.y, z * o.z}; }
    float3 operator/(float3 o) const { return {x / o.x, y / o.y, z / o.z}; }
    float3 operator*(float k) const { return {x * k, y * k, z * k}; }
};
inline float dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(float3 a) { return std::sqrt(dot(a, a)); }
inline float3 normalize(float3 a) { return a * (1 / std::max(1e-6f, length(a))); }
inline float abs(float a) { return std::fabs(a); }
inline float max(float a, float b) { return a > b ? a : b; }
inline float min(float a, float b) { return a < b ? a : b; }
inline float clamp(float a, float from, float to) { return min(max(a, from), to); }
inline float lerp(float a, float b, float k) { return a + (b - a) * k; }
inline float pow(float a, float b) { return std::pow(a, b); }
inline float exp(float a) { return std::exp(a); }
inline float sqrt(float a) { return std::sqrt(a); }
inline float sin(float a) { return std::sin(a); }
inline float cos(float a) { return std::cos(a); }
inline float smoothstep(float from, float to, float x) {
    const float t = clamp((x - from) / (to - from), 0, 1);
    return t * t * (3 - 2 * t);
}

// The same words are compiled here and by the graphics card, so what they say has to be
// right in both languages. Sizes are in millimeters.
#define AIRPODS_ART(...) \
    __VA_ARGS__          \
    inline constexpr char kShapes[] = #__VA_ARGS__;

AIRPODS_ART(
static const int kPro = 0; static const int kStem = 1; static const int kLong = 2; static const int kMax = 3;
static const int kProCase = 4; static const int kStemCase = 5; static const int kLongCase = 6;
static const int kWhite = 0; static const int kTip = 1; static const int kDark = 2; static const int kMetal = 3; static const int kLight = 4;
static const int kShell = 5; static const int kFrame = 6; static const int kNet = 7; static const int kInner = 8;

struct Hit {
    float away;
    int stuff;
};
inline Hit Add(Hit hit, float away, int stuff) {
    if (away < hit.away) {
        hit.away = away;
        hit.stuff = stuff;
    }
    return hit;
}
inline float hypot2(float a, float b) { return sqrt(a * a + b * b); }
/* Together, with a soft bend between them. */
inline float Melt(float a, float b, float k) {
    const float h = max(k - abs(a - b), 0.0f) / k;
    return min(a, b) - h * h * k * 0.25f;
}
inline float3 Turn(float3 p, float yaw, float pitch) {
    const float c = cos(yaw); const float s = sin(yaw); const float d = cos(pitch); const float e = sin(pitch);
    const float3 q = float3(c * p.x + s * p.z, p.y, c * p.z - s * p.x);
    return float3(q.x, d * q.y - e * q.z, e * q.y + d * q.z);
}
inline float Ball(float3 p, float3 r) {
    const float3 a = p / r;
    const float3 b = a / r;
    const float k = length(a);
    return k * (k - 1.0f) / max(1e-4f, length(b));
}
/* Between two points, thicker at one of them. */
inline float Rod(float3 p, float3 a, float3 b, float ra, float rb) {
    const float3 ab = b - a; const float3 ap = p - a;
    const float t = clamp(dot(ap, ab) / dot(ab, ab), 0.0f, 1.0f);
    return length(ap - ab * t) - lerp(ra, rb, t);
}
/* With flat ends that are a bit round. */
inline float Pipe(float3 p, float3 a, float3 b, float r, float bend) {
    const float3 ab = b - a; const float3 ap = p - a;
    const float size = length(ab); const float along = dot(ap, ab) / size;
    const float x = length(ap - ab * (along / size)) - r + bend;
    const float y = abs(along - size / 2.0f) - size / 2.0f + bend;
    return min(max(x, y), 0.0f) + hypot2(max(x, 0.0f), max(y, 0.0f)) - bend;
}
/* An oblong with round corners, and how far it is from its edge. */
inline float Oblong(float x, float y, float w, float h, float corner) {
    const float dx = abs(x) - w + corner; const float dy = abs(y) - h + corner;
    return hypot2(max(dx, 0.0f), max(dy, 0.0f)) + min(max(dx, dy), 0.0f) - corner;
}
/* That with a thickness, and with an edge that bends over it. */
inline float Pillow(float flat, float off, float thick, float bend) {
    const float a = flat + bend; const float b = abs(off) - thick + bend;
    return hypot2(max(a, 0.0f), max(b, 0.0f)) + min(max(a, b), 0.0f) - bend;
}

/* Half of what is in the picture. */
inline float Reach(int kind) {
    return kind == kMax ? 100.0f : kind == kPro ? 26.5f : kind == kStem ? 25.5f : kind == kLong ? 25.0f : kind == kLongCase ? 30.0f : 33.0f;
}

/* One of the two, the one on the right in the picture. Its tip looks to the middle. */
inline Hit Pod(float3 at, int kind) {
    const bool tips = kind == kPro; const bool longer = kind == kLong;
    const float3 p = Turn(at - float3(tips ? 14.8f : 13.0f, longer ? 11.0f : 7.6f, 0.0f), -0.16f, 0.10f);
    const float3 head = tips ? float3(8.3f, 7.3f, 7.4f) : float3(8.0f, 7.6f, 7.6f);
    const float3 into = normalize(tips ? float3(-0.62f, -0.16f, 0.76f) : float3(-0.60f, -0.04f, 0.80f));
    float body = Ball(p, head);
    body = Melt(body, Rod(p, into * 2.0f, into * (tips ? 7.4f : 8.4f), 6.4f, tips ? 4.4f : 4.9f), 3.0f);
    const float3 low = float3(4.4f, longer ? -31.0f : -21.5f, -1.0f);
    body = Melt(body, Pipe(p, float3(3.6f, 0.5f, -1.6f), low, longer ? 2.9f : 3.15f, 1.1f), 3.6f);
    Hit hit;
    hit.away = body;
    hit.stuff = kWhite;
    /* Where the sound of outside comes in, and what is at the end of the stem. */
    const float3 vent = normalize(float3(0.42f, 0.70f, 0.56f));
    if (body < 0.3f && (length(p - vent * head) < (tips ? 2.5f : 1.9f))) {
        hit.stuff = kDark;
    }
    if (body < 0.3f && p.y < low.y + 1.5f) {
        hit.stuff = kMetal;
    }
    if (tips) {
        /* Soft, and wider than what it sits on. */
        hit = Add(hit, Pipe(p, into * 9.4f, into * 11.0f, 4.5f, 0.5f), kDark);
        const float dome = max(Ball(p - into * 12.6f, float3(6.3f, 5.8f, 6.3f)), 10.6f - dot(p, into));
        hit = Add(hit, max(dome, 0.0f - Rod(p, into * 15.0f, into * 24.0f, 2.3f, 2.3f)), kTip);
        hit = Add(hit, Pipe(p, into * 11.0f, into * 16.6f, 2.5f, 0.3f), kDark);
    } else {
        const float3 mouth = p - into * 13.0f;
        if (body < 0.3f && length(float3(mouth.x, mouth.y * 0.75f, mouth.z)) < 3.1f) {
            hit.stuff = kDark;
        }
    }
    return hit;
}

inline Hit Headphones(float3 p) {
    const float3 m = float3(abs(p.x), p.y, p.z);
    Hit hit;
    hit.away = 1000.0f;
    hit.stuff = kWhite;
    /* The arch. Its frame is one tube on each side, that splits in two around the net. */
    const float low = 6.0f; const float wide = 75.5f; const float high = 82.0f; const float n = 2.12f;
    const float x = m.x / wide; const float y = max(p.y - low, 0.0f) / high;
    const float r = max(pow(max(pow(x, n) + pow(y, n), 1e-6f), 1.0f / n), 0.05f);
    const float slope = hypot2(pow(x, n - 1.0f) / wide, pow(y, n - 1.0f) / high) / pow(r, n - 1.0f);
    const float arch = clamp((r - 1.0f) / max(slope, 0.008f), -40.0f, 200.0f);
    const float apart = 18.5f * smoothstep(26.0f, 74.0f, p.y);
    hit = Add(hit, length(float3(arch, max(low - p.y, 0.0f), abs(p.z) - apart)) - 3.6f, kFrame);
    if (p.y > 34.0f) {
        hit = Add(hit, hypot2(max(abs(p.z) - apart, 0.0f), arch + 1.6f) - 1.4f, kNet);
    }
    hit = Add(hit, Pipe(m, float3(75.5f, 8.0f, 0.0f), float3(75.0f, -10.0f, 0.0f), 2.4f, 0.4f), kMetal);
    /* The cups hang, and lean in with what is below. */
    const float3 o = m - float3(56.0f, -52.0f, 0.0f);
    const float3 c = float3(o.x * 0.891f - o.y * 0.454f, o.x * 0.454f + o.y * 0.891f, o.z);
    const float bulge = (c.y * c.y / 2209.0f + c.z * c.z / 1521.0f) * 4.0f;
    hit = Add(hit, Pillow(Oblong(c.z, c.y, 39.0f, 47.0f, 33.5f), c.x + bulge - 1.0f, 10.5f, 9.0f), kShell);
    const float ring = Oblong(c.z, c.y, 36.0f, 44.0f, 31.0f);
    hit = Add(hit, Pillow(ring + 2.0f, c.x + 10.5f, 2.6f, 1.0f), kDark);
    const float soft = Pillow(ring, c.x + 21.0f, 9.5f, 9.0f);
    const float hole = max(Oblong(c.z, c.y, 17.0f, 25.0f, 16.0f), c.x + 19.0f);
    /* The way into the hole is round as well. */
    const float h = max(4.0f - abs(soft + hole), 0.0f) / 4.0f;
    hit = Add(hit, max(0.0f - hole, soft) + h * h, kNet);
    hit = Add(hit, max(Oblong(c.z, c.y, 17.5f, 25.5f, 16.0f), abs(c.x + 18.0f) - 1.0f), kInner);
    if (p.x > 0.0f) {
        /* The crown, and a button. */
        hit = Add(hit, Pipe(c, float3(-1.5f, 44.0f, 17.0f), float3(-1.5f, 49.5f, 19.0f), 4.3f, 0.7f), kMetal);
        hit = Add(hit, Rod(c, float3(-1.5f, 46.2f, -20.0f), float3(-1.5f, 46.8f, -10.0f), 2.2f, 2.2f), kShell);
    }
    return hit;
}

inline Hit Box(float3 p, int kind) {
    const float w = kind == kLongCase ? 22.2f : kind == kStemCase ? 25.5f : 30.3f;
    const float h = kind == kLongCase ? 26.8f : kind == kStemCase ? 23.2f : 22.6f;
    const float bulge = (p.x * p.x / (w * w) + p.y * p.y / (h * h)) * 2.0f;
    float body = Pillow(Oblong(p.x, p.y, w, h, kind == kLongCase ? 16.0f : 20.0f), abs(p.z) + bulge, 11.4f, 10.2f) * 0.9f;
    const float seam = p.y - h + (kind == kLongCase ? 17.5f : 14.6f);
    Hit hit;
    hit.stuff = kWhite;
    if (body < 0.6f) {
        body += 0.34f * exp(0.0f - seam * seam / 0.07f); /* The gap below the lid. */
        if (p.z > 0.0f && hypot2(p.x, seam + 7.0f) < 0.80f) {
            hit.stuff = kLight;
        }
        if (p.z < 0.0f) {
            /* The hinge, and the button for finding a computer. */
            if (Oblong(p.x, seam + 0.4f, 9.5f, 1.9f, 0.8f) < 0.0f) {
                hit.stuff = kMetal;
            }
            const float knob = hypot2(p.x, seam + 11.0f) - 3.6f;
            body += 0.16f * exp(0.0f - knob * knob / 0.05f);
        }
    }
    hit.away = body;
    return hit;
}

/* The whole of it, turned by `spin` around what is up, and seen from a bit above. */
inline Hit Scene(float3 at, int kind, float spin) {
    const float tilt = kind == kMax ? 0.13f : kind < kMax ? 0.05f : 0.14f;
    const float3 p = Turn(Turn(at, 0.0f, tilt), spin, 0.0f);
    if (kind == kMax) {
        return Headphones(p);
    }
    if (kind > kMax) {
        return Box(p, kind);
    }
    return Pod(float3(abs(p.x), p.y, p.z), kind);
}

/* What is around it, as it is seen in something shiny: a large lamp above on the left, */
/* a dimmer one on the right, and a dark floor. */
inline float Room(float3 d) {
    return lerp(0.42f, 0.86f, smoothstep(-0.5f, 0.8f, d.y)) + 1.1f * smoothstep(0.35f, 1.0f, dot(d, normalize(float3(-0.45f, 0.72f, 0.55f)))) +
           0.45f * smoothstep(0.60f, 1.0f, dot(d, normalize(float3(0.88f, 0.15f, 0.30f))));
}
inline float3 Tint(int stuff) {
    return stuff == kWhite ? float3(0.955f, 0.960f, 0.975f) : stuff == kTip ? float3(0.92f, 0.925f, 0.94f) : stuff == kShell ? float3(0.74f, 0.745f, 0.76f) :
           stuff == kFrame ? float3(0.95f, 0.955f, 0.965f) : stuff == kNet ? float3(0.80f, 0.81f, 0.83f) : stuff == kInner ? float3(0.20f, 0.21f, 0.23f) :
           stuff == kLight ? float3(0.36f, 0.93f, 0.55f) : stuff == kMetal ? float3(0.62f, 0.63f, 0.66f) : float3(0.075f, 0.080f, 0.090f);
}
inline float Gloss(int stuff) {
    return stuff == kWhite ? 0.9f : stuff == kShell ? 1.1f : stuff == kFrame ? 0.5f : stuff == kTip ? 0.3f : stuff == kDark ? 0.7f : 0.12f;
}
/* `n` is where its surface looks to, `open` is how much light gets there. */
inline float3 Lit(int stuff, float3 n, float open) {
    const float facing = clamp(n.z, 0.0f, 1.0f);
    const float shine = Room(float3(2.0f * n.z * n.x, 2.0f * n.z * n.y, 2.0f * n.z * n.z - 1.0f));
    if (stuff == kLight) {
        return Tint(stuff);
    }
    if (stuff == kMetal) {
        return Tint(stuff) * (shine * open);
    }
    const float lit = max(0.0f, dot(n, normalize(float3(-0.50f, 0.78f, 0.62f))) * 0.60f + 0.40f) * 0.46f + max(0.0f, dot(n, normalize(float3(0.75f, 0.10f, 0.55f)))) * 0.17f + 0.46f + 0.05f * n.y;
    const float over = Gloss(stuff) * ((stuff == kShell ? 0.19f : 0.05f) + 0.55f * pow(1.0f - facing, 4.0f)) * shine * open;
    return Tint(stuff) * (lit * open) + float3(over, over, over);
}
)
#undef AIRPODS_ART

inline int KindOf(airpods::Shape shape, What what) {
    using airpods::Shape;
    const bool box = what == What::kCase;
    return shape == Shape::kMax || shape == Shape::kOther ? kMax : shape == Shape::kLong ? (box ? kLongCase : kLong) : shape == Shape::kStem ? (box ? kStemCase : kStem) : box ? kProCase : kPro;
}
// How they're turned when they don't turn: so that there's something to see of each part.
inline float Pose(int kind) { return kind == kMax ? 0.42f : kind > kMax ? -0.10f : 0; }

// `size` is its width and height in pixels.
inline Image Draw(airpods::Shape shape, What what, int size, float turn = 0) {
    const int kind = KindOf(shape, what);
    const float half = Reach(kind), deep = half * 1.6f, spin = Pose(kind) + turn;
    Image image{size, size, std::vector<uint32_t>((size_t)size * size)};
    auto away = [&](float3 q) { return Scene(q, kind, spin).away; };
    auto look = [&](float x, float y, float3& c) {
        float3 p{x, y, deep};
        Hit hit{};
        int steps = 0;
        for (; steps < 110; steps++) {
            hit = Scene(p, kind, spin);
            if (hit.away < 0.0007f * half) {
                break;
            }
            p.z -= hit.away * 0.82f;
            if (p.z < -deep) {
                return false;
            }
        }
        if (steps == 110 && hit.away > 0.5f) {
            return false;
        }
        const float e = 0.002f * half;
        const float3 n = normalize({away(p + float3{e, 0, 0}) - away(p - float3{e, 0, 0}), away(p + float3{0, e, 0}) - away(p - float3{0, e, 0}), away(p + float3{0, 0, e}) - away(p - float3{0, 0, e})});
        // Darker where it's near to something else.
        float open = 1;
        for (int i = 1; i <= 4; i++) {
            const float reach = i * half * 0.045f;
            open -= max(0, reach - away(p + n * reach)) / reach * 0.20f;
        }
        c = Lit(hit.stuff, n, clamp(open, 0.35f, 1));
        return true;
    };
    constexpr float kAt[4][2] = {{-0.125f, -0.375f}, {0.375f, -0.125f}, {-0.375f, 0.125f}, {0.125f, 0.375f}};
    for (int j = 0; j < size; j++) {
        for (int i = 0; i < size; i++) {
            float3 sum;
            float solid = 0;
            for (auto& at : kAt) {
                if (float3 c; look(((i + 0.5f + at[0]) / size * 2 - 1) * half, (1 - (j + 0.5f + at[1]) / size * 2) * half, c)) {
                    sum = sum + float3{min(c.x, 1), min(c.y, 1), min(c.z, 1)};
                    solid++;
                }
            }
            auto byte = [](float v) { return (uint32_t)std::lround(std::clamp(v / 4, 0.0f, 1.0f) * 255); };
            const uint32_t a = byte(solid);
            image.pixels[(size_t)j * size + i] = a << 24 | std::min(byte(sum.x), a) << 16 | std::min(byte(sum.y), a) << 8 | std::min(byte(sum.z), a);
        }
    }
    return image;
}

}  // namespace airpods_art
