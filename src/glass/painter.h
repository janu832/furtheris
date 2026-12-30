// Draws glass panels, icons and simple shapes with Direct3D 11.
#pragma once
#include "shader_cache.h"

struct GlassStyle {
    float radius = 24;
    float bevel = 18;       // Width of the curved edge, pixels.
    float depth = 26;       // Thickness of the glass, pixels.
    float blur = 3;         // Pixels.
    float dispersion = 0.10f;
    float highlight = 0.9f;
    float shadow = 0.32f;
    float corner = 2.5f;    // 2 = round like a circle, more = continuous.
    float tint[4] = {1, 1, 1, 0.14f};

    // Clearer and more like a lens. 0 leaves it as it is, 1 is like crystal.
    void Clear(float amount) {
        tint[3] *= 1 - 0.62f * amount;
        blur *= 1 - 0.66f * amount;
        depth *= 1 + 0.40f * amount;
        dispersion *= 1 + 0.80f * amount;
        highlight *= 1 + 0.35f * amount;
    }
};

// The picture behind the glass, and where it is.
struct Backdrop {
    ID3D11ShaderResourceView* view = nullptr;
    float uvMatrix[4] = {};
    float uvOffset[2] = {};
    float linear = 0;
    float whiteScale = 1;
    float origin[2] = {};  // Of the target, in pixels of the captured screen.
};

static const char kPanelShader[] = R"(
cbuffer Constants : register(b0) {
    float2 g_center;     // Of the shape, in the target.
    float2 g_half;
    float2 g_view;       // Size of the target.
    float2 g_viewOrigin; // Where the target starts in the texture.
    float4 g_uvMatrix;
    float2 g_uvOffset;
    float g_linear;
    float g_whiteScale;
    float2 g_origin;
    float g_hasScreen;
    float g_expand;
    float4 g_tint;
    float g_radius;
    float g_bevel;
    float g_depth;
    float g_blur;
    float g_dispersion;
    float g_highlight;
    float g_shadow;
    float g_opacity;
    float g_iconScale;
    float g_tile;
    float g_dark;
    float g_pressed;
    float g_corner;
    float3 g_unused;
    float4 g_tileTop;     // Of an icon, if its alpha is 1.
    float4 g_tileBottom;
};

Texture2D g_texture : register(t0);
Texture2D g_shapeFrom : register(t1);
#define g_texture1 g_shapeFrom
Texture2D g_shapeTo : register(t2);
SamplerState g_sampler : register(s0);
static const float2 kLight = float2(-0.5524, -0.8336);

float3 Screen(float2 p) {
    float2 d = p + g_origin;
    float2 uv = float2(dot(g_uvMatrix.xy, d), dot(g_uvMatrix.zw, d)) + g_uvOffset;
    float3 c = g_texture.SampleLevel(g_sampler, uv, 0).rgb;
    if (g_linear > 0.5) {
        c = saturate(c * g_whiteScale);
        c = lerp(1.055 * pow(max(c, 1e-5), 1.0 / 2.4) - 0.055, c * 12.92,
                 step(c, 0.0031308));
    }
    return c;
}

// Points spread evenly in a circle, like the seeds of a sunflower: `turn` is what the
// noise of a pixel turns them by.
static const int kTaps = 18;
static const float2 kSeeds[kTaps] = {
    float2(0.166667, 0.000000), float2(-0.212859, 0.194998), float2(0.032579, -0.371251),
    float2(0.268300, 0.349942), float2(-0.492358, -0.087085), float2(0.466398, -0.296695),
    float2(-0.155992, 0.580326), float2(-0.297527, -0.572839), float2(0.645493, 0.235714),
    float2(-0.671513, 0.277214), float2(0.323695, -0.691776), float2(0.239246, 0.762660),
    float2(-0.721026, -0.417812), float2(0.845818, -0.185988), float2(-0.516161, 0.734257),
    float2(-0.119297, -0.920260), float2(0.732128, 0.616973), float2(-0.985169, 0.040794)
};
float2 Around(int k, float2 turn) {
    return g_blur * float2(kSeeds[k].x * turn.x - kSeeds[k].y * turn.y, kSeeds[k].x * turn.y + kSeeds[k].y * turn.x);
}

// A box with continuous corners. x = distance in pixels, yz = direction out.
float3 Box(float2 p, float2 h, float r) {
    float n = g_corner;
    float2 q = abs(p) - h + r;
    float2 s = float2(p.x < 0.0 ? -1.0 : 1.0, p.y < 0.0 ? -1.0 : 1.0);
    if (min(q.x, q.y) <= 0.0) {
        // Along a straight side. In the middle, directions blend smoothly.
        float2 side = q.x > q.y ? float2(1.0, 0.0) : float2(0.0, 1.0);
        return float3(max(q.x, q.y) - r, side * s);
    }
    float2 a = pow(max(q, 1e-4), n);
    float len = pow(a.x + a.y, 1.0 / n);
    float2 g = pow(max(q, 1e-4) / len, n - 1.0);
    float gl = max(length(g), 1e-4);
    return float3((len - r) / gl, g / gl * s);
}

struct VsOut {
    float4 pos : SV_Position;
    float2 p : POSITION0;
    nointerpolation float luma : LUMA;
};

VsOut Corner(uint id) {
    VsOut o;
    float2 c = float2(id & 1 ? 1.0 : -1.0, id & 2 ? 1.0 : -1.0);
    o.p = g_center + c * (g_half + g_expand);
    float2 ndc = o.p / g_view * 2.0 - 1.0;
    o.pos = float4(ndc.x, -ndc.y, 0.0, 1.0);
    o.luma = 0.5;
    return o;
}

VsOut VsPlain(uint id : SV_VertexID) {
    return Corner(id);
}

// Also measures how bright it is behind the glass.
VsOut VsGlass(uint id : SV_VertexID) {
    VsOut o = Corner(id);
    if (g_hasScreen > 0.5) {
        float sum = 0.0;
        for (int i = 0; i < 48; i++) {
            float2 at = float2(frac((i + 0.5) * 0.7548777), frac((i + 0.5) * 0.5698403));
            sum += dot(Screen(g_center + (at * 2.0 - 1.0) * g_half),
                       float3(0.299, 0.587, 0.114));
        }
        o.luma = sum / 48.0;
    }
    return o;
}

float4 PsGlass(VsOut i) : SV_Target {
    float2 p = i.p - g_center;
    float3 b = Box(p, g_half, g_radius);
    float edge = -b.x;
    float2 n = b.yz;
    float cover = saturate(edge + 0.5);

    // Shadow: a wide one that falls down, and a tight one for the contour.
    float ds = Box(p - float2(0.0, g_expand * 0.22), g_half, g_radius).x;
    float soft = 1.0 - smoothstep(-g_expand * 0.5, g_expand * 0.75, ds);
    float tight = exp(-max(b.x, 0.0) / 2.0);
    float shadow = saturate(soft * soft * 0.8 + tight * 0.35) * g_shadow;
    if (cover <= 0.0) {
        return float4(0.0, 0.0, 0.0, shadow) * g_opacity;
    }

    // A curved edge that gets flat at `g_bevel`, bent by Snell's law.
    float t = clamp(edge / g_bevel, 0.015, 1.0);
    float inv = 1.0 - t;
    float inv4 = inv * inv * inv * inv;
    float height = pow(max(1.0 - inv4, 1e-5), 0.25);
    float slope = inv * inv * inv / pow(max(1.0 - inv4, 1e-5), 0.75);
    float angle = atan(slope * g_depth / g_bevel);
    float inside = asin(sin(angle) / 1.5);
    float bend = tan(angle - inside) * g_depth * (0.35 + height);

    float3 col;
    if (g_hasScreen > 0.5) {
        float noise = frac(52.9829189 * frac(dot(i.pos.xy, float2(0.06711056, 0.00583715))));
        col = 0.0;
        float2 turn;
        sincos(noise * 2.39996, turn.y, turn.x);
        if (abs(bend) < 0.05) {
            // Flat glass, which is most of it: all colors come from the same place.
            [loop] for (int k = 0; k < kTaps; k++) {
                col += Screen(i.p + Around(k, turn));
            }
        } else {
            [loop] for (int k = 0; k < kTaps; k++) {
                float2 o = Around(k, turn);
                col.r += Screen(i.p - n * bend * (1.0 - g_dispersion) + o).r;
                col.g += Screen(i.p - n * bend + o).g;
                col.b += Screen(i.p - n * bend * (1.0 + g_dispersion) + o).b;
            }
        }
        col /= kTaps;
        float grey = dot(col, float3(0.299, 0.587, 0.114));
        col = saturate(lerp(grey.xxx, col, 1.22));
    } else {
        col = lerp(0.80, 0.20, g_dark).xxx;
    }
    // More tint where it's needed for what's on the glass to be readable.
    float against = g_dark > 0.5 ? i.luma : 1.0 - i.luma;
    col = lerp(col, g_tint.rgb, saturate(g_tint.a * (0.7 + 1.1 * against)));

    // Light on the edge: strongest towards the light, and on the far side,
    // where it leaves the glass.
    float facing = dot(n, kLight);
    float rim = exp(-max(edge - 0.6, 0.0) / 0.9);
    float glow = 0.24 + 0.90 * pow(saturate(facing), 1.5) +
                 0.62 * pow(saturate(-facing), 2.2);
    float sheen = inv * inv * inv * (0.16 * saturate(facing) + 0.10 * saturate(-facing));
    col *= 1.0 - inv4 * saturate(-facing * 0.6 + 0.3) * 0.22;
    float shine = saturate((rim * glow + sheen) * g_highlight);
    // It takes some of the color that comes through there.
    float3 through = lerp(1.0.xxx, saturate(col * 1.7 + 0.22), 0.55 * smoothstep(1.0, 1.4, g_highlight));
    col = 1.0 - (1.0 - col) * (1.0 - shine * through);
    // Contour just outside of the rim, for bright backgrounds.
    col *= 1.0 - exp(-max(edge, 0.0) / 0.7) * smoothstep(0.45, 0.95, i.luma) * 0.30;

    float dither = (frac(52.9829189 * frac(dot(i.pos.xy, float2(0.00583715, 0.06711056)))) - 0.5) / 255.0;
    col = saturate(col + dither);
    return float4(col * cover, cover + (1.0 - cover) * shadow) * g_opacity;
}

// An icon cut to our shape, or put on a tile if it has a shape of its own.
float4 PsIcon(VsOut i) : SV_Target {
    float2 p = i.p - g_center;
    float3 b = Box(p, g_half, g_radius);
    float edge = -b.x;
    float cover = saturate(edge + 0.5);
    float size = g_half.x * 2.0;
    float ds = Box(p - float2(0.0, size * 0.035), g_half, g_radius).x;
    float soft = 1.0 - smoothstep(-size * 0.05, size * 0.11, ds);
    float shadow = soft * soft * g_shadow;
    if (cover <= 0.0) {
        return float4(0.0, 0.0, 0.0, shadow) * g_opacity;
    }
    float2 uv = p / (g_half * 2.0 * g_iconScale) + 0.5;
    float4 c = 0.0;
    if (all(uv > 0.0) && all(uv < 1.0)) {
        c = g_texture.SampleBias(g_sampler, uv, -0.6) * float4(g_tint.rgb, 1.0);
    }
    float v = p.y / size + 0.5;
    float3 tile = g_dark > 0.5 ? lerp(float3(0.27, 0.28, 0.31), float3(0.13, 0.135, 0.15), v)
                               : lerp(float3(1.0, 1.0, 1.0), float3(0.88, 0.90, 0.93), v);
    if (g_tileTop.a > 0.5) {
        tile = lerp(g_tileTop.rgb, g_tileBottom.rgb, v);
    }
    if (g_tileTop.a > 1.5) {
        // On a piece of glass that's already there: only the picture and the light.
        float facing = dot(b.yz, kLight);
        float edgeLight = exp(-max(edge - 0.5, 0.0) / 0.9) * (0.10 + 0.72 * pow(saturate(facing), 1.5) + 0.42 * pow(saturate(-facing), 2.0));
        float light = saturate((edgeLight + 0.10 * smoothstep(0.55, 0.0, v)) * g_highlight);
        float4 on = float4(c.rgb * (1.0 - light) + light, c.a * (1.0 - light) + light);
        on.rgb *= 1.0 - 0.35 * g_pressed;
        return on * cover * g_opacity;
    }
    float3 col = c.rgb + tile * (1.0 - c.a);
    // Glass over the icon: a thin rim and a soft light from above.
    float facing = dot(b.yz, kLight);
    float rim = exp(-max(edge - 0.5, 0.0) / 0.8);
    float shine = rim * (0.12 + 0.50 * pow(saturate(facing), 1.5) + 0.22 * pow(saturate(-facing), 2.0)) +
                  0.07 * smoothstep(0.55, 0.0, v);
    col = 1.0 - (1.0 - saturate(col)) * (1.0 - saturate(shine * g_highlight));
    col *= 1.0 - 0.35 * g_pressed;
    return float4(col * cover, cover + (1.0 - cover) * shadow) * g_opacity;
}

// A shape from a distance field: x = distance in pixels, yz = its bevel.
float3 Shape(float2 p) {
    float2 uv = p / (g_half * 2.0) + 0.5;
    float3 s = lerp(g_shapeFrom.SampleLevel(g_sampler, uv, 0).xyz, g_shapeTo.SampleLevel(g_sampler, uv, 0).xyz, g_tile);
    return float3(s.x * g_radius, s.yz);
}

// Glass in that shape, thick and round like a drop. g_radius is what a distance
// of 1 means, g_tile how far one shape has turned into the other.
float4 PsRelief(VsOut i) : SV_Target {
    float2 p = i.p - g_center;
    float3 s = Shape(p);
    float edge = -s.x;
    float cover = saturate(edge + 0.5);

    float ds = Shape(p - float2(0.0, g_bevel * 0.42)).x;
    float soft = 1.0 - smoothstep(-g_bevel * 0.5, g_bevel * 1.5, ds);
    float tight = exp(-max(s.x, 0.0) / 1.8);
    float shadow = saturate(soft * soft * 0.85 + tight * 0.30) * g_shadow;
    if (cover <= 0.0) {
        return float4(0.0, 0.0, 0.0, shadow) * g_opacity;
    }

    float2 n = s.yz;
    float slope = saturate(length(n));
    float2 dir = n / max(length(n), 1e-4);
    float facing = dot(dir, kLight);
    float3 col = 0.0;
    float noise = frac(52.9829189 * frac(dot(i.pos.xy, float2(0.06711056, 0.00583715))));
    float2 turn;
    sincos(noise * 2.39996, turn.y, turn.x);
    [loop] for (int k = 0; k < kTaps; k++) {
        float2 o = Around(k, turn);
        col.r += Screen(i.p - n * g_depth * (1.0 - g_dispersion) + o).r;
        col.g += Screen(i.p - n * g_depth + o).g;
        col.b += Screen(i.p - n * g_depth * (1.0 + g_dispersion) + o).b;
    }
    col /= kTaps;
    float grey = dot(col, float3(0.299, 0.587, 0.114));
    col = saturate(lerp(grey.xxx, col, 1.25));
    // Lit from above, so that it stands out on any picture.
    col = lerp(col, g_tint.rgb, saturate(g_tint.a * (0.85 + 0.35 * i.luma)));
    col += (1.0 - col) * 0.13 * smoothstep(0.35, -0.35, p.y / (g_half.y * 2.0));

    // The side away from the light is in shade, the other one shines.
    col *= 1.0 - slope * saturate(-facing * 0.75 + 0.25) * 0.30;
    float width = max(1.1, g_bevel * 0.075);
    float rim = 1.0 - smoothstep(width * 0.5, width * 2.0, edge);
    float glow = 0.26 + 0.95 * pow(saturate(facing), 1.5) + 0.70 * pow(saturate(-facing), 2.2);
    float sheen = slope * slope * (0.60 * pow(saturate(facing), 2.2) + 0.26 * pow(saturate(-facing), 3.0));
    col = 1.0 - (1.0 - col) * (1.0 - saturate((rim * glow + sheen) * g_highlight));
    col *= 1.0 - exp(-max(edge, 0.0) / 0.7) * smoothstep(0.55, 0.95, i.luma) * 0.22;
    return float4(saturate(col) * cover, cover + (1.0 - cover) * shadow) * g_opacity;
}

// Writing without anything behind it: white on what's dark, and the other way
// around, with a soft shadow where the picture is nearly as bright.
float4 PsInk(VsOut i) : SV_Target {
    float2 uv = (i.p - g_center) / (g_half * 2.0) + 0.5;
    float2 one = 0.5 / g_half;
    float a = g_texture1.SampleLevel(g_sampler, uv, 0).a;
    float soft = 0.0;
    for (int k = 0; k < 16; k++) {
        float w = (k + 0.5) * 2.39996;
        float2 o = sqrt((k + 0.5) / 16.0) * g_blur * float2(cos(w), sin(w)) - float2(0.0, g_blur * 0.18);
        soft += g_texture1.SampleLevel(g_sampler, uv + o * one, 0).a;
    }
    soft = saturate(soft / 16.0 * 1.6);
    float ink = i.luma > 0.62 ? 0.04 : 1.0;
    float light = dot(Screen(i.p), float3(0.299, 0.587, 0.114));
    float near = ink > 0.5 ? smoothstep(0.25, 0.85, light) : smoothstep(0.75, 0.25, light);
    float shadow = soft * (0.14 + 0.62 * near) * (1.0 - a);
    return float4((ink * a + (1.0 - ink) * shadow).xxx, a + shadow) * g_opacity;
}

// Blurs what's behind, more and more towards the top, and not at all at the bottom.
float4 PsVeil(VsOut i) : SV_Target {
    float t = saturate((i.p.y - g_center.y + g_half.y) / (g_half.y * 2.0));
    float much = 1.0 - smoothstep(0.25, 1.0, t);
    float noise = frac(52.9829189 * frac(dot(i.pos.xy, float2(0.06711056, 0.00583715))));
    float3 col = 0.0;
    for (int k = 0; k < 14; k++) {
        float a = (k + noise) * 2.39996;
        col += Screen(i.p + sqrt((k + 0.5) / 14.0) * g_blur * (0.35 + 0.65 * much) * float2(cos(a), sin(a)));
    }
    col = lerp(col / 14.0, g_tint.rgb, g_tint.a * much);
    return float4(col * much, much) * g_opacity;
}

float4 PsSolid(VsOut i) : SV_Target {
    float cover = saturate(0.5 - Box(i.p - g_center, g_half, g_radius).x);
    return float4(g_tint.rgb, 1.0) * (g_tint.a * cover * g_opacity);
}

// Makes a picture four times smaller. g_uvOffset is the size of a pixel of it.
float4 PsDown(VsOut i) : SV_Target {
    float2 uv = i.p / g_view;
    float3 c = 0.0;
    for (int k = 0; k < 4; k++) {
        c += g_texture.SampleLevel(g_sampler, uv + float2(k & 1 ? 1.0 : -1.0, k & 2 ? 1.0 : -1.0) * g_uvOffset, 0).rgb;
    }
    return float4(c / 4.0, 1.0);
}

float4 PsTinted(VsOut i) : SV_Target {
    float2 uv = (i.p - g_center) / (g_half * 2.0) + 0.5;
    return g_texture.SampleBias(g_sampler, uv, -0.6) * g_tint * g_opacity;
}

float4 PsPicture(VsOut i) : SV_Target {
    float2 uv = (i.p - g_center) / (g_half * 2.0) + 0.5;
    return g_texture.SampleLevel(g_sampler, uv, 0) * g_opacity;
}
)";

class GlassPainter {
   public:
    RECT clip{};  // If it isn't empty, nothing is drawn outside of it. In the texture of the target.

    HRESULT Init(ID3D11Device* device) {
        static ComPtr<ID3DBlob> blobs[11];
        static const struct {
            const char* entry;
            const char* target;
        } shaders[] = {{"VsPlain", "vs_5_0"}, {"VsGlass", "vs_5_0"}, {"PsGlass", "ps_5_0"},
                       {"PsIcon", "ps_5_0"},  {"PsSolid", "ps_5_0"}, {"PsPicture", "ps_5_0"},
                       {"PsDown", "ps_5_0"},  {"PsRelief", "ps_5_0"},
                       {"PsInk", "ps_5_0"},   {"PsTinted", "ps_5_0"}, {"PsVeil", "ps_5_0"}};
        HRESULT hr = S_OK;
        for (int i = 0; i < 11 && SUCCEEDED(hr); i++) {
            hr = CachedShader(kPanelShader, sizeof(kPanelShader) - 1, shaders[i].entry, shaders[i].target, blobs[i]);
            if (FAILED(hr)) {
                return hr;
            }
            void* code = blobs[i]->GetBufferPointer();
            SIZE_T size = blobs[i]->GetBufferSize();
            hr = i < 2 ? device->CreateVertexShader(code, size, nullptr, &m_vs[i])
                       : device->CreatePixelShader(code, size, nullptr, &m_ps[i - 2]);
        }

        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = sizeof(Constants);
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (SUCCEEDED(hr)) hr = device->CreateBuffer(&bd, nullptr, &m_buffer);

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
        blend.RenderTarget[0].SrcBlend = blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
        blend.RenderTarget[0].DestBlend = blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_SRC_ALPHA;
        if (SUCCEEDED(hr)) hr = device->CreateBlendState(&blend, &m_cut);
        blend.RenderTarget[0].SrcBlend = blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_INV_DEST_ALPHA;
        blend.RenderTarget[0].DestBlend = blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
        if (SUCCEEDED(hr)) hr = device->CreateBlendState(&blend, &m_under);
        return hr;
    }

    // Everything is drawn in pixels from the top left corner of `area`.
    void Begin(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, const RECT& area, bool dark) {
        m_context = context;
        m_c = {};
        m_c.view[0] = (float)(area.right - area.left);
        m_c.view[1] = (float)(area.bottom - area.top);
        m_c.dark = dark;
        D3D11_VIEWPORT vp{(float)area.left, (float)area.top, m_c.view[0], m_c.view[1], 0, 1};
        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        context->RSSetState(m_raster.Get());
        context->RSSetViewports(1, &vp);
        RECT part = area;
        if (!IsRectEmpty(&clip)) {
            IntersectRect(&part, &area, &clip);
        }
        context->RSSetScissorRects(1, &part);
        m_part = part, m_top = area.top;
        context->OMSetBlendState(m_blend.Get(), nullptr, 0xFFFFFFFF);
        context->OMSetRenderTargets(1, &target, nullptr);
        context->VSSetConstantBuffers(0, 1, m_buffer.GetAddressOf());
        context->PSSetConstantBuffers(0, 1, m_buffer.GetAddressOf());
        context->VSSetSamplers(0, 1, m_sampler.GetAddressOf());
        context->PSSetSamplers(0, 1, m_sampler.GetAddressOf());
    }

    // From now until the next `Begin`, nothing is drawn below `y`.
    void Above(float y) {
        RECT part = m_part;
        part.bottom = std::clamp((LONG)std::min(m_top + std::ceil(y), 1e6f), part.top, part.bottom);
        m_context->RSSetScissorRects(1, &part);
    }

    void Glass(const D2D_RECT_F& r, const GlassStyle& style, const Backdrop& back, float expand, float opacity) {
        Place(r, expand, opacity);
        Look(back, style);
        m_c.radius = std::min({style.radius, m_c.half[0], m_c.half[1]});
        m_c.corner = style.corner;
        m_c.bevel = std::max(1.0f, std::min({style.bevel, m_c.half[0], m_c.half[1]}));
        Draw(1, 0, back.view);
        m_c.corner = 2.5f;
    }

    // `from` and `to` are distance fields, which cover all of `r`. `range` is
    // the farthest distance in them, in pixels.
    void Relief(const D2D_RECT_F& r, const GlassStyle& style, const Backdrop& back, ID3D11ShaderResourceView* from,
                ID3D11ShaderResourceView* to, float morph, float range, float opacity) {
        Place(r, 0, opacity);
        Look(back, style);
        m_c.radius = range;
        m_c.bevel = style.bevel;
        m_c.tile = morph;
        Draw(1, 5, back.view, from, to);
    }

    // Another background for icons, and a color for what's on it.
    struct Tile {
        float top[3], bottom[3], ink[3];
        float scale;
    };
    // On a piece of glass that was drawn before. `ink` is a color to multiply it with.
    void OnGlass(const D2D_RECT_F& r, ID3D11ShaderResourceView* icon, float scale, const float (&ink)[3], float pressed, float opacity) {
        Place(r, 0, opacity);
        m_c.radius = (r.right - r.left) * 0.30f;
        m_c.iconScale = scale;
        m_c.highlight = 1;
        m_c.shadow = 0;
        m_c.pressed = pressed;
        std::copy(ink, ink + 3, m_c.tint);
        m_c.tileTop[3] = 2;
        Draw(0, 1, icon);
        m_c.tileTop[3] = 0;
    }

    void Icon(const D2D_RECT_F& r, ID3D11ShaderResourceView* icon, bool fullBleed, float pressed, float opacity, const Tile* own = nullptr) {
        float size = r.right - r.left;
        Place(r, size * 0.16f, opacity);
        m_c.radius = size * 0.30f;
        m_c.iconScale = fullBleed ? 1.0f : 0.76f;
        m_c.highlight = 1;
        m_c.shadow = 0.30f;
        m_c.pressed = pressed;
        m_c.tint[0] = m_c.tint[1] = m_c.tint[2] = 1;
        m_c.tileTop[3] = own != nullptr;
        if (own) {
            std::copy(own->top, own->top + 3, m_c.tileTop);
            std::copy(own->bottom, own->bottom + 3, m_c.tileBottom);
            std::copy(own->ink, own->ink + 3, m_c.tint);
            m_c.iconScale = own->scale;
        }
        Draw(0, 1, icon);
    }

    void Solid(const D2D_RECT_F& r, float radius, float red, float green, float blue, float alpha) {
        Place(r, 1, 1);
        m_c.corner = radius * 2 >= std::min(r.right - r.left, r.bottom - r.top) - 1 ? 2.0f : GlassStyle().corner;  // Round is round.
        m_c.radius = std::min({radius, m_c.half[0], m_c.half[1]});
        m_c.tint[0] = red, m_c.tint[1] = green, m_c.tint[2] = blue, m_c.tint[3] = alpha;
        Draw(0, 2, nullptr);
    }

    // Cuts away what's outside of the rounded `r`, which is all of a window. The
    // shadow that Windows draws starts at smaller corners, so a bit of it is
    // added in between. `edge` is the color of the line around the window.
    void Corners(const D2D_RECT_F& r, float radius, float s, const float (&edge)[3]) {
        m_context->OMSetBlendState(m_cut.Get(), nullptr, 0xFFFFFFFF);
        Solid(r, radius, 0, 0, 0, 1);
        m_context->OMSetBlendState(m_under.Get(), nullptr, 0xFFFFFFFF);
        Solid({r.left, r.top, r.right, r.top + radius}, 0, 0, 0, 0, 0.14f);
        Solid({r.left, r.bottom - radius, r.right, r.bottom}, 0, 0, 0, 0, 0.34f);
        m_context->OMSetBlendState(m_blend.Get(), nullptr, 0xFFFFFFFF);
        // Windows has something black behind the first row of pixels, which
        // would be a short dash next to the line.
        Solid({r.left + 5 * s, r.top, r.left + radius, r.top + 1}, 0, edge[0], edge[1], edge[2], 1);
        Solid({r.right - radius, r.top, r.right - 5 * s, r.top + 1}, 0, edge[0], edge[1], edge[2], 1);
    }

    void Picture(const D2D_RECT_F& r, ID3D11ShaderResourceView* view, float opacity) {
        Place(r, 0, opacity);
        Draw(0, 3, view);
    }

    // Like `Picture`, but as bright as `light`.
    void Tinted(const D2D_RECT_F& r, ID3D11ShaderResourceView* view, float light, float opacity) {
        Place(r, 0, opacity);
        m_c.tint[0] = m_c.tint[1] = m_c.tint[2] = light;
        m_c.tint[3] = 1;
        Draw(0, 7, view);
    }

    // `view` only says where there's ink. Its color comes from what's behind all of `r`.
    void Ink(const D2D_RECT_F& r, ID3D11ShaderResourceView* view, const Backdrop& back, float shadow, float opacity) {
        Place(r, 0, opacity);
        GlassStyle style;
        style.blur = shadow;
        Look(back, style);
        Draw(1, 6, back.view, view);
    }

    void Veil(const D2D_RECT_F& r, const Backdrop& back, float blur, bool dark, float opacity) {
        Place(r, 0, opacity);
        GlassStyle style;
        style.blur = blur;
        style.tint[0] = style.tint[1] = style.tint[2] = dark ? 0.02f : 1.0f;
        style.tint[3] = dark ? 0.20f : 0.16f;
        Look(back, style);
        Draw(1, 8, back.view);
    }

    // Fills the whole target with a smaller version of `view`.
    void Down(ID3D11ShaderResourceView* view) {
        Place({0, 0, m_c.view[0], m_c.view[1]}, 0, 1);
        m_c.uvOffset[0] = 0.25f / m_c.view[0];
        m_c.uvOffset[1] = 0.25f / m_c.view[1];
        Draw(0, 4, view);
    }

    void End() {
        ID3D11RenderTargetView* none = nullptr;
        m_context->OMSetRenderTargets(1, &none, nullptr);
        m_context = nullptr;
    }

   private:
    struct alignas(16) Constants {
        float center[2], half[2];
        float view[2], viewOrigin[2];
        float uvMatrix[4];
        float uvOffset[2], linear, whiteScale;
        float origin[2], hasScreen, expand;
        float tint[4];
        float radius, bevel, depth, blur;
        float dispersion, highlight, shadow, opacity;
        float iconScale, tile, dark, pressed;
        float corner = 2.5f, unused[3];
        float tileTop[4], tileBottom[4];
    };

    void Place(const D2D_RECT_F& r, float expand, float opacity) {
        m_c.center[0] = (r.left + r.right) / 2;
        m_c.center[1] = (r.top + r.bottom) / 2;
        m_c.half[0] = (r.right - r.left) / 2;
        m_c.half[1] = (r.bottom - r.top) / 2;
        m_c.expand = expand;
        m_c.opacity = opacity;
    }

    void Look(const Backdrop& back, const GlassStyle& style) {
        std::copy(back.uvMatrix, back.uvMatrix + 4, m_c.uvMatrix);
        std::copy(back.uvOffset, back.uvOffset + 2, m_c.uvOffset);
        std::copy(back.origin, back.origin + 2, m_c.origin);
        m_c.linear = back.linear;
        m_c.whiteScale = back.whiteScale;
        m_c.hasScreen = back.view != nullptr;
        std::copy(style.tint, style.tint + 4, m_c.tint);
        m_c.depth = style.depth;
        m_c.blur = style.blur;
        m_c.dispersion = style.dispersion;
        m_c.highlight = style.highlight;
        m_c.shadow = style.shadow;
    }

    void Draw(int vs, int ps, ID3D11ShaderResourceView* view, ID3D11ShaderResourceView* from = nullptr,
              ID3D11ShaderResourceView* to = nullptr) {
        ID3D11ShaderResourceView* views[] = {view, from, to};
        m_context->UpdateSubresource(m_buffer.Get(), 0, nullptr, &m_c, 0, 0);
        m_context->VSSetShader(m_vs[vs].Get(), nullptr, 0);
        m_context->PSSetShader(m_ps[ps].Get(), nullptr, 0);
        m_context->VSSetShaderResources(0, 1, &view);
        m_context->PSSetShaderResources(0, 3, views);
        m_context->Draw(4, 0);
        ID3D11ShaderResourceView* none[3] = {};
        m_context->VSSetShaderResources(0, 1, none);
        m_context->PSSetShaderResources(0, 3, none);
    }

    ID3D11DeviceContext* m_context = nullptr;
    RECT m_part{};  // What may be drawn on since `Begin`, and where it starts.
    LONG m_top = 0;
    Constants m_c{};
    ComPtr<ID3D11VertexShader> m_vs[2];
    ComPtr<ID3D11PixelShader> m_ps[9];
    ComPtr<ID3D11Buffer> m_buffer;
    ComPtr<ID3D11SamplerState> m_sampler;
    ComPtr<ID3D11RasterizerState> m_raster;
    ComPtr<ID3D11BlendState> m_blend, m_cut, m_under;
};
