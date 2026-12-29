// Other looks for the icons of apps: dark, clear and tinted. An icon is split
// into its background and what's drawn on it, which works for most of them, as
// the background is one color or one gradient that reaches the edge.
#pragma once
#include "../core/pack.h"
#include "apps.h"

namespace icon_styles {

enum Style { kColor, kDark, kClear, kTinted, kStyles };

// What's drawn on an icon, cut out and as large as it can be.
struct Glyph {
    int size = 0;
    std::vector<uint32_t> pixels;  // Premultiplied.
    float scale = 0.6f;            // Of the tile it goes on.
    float back = 0;  // How light the background was.
    bool hadPlate = false;         // For tests.
    pack::Packed packed;           // Instead of `pixels`, while nobody looks.
};

struct Rgb {
    float r = 0, g = 0, b = 0;
    float Light() const { return 0.299f * r + 0.587f * g + 0.114f * b; }
    float Vivid() const { return std::max({r, g, b}) - std::min({r, g, b}); }
};
inline Rgb operator+(Rgb a, Rgb b) { return {a.r + b.r, a.g + b.g, a.b + b.b}; }
inline Rgb operator*(Rgb a, float k) { return {a.r * k, a.g * k, a.b * k}; }
inline float Apart(Rgb a, Rgb b) {
    const float r = a.r - b.r, g = a.g - b.g, c = a.b - b.b;
    return std::sqrt(r * r * 0.9f + g * g * 1.4f + c * c * 0.7f);
}
inline float Smooth(float lo, float hi, float x) {
    const float t = std::clamp((x - lo) / (hi - lo), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

// A color that changes evenly across the icon.
struct Plate {
    Rgb at, right, down;
    Rgb Color(float x, float y) const { return at + right * x + down * y; }

    // The best one for the points, by least squares.
    template <class Points>
    bool Fit(const Points& points) {
        double n = 0, x = 0, y = 0, xx = 0, xy = 0, yy = 0, c[3] = {}, cx[3] = {}, cy[3] = {};
        for (auto& p : points) {
            const float v[3] = {p.color.r, p.color.g, p.color.b};
            n++, x += p.x, y += p.y, xx += p.x * p.x, xy += p.x * p.y, yy += p.y * p.y;
            for (int k = 0; k < 3; k++) {
                c[k] += v[k], cx[k] += v[k] * p.x, cy[k] += v[k] * p.y;
            }
        }
        const double det = n * (xx * yy - xy * xy) - x * (x * yy - xy * y) + y * (x * xy - xx * y);
        if (n < 12 || std::fabs(det) < 1e-9 * n) {
            return false;
        }
        float a[3], r[3], d[3];
        for (int k = 0; k < 3; k++) {
            a[k] = (float)((c[k] * (xx * yy - xy * xy) - x * (cx[k] * yy - xy * cy[k]) + y * (cx[k] * xy - xx * cy[k])) / det);
            r[k] = (float)((n * (cx[k] * yy - cy[k] * xy) - c[k] * (x * yy - xy * y) + y * (x * cy[k] - cx[k] * y)) / det);
            d[k] = (float)((n * (xx * cy[k] - xy * cx[k]) - x * (x * cy[k] - cx[k] * y) + c[k] * (x * xy - xx * y)) / det);
        }
        at = {a[0], a[1], a[2]}, right = {r[0], r[1], r[2]}, down = {d[0], d[1], d[2]};
        return true;
    }
};

// `colored` keeps the colors, for the dark look. Otherwise it's in shades of white.
// `where` gets how much of each pixel of the icon belongs to it.
inline Glyph Face(const IconImage& icon, bool colored);
inline Glyph Cut(const IconImage& icon, bool colored, std::vector<float>* where = nullptr) {
    if (icon.drawing == IconImage::kFace && !where) {
        return Face(icon, colored);
    }
    const int n = icon.size;
    struct Point {
        float x, y;
        Rgb color;
    };
    std::vector<Rgb> color((size_t)n * n);
    std::vector<float> alpha((size_t)n * n), mask((size_t)n * n);
    float area = 0;
    for (size_t i = 0; i < color.size(); i++) {
        const uint32_t p = icon.pixels[i];
        const float a = (p >> 24) / 255.0f, k = a > 0 ? 1 / (a * 255) : 0;
        color[i] = {std::min(1.0f, (p >> 16 & 255) * k), std::min(1.0f, (p >> 8 & 255) * k), std::min(1.0f, (p & 255) * k)};
        alpha[i] = a;
        area += a;
    }
    // How solid the icon is all around a point: 0 close its edge.
    auto around = [&](int x, int y, int reach) {
        float least = 1;
        static const int way[8][2] = {{10, 0}, {-10, 0}, {0, 10}, {0, -10}, {7, 7}, {7, -7}, {-7, 7}, {-7, -7}};
        for (auto& w : way) {
            const int u = x + w[0] * reach / 10, v = y + w[1] * reach / 10;
            least = std::min(least, u < 0 || v < 0 || u >= n || v >= n ? 0.0f : alpha[(size_t)v * n + u]);
        }
        return least;
    };

    Glyph glyph;
    Plate plate;
    const int step = std::max(1, n / 128), thin = std::max(1, n / 40), wide = std::max(3, n / 15);
    if (area > 0.68f * n * n) {
        std::vector<Point> ring, inner, close;
        for (int y = 0; y < n; y += step) {
            for (int x = 0; x < n; x += step) {
                if (alpha[(size_t)y * n + x] > 0.95f && around(x, y, thin) > 0.95f) {
                    const Point p{(x + 0.5f) / n - 0.5f, (y + 0.5f) / n - 0.5f, color[(size_t)y * n + x]};
                    (around(x, y, wide) < 0.5f ? ring : inner).push_back(p);
                }
            }
        }
        if (ring.size() > 24) {
            // From the color in the middle of all, to what most of them follow.
            auto middle = [&](auto part) {
                std::vector<float> v;
                for (auto& p : ring) {
                    v.push_back(p.color.*part);
                }
                std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
                return v[v.size() / 2];
            };
            plate.at = {middle(&Rgb::r), middle(&Rgb::g), middle(&Rgb::b)};
            bool fits = true;
            size_t most = 0;
            for (int turn = 0; turn < 6 && fits; turn++) {
                close.clear();
                const float limit = turn == 0 ? 0.45f : turn < 3 ? 0.28f : 0.18f;
                for (auto& p : ring) {
                    if (Apart(p.color, plate.Color(p.x, p.y)) < limit) {
                        close.push_back(p);
                    }
                }
                most = close.size();
                if (turn >= 3) {
                    // And what of the inside is the same, as gradients aren't quite even.
                    for (auto& p : inner) {
                        if (Apart(p.color, plate.Color(p.x, p.y)) < 0.13f) {
                            close.push_back(p);
                        }
                    }
                }
                fits = plate.Fit(close);
            }
            glyph.hadPlate = fits && most > ring.size() * 0.62f;
        }
    }

    if (glyph.hadPlate) {
        // A background is the same on the left and on the right. A folder with its tab or
        // a page with a folded corner isn't: that's the thing itself.
        float other = 0;
        for (int y = 0; y < n; y++) {
            for (int x = 0; x < n / 2; x++) {
                other += std::fabs(alpha[(size_t)y * n + x] - alpha[(size_t)y * n + n - 1 - x]);
            }
        }
        glyph.hadPlate = other < 0.02f * area;
    }
    if (icon.drawing == IconImage::kObject) {
        glyph.hadPlate = false;  // It only looks like one.
    }
    float light = 0, weight = 0;
    Rgb mean, back;
    if (glyph.hadPlate) {
        float covered = 0;
        int l = n, t = n, r = 0, b = 0;
        for (int y = 0; y < n; y++) {
            for (int x = 0; x < n; x++) {
                const size_t i = (size_t)y * n + x;
                if (alpha[i] <= 0) {
                    continue;
                }
                const float apart = Apart(color[i], plate.Color((x + 0.5f) / n - 0.5f, (y + 0.5f) / n - 0.5f));
                mask[i] = Smooth(0.15f, 0.36f, apart) * alpha[i] * Smooth(0.2f, 0.9f, around(x, y, thin));
                covered += mask[i];
                if (mask[i] > 0.5f) {
                    l = std::min(l, x), r = std::max(r, x), t = std::min(t, y), b = std::max(b, y);
                }
                const float w = mask[i] * apart;
                light += color[i].Light() * w, mean = mean + color[i] * w, weight += w;
            }
        }
        // Nothing on it, only a stripe, or all of it: then it's one thing.
        glyph.hadPlate = std::min(r - l, b - t) > n * 0.18f && covered > 0.02f * area && covered < 0.80f * area && weight > 0;
    }
    float lo = 0, hi = 1;
    if (glyph.hadPlate) {
        light /= weight, mean = mean * (1 / weight), back = plate.at;
        glyph.back = back.Light();
    } else {
        mask = alpha;
        std::vector<float> lights;
        for (size_t i = 0; i < color.size(); i += 3) {
            if (alpha[i] > 0.6f) {
                lights.push_back(color[i].Light());
            }
        }
        if (!lights.empty()) {
            std::sort(lights.begin(), lights.end());
            lo = lights[lights.size() / 20], hi = std::max(lo + 0.15f, lights[lights.size() * 19 / 20]);
        }
    }
    if (where) {
        *where = mask;
    }
    // A white sign on a colored background takes over its color.
    const bool swap = glyph.hadPlate && mean.Vivid() < 0.22f && back.Vivid() > 0.20f;
    const float top = std::max({back.r, back.g, back.b, 0.01f});
    const Rgb lifted = back * (std::max(top, 0.92f) / top);

    int left = n, up = n, right = -1, bottom = -1;
    for (int y = 0; y < n; y++) {
        for (int x = 0; x < n; x++) {
            if (mask[(size_t)y * n + x] > 0.3f) {
                left = std::min(left, x), right = std::max(right, x), up = std::min(up, y), bottom = std::max(bottom, y);
            }
        }
    }
    if (right < left) {
        return glyph;
    }
    const float side = std::max({(float)(right - left + 1), (float)(bottom - up + 1), n * 0.30f}) * 1.04f;
    const float x0 = (left + right + 1 - side) / 2, y0 = (up + bottom + 1 - side) / 2;
    glyph.scale = glyph.hadPlate ? 0.60f : 0.74f;
    glyph.size = std::min(192, n);
    glyph.pixels.assign((size_t)glyph.size * glyph.size, 0);
    // What's most unlike the background is the strongest, and the rest lets the
    // glass through, so that shapes on each other can be told apart on any glass.
    float low = lo, high = hi;
    if (glyph.hadPlate && !colored) {
        std::vector<float> lights;
        for (size_t i = 0; i < color.size(); i += 3) {
            if (mask[i] > 0.7f) {
                lights.push_back(color[i].Light());
            }
        }
        if (!lights.empty()) {
            std::sort(lights.begin(), lights.end());
            low = lights[lights.size() / 14], high = lights[lights.size() * 13 / 14];
        }
    }
    const bool darkSign = glyph.hadPlate && back.Light() > 0.72f;
    auto strength = [&](float l) {
        if (!glyph.hadPlate) {
            return 1.0f;
        }
        // One color that only gets a bit lighter is one tone.
        const float two = 0.60f * Smooth(0.26f, 0.60f, high - low), s = std::clamp((l - low) / std::max(high - low, 0.01f), 0.0f, 1.0f);
        return 1 - two * (darkSign ? s : 1 - s);
    };
    auto shade = [&](size_t i) {
        const float l = color[i].Light();
        const float grey = glyph.hadPlate ? 1 - 0.55f * std::min(1.0f, std::fabs(l - light) * 1.4f) : 0.52f + 0.48f * std::clamp((l - lo) / (hi - lo), 0.0f, 1.0f);
        if (!colored) {
            return glyph.hadPlate ? Rgb{1, 1, 1} : Rgb{grey, grey, grey};  // On a background, its shades are in how much of it there is.
        }
        if (swap) {
            return lifted * grey;
        }
        // Dark on dark can't be seen. What's drawn with black alone gets white.
        const float more = mean.Light() < 0.45f ? std::max(0.0f, 1 - l * 2) * (1 - color[i].Vivid()) * 0.92f : std::max(0.0f, 0.34f - l);
        return glyph.hadPlate ? color[i] * (1 - more) + Rgb{more, more, more} : color[i];
    };
    for (int y = 0; y < glyph.size; y++) {
        for (int x = 0; x < glyph.size; x++) {
            // Between four pixels, by how much of each is there.
            const float u = x0 + (x + 0.5f) * side / glyph.size - 0.5f, v = y0 + (y + 0.5f) * side / glyph.size - 0.5f;
            const int iu = (int)std::floor(u), iv = (int)std::floor(v);
            Rgb sum;
            float a = 0;
            for (int k = 0; k < 4; k++) {
                const int px = iu + (k & 1), py = iv + (k >> 1);
                if (px < 0 || py < 0 || px >= n || py >= n) {
                    continue;
                }
                const size_t i = (size_t)py * n + px;
                const float w = (k & 1 ? u - iu : 1 - u + iu) * (k >> 1 ? v - iv : 1 - v + iv) * mask[i] * (colored ? 1 : strength(color[i].Light()));
                if (w > 0) {
                    sum = sum + shade(i) * w;
                    a += w;
                }
            }
            auto byte = [](float f) { return (uint32_t)std::lround(std::clamp(f, 0.0f, 1.0f) * 255); };
            glyph.pixels[(size_t)y * glyph.size + x] = byte(a) << 24 | byte(std::min(sum.r, a)) << 16 | byte(std::min(sum.g, a)) << 8 | byte(std::min(sum.b, a));
        }
    }
    return glyph;
}

// Two halves of a face, one light and one in a color, with dark lines on both. The
// light one stays bright, the other lets the glass through, and the lines turn
// around: holes in the light one, and bright on the other.
inline Glyph Face(const IconImage& icon, bool colored) {
    const int n = icon.size;
    Glyph glyph;
    glyph.size = n, glyph.hadPlate = true, glyph.scale = 1;
    glyph.pixels.assign((size_t)n * n, 0);
    for (int y = 0; y < n; y++) {
        // From both sides, which half the lines are on.
        std::vector<float> half(n, -1);
        auto color = [&](int x) {
            const uint32_t p = icon.pixels[(size_t)y * n + x];
            const float k = 1.0f / std::max(1u, p >> 24);
            return Rgb{std::min(1.0f, (p >> 16 & 255) * k), std::min(1.0f, (p >> 8 & 255) * k), std::min(1.0f, (p & 255) * k)};
        };
        for (int x = 0; x < n; x++) {
            const Rgb c = color(x);
            if (icon.pixels[(size_t)y * n + x] >> 24 > 200 && std::max({c.r, c.g, c.b}) > 0.80f) {
                half[x] = Smooth(0.45f, 0.80f, c.r);  // The colored one is blue.
            }
        }
        for (int x = 1; x < n; x++) {
            half[x] = half[x] < 0 ? half[x - 1] : half[x];
        }
        for (int x = n - 1; x-- > 0;) {
            half[x] = half[x] < 0 ? half[x + 1] : half[x];
        }
        for (int x = 0; x < n; x++) {
            const float a = (icon.pixels[(size_t)y * n + x] >> 24) / 255.0f, light = std::max(half[x], 0.0f);
            const Rgb c = color(x);
            const float line = 1 - Smooth(0.10f, 0.78f, std::max({c.r, c.g, c.b}));
            const float bright = light * (1 - line) + (1 - light) * line;
            Rgb out{1, 1, 1};
            float alpha = a * (0.16f + 0.80f * bright);
            if (colored) {
                out = Rgb{0.05f, 0.13f, 0.25f} * (1 - bright) + Rgb{0.16f, 0.66f, 1.0f} * bright;
                alpha = a * (0.45f + 0.55f * bright);
            }
            auto byte = [](float f) { return (uint32_t)std::lround(std::clamp(f, 0.0f, 1.0f) * 255); };
            glyph.pixels[(size_t)y * n + x] = byte(alpha) << 24 | byte(out.r * alpha) << 16 | byte(out.g * alpha) << 8 | byte(out.b * alpha);
        }
    }
    return glyph;
}

// An icon in its own colors for a piece of glass: its background lets the glass
// through, and what's drawn on it doesn't. One without a background is as it is.
inline Glyph Glassy(const IconImage& icon) {
    std::vector<float> mask;
    const Glyph cut = icon.fullBleed ? Cut(icon, true, &mask) : Glyph{};
    Glyph glyph;
    glyph.size = icon.size;
    glyph.pixels = icon.pixels;
    glyph.hadPlate = cut.hadPlate;
    glyph.scale = icon.fullBleed ? 1.0f : 0.74f;
    for (size_t i = 0; icon.fullBleed && i < glyph.pixels.size(); i++) {
        // More of it stays at the bottom, like in thick glass.
        const float y = (float)(i / icon.size) / icon.size, plate = cut.hadPlate ? 0.60f + 0.20f * y + (cut.back > 0.78f ? 0.24f * (1 - 0.6f * y) : 0) : 0.90f;  // White has to stay white on the dark.
        const float keep = plate + (1 - plate) * (cut.hadPlate ? std::clamp(mask[i] * 1.15f, 0.0f, 1.0f) : 0.0f);
        const uint32_t p = glyph.pixels[i];
        uint32_t out = 0;
        for (int k = 0; k < 32; k += 8) {
            out |= (uint32_t)std::lround((p >> k & 255) * keep) << k;
        }
        glyph.pixels[i] = out;
    }
    return glyph;
}

// How it's drawn: 0 = in its colors on glass, 1 = cut out in its colors, 2 = in white.
inline int KindOf(int style) { return style == kColor ? 0 : style == kDark ? 1 : 2; }
inline Glyph Look(const IconImage& icon, int kind) {
    if (icon.packed) {
        IconImage whole;
        whole.size = icon.size, whole.fullBleed = icon.fullBleed, whole.drawing = icon.drawing, whole.pixels = icon.packed->Unpack();
        if (whole.pixels.empty()) {
            return {};
        }
        return Look(whole, kind);
    }
    return kind ? Cut(icon, kind == 1) : Glassy(icon);
}
inline std::shared_ptr<const Glyph> Made(const IconImage& icon, int kind, bool ahead = false) {
    static std::mutex mutex;
    std::shared_ptr<const Glyph> made;
    {
        std::lock_guard lock(mutex);
        if (icon.made && (icon.madeFor == kind || !icon.IsWhole())) {  // Another look has to do until it's loaded again.
            made = icon.keep || ahead ? icon.made : std::exchange(icon.made, nullptr);
        }
    }
    if (made && made->packed.count) {
        auto whole = std::make_shared<Glyph>();
        whole->size = made->size, whole->scale = made->scale, whole->back = made->back, whole->hadPlate = made->hadPlate;
        whole->pixels = made->packed.Unpack();
        return whole;
    }
    if (made) {
        return made;
    }
    const auto glyph = std::make_shared<const Glyph>(Look(icon, kind));
    if (icon.keep || ahead) {
        std::lock_guard lock(mutex);
        icon.made = glyph, icon.madeFor = kind;
    }
    return glyph;
}

// The color of the tinted look: the one Windows uses, or one of those for widgets.
inline Rgb WindowsColor();
// The look that was chosen. Colored icons get dark with everything else.
inline int Current() { return g_settings.iconStyle == kColor && g_settings.iconDark && IsDark() ? kDark : g_settings.iconStyle; }
// For the thread that loads an icon.
inline void MakeAhead(const std::shared_ptr<IconImage>& icon) {
    if (!icon) {
        return;
    }
    Made(*icon, KindOf(Current()), true);
    auto packed = std::make_shared<pack::Packed>();
    if (icon->pixels.size() > 4096 && packed->Pack(icon->pixels)) {
        icon->packed = std::move(packed);
        Free(icon->pixels);
    }
}
inline const bool kMakesAhead = (g_makeAhead = MakeAhead, true);
// Only its look stays, which is all that's needed of most. Loaded again for another one.
inline void KeepLook(IconImage& icon) {
    const int kind = KindOf(Current());
    auto glyph = std::make_shared<Glyph>(Look(icon, kind));
    if (glyph->pixels.empty()) {
        return;
    }
    if (glyph->packed.Pack(glyph->pixels)) {
        Free(glyph->pixels);
    }
    Free(icon.pixels);
    icon.made = glyph, icon.madeFor = kind, icon.keep = true;
}
inline bool IsLookOld(const IconImage& icon) { return !icon.IsWhole() && icon.madeFor != KindOf(Current()); }

inline Rgb WindowsColor() {
    DWORD value = 0, size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", L"AccentColor", RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS) {
        return {0.25f, 0.55f, 0.95f};
    }
    return {(value & 255) / 255.0f, (value >> 8 & 255) / 255.0f, (value >> 16 & 255) / 255.0f};
}

}  // namespace icon_styles
