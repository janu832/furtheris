// Text as a piece of glass: a distance field with the direction and strength of
// its bevel, for the "PsRelief" shader. It's made in one size, and can be drawn
// in any.
#pragma once
#include <dwrite_1.h>
#include <wincodec.h>

#include "../glass/canvas.h"

struct Relief {
    struct Texel {
        int16_t distance, bevelX, bevelY, unused;
    };
    static constexpr float kDigits = 200;  // Height of the digits it's made in.
    static constexpr float kMargin = 48;   // Around them, also the farthest distance.
    static constexpr float kBevel = 21;    // Width of the curved edge.

    int width = 0, height = 0;
    std::vector<Texel> texels;

    ID3D11ShaderResourceView* View(ID3D11Device* device) {
        if (!m_view && !texels.empty()) {
            D3D11_TEXTURE2D_DESC td{};
            td.Width = width, td.Height = height;
            td.MipLevels = td.ArraySize = 1;
            td.Format = DXGI_FORMAT_R16G16B16A16_SNORM;
            td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_IMMUTABLE;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            D3D11_SUBRESOURCE_DATA data{texels.data(), (UINT)width * (UINT)sizeof(Texel), 0};
            ComPtr<ID3D11Texture2D> texture;
            if (SUCCEEDED(device->CreateTexture2D(&td, &data, &texture)) && SUCCEEDED(device->CreateShaderResourceView(texture.Get(), nullptr, &m_view))) {
                Free(texels);  // The graphics card has them now. Made again when that's lost.
            }
        }
        return m_view.Get();
    }

    // Signed distances to the edge of what's covered, negative inside.
    static std::vector<float> Distances(const std::vector<float>& cover, int w, int h) {
        constexpr float kFar = 1e10f;
        std::vector<float> outer(cover.size()), inner(cover.size());
        for (size_t i = 0; i < cover.size(); i++) {
            // The part of a pixel that's covered says where in it the edge is.
            const float a = cover[i], d = 0.5f - a;
            outer[i] = a >= 1 ? 0 : a <= 0 ? kFar : d > 0 ? d * d : 0;
            inner[i] = a >= 1 ? kFar : a <= 0 ? 0 : d < 0 ? d * d : 0;
        }
        Transform(outer, w, h);
        Transform(inner, w, h);
        for (size_t i = 0; i < cover.size(); i++) {
            outer[i] = std::sqrt(outer[i]) - std::sqrt(inner[i]);
        }
        return outer;
    }

    // From how much each pixel is covered.
    static Relief Make(const std::vector<float>& cover, int w, int h, float round) {
        Relief r;
        r.width = w, r.height = h;
        std::vector<float> d = Distances(cover, w, h);
        // Made thinner and then grown again, which rounds the corners.
        std::vector<float> thin(d.size());
        for (size_t i = 0; i < d.size(); i++) {
            thin[i] = std::clamp(0.5f - (d[i] + round), 0.0f, 1.0f);
        }
        d = Distances(thin, w, h);
        std::vector<V2> field(d.size());
        for (size_t i = 0; i < d.size(); i++) {
            field[i] = {d[i] - round, 0};
        }
        Smooth(field, w, h, 1.3f);
        for (size_t i = 0; i < d.size(); i++) {
            d[i] = field[i].x;
        }
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                const int x0 = std::max(x - 1, 0), x1 = std::min(x + 1, w - 1), y0 = std::max(y - 1, 0), y1 = std::min(y + 1, h - 1);
                const float gx = d[y * w + x1] - d[y * w + x0], gy = d[y1 * w + x] - d[y0 * w + x];
                const float length = std::sqrt(gx * gx + gy * gy), t = std::clamp(-d[y * w + x] / kBevel, 0.0f, 1.0f);
                const float m = (1 - t) * (1 - t);
                field[y * w + x] = length > 1e-6f ? V2{gx * m / length, gy * m / length} : V2{0, 0};
            }
        }
        Smooth(field, w, h, 3.4f);

        auto snorm = [](float v) { return (int16_t)std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f); };
        r.texels.resize(d.size());
        for (size_t i = 0; i < d.size(); i++) {
            r.texels[i] = {snorm(d[i] / kMargin), snorm(field[i].x), snorm(field[i].y), 0};
        }
        return r;
    }

    // The lines are centered, one below the other.
    static Relief Text(const std::vector<std::wstring>& lines) {
        Relief none;
        PCWSTR family = Family();
        ComPtr<IDWriteTextFormat> font;
        const float em = kDigits / 0.70f;
        if (!Ui::DWrite() || FAILED(Ui::DWrite()->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                                                   DWRITE_FONT_STRETCH_NORMAL, em, L"en-us", &font))) {
            return none;
        }
        font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        struct Line {
            ComPtr<IDWriteTextLayout> layout;
            float width = 0, baseline = 0;
        };
        std::vector<Line> all;
        float widest = 1;
        for (auto& text : lines) {
            Line line;
            DWRITE_TEXT_METRICS metrics{};
            DWRITE_LINE_METRICS inner{};
            UINT32 count = 0;
            if (FAILED(Ui::DWrite()->CreateTextLayout(text.c_str(), (UINT32)text.size(), font.Get(), 10000, 1000, &line.layout))) {
                return none;
            }
            // Digits this big look better a bit closer together.
            ComPtr<IDWriteTextLayout1> newer;
            if (SUCCEEDED(line.layout.As(&newer))) {
                newer->SetCharacterSpacing(-em * 0.017f, -em * 0.017f, 0, {0, (UINT32)text.size()});
            }
            if (FAILED(line.layout->GetMetrics(&metrics)) || FAILED(line.layout->GetLineMetrics(&inner, 1, &count))) {
                return none;
            }
            line.width = metrics.width;
            line.baseline = inner.baseline;
            widest = std::max(widest, line.width);
            all.push_back(line);
        }
        const float step = kDigits * 1.17f;
        const int w = (int)std::ceil(widest + 2 * kMargin), h = (int)std::ceil(kDigits + step * (all.size() - 1) + 2 * kMargin);

        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICBitmap> bitmap;
        ComPtr<ID2D1RenderTarget> target;
        D2D1_RENDER_TARGET_PROPERTIES props{};
        props.pixelFormat = {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED};
        props.dpiX = props.dpiY = 96;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
            FAILED(wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap)) ||
            FAILED(Ui::D2d()->CreateWicBitmapRenderTarget(bitmap.Get(), &props, &target))) {
            return none;
        }
        target->BeginDraw();
        const D2D1_COLOR_F clear{0, 0, 0, 0};
        target->Clear(&clear);
        {
            Pen pen(target.Get());
            for (size_t i = 0; i < all.size(); i++) {
                const float base = kMargin + kDigits + step * i;
                target->DrawTextLayout({(w - all[i].width) / 2, base - all[i].baseline}, all[i].layout.Get(), pen.Ink({1, 1, 1}),
                                       D2D1_DRAW_TEXT_OPTIONS_NONE);
            }
        }
        if (FAILED(target->EndDraw())) {
            return none;
        }
        std::vector<uint32_t> pixels((size_t)w * h);
        if (FAILED(bitmap->CopyPixels(nullptr, w * 4, (UINT)pixels.size() * 4, (BYTE*)pixels.data()))) {
            return none;
        }
        std::vector<float> cover(pixels.size());
        for (size_t i = 0; i < pixels.size(); i++) {
            cover[i] = (pixels[i] >> 24) / 255.0f;
        }
        return Make(cover, w, h, 9);
    }

    // The nicest font for big digits that's there.
    static PCWSTR Family() {
        static const PCWSTR best = [] {
            ComPtr<IDWriteFontCollection> fonts;
            for (PCWSTR name : {L"Segoe UI Variable Display", L"Segoe UI", L"Inter Display"}) {
                UINT32 index;
                BOOL exists = FALSE;
                if (Ui::DWrite() && (fonts || SUCCEEDED(Ui::DWrite()->GetSystemFontCollection(&fonts))) &&
                    SUCCEEDED(fonts->FindFamilyName(name, &index, &exists)) && exists) {
                    return name;
                }
            }
            return L"Segoe UI";
        }();
        return best;
    }

   private:
    // Squared distances to the nearest pixel with 0, by Felzenszwalb and
    // Huttenlocher.
    static void Transform(std::vector<float>& grid, int w, int h) {
        const int most = std::max(w, h);
        std::vector<float> f(most), z(most + 1);
        std::vector<int> v(most);
        auto line = [&](float* at, int stride, int n) {
            for (int q = 0; q < n; q++) {
                f[q] = at[q * stride];
            }
            int k = 0;
            v[0] = 0;
            z[0] = -1e20f, z[1] = 1e20f;
            for (int q = 1; q < n; q++) {
                float s;
                do {
                    const int r = v[k];
                    s = (f[q] - f[r] + (float)q * q - (float)r * r) / (2.0f * (q - r));
                } while (s <= z[k] && --k > -1);
                k++;
                v[k] = q;
                z[k] = s, z[k + 1] = 1e20f;
            }
            k = 0;
            for (int q = 0; q < n; q++) {
                while (z[k + 1] < q) {
                    k++;
                }
                const float away = (float)(q - v[k]);
                at[q * stride] = f[v[k]] + away * away;
            }
        };
        for (int x = 0; x < w; x++) {
            line(&grid[x], w, h);
        }
        for (int y = 0; y < h; y++) {
            line(&grid[(size_t)y * w], 1, w);
        }
    }

    static void Smooth(std::vector<V2>& field, int w, int h, float sigma) {
        const int radius = (int)std::ceil(sigma * 2.5f);
        std::vector<float> kernel(radius + 1);
        float sum = 0;
        for (int i = 0; i <= radius; i++) {
            kernel[i] = std::exp(-0.5f * i * i / (sigma * sigma));
            sum += i ? 2 * kernel[i] : kernel[i];
        }
        std::vector<V2> other(field.size());
        for (int pass = 0; pass < 2; pass++) {
            const auto& from = pass ? other : field;
            auto& to = pass ? field : other;
            const int step = pass ? w : 1, n = pass ? h : w;
            for (int y = 0; y < h; y++) {
                for (int x = 0; x < w; x++) {
                    const int pos = pass ? y : x, at = y * w + x;
                    V2 a{from[at].x * kernel[0], from[at].y * kernel[0]};
                    for (int i = 1; i <= radius; i++) {
                        const V2 &b = from[at - std::min(i, pos) * step], &c = from[at + std::min(i, n - 1 - pos) * step];
                        a.x += (b.x + c.x) * kernel[i];
                        a.y += (b.y + c.y) * kernel[i];
                    }
                    to[at] = {a.x / sum, a.y / sum};
                }
            }
        }
    }

    ComPtr<ID3D11ShaderResourceView> m_view;
};
