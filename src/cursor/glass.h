// The glass the cursor is made of, and its motion blur. From Refractive Glass
// Cursor by janu832.
#pragma once
#include <array>

#include "../glass/shader_cache.h"
#include "shapes.h"

namespace cursor {

constexpr int kPathMax = 64;  // Steps along the motion blur.

struct alignas(16) GlassConstants {
    float origin[2];    // Hotspot in the render target.
    float cursor[2];    // Hotspot on the captured screen.
    float inverse[4];   // Pixels around the hotspot -> shape units.
    float uvMatrix[4];  // Screen pixels -> texture coordinates.
    float uvOffset[2];
    float scale;  // Pixels per shape unit.
    float opacity;
    float refraction;  // Pixels.
    float zoom;
    float blur;  // Pixels.
    float dispersion;
    float tint[4];
    float contrast;
    float highlight;
    float shadow;
    float morph;
    float center[2];
    float busyCenter[2];
    float busyRadius;
    float busy;
    float time;
    float linearInput;  // The capture is scRGB rather than sRGB.
    float whiteScale;
    float pathCount;  // Steps in use, 0 = no motion blur.
    float head;       // Opacity of the sharp glass in front of the blur.
    float pad;
    // Where the glass was, from now back in time: x and y in pixels from the
    // hotspot, and how much the step from here to the next one covers.
    float path[kPathMax + 1][4];
};

static const char kShader[] = R"(
cbuffer Constants : register(b0) {
    float2 g_origin;
    float2 g_cursor;
    float4 g_inverse;
    float4 g_uvMatrix;
    float2 g_uvOffset;
    float g_scale;
    float g_opacity;
    float g_refraction;
    float g_zoom;
    float g_blur;
    float g_dispersion;
    float4 g_tint;
    float g_contrast;
    float g_highlight;
    float g_shadow;
    float g_morph;
    float2 g_center;
    float2 g_busyCenter;
    float g_busyRadius;
    float g_busy;
    float g_time;
    float g_linear;
    float g_whiteScale;
    float g_pathCount;
    float g_head;
    float g_pad;
    float4 g_path[65];
};

Texture2D g_screen : register(t0);
Texture2D g_shapeFrom : register(t1);
Texture2D g_shapeTo : register(t2);
SamplerState g_sampler : register(s0);

static const float kExtent = 1.5;
static const float kSdfRange = 0.5;
static const float kPi = 3.14159265;

float3 Screen(float2 p) {
    float2 d = p + g_cursor;
    float2 uv = float2(dot(g_uvMatrix.xy, d), dot(g_uvMatrix.zw, d)) + g_uvOffset;
    float3 c = g_screen.SampleLevel(g_sampler, uv, 0).rgb;
    if (g_linear > 0.5) {
        c = saturate(c * g_whiteScale);
        c = lerp(1.055 * pow(max(c, 1e-5), 1.0 / 2.4) - 0.055, c * 12.92,
                 step(c, 0.0031308));
    }
    return c;
}

// x = distance in shape units, yz = bevel.
float3 Glass(float2 p) {
    float2 q = float2(dot(g_inverse.xy, p), dot(g_inverse.zw, p));
    if (max(abs(q.x), abs(q.y)) >= kExtent) {
        return float3(kSdfRange, 0.0, 0.0);
    }
    float2 uv = q / (2.0 * kExtent) + 0.5;
    float3 s = g_shapeTo.SampleLevel(g_sampler, uv, 0).xyz;
    if (g_morph < 1.0) {
        s = lerp(g_shapeFrom.SampleLevel(g_sampler, uv, 0).xyz, s, g_morph);
    }
    return float3(s.x * kSdfRange, s.yz);
}

struct VsOut {
    float4 pos : SV_Position;
    nointerpolation float luma : LUMA;
};

VsOut VsLayer(uint id : SV_VertexID) {
    VsOut o;
    o.pos = float4(id == 1 ? 3.0 : -1.0, id == 2 ? -3.0 : 1.0, 0.0, 1.0);
    o.luma = 0.0;
    return o;
}

// For what the capture doesn't have: the screen, and on it the pictures of
// windows that are left out of it.
float4 PsScreen(VsOut i) : SV_Target {
    return float4(Screen(i.pos.xy), 1.0);
}

float4 PsWindow(VsOut i) : SV_Target {
    float2 d = i.pos.xy + g_cursor;
    float2 uv = float2(dot(g_uvMatrix.xy, d), dot(g_uvMatrix.zw, d));
    return any(uv < 0.0) || any(uv > 1.0) ? 0.0 : g_screen.SampleLevel(g_sampler, uv, 0);
}

VsOut VsMain(uint id : SV_VertexID) {
    VsOut o;
    o.pos = float4(id == 1 ? 3.0 : -1.0, id == 2 ? -3.0 : 1.0, 0.0, 1.0);
    // Average brightness behind the glass.
    float sum = 0.0;
    for (int i = 0; i < 24; i++) {
        float a = i * 2.39996;
        float r = sqrt((i + 0.5) / 24.0) * g_scale * 0.6;
        float3 c = Screen(g_center * g_scale + r * float2(cos(a), sin(a)));
        sum += dot(c, float3(0.299, 0.587, 0.114));
    }
    o.luma = sum / 24.0;
    return o;
}

// What's seen through the glass at `p`, whose hotspot is `shift` away from the
// current one, before any light on it.
float3 Refract(float2 p, float2 shift, float2 n, float bright, float contrast) {
    // The bevel bends the view towards the inside of the glass.
    float2 zc = g_center * g_scale + shift;
    float2 at = zc + (p - zc) / g_zoom;
    float2 bend = -n * g_refraction;
    float2 spread = bend * g_dispersion * 0.35 - n * g_dispersion * 1.2;
    float3 col = 0.0;
    const int kTaps = 14;
    for (int k = 0; k < kTaps; k++) {
        float a = k * 2.39996;
        float2 o = sqrt((k + 0.5) / kTaps) * g_blur * float2(cos(a), sin(a));
        col.r += Screen(at + bend - spread + o).r;
        col.g += Screen(at + bend + o).g;
        col.b += Screen(at + bend + spread + o).b;
    }
    col /= kTaps;

    // Glass makes the colors behind it a little richer.
    float grey = dot(col, float3(0.299, 0.587, 0.114));
    col = saturate(lerp(grey.xxx, col, 1.18));

    // Stand out: darker on a bright background, brighter on a dark one.
    col = lerp(col, (1.0 - bright).xxx, contrast * lerp(0.20, 0.16, bright));
    return lerp(col, g_tint.rgb, g_tint.a);
}

static const float2 kLight = float2(-0.5524, -0.8336);

// Reflections: on the rim towards the light, and again on the far side, where
// the light leaves the glass, plus a soft one on the bevel.
float2 Reflect(float edge, float2 n) {
    float slope = saturate(length(n));
    float facing = dot(n / max(length(n), 1e-4), kLight);
    float width = max(1.4, g_scale * 0.028);
    float rim = 1.0 - smoothstep(width * 0.35, width * 1.5, edge);
    float glow = 0.22 + 0.95 * pow(saturate(facing), 1.6) +
                 0.60 * pow(saturate(-facing), 2.4);
    return float2(rim * glow,
                  slope * slope * pow(saturate(facing), 3.0) * 0.30);
}

// Motion blur: the glass at every place it has just been to, averaged.
float4 Streak(float2 p, float2 pixel, float bright) {
    // Turns the steps between the places into fine noise.
    float noise = frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
    float depth = 0.0;
    float2 n = 0.0;
    float2 shift = 0.0;
    float light = 0.0;
    int count = (int)g_pathCount;
    [loop] for (int k = 0; k < count; k++) {
        float2 at = lerp(g_path[k].xy, g_path[k + 1].xy, noise);
        float3 s = Glass(p - at);
        float edge = -s.x * g_scale;
        float w = saturate(edge + 0.5) * g_path[k].z;
        if (w > 0.0) {
            float2 r = Reflect(edge, s.yz);
            depth += w;
            n += s.yz * w;
            shift += at * w;
            light += (r.x + r.y) * w;
        }
    }
    if (depth < 0.002) {
        return 0.0;
    }
    float3 col = Refract(p, shift / depth, n / depth, bright, g_contrast * 1.8);
    col = 1.0 - (1.0 - col) * (1.0 - saturate(light / depth * g_highlight));
    float alpha = 1.0 - exp(-depth);
    return float4(col * alpha, alpha);
}

// The sharp glass and its shadow.
float4 Sharp(float2 p, float bright) {
    float3 s = Glass(p);
    float edge = -s.x * g_scale;  // Pixels inside the glass.
    float cover = saturate(edge + 0.5);

    // Shadow: a soft one that falls down, and a tight one for the contour.
    float2 drop = float2(0.02, 0.06) * g_scale;
    float ds = Glass(p - drop).x;
    float soft = 1.0 - smoothstep(-0.10, 0.17, ds);
    float tight = exp(-max(s.x, 0.0) * g_scale / 1.6);
    float shadow = saturate(soft * soft * 0.75 + tight * 0.45) * g_shadow;
    if (cover <= 0.0) {
        return float4(0.0, 0.0, 0.0, shadow);
    }

    float2 n = s.yz;
    float3 col = Refract(p, 0.0, n, bright, g_contrast);

    // Depth: the bevel facing away from the light is in shade.
    float facing = dot(n / max(length(n), 1e-4), kLight);
    col *= 1.0 - saturate(length(n)) * saturate(-facing * 0.6 + 0.4) * 0.16 *
                     (0.4 + bright);

    // Dark contour just outside of the rim, for bright backgrounds.
    float contour = 1.0 - smoothstep(0.0, 1.3, edge);
    col *= 1.0 - contour * bright * g_contrast * 0.55;
    float2 r = Reflect(edge, n);
    float shine = saturate(r.x * (1.0 - 0.6 * contour * bright) + r.y);
    col = 1.0 - (1.0 - col) * (1.0 - saturate(shine * g_highlight));

    // The spinning part of a busy ring.
    if (g_busy > 0.0) {
        float2 q = float2(dot(g_inverse.xy, p), dot(g_inverse.zw, p)) - g_busyCenter;
        float onRing = 1.0 - smoothstep(0.10, 0.13, abs(length(q) - g_busyRadius));
        float turn = frac(atan2(q.y, q.x) / (2.0 * kPi) - g_time * 0.9);
        float3 mark = lerp(float3(1.0, 1.0, 1.0), float3(0.05, 0.07, 0.10), bright);
        col = lerp(col, mark, onRing * g_busy * pow(turn, 2.2) * 0.85);
    }
    return float4(col * cover, cover + (1.0 - cover) * shadow);
}

float4 PsMain(VsOut i) : SV_Target {
    float2 p = i.pos.xy - g_origin;
    float bright = smoothstep(0.25, 0.75, i.luma);
    float4 result = Sharp(p, bright) * g_head;
    if (g_pathCount > 0.0 && result.a < 0.999) {
        result += Streak(p, i.pos.xy, bright) * (1.0 - result.a);
    }
    return result * g_opacity;
}
)";

class GlassPainter {
   public:
    HRESULT Init(ID3D11Device* device) {
        m_device = device;
        static ComPtr<ID3DBlob> blobs[5];
        static const struct {
            const char* entry;
            const char* target;
        } shaders[] = {
            {"VsMain", "vs_5_0"}, {"VsLayer", "vs_5_0"}, {"PsMain", "ps_5_0"}, {"PsScreen", "ps_5_0"}, {"PsWindow", "ps_5_0"}};
        HRESULT hr = S_OK;
        for (int i = 0; i < 5 && SUCCEEDED(hr); i++) {
            hr = CachedShader(kShader, sizeof(kShader) - 1, shaders[i].entry, shaders[i].target, blobs[i]);
            if (SUCCEEDED(hr)) {
                void* code = blobs[i]->GetBufferPointer();
                const SIZE_T size = blobs[i]->GetBufferSize();
                hr = i < 2 ? device->CreateVertexShader(code, size, nullptr, &m_vs[i])
                           : device->CreatePixelShader(code, size, nullptr, &m_ps[i - 2]);
            }
        }

        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = sizeof(GlassConstants);
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (SUCCEEDED(hr)) hr = device->CreateBuffer(&bd, nullptr, &m_constants);

        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        if (SUCCEEDED(hr)) hr = device->CreateSamplerState(&sd, &m_sampler);

        D3D11_RASTERIZER_DESC rd{};
        rd.FillMode = D3D11_FILL_SOLID;
        rd.CullMode = D3D11_CULL_NONE;
        rd.DepthClipEnable = TRUE;
        rd.ScissorEnable = TRUE;
        if (SUCCEEDED(hr)) hr = device->CreateRasterizerState(&rd, &m_raster);
        D3D11_BLEND_DESC blend{};
        blend.RenderTarget[0] = {TRUE,
                                 D3D11_BLEND_ONE,
                                 D3D11_BLEND_INV_SRC_ALPHA,
                                 D3D11_BLEND_OP_ADD,
                                 D3D11_BLEND_ONE,
                                 D3D11_BLEND_INV_SRC_ALPHA,
                                 D3D11_BLEND_OP_ADD,
                                 D3D11_COLOR_WRITE_ENABLE_ALL};
        if (SUCCEEDED(hr)) hr = device->CreateBlendState(&blend, &m_blend);
        return hr;
    }

    // Fills `target` with a part of the screen, or puts a window's picture on it.
    void Layer(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, SIZE size, const GlassConstants& constants,
               ID3D11ShaderResourceView* view, bool window) {
        const RECT area{0, 0, size.cx, size.cy};
        Run(context, target, area, area, constants, {view, nullptr, nullptr}, 1, window ? 2 : 1,
            window ? m_blend.Get() : nullptr);
    }

    // Draws over everything inside of `scissor`, with premultiplied alpha.
    void Draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, const RECT& viewport, const RECT& scissor,
              const GlassConstants& constants, ID3D11ShaderResourceView* screen, Shape from, Shape to) {
        Run(context, target, viewport, scissor, constants, {screen, ShapeView(from), ShapeView(to)}, 0, 0, nullptr);
    }

   private:
    void Run(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, const RECT& viewport, const RECT& scissor,
             const GlassConstants& constants, std::array<ID3D11ShaderResourceView*, 3> views, int vs, int ps,
             ID3D11BlendState* blend) {
        context->UpdateSubresource(m_constants.Get(), 0, nullptr, &constants, 0, 0);
        D3D11_VIEWPORT vp{(float)viewport.left,
                          (float)viewport.top,
                          (float)(viewport.right - viewport.left),
                          (float)(viewport.bottom - viewport.top),
                          0,
                          1};

        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->RSSetState(m_raster.Get());
        context->RSSetViewports(1, &vp);
        context->RSSetScissorRects(1, &scissor);
        context->VSSetShader(m_vs[vs].Get(), nullptr, 0);
        context->PSSetShader(m_ps[ps].Get(), nullptr, 0);
        context->VSSetConstantBuffers(0, 1, m_constants.GetAddressOf());
        context->PSSetConstantBuffers(0, 1, m_constants.GetAddressOf());
        context->VSSetSamplers(0, 1, m_sampler.GetAddressOf());
        context->PSSetSamplers(0, 1, m_sampler.GetAddressOf());
        context->VSSetShaderResources(0, 1, views.data());
        context->PSSetShaderResources(0, 3, views.data());
        context->OMSetBlendState(blend, nullptr, 0xFFFFFFFF);
        context->OMSetRenderTargets(1, &target, nullptr);
        context->Draw(3, 0);

        ID3D11ShaderResourceView* noViews[3] = {};
        ID3D11RenderTargetView* noTarget = nullptr;
        context->VSSetShaderResources(0, 1, noViews);
        context->PSSetShaderResources(0, 3, noViews);
        context->OMSetRenderTargets(1, &noTarget, nullptr);
    }

    ID3D11ShaderResourceView* ShapeView(Shape shape) {
        auto& view = m_shapes[(int)shape];
        if (!view) {
            // Kept for when the graphics card or the monitors change.
            static std::vector<ShapeTexel> baked[(int)Shape::Count];
            auto& texels = baked[(int)shape];
            if (texels.empty()) {
                texels = BakeShape(shape);
            }
            D3D11_TEXTURE2D_DESC td{};
            td.Width = td.Height = kShapeTex;
            td.MipLevels = td.ArraySize = 1;
            td.Format = DXGI_FORMAT_R16G16B16A16_SNORM;
            td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_IMMUTABLE;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            D3D11_SUBRESOURCE_DATA data{texels.data(), kShapeTex * sizeof(ShapeTexel), 0};
            ComPtr<ID3D11Texture2D> tex;
            if (SUCCEEDED(m_device->CreateTexture2D(&td, &data, &tex))) {
                m_device->CreateShaderResourceView(tex.Get(), nullptr, &view);
            }
        }
        return view.Get();
    }

    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11VertexShader> m_vs[2];
    ComPtr<ID3D11PixelShader> m_ps[3];
    ComPtr<ID3D11BlendState> m_blend;
    ComPtr<ID3D11Buffer> m_constants;
    ComPtr<ID3D11SamplerState> m_sampler;
    ComPtr<ID3D11RasterizerState> m_raster;
    ComPtr<ID3D11ShaderResourceView> m_shapes[(int)Shape::Count];
};

}  // namespace cursor
