// Whether parts of two pictures differ. Windows also says that something changed
// where only our own window was drawn again, though captures don't have it. Without
// a look at it, the glass would be drawn again for that, and so on forever.
#pragma once
#include "shader_cache.h"

inline constexpr char kCompareShader[] = R"(
cbuffer Where : register(b0) { int2 from; int2 none; };
Texture2D now : register(t0);
Texture2D before : register(t1);
float4 Vs(uint id : SV_VertexID) : SV_Position { return float4(id == 1 ? 3 : -1, id == 2 ? -3 : 1, 0, 1); }
float4 Ps(float4 at : SV_Position) : SV_Target {
    int3 p = int3((int2)at.xy + from, 0);
    if (all(abs(now.Load(p).rgb - before.Load(p).rgb) < 0.001)) discard;
    return 1;
}
)";

class Compare {
   public:
    static constexpr size_t kMost = 24;

    // Gets ready to look at how `now` differs from `before`. False if it can't.
    bool Begin(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* now, ID3D11ShaderResourceView* before) {
        if (m_failed || (!m_ps && FAILED(Init(device)))) {
            m_failed = true;
            return false;
        }
        m_now = nullptr;
        if (FAILED(device->CreateShaderResourceView(now, nullptr, &m_now))) {
            return false;
        }
        ID3D11ShaderResourceView* views[] = {m_now.Get(), before};
        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(m_vs.Get(), nullptr, 0);
        context->PSSetShader(m_ps.Get(), nullptr, 0);
        context->PSSetShaderResources(0, 2, views);
        context->PSSetConstantBuffers(0, 1, m_buffer.GetAddressOf());
        context->RSSetState(m_raster.Get());
        context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
        m_asked = 0;
        return true;
    }
    // Of one place, which are all of `parts`.
    void Look(ID3D11Device* device, ID3D11DeviceContext* context, size_t place, const std::vector<RECT>& parts) {
        ComPtr<ID3D11Query>& query = m_queries[place];
        if (!query) {
            const D3D11_QUERY_DESC qd{D3D11_QUERY_OCCLUSION_PREDICATE, 0};
            if (FAILED(device->CreateQuery(&qd, &query))) {
                return;
            }
        }
        context->Begin(query.Get());
        for (const RECT& r : parts) {
            // In pieces, as what it draws to is small, and nobody needs it.
            for (LONG y = r.top; y < r.bottom; y += kSide) {
                for (LONG x = r.left; x < r.right; x += kSide) {
                    const LONG w = std::min(kSide, r.right - x), h = std::min(kSide, r.bottom - y);
                    const int from[4] = {(int)x, (int)y, 0, 0};
                    const D3D11_VIEWPORT vp{0, 0, (float)w, (float)h, 0, 1};
                    context->UpdateSubresource(m_buffer.Get(), 0, nullptr, from, 0, 0);
                    context->RSSetViewports(1, &vp);
                    context->OMSetRenderTargets(1, m_target.GetAddressOf(), nullptr);
                    context->Draw(3, 0);
                }
            }
        }
        context->End(query.Get());
        m_asked |= 1u << place;
    }
    unsigned Asked() const { return m_asked; }
    // Waits a moment for the answers: a bit for each place that differs. `late` gets
    // those that aren't known yet, ask `Late` for them.
    unsigned End(ID3D11DeviceContext* context, unsigned& late) {
        ID3D11ShaderResourceView* none[2] = {};
        ID3D11RenderTargetView* nowhere = nullptr;
        context->PSSetShaderResources(0, 2, none);
        context->OMSetRenderTargets(1, &nowhere, nullptr);
        context->Flush();
        m_now = nullptr;
        LARGE_INTEGER from, now, second;
        QueryPerformanceFrequency(&second);
        QueryPerformanceCounter(&from);
        unsigned differ = 0;
        late = m_asked;
        for (;;) {
            differ |= Late(context, late);
            QueryPerformanceCounter(&now);
            if (!late || (now.QuadPart - from.QuadPart) * 1000 > second.QuadPart) {
                return differ;
            }
            SwitchToThread();
        }
    }
    unsigned Late(ID3D11DeviceContext* context, unsigned& late) {
        unsigned differ = 0;
        for (size_t i = 0; i < kMost; i++) {
            BOOL any = FALSE;
            if (late >> i & 1) {
                const HRESULT hr = context->GetData(m_queries[i].Get(), &any, sizeof(any), 0);
                if (hr != S_FALSE) {
                    late &= ~(1u << i);
                    differ |= FAILED(hr) || any ? 1u << i : 0;
                }
            }
        }
        return differ;
    }

   private:
    static constexpr LONG kSide = 512;

    HRESULT Init(ID3D11Device* device) {
        static ComPtr<ID3DBlob> vs, ps;
        HRESULT hr = CachedShader(kCompareShader, sizeof(kCompareShader) - 1, "Vs", "vs_5_0", vs);
        if (SUCCEEDED(hr)) hr = CachedShader(kCompareShader, sizeof(kCompareShader) - 1, "Ps", "ps_5_0", ps);
        if (SUCCEEDED(hr)) hr = device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &m_vs);
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = 16;
        bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (SUCCEEDED(hr)) hr = device->CreateBuffer(&bd, nullptr, &m_buffer);
        D3D11_TEXTURE2D_DESC td{};
        td.Width = td.Height = kSide;
        td.MipLevels = td.ArraySize = td.SampleDesc.Count = 1;
        td.Format = DXGI_FORMAT_R8_UNORM;
        td.BindFlags = D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> texture;
        if (SUCCEEDED(hr)) hr = device->CreateTexture2D(&td, nullptr, &texture);
        if (SUCCEEDED(hr)) hr = device->CreateRenderTargetView(texture.Get(), nullptr, &m_target);
        D3D11_RASTERIZER_DESC rd{};
        rd.FillMode = D3D11_FILL_SOLID;
        rd.CullMode = D3D11_CULL_NONE;
        rd.DepthClipEnable = TRUE;
        if (SUCCEEDED(hr)) hr = device->CreateRasterizerState(&rd, &m_raster);
        if (SUCCEEDED(hr)) hr = device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &m_ps);
        return hr;
    }

    ComPtr<ID3D11VertexShader> m_vs;
    ComPtr<ID3D11PixelShader> m_ps;
    ComPtr<ID3D11Buffer> m_buffer;
    ComPtr<ID3D11RenderTargetView> m_target;
    ComPtr<ID3D11RasterizerState> m_raster;
    ComPtr<ID3D11ShaderResourceView> m_now;
    ComPtr<ID3D11Query> m_queries[kMost];
    unsigned m_asked = 0;
    bool m_failed = false;
};
