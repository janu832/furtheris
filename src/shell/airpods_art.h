// Pictures of AirPods and their case, for the card and the island. They're of our own
// making: shapes from a few formulas, lit and drawn once, off the thread that draws.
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

struct V {
    float x = 0, y = 0, z = 0;
    V operator+(V o) const { return {x + o.x, y + o.y, z + o.z}; }
    V operator-(V o) const { return {x - o.x, y - o.y, z - o.z}; }
    V operator*(float k) const { return {x * k, y * k, z * k}; }
};
inline float Dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Length(V a) { return std::sqrt(Dot(a, a)); }
inline V Unit(V a) { return a * (1 / std::max(1e-6f, Length(a))); }
inline float Mix(float a, float b, float k) { return a + (b - a) * k; }
inline float Step(float from, float to, float x) {
    const float t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
// Together, with a soft bend between them.
inline float Melt(float a, float b, float k) {
    const float h = std::max(k - std::fabs(a - b), 0.0f) / k;
    return std::min(a, b) - h * h * k * 0.25f;
}
inline V Turn(V p, float yaw, float pitch) {
    const float c = std::cos(yaw), s = std::sin(yaw), d = std::cos(pitch), e = std::sin(pitch);
    p = {c * p.x + s * p.z, p.y, -s * p.x + c * p.z};
    return {p.x, d * p.y - e * p.z, e * p.y + d * p.z};
}
inline float Ball(V p, V r) {
    const V a{p.x / r.x, p.y / r.y, p.z / r.z}, b{a.x / r.x, a.y / r.y, a.z / r.z};
    const float k = Length(a);
    return k * (k - 1) / std::max(1e-4f, Length(b));
}
// Between two points, thicker at one of them.
inline float Rod(V p, V a, V b, float ra, float rb) {
    const V ab = b - a, ap = p - a;
    const float t = std::clamp(Dot(ap, ab) / Dot(ab, ab), 0.0f, 1.0f);
    return Length(ap - ab * t) - Mix(ra, rb, t);
}
// With flat ends that are a bit round.
inline float Pipe(V p, V a, V b, float r, float round) {
    const V ab = b - a, ap = p - a;
    const float length = Length(ab), along = Dot(ap, ab) / length;
    const V off = ap - ab * (along / length);
    const float x = Length(off) - r + round, y = std::fabs(along - length / 2) - length / 2 + round;
    return std::min(std::max(x, y), 0.0f) + std::hypot(std::max(x, 0.0f), std::max(y, 0.0f)) - round;
}

enum Stuff { kWhite, kTip, kDark, kMetal, kLight, kShell, kFrame, kNet, kInner };
struct Hit {
    float away;
    Stuff stuff;
};
inline void Add(Hit& hit, float away, Stuff stuff) {
    if (away < hit.away) {
        hit = {away, stuff};
    }
}

struct Scene {
    airpods::Shape shape;
    What what;

    float Size() const {  // Half of what's in the picture, in millimeters.
        if (what == What::kCase) return shape == airpods::Shape::kLong ? 30.0f : 33.0f;
        return shape == airpods::Shape::kMax || shape == airpods::Shape::kOther ? 102.0f : shape == airpods::Shape::kLong ? 25.0f : 25.5f;
    }

    // One of the two, the one on the right in the picture. Its tip looks to the middle.
    Hit Pod(V p) const {
        using airpods::Shape;
        const bool tips = shape == Shape::kPro, longer = shape == Shape::kLong;
        p = Turn(p - V{tips ? 14.8f : 13.0f, longer ? 11.0f : 7.6f, 0}, -0.16f, 0.10f);
        const V head = tips ? V{8.3f, 7.3f, 7.4f} : V{8.0f, 7.6f, 7.6f};
        const V into = Unit(tips ? V{-0.62f, -0.16f, 0.76f} : V{-0.60f, -0.04f, 0.80f});
        float body = Ball(p, head);
        body = Melt(body, Rod(p, into * 2, into * (tips ? 7.4f : 8.4f), 6.4f, tips ? 4.4f : 4.9f), 3.0f);
        const V top{3.6f, 0.5f, -1.6f}, end{4.4f, longer ? -31.0f : -21.5f, -1.0f};
        body = Melt(body, Pipe(p, top, end, longer ? 2.9f : 3.15f, 1.1f), 3.6f);
        Hit hit{body, kWhite};
        // Where the sound of outside comes in, and what's at the end of the stem.
        const V vent = Unit(V{0.42f, 0.70f, 0.56f});
        const float around = Length((p - V{vent.x * head.x, vent.y * head.y, vent.z * head.z}) - V{});
        if (around < (tips ? 2.5f : 1.9f) && body < 0.3f) {
            hit = {body - 0.02f, kDark};
        }
        if (p.y < end.y + 1.5f && body < 0.3f) {
            hit = {body - 0.02f, kMetal};
        }
        if (tips) {
            // Soft, and wider than what it sits on.
            const float ring = Pipe(p, into * 9.4f, into * 11.0f, 4.5f, 0.5f);
            Add(hit, ring, kDark);
            const float dome = std::max(Ball(p - into * 12.6f, {6.3f, 5.8f, 6.3f}), 10.6f - Dot(p, into));
            const float hole = Rod(p, into * 15, into * 24, 2.3f, 2.3f);
            Add(hit, std::max(dome, -hole), kTip);
            Add(hit, Pipe(p, into * 11, into * 16.6f, 2.5f, 0.3f), kDark);
        } else {
            const V mouth = p - into * 13.0f;
            if (Length({mouth.x * 1.0f, mouth.y * 0.75f, mouth.z}) < 3.1f && body < 0.3f) {
                hit = {body - 0.02f, kDark};
            }
        }
        return hit;
    }

    // An oblong with round corners, and how far it is from its edge.
    static float Oblong(float x, float y, float w, float h, float corner) {
        const float dx = std::fabs(x) - w + corner, dy = std::fabs(y) - h + corner;
        return std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - corner;
    }
    // That with a thickness, and with an edge that bends over it.
    static float Pillow(float flat, float off, float half, float bend) {
        const float a = flat + bend, b = std::fabs(off) - half + bend;
        return std::hypot(std::max(a, 0.0f), std::max(b, 0.0f)) + std::min(std::max(a, b), 0.0f) - bend;
    }

    Hit Headphones(V p) const {
        p = Turn(p, 0.66f, 0.13f);
        p.y += 1.5f;
        const V m{std::fabs(p.x), p.y, p.z};
        Hit hit{1e3f, kWhite};
        // The arch. Its frame is one tube on each side, that splits in two around the net.
        constexpr float kLow = 22, kWide = 63, kHigh = 72;
        {
            const float x = m.x / kWide, y = std::max(p.y - kLow, 0.0f) / kHigh;
            const float r = std::pow(std::pow(x, 2.35f) + std::pow(y, 2.35f), 1 / 2.35f);
            const float gx = std::pow(x, 1.35f) / kWide, gy = std::pow(y, 1.35f) / kHigh;
            const float slope = std::hypot(gx, gy) / std::pow(std::max(r, 0.05f), 1.35f);
            const float arch = std::clamp((r - 1) / std::max(slope, 0.008f), -40.0f, 200.0f), below = std::max(kLow - p.y, 0.0f);
            const float wide = 18.5f * Step(30, 74, p.y);
            Add(hit, Length({arch, below, std::fabs(p.z) - wide}) - 3.5f, kFrame);
            if (p.y > 40) {
                Add(hit, std::hypot(std::max(std::fabs(p.z) - wide, 0.0f), arch + 1.4f) - 1.3f, kNet);
            }
        }
        Add(hit, Pipe(m, {63, 23, 0}, {65.5f, 2, 0}, 2.5f, 0.4f), kMetal);
        // The cups lean in a little, like on a head.
        V c = m - V{66.5f, -38, 0};
        c = {c.x * 0.996f + c.y * 0.087f, c.y * 0.996f - c.x * 0.087f, c.z};
        const float bulge = (c.y * c.y / (47 * 47) + c.z * c.z / (39 * 39)) * 4.0f;
        Add(hit, Pillow(Oblong(c.z, c.y, 39, 47, 33.5f), c.x + bulge - 1, 10.5f, 9.0f), kShell);
        const float ring = Oblong(c.z, c.y, 36, 44, 31);
        Add(hit, Pillow(ring + 2.0f, c.x + 10.5f, 2.6f, 1.0f), kDark);
        const float soft = Pillow(ring, c.x + 21, 9.5f, 9.0f), hole = std::max(Oblong(c.z, c.y, 17, 25, 16), c.x + 19);
        const float in = std::min(std::max(-hole, soft) + 0.0f, 1e3f);
        // The way into the hole is round as well.
        const float h = std::max(4.0f - std::fabs(soft + hole), 0.0f) / 4.0f;
        Add(hit, in + h * h * 1.0f, kNet);
        Add(hit, std::max(Oblong(c.z, c.y, 17.5f, 25.5f, 16), std::fabs(c.x + 18) - 1.0f), kInner);
        if (p.x > 0) {
            Add(hit, Pipe(c, {-1.5f, 44, 17}, {-1.5f, 49.5f, 19}, 4.3f, 0.7f), kMetal);  // The crown, and a button.
            const V b = c - V{-1.5f, 46.2f, -15};
            Add(hit, Rod(b, {0, 0, -5}, {0, 0.6f, 5}, 2.2f, 2.2f), kShell);
        }
        return hit;
    }

    Hit Box(V p) const {
        using airpods::Shape;
        p = Turn(p, -0.10f, 0.16f);
        const V half = shape == Shape::kLong ? V{22.2f, 26.8f, 10.7f} : shape == Shape::kStem ? V{25.5f, 23.2f, 10.7f} : V{30.3f, 22.6f, 10.9f};
        // Seen from the front the corners are wide, and it gets thinner to its edges.
        const float corner = shape == Shape::kLong ? 16.0f : 20.0f, bend = 10.2f;
        const float dx = std::fabs(p.x) - half.x + corner, dy = std::fabs(p.y) - half.y + corner;
        const float flat = std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - corner;
        const float bulge = (p.x * p.x / (half.x * half.x) + p.y * p.y / (half.y * half.y)) * 2.0f;
        float body = Pillow(flat, std::fabs(p.z) + bulge, half.z + 0.6f, bend) * 0.9f;
        const float seam = half.y - (shape == Shape::kLong ? 17.5f : 14.6f);
        body += 0.34f * std::exp(-(p.y - seam) * (p.y - seam) / 0.07f);  // The gap below the lid.
        Hit hit{body, kWhite};
        if (std::hypot(p.x, p.y - seam + 7.0f) < 0.80f && p.z > 0 && body < 0.3f) {
            hit = {body - 0.02f, kLight};
        }
        return hit;
    }

    Hit At(V p) const {
        if (what == What::kCase) {
            return Box(p);
        }
        if (shape == airpods::Shape::kMax || shape == airpods::Shape::kOther) {
            return Headphones(p);
        }
        p.x = std::fabs(p.x);
        return Pod(p);
    }
};

// What's around it, as it's seen in something shiny: a large lamp above on the left,
// a dimmer one on the right, and a dark floor.
inline float Room(V d) {
    const float up = Mix(0.42f, 0.86f, Step(-0.5f, 0.8f, d.y));
    const float lamp = Step(0.35f, 1.0f, Dot(d, Unit({-0.45f, 0.72f, 0.55f}))), side = Step(0.60f, 1.0f, Dot(d, Unit({0.88f, 0.15f, 0.30f})));
    return up + 1.1f * lamp + 0.45f * side;
}

// `size` is its width and height in pixels.
inline Image Draw(airpods::Shape shape, What what, int size) {
    const Scene scene{shape, what};
    const float half = scene.Size(), deep = half * 1.6f;
    Image image{size, size, std::vector<uint32_t>((size_t)size * size)};
    struct Light {
        float r = 0, g = 0, b = 0, a = 0;
    };
    const V key = Unit({-0.50f, 0.78f, 0.62f}), fill = Unit({0.75f, 0.10f, 0.55f});
    auto look = [&](float x, float y) -> Light {
        V p{x, y, deep};
        const V ray{0, 0, -1};
        float z = 0;
        Hit hit{};
        int steps = 0;
        for (; steps < 110; steps++) {
            p.z = deep - z;
            hit = scene.At(p);
            if (hit.away < 0.02f * half / 30) {
                break;
            }
            z += hit.away * 0.82f;
            if (z > 2 * deep) {
                return {};
            }
        }
        if (steps == 110 && hit.away > 0.5f) {
            return {};
        }
        const float e = 0.02f * half / 10;
        auto away = [&](V q) { return scene.At(q).away; };
        const V n = Unit({away(p + V{e, 0, 0}) - away(p - V{e, 0, 0}), away(p + V{0, e, 0}) - away(p - V{0, e, 0}), away(p + V{0, 0, e}) - away(p - V{0, 0, e})});
        // Darker where it's near to something else.
        float open = 1;
        for (int i = 1; i <= 4; i++) {
            const float reach = i * half * 0.045f;
            open -= std::max(0.0f, reach - away(p + n * reach)) / reach * 0.20f;
        }
        open = std::clamp(open, 0.35f, 1.0f);
        const float facing = std::clamp(-Dot(n, ray), 0.0f, 1.0f), rim = std::pow(1 - facing, 4.0f);
        const V back = ray - n * (2 * Dot(ray, n));
        const float lit = std::max(0.0f, Dot(n, key) * 0.60f + 0.40f) * 0.46f + std::max(0.0f, Dot(n, fill)) * 0.17f + 0.46f + 0.05f * n.y;
        const float shine = Room(back);
        Light c;
        auto tone = [&](float r, float g, float b, float gloss) {
            const float base = lit * open, over = gloss * (0.05f + 0.55f * rim) * shine * open;
            c = {r * base + over, g * base + over, b * base + over, 1};
        };
        switch (hit.stuff) {
            case kWhite: tone(0.955f, 0.960f, 0.975f, 0.9f); break;
            case kTip: tone(0.92f, 0.925f, 0.94f, 0.30f); break;
            case kShell: tone(0.90f, 0.91f, 0.93f, 1.5f); break;
            case kFrame: tone(0.95f, 0.955f, 0.965f, 0.5f); break;
            case kNet: tone(0.80f, 0.81f, 0.83f, 0.12f); break;
            case kInner: tone(0.20f, 0.21f, 0.23f, 0.1f); break;
            case kDark: tone(0.075f, 0.080f, 0.090f, 0.7f); break;
            case kLight: c = {0.36f, 0.93f, 0.55f, 1}; break;
            case kMetal: c = {0.62f * shine * open, 0.63f * shine * open, 0.66f * shine * open, 1}; break;
        }
        return c;
    };
    constexpr float kAt[4][2] = {{-0.125f, -0.375f}, {0.375f, -0.125f}, {-0.375f, 0.125f}, {0.125f, 0.375f}};
    for (int j = 0; j < size; j++) {
        for (int i = 0; i < size; i++) {
            Light sum;
            for (auto& at : kAt) {
                const Light c = look(((i + 0.5f + at[0]) / size * 2 - 1) * half, (1 - (j + 0.5f + at[1]) / size * 2) * half);
                sum.r += std::min(c.r, 1.0f), sum.g += std::min(c.g, 1.0f), sum.b += std::min(c.b, 1.0f), sum.a += c.a;
            }
            auto byte = [](float v) { return (uint32_t)std::lround(std::clamp(v / 4, 0.0f, 1.0f) * 255); };
            const uint32_t a = byte(sum.a);
            image.pixels[(size_t)j * size + i] = a << 24 | std::min(byte(sum.r), a) << 16 | std::min(byte(sum.g), a) << 8 | std::min(byte(sum.b), a);
        }
    }
    return image;
}

}  // namespace airpods_art
