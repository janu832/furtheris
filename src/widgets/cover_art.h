// The cover of what plays, drawn sharp at any size.
#pragma once
#include "../glass/canvas.h"
#include "music.h"

namespace music {

// Half as large, as often as it takes to be near `side`, so that nothing flickers in it.
inline UINT Halved(const Cover& cover, float side, std::vector<uint32_t>& out) {
    out = cover.pixels;
    UINT n = cover.size;
    while (n / 2 >= side && n > 8) {
        std::vector<uint32_t> half((size_t)(n / 2) * (n / 2));
        for (UINT y = 0; y < n / 2; y++) {
            for (UINT x = 0; x < n / 2; x++) {
                const uint32_t* a = &out[(size_t)y * 2 * n + x * 2];
                const uint32_t p[] = {a[0], a[1], a[n], a[n + 1]};
                uint32_t even = 0, odd = 0;
                for (uint32_t v : p) {
                    even += v & 0xFF00FF, odd += v >> 8 & 0xFF;
                }
                half[(size_t)y * (n / 2) + x] = (even >> 2 & 0xFF00FF) | (odd >> 2 & 0xFF) << 8;
            }
        }
        out = std::move(half);
        n /= 2;
    }
    return n;
}

// Returns whether there was a cover to draw.
inline bool PaintPixels(Pen& pen, const std::vector<uint32_t>& pixels, UINT n, const D2D_RECT_F& place, const D2D_RECT_F& r, float round, float opacity = 1) {
    ComPtr<ID2D1Bitmap> bitmap;
    ComPtr<ID2D1BitmapBrush> brush;
    D2D1_BITMAP_PROPERTIES props{{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE}, 96, 96};
    const D2D1_BITMAP_BRUSH_PROPERTIES tiles{D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR};
    D2D1_BRUSH_PROPERTIES at{opacity, {}};
    at.transform._11 = (place.right - place.left) / n, at.transform._22 = (place.bottom - place.top) / n;
    at.transform._31 = place.left, at.transform._32 = place.top;
    if (!n || FAILED(pen.t->CreateBitmap({n, n}, pixels.data(), n * 4, &props, &bitmap)) ||
        FAILED(pen.t->CreateBitmapBrush(bitmap.Get(), &tiles, &at, &brush))) {
        return false;
    }
    const D2D1_ROUNDED_RECT shape{r, round, round};
    pen.t->FillRoundedRectangle(&shape, brush.Get());
    return true;
}
inline bool PaintCover(Pen& pen, const Cover* cover, const D2D_RECT_F& r, float round) {
    if (!cover || !cover->size) {
        return false;
    }
    std::vector<uint32_t> pixels;
    const UINT n = Halved(*cover, r.right - r.left, pixels);
    return PaintPixels(pen, pixels, n, r, r, round);
}

// The colors of a cover, soft and darker, as something to write on. 48 x 48.
inline std::vector<uint32_t> Mood(const Cover* cover) {
    constexpr int kSmall = 6, kOut = 48;
    float grid[kSmall][kSmall][3];
    std::vector<uint32_t> tiny;
    const UINT n = cover && cover->size ? Halved(*cover, 24, tiny) : 0;
    for (int y = 0; y < kSmall; y++) {
        for (int x = 0; x < kSmall; x++) {
            float c[3] = {0.30f - 0.02f * y, 0.33f - 0.025f * y, 0.42f - 0.025f * y};
            if (n) {
                float sum[3] = {}, count = 0;
                for (UINT v = y * n / kSmall; v < std::max<UINT>((y + 1) * n / kSmall, y * n / kSmall + 1) && v < n; v++) {
                    for (UINT u = x * n / kSmall; u < std::max<UINT>((x + 1) * n / kSmall, x * n / kSmall + 1) && u < n; u++) {
                        const uint32_t p = tiny[(size_t)v * n + u];
                        sum[0] += (p >> 16 & 255) / 255.0f, sum[1] += (p >> 8 & 255) / 255.0f, sum[2] += (p & 255) / 255.0f, count++;
                    }
                }
                const float grey = (sum[0] * 0.3f + sum[1] * 0.59f + sum[2] * 0.11f) / count;
                // Bright covers get darker than dark ones, so that white can be read on all.
                const float dark = 0.80f - 0.42f * grey;
                for (int k = 0; k < 3; k++) {
                    c[k] = std::clamp((grey + (sum[k] / count - grey) * 1.35f) * dark + 0.03f, 0.0f, 1.0f);
                }
            }
            std::copy(c, c + 3, grid[y][x]);
        }
    }
    std::vector<uint32_t> out(kOut * kOut);
    for (int y = 0; y < kOut; y++) {
        for (int x = 0; x < kOut; x++) {
            // Smooth in both directions: a bell over the few colors.
            const float u = (x + 0.5f) / kOut * kSmall - 0.5f, v = (y + 0.5f) / kOut * kSmall - 0.5f;
            float sum[3] = {}, all = 0;
            for (int j = 0; j < kSmall; j++) {
                for (int i = 0; i < kSmall; i++) {
                    const float w = std::exp(-((u - i) * (u - i) + (v - j) * (v - j)) / 1.1f);
                    for (int k = 0; k < 3; k++) {
                        sum[k] += grid[j][i][k] * w;
                    }
                    all += w;
                }
            }
            auto byte = [&](int k) { return (uint32_t)std::lround(std::clamp(sum[k] / all, 0.0f, 1.0f) * 255); };
            out[(size_t)y * kOut + x] = 0xFF000000 | byte(0) << 16 | byte(1) << 8 | byte(2);
        }
    }
    return out;
}

// A note, for when there's no cover.
inline void PaintNote(Pen& pen, float x, float y, float size, const Color& c) {
    const float u = size * 0.021f;
    const Color full{c.r, c.g, c.b};
    // As one thing, or it would be brighter where its parts meet.
    D2D1_LAYER_PARAMETERS layer{};
    layer.contentBounds = {x - size, y - size, x + size, y + size};
    layer.maskTransform._11 = layer.maskTransform._22 = 1;
    layer.opacity = c.a;
    pen.t->PushLayer(&layer, nullptr);
    pen.Dot(x - 7 * u, y + 9 * u, 4.2f * u, full);
    pen.Dot(x + 7 * u, y + 7 * u, 4.2f * u, full);
    pen.Path({{x - 3.9f * u, y + 9 * u}, {x - 3.9f * u, y - 9 * u}, {x + 10.1f * u, y - 12 * u}, {x + 10.1f * u, y + 7 * u}}, false, full, 2.4f * u);
    pen.t->PopLayer();
}

}  // namespace music
