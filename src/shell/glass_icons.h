// Icons on small pieces of glass, where there's no real glass to draw them on:
// in the settings, in the search and in Files. They follow the style that was
// chosen for the dock, so every icon gets its colors.
#pragma once
#include <set>

#include "../core/away.h"
#include "../widgets/clock_face.h"
#include "icon_styles.h"

struct GlassLook {
    bool dark = false;
    int style = icon_styles::kColor;
    icon_styles::Rgb tint;

    static GlassLook Now() {
        const auto& t = clock_face::kTints[std::clamp(g_settings.iconTint, 0, clock_face::kTintCount - 1)];
        return {IsDark(), icon_styles::Current(), g_settings.iconTint ? icon_styles::Rgb{t.r, t.g, t.b} : icon_styles::WindowsColor()};
    }
    // Bright enough on the dark, whatever the color is.
    icon_styles::Rgb Bright() const { return tint * std::max(1.0f, 0.95f / std::max({tint.r, tint.g, tint.b, 0.05f})); }
    // Of a sign that has a color of its own.
    Color Ink(const Color& own) const {
        if (style != icon_styles::kDark) {
            return Ink();
        }
        const float up = std::max(1.0f, 0.95f / std::max({own.r, own.g, own.b, 0.05f}));
        return {std::min(1.0f, own.r * up * 0.92f + 0.08f), std::min(1.0f, own.g * up * 0.92f + 0.08f), std::min(1.0f, own.b * up * 0.92f + 0.08f)};
    }
    // Of a sign on the glass.
    Color Ink() const {
        const auto b = Bright();
        return style == icon_styles::kClear && !dark ? Color{0.16f, 0.17f, 0.20f} : style == icon_styles::kTinted ? Color{b.r * 0.8f + 0.2f, b.g * 0.8f + 0.2f, b.b * 0.8f + 0.2f} : Color{1, 1, 1};
    }
};

namespace glass_tile {

inline constexpr float kRound = 0.27f;  // Of its width.

// Counted here for each pixel, with `at(down, edge, facing)` giving its color:
// `down` is 0 at the top and 1 at the bottom, `edge` is how deep in it is, and
// `facing` is 1 where the edge looks at the light and -1 where it looks away.
// Counted once for all that have the same `name`.
template <class At>
void Draw(Pen& pen, const D2D_RECT_F& r, std::vector<float> name, At at) {
    const int size = (int)std::lround(r.right - r.left);
    if (size < 4) {
        return;
    }
    name.push_back((float)size);
    const D2D_RECT_F to{std::round(r.left), std::round(r.top), std::round(r.left) + size, std::round(r.top) + size};
    auto* kept = pen.serial ? Plotter::Kept() : nullptr;
    if (kept) {
        if (const auto had = kept->find(name); had != kept->end()) {
            pen.t->DrawBitmap(had->second.Get(), &to, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
            return;
        }
    }
    const float radius = size * kRound, half = size / 2.0f;
    std::vector<uint32_t> pixels((size_t)size * size);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            const float px = x + 0.5f - half, py = y + 0.5f - half;
            const float qx = std::abs(px) - half + radius, qy = std::abs(py) - half + radius;
            const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f), away = std::sqrt(ox * ox + oy * oy);
            const float edge = radius - away - std::min(std::max(qx, qy), 0.0f);
            const float cover = std::clamp(edge + 0.5f, 0.0f, 1.0f);
            if (cover <= 0) {
                continue;
            }
            float nx = qx > qy ? 1.0f : 0.0f, ny = 1 - nx;
            if (away > 0.001f) {
                nx = ox / away, ny = oy / away;
            }
            const float facing = -0.6f * (px < 0 ? -nx : nx) - 0.8f * (py < 0 ? -ny : ny);
            const Color c = at((y + 0.5f) / size, std::max(edge, 0.0f), facing);
            const float alpha = std::clamp(c.a, 0.0f, 1.0f) * cover;
            auto part = [&](float v) { return (uint32_t)std::lround(std::clamp(v, 0.0f, 1.0f) * alpha * 255); };
            pixels[(size_t)y * size + x] = (uint32_t)std::lround(alpha * 255) << 24 | part(c.r) << 16 | part(c.g) << 8 | part(c.b);
        }
    }
    ComPtr<ID2D1Bitmap> bitmap;
    const D2D1_BITMAP_PROPERTIES props{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
    if (SUCCEEDED(pen.t->CreateBitmap({(UINT32)size, (UINT32)size}, pixels.data(), size * 4, &props, &bitmap))) {
        pen.t->DrawBitmap(bitmap.Get(), &to, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
        if (kept && size <= 96) {
            if (kept->size() >= 64) {
                kept->clear();
            }
            (*kept)[name] = bitmap;
        }
    }
}

// The glass itself. `color` is what it's colored with, if it is.
inline void Back(Pen& pen, const D2D_RECT_F& r, const GlassLook& look, const Color* color = nullptr) {
    const float size = r.right - r.left, radius = size * kRound;
    for (float k : {0.05f, 0.025f}) {  // A soft shadow below.
        pen.Fill({r.left - size * k * 0.5f, r.top + size * k * 0.4f, r.right + size * k * 0.5f, r.bottom + size * k * 1.4f}, radius * (1 + k), {0, 0, 0, look.dark ? 0.14f : 0.06f});
    }
    Color top, bottom;
    if (look.style == icon_styles::kDark) {
        top = {0.25f, 0.255f, 0.28f, 0.94f}, bottom = {0.085f, 0.09f, 0.105f, 0.94f};
    } else if (look.style == icon_styles::kTinted) {
        const auto b = look.Bright();
        top = {0.10f + b.r * 0.16f, 0.10f + b.g * 0.16f, 0.10f + b.b * 0.16f, 0.94f};
        bottom = {0.04f + b.r * 0.06f, 0.04f + b.g * 0.06f, 0.04f + b.b * 0.06f, 0.94f};
    } else if (look.style == icon_styles::kColor && color) {
        auto up = [](float v) { return std::min(1.0f, v + 0.16f * (1 - v) + 0.05f); };
        top = {up(color->r), up(color->g), up(color->b), 0.90f}, bottom = {color->r * 0.92f, color->g * 0.92f, color->b * 0.92f, 0.96f};
    } else if (look.dark) {
        top = {1, 1, 1, 0.27f}, bottom = {1, 1, 1, 0.12f};
    } else {
        top = {1, 1, 1, 0.96f}, bottom = {0.84f, 0.88f, 0.94f, 0.92f};
    }
    Draw(pen, r, {0, top.r, top.g, top.b, top.a, bottom.r, bottom.g, bottom.b, bottom.a}, [&](float down, float, float) {
        auto mix = [&](float a, float b) { return a + (b - a) * down; };
        return Color{mix(top.r, bottom.r), mix(top.g, bottom.g), mix(top.b, bottom.b), mix(top.a, bottom.a)};
    });
}

// Light on it: from above, and along its edge.
inline void Shine(Pen& pen, const D2D_RECT_F& r, const GlassLook& look) {
    const float line = std::max(1.0f, (r.right - r.left) / 40);
    const bool pale = !look.dark && look.style == icon_styles::kClear;
    Draw(pen, r, {1, pale ? 1.0f : 0.0f, r.right - r.left}, [&](float down, float edge, float facing) {
        const float to = std::max(facing, 0.0f), back = std::max(-facing, 0.0f);
        const float rim = std::exp(-std::max(edge - line * 0.5f, 0.0f) / (line * 0.7f));
        const float light = rim * (0.14f + 0.66f * to * std::sqrt(to) + 0.36f * back * back) + 0.17f * std::max(0.0f, 1 - down / 0.52f);
        const float shade = pale ? rim * 0.16f * (1 - to) : 0;  // Else white on white has no edge.
        const float alpha = light + shade * (1 - light);
        const float white = alpha > 0 ? light / alpha : 1;
        return Color{white, white, white, alpha};
    });
}

}  // namespace glass_tile

class GlassIcons {
   public:
    // Before each drawing, as a bitmap belongs to what it's drawn on.
    // With `aside`, icons that are new are made on threads of their own. Until then there's
    // plain glass, and `Arrived` says when to draw again.
    void Begin(bool aside = false) { m_begins = true, m_aside = aside; }
    bool Arrived() {
        std::lock_guard lock(m_made->mutex);
        for (auto& [key, sign] : m_made->done) {
            m_asked.erase(key);
            if (sign.image) {
                m_images.push_back(sign.image);
            }
            m_scaled[key] = std::move(sign);
        }
        return !std::exchange(m_made->done, {}).empty();
    }
    // The graphics card is left alone, and any bitmap would keep it.
    void Lost() { m_bitmaps.clear(); }
    void Clear() { m_images.clear(), m_scaled.clear(), m_bitmaps.clear(); }
    // While it isn't seen. Some small ones stay, so that they're there at once.
    void Rest() {
        m_bitmaps.clear();
        std::erase_if(m_scaled, [](auto& one) { return one.second.pixels.empty(); });  // Maybe the next time.
        if (m_scaled.size() > 120) {
            Clear();
        }
    }

    // The first one of `names` that Furtheris comes with. False if there's none.
    bool Paint(Pen& pen, std::initializer_list<PCWSTR> names, const D2D_RECT_F& r, const GlassLook& look) {
        const int number = First(names), size = Size(r);
        return number && Glass(pen, {(size_t)number, size, look.style, look.dark}, r, look, [number, size] { return LoadFromSet(number, size <= 48 ? 128 : 256); }, false);
    }
    // Any app's.
    bool Paint(Pen& pen, const std::shared_ptr<IconImage>& icon, const D2D_RECT_F& r, const GlassLook& look) {
        return icon && Glass(pen, {(size_t)icon.get(), Size(r), look.style, look.dark}, r, look, [icon] { return icon; }, true);
    }
    // Without glass, for a folder.
    bool PaintPlain(Pen& pen, std::initializer_list<PCWSTR> names, const D2D_RECT_F& r, float opacity) {
        const int number = First(names), size = Size(r);
        // Folders are in the color that was chosen too, and stay as they are otherwise.
        const GlassLook look = GlassLook::Now();
        const bool own = look.style != icon_styles::kTinted && look.style != icon_styles::kClear;
        const Key key{(size_t)number, size, own ? -1 : -1 - look.style, !own && look.dark};
        if (!number || size < 4) {
            return false;
        }
        const auto [at, fresh] = m_scaled.try_emplace(key);
        if (fresh) {
            if (const auto image = LoadFromSet(number, 256)) {
                at->second = {size, Scale(image->pixels, image->size, size)};
                const auto b = look.style == icon_styles::kTinted ? look.Bright() : look.dark ? icon_styles::Rgb{0.86f, 0.88f, 0.92f} : icon_styles::Rgb{0.70f, 0.74f, 0.80f};
                for (uint32_t& p : at->second.pixels) {
                    if (own || !(p >> 24)) {
                        continue;
                    }
                    const float a = (p >> 24) / 255.0f, light = icon_styles::Rgb{(p >> 16 & 255) / 255.0f, (p >> 8 & 255) / 255.0f, (p & 255) / 255.0f}.Light() / a;
                    auto part = [&](float v) { return (uint32_t)std::lround(std::clamp(v * (0.45f + 0.75f * light), 0.0f, 1.0f) * a * 255); };
                    p = (p & 0xFF000000) | part(b.r) << 16 | part(b.g) << 8 | part(b.b);
                }
            }
        }
        return Put(pen, key, at->second, {std::round(r.left), std::round(r.top), std::round(r.left) + size, std::round(r.top) + size}, 0, opacity);
    }

    // Each pixel is the mean of all that it covers. Both are premultiplied.
    static std::vector<uint32_t> Scale(const std::vector<uint32_t>& from, int n, int size) {
        std::vector<uint32_t> to((size_t)size * size);
        const float k = (float)n / size;
        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                const float l = x * k, t = y * k, r = l + std::max(k, 1.0f), b = t + std::max(k, 1.0f);
                float sum[4] = {}, all = 0;
                for (int v = (int)t; v < std::min(n, (int)std::ceil(b)); v++) {
                    for (int u = (int)l; u < std::min(n, (int)std::ceil(r)); u++) {
                        const float part = (std::min(r, u + 1.0f) - std::max(l, (float)u)) * (std::min(b, v + 1.0f) - std::max(t, (float)v));
                        const uint32_t p = from[(size_t)v * n + u];
                        for (int i = 0; i < 4; i++) {
                            sum[i] += part * (p >> (i * 8) & 255);
                        }
                        all += part;
                    }
                }
                uint32_t pixel = 0;
                for (int i = 0; i < 4 && all > 0; i++) {
                    pixel |= (uint32_t)std::lround(sum[i] / all) << (i * 8);
                }
                to[(size_t)y * size + x] = pixel;
            }
        }
        return to;
    }

   private:
    using Key = std::tuple<size_t, int, int, bool>;  // Which one, how large, its style, and on what.
    struct Sign {
        int size = 0;
        std::vector<uint32_t> pixels;
        bool whole = false;  // As large as the glass.
        std::shared_ptr<IconImage> image;
    };

    static int Size(const D2D_RECT_F& r) { return (int)std::lround(r.right - r.left); }
    static int First(std::initializer_list<PCWSTR> names) {
        for (PCWSTR name : names) {
            if (const int number = icon_set::Number(icon_set::Core(name)); icon_set::Resource(number)) {
                return number;
            }
        }
        return 0;
    }

    static Sign MakeSign(int size, const GlassLook& look, const std::shared_ptr<IconImage>& image, bool named) {
        Sign sign;
        if (image) {
            if (named) {
                sign.image = image;  // Its address is its name here.
            }
            const bool colored = look.style == icon_styles::kColor;
            const auto made = icon_styles::Made(*image, icon_styles::KindOf(look.style));
            const icon_styles::Glyph& g = *made;
            if (!g.pixels.empty()) {
                sign.whole = g.scale >= 1;
                sign.size = sign.whole ? size : std::max(4, (int)std::lround(size * (colored ? g.scale : std::min(0.86f, g.scale * (size <= 48 ? 1.18f : 1.06f)))));
                sign.pixels = Scale(g.pixels, g.size, sign.size);
                if (!colored && look.style != icon_styles::kDark) {
                    const Color ink = look.Ink();
                    for (uint32_t& p : sign.pixels) {
                        p = (p & 0xFF000000) | (uint32_t)std::lround((p >> 16 & 255) * ink.r) << 16 | (uint32_t)std::lround((p >> 8 & 255) * ink.g) << 8 | (uint32_t)std::lround((p & 255) * ink.b);
                    }
                }
            }
        }
        return sign;
    }

    template <class Load>
    bool Glass(Pen& pen, const Key& key, const D2D_RECT_F& place, const GlassLook& look, Load load, bool named) {
        const int size = std::get<1>(key);
        if (size < 8) {
            return false;
        }
        if (m_aside && !m_scaled.contains(key)) {
            if (m_asked.insert(key).second) {
                away::Do([key, look, load, named, made = m_made] {
                    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
                    Sign sign = MakeSign(std::get<1>(key), look, load(), named);
                    std::lock_guard lock(made->mutex);
                    made->done.emplace_back(key, std::move(sign));
                });
            }
            const D2D_RECT_F r{std::round(place.left), std::round(place.top), std::round(place.left) + size, std::round(place.top) + size};
            glass_tile::Back(pen, r, look);
            glass_tile::Shine(pen, r, look);
            return true;
        }
        const auto [at, fresh] = m_scaled.try_emplace(key);
        Sign& sign = at->second;
        if (fresh) {
            sign = MakeSign(size, look, load(), named);
            if (sign.image) {
                m_images.push_back(sign.image);
            }
        }
        if (sign.pixels.empty()) {
            return false;
        }
        const D2D_RECT_F r{std::round(place.left), std::round(place.top), std::round(place.left) + size, std::round(place.top) + size};
        const float in = std::floor((size - sign.size) / 2.0f);
        glass_tile::Back(pen, r, look);
        Put(pen, key, sign, {r.left + in, r.top + in, r.left + in + sign.size, r.top + in + sign.size}, sign.whole ? size * glass_tile::kRound : 0, 1);
        glass_tile::Shine(pen, r, look);
        return true;
    }

    bool Put(Pen& pen, const Key& key, const Sign& sign, const D2D_RECT_F& r, float radius, float opacity) {
        if (sign.pixels.empty()) {
            return false;
        }
        if (const bool begins = std::exchange(m_begins, false); pen.serial != m_serial || (begins && (!pen.serial || m_bitmaps.size() > 160))) {
            m_bitmaps.clear();
        }
        m_serial = pen.serial;
        ComPtr<ID2D1Bitmap>& bitmap = m_bitmaps[key];
        const D2D1_BITMAP_PROPERTIES props{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
        if (!bitmap && FAILED(pen.t->CreateBitmap({(UINT32)sign.size, (UINT32)sign.size}, sign.pixels.data(), sign.size * 4, &props, &bitmap))) {
            return false;
        }
        if (radius <= 0) {
            pen.t->DrawBitmap(bitmap.Get(), &r, opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
            return true;
        }
        ComPtr<ID2D1BitmapBrush> brush;
        const D2D1_BITMAP_BRUSH_PROPERTIES tiles{D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR};
        D2D1_BRUSH_PROPERTIES at{opacity, {}};
        at.transform._11 = at.transform._22 = 1, at.transform._31 = r.left, at.transform._32 = r.top;
        if (FAILED(pen.t->CreateBitmapBrush(bitmap.Get(), &tiles, &at, &brush))) {
            return false;
        }
        const D2D1_ROUNDED_RECT shape{r, radius, radius};
        pen.t->FillRoundedRectangle(&shape, brush.Get());
        return true;
    }

    std::vector<std::shared_ptr<IconImage>> m_images;
    std::map<Key, Sign> m_scaled;
    std::map<Key, ComPtr<ID2D1Bitmap>> m_bitmaps;
    struct Made {
        std::mutex mutex;
        std::vector<std::pair<Key, Sign>> done;
    };
    std::shared_ptr<Made> m_made = std::make_shared<Made>();
    std::set<Key> m_asked;
    bool m_begins = true, m_aside = false;
    unsigned m_serial = 0;
};
