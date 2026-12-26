// Icons of apps on the graphics card, in all their styles.
#pragma once
#include <map>

#include "../glass/painter.h"
#include "apps.h"
#include "icon_styles.h"

struct IconLook {
    bool dark = false;
    float refraction = 1;
    int style = icon_styles::kColor;
    icon_styles::Rgb tint{0.25f, 0.55f, 0.95f};
};

class IconArt {
   public:
    struct Texture {
        ComPtr<ID3D11Texture2D> texture;
        ComPtr<ID3D11ShaderResourceView> view;
        float scale = 0;
        int kind = -1;  // 0 = for glass, 1 = cut out in its colors, 2 = in white.
    };
    IconArt(ID3D11Device* device, GlassPainter& painter) : m_device(device), m_painter(painter) {}

    void Draw(const D2D_RECT_F& r, const IconLook& f, const Backdrop& back, const Texture& texture, const IconImage& icon, float pressed,
                  float opacity) {
        // Every icon is on a small piece of glass, which is on the glass of the dock.
        const float size = r.right - r.left;
        (void)icon;
        GlassStyle glass;
        glass.radius = size * 0.30f;
        glass.bevel = size * 0.15f;
        glass.depth = size * 0.26f * f.refraction;
        glass.blur = size * 0.06f;
        glass.shadow = 0.24f;
        glass.highlight = 0.95f;
        float ink[3] = {1, 1, 1};
        float tint[4] = {1, 1, 1, 0.40f};
        if (f.style == icon_styles::kColor) {
            const float colors[2][4] = {{1, 1, 1, 0.42f}, {0.72f, 0.75f, 0.82f, 0.30f}};
            std::copy(colors[f.dark], colors[f.dark] + 4, tint);
        } else if (f.style == icon_styles::kClear) {
            const float colors[2][4] = {{1, 1, 1, 0.44f}, {0.60f, 0.62f, 0.66f, 0.34f}};
            std::copy(colors[f.dark], colors[f.dark] + 4, tint);
            ink[0] = ink[1] = ink[2] = f.dark ? 1.0f : 0.20f;
        } else {
            tint[0] = 0.07f, tint[1] = 0.073f, tint[2] = 0.085f, tint[3] = 0.80f;
            if (f.style == icon_styles::kTinted) {
                // Bright enough on the dark, whatever the color is.
                const auto t = f.tint;
                const float up = std::max(1.0f, 0.95f / std::max({t.r, t.g, t.b, 0.05f}));
                const float c[3] = {t.r * up, t.g * up, t.b * up};
                for (int i = 0; i < 3; i++) {
                    ink[i] = c[i] * 0.80f + 0.20f;
                    tint[i] = 0.05f + c[i] * 0.10f;
                }
            }
        }
        std::copy(tint, tint + 4, glass.tint);
        m_painter.Glass(r, glass, back, size * 0.14f, opacity);
        m_painter.OnGlass(r, texture.view.Get(), texture.scale, ink, pressed, opacity);
    }

    // Before drawing, as it draws to textures of its own.
    Texture* Get(ID3D11DeviceContext* context, const std::shared_ptr<IconImage>& icon, int style) {
        if (!icon) {
            return nullptr;
        }
        Texture& t = m_icons[icon];
        const int kind = icon_styles::KindOf(style);
        if (!t.view || t.kind != kind) {
            t = {};
            t.kind = kind;
            const auto glyph = icon_styles::Made(*icon, kind);
            const bool empty = glyph->pixels.empty();
            if (empty && icon->pixels.empty()) {
                return nullptr;
            }
            const int size = empty ? icon->size : glyph->size;
            t.scale = empty ? 0.74f : glyph->scale;
            D3D11_TEXTURE2D_DESC td = Desc(size, size, 0);
            td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
            if (FAILED(MakeTexture(td, nullptr, t.texture, t.view))) {
                return nullptr;
            }
            context->UpdateSubresource(t.texture.Get(), 0, nullptr, (empty ? icon->pixels : glyph->pixels).data(), size * 4, 0);
            context->GenerateMips(t.view.Get());
        }
        return &t;
    }

   private:
    HRESULT MakeTexture(const D3D11_TEXTURE2D_DESC& desc, const D3D11_SUBRESOURCE_DATA* data,
                        ComPtr<ID3D11Texture2D>& texture, ComPtr<ID3D11ShaderResourceView>& view) {
        HRESULT hr = m_device->CreateTexture2D(&desc, data, &texture);
        return FAILED(hr) ? hr : m_device->CreateShaderResourceView(texture.Get(), nullptr, &view);
    }

    static D3D11_TEXTURE2D_DESC Desc(UINT w, UINT h, UINT mips) {
        D3D11_TEXTURE2D_DESC td{};
        td.Width = w;
        td.Height = h;
        td.MipLevels = mips;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        return td;
    }

    ID3D11Device* m_device;
    GlassPainter& m_painter;
    std::map<std::shared_ptr<IconImage>, Texture> m_icons;
};
