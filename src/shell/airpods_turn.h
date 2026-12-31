// AirPods that turn, drawn by the graphics card from the shapes of airpods_art.h. Only
// does something while someone asks for a picture.
#pragma once
#include "../glass/shader_cache.h"
#include "airpods_art.h"

class PodsTurn {
   public:
    // Null until its shader is there, or if there can't be one. Doesn't wait for that.
    // `size` is in pixels.
    ID3D11ShaderResourceView* Draw(ID3D11Device* device, ID3D11DeviceContext* context, int kind, int size, float spin) {
        if (m_device != device) {
            Clear();
            m_device = device;
        }
        const auto code = Compiled(kind);
        if (!code) {
            return nullptr;
        }
        One& one = m_all[kind];
        if (!one.shader && (one.broken || FAILED(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &one.shader)))) {
            one.broken = true;
            return nullptr;
        }
        if (!m_vertex) {
            const auto corners = Compiled(kCorners);
            D3D11_BUFFER_DESC bd{16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
            if (!corners || FAILED(device->CreateBuffer(&bd, nullptr, &m_buffer)) || FAILED(device->CreateVertexShader(corners->GetBufferPointer(), corners->GetBufferSize(), nullptr, &m_vertex))) {
                return nullptr;
            }
        }
        if (one.size != size) {
            one.target = nullptr, one.view = nullptr;
            D3D11_TEXTURE2D_DESC td{};
            td.Width = td.Height = size;
            td.MipLevels = td.ArraySize = 1;
            td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            td.SampleDesc.Count = 1;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
            ComPtr<ID3D11Texture2D> texture;
            if (FAILED(device->CreateTexture2D(&td, nullptr, &texture)) || FAILED(device->CreateRenderTargetView(texture.Get(), nullptr, &one.target)) ||
                FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &one.view))) {
                one.size = 0;
                return nullptr;
            }
            one.size = size;
        }
        const float values[4]{spin, airpods_art::Reach(kind), 2.0f / size, 0};
        context->UpdateSubresource(m_buffer.Get(), 0, nullptr, values, 0, 0);
        const D3D11_VIEWPORT port{0, 0, (float)size, (float)size, 0, 1};
        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->RSSetState(nullptr);
        context->RSSetViewports(1, &port);
        context->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
        ID3D11ShaderResourceView* nothing = nullptr;
        context->PSSetShaderResources(0, 1, &nothing);
        context->OMSetRenderTargets(1, one.target.GetAddressOf(), nullptr);
        context->VSSetShader(m_vertex.Get(), nullptr, 0);
        context->PSSetShader(one.shader.Get(), nullptr, 0);
        context->PSSetConstantBuffers(0, 1, m_buffer.GetAddressOf());
        context->Draw(3, 0);
        ID3D11RenderTargetView* none = nullptr;
        context->OMSetRenderTargets(1, &none, nullptr);
        return one.view.Get();
    }
    void Clear() {
        m_all.clear();
        m_vertex = nullptr, m_buffer = nullptr, m_device = nullptr;
    }

   private:
    static constexpr int kCorners = -1;
    static constexpr char kDraw[] = R"(
cbuffer Turned : register(b0) { float g_spin; float g_reach; float g_pixel; float g_none; };
float4 Vs(uint id : SV_VertexID) : SV_Position { return float4(id == 1 ? 3 : -1, id == 2 ? -3 : 1, 0, 1); }
#ifdef KIND
float Away(float3 p) { return Scene(p, KIND, g_spin).away; }
float4 Look(float2 at) {
    const float deep = g_reach * 1.6;
    float3 p = float3(at * g_reach, deep);
    Hit hit = (Hit)0;
    hit.away = 1000;
    [loop] for (int i = 0; i < 90; i++) {
        hit = Scene(p, KIND, g_spin);
        if (hit.away < 0.0012 * g_reach || p.z < -deep) break;
        p.z -= hit.away * 0.82;
    }
    if (p.z < -deep || hit.away > 0.5) return 0;
    float3 n = 0;
    [loop] for (int j = 0; j < 4; j++) {
        const float3 to = float3(j == 0 || j == 3 ? 1 : -1, j == 1 || j == 3 ? 1 : -1, j == 2 || j == 3 ? 1 : -1);
        n += to * Away(p + to * 0.002 * g_reach);
    }
    n = normalize(n);
    float open = 1;
    [loop] for (int k = 1; k <= 4; k++) {
        const float reach = k * g_reach * 0.045;
        open -= max(0, reach - Away(p + n * reach)) / reach * 0.2;
    }
    return float4(saturate(Lit(hit.stuff, n, clamp(open, 0.35, 1))), 1);
}
float4 Ps(float4 at : SV_Position) : SV_Target {
    static const float2 kAt[4] = {float2(-0.125, -0.375), float2(0.375, -0.125), float2(-0.375, 0.125), float2(0.125, 0.375)};
    float4 sum = 0;
    [loop] for (int i = 0; i < 4; i++) {
        const float2 q = (at.xy + kAt[i]) * g_pixel - 1;
        sum += Look(float2(q.x, -q.y));
    }
    return sum / 4;
}
#endif
)";
    struct One {
        ComPtr<ID3D11PixelShader> shader;
        ComPtr<ID3D11RenderTargetView> target;
        ComPtr<ID3D11ShaderResourceView> view;
        int size = 0;
        bool broken = false;
    };
    struct Shared {
        std::mutex mutex;
        std::map<int, ComPtr<ID3DBlob>> made;  // Null while it's being made, and if that didn't work.
    };

    // Takes a second the first time, so it's done on a thread.
    static ComPtr<ID3DBlob> Compiled(int kind) {
        static Shared* const shared = new Shared;  // The thread may outlive everything else.
        std::lock_guard lock(shared->mutex);
        const auto [at, fresh] = shared->made.try_emplace(kind);
        if (fresh) {
            std::thread([kind] {
                SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
                std::string source = kind == kCorners ? "" : "#define KIND " + std::to_string(kind) + "\n" + airpods_art::kShapes;
                source += kDraw;
                ComPtr<ID3DBlob> blob;
                CachedShader(source.c_str(), source.size(), kind == kCorners ? "Vs" : "Ps", kind == kCorners ? "vs_5_0" : "ps_5_0", blob);
                std::lock_guard inner(shared->mutex);
                shared->made[kind] = blob;
            }).detach();
        }
        return at->second;
    }

    ID3D11Device* m_device = nullptr;
    ComPtr<ID3D11VertexShader> m_vertex;
    ComPtr<ID3D11Buffer> m_buffer;
    std::map<int, One> m_all;
};
