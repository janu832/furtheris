// A smaller copy of a picture. Frosted glass looks smoother with it, and is
// cheaper to draw.
#pragma once
#include "painter.h"

class SoftCopy {
   public:
    void Outdated() { m_ready = false; }

    ID3D11ShaderResourceView* Get(GlassPainter& painter, ID3D11Device* device, ID3D11DeviceContext* context,
                                  ID3D11Texture2D* source, ID3D11ShaderResourceView* view) {
        if (m_ready && m_view) {
            return m_view.Get();
        }
        D3D11_TEXTURE2D_DESC td, now{};
        source->GetDesc(&td);
        td.Width = std::max(1u, td.Width / 4), td.Height = std::max(1u, td.Height / 4);
        if (m_texture) {
            m_texture->GetDesc(&now);
        }
        if (now.Width != td.Width || now.Height != td.Height || now.Format != td.Format) {
            td.MipLevels = td.ArraySize = 1;
            td.Usage = D3D11_USAGE_DEFAULT;
            td.CPUAccessFlags = td.MiscFlags = 0;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
            m_texture = nullptr, m_view = nullptr, m_target = nullptr;
            if (FAILED(device->CreateTexture2D(&td, nullptr, &m_texture)) ||
                FAILED(device->CreateShaderResourceView(m_texture.Get(), nullptr, &m_view)) ||
                FAILED(device->CreateRenderTargetView(m_texture.Get(), nullptr, &m_target))) {
                m_texture = nullptr;
                m_view = nullptr;
                return nullptr;
            }
        }
        painter.Begin(context, m_target.Get(), {0, 0, (LONG)td.Width, (LONG)td.Height}, false);
        painter.Down(view);
        painter.End();
        m_ready = true;
        return m_view.Get();
    }

   private:
    ComPtr<ID3D11Texture2D> m_texture;
    ComPtr<ID3D11ShaderResourceView> m_view;
    ComPtr<ID3D11RenderTargetView> m_target;
    bool m_ready = false;
};
