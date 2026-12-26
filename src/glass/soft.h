// A smaller copy of a picture. Frosted glass looks smoother with it, and is
// cheaper to draw.
#pragma once
#include "painter.h"

class SoftCopy {
   public:
    void Outdated() { m_all = true; }
    void Outdated(const RECT& r) { UnionRect(&m_old, &m_old, &r); }  // Only there, in the source.

    ID3D11ShaderResourceView* Get(GlassPainter& painter, ID3D11Device* device, ID3D11DeviceContext* context,
                                  ID3D11Texture2D* source, ID3D11ShaderResourceView* view) {
        if (!m_all && IsRectEmpty(&m_old) && m_view) {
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
            m_all = true;
            if (FAILED(device->CreateTexture2D(&td, nullptr, &m_texture)) ||
                FAILED(device->CreateShaderResourceView(m_texture.Get(), nullptr, &m_view)) ||
                FAILED(device->CreateRenderTargetView(m_texture.Get(), nullptr, &m_target))) {
                m_texture = nullptr;
                m_view = nullptr;
                return nullptr;
            }
        }
        painter.Begin(context, m_target.Get(), {0, 0, (LONG)td.Width, (LONG)td.Height}, false);
        if (!m_all) {
            const RECT part{std::max(0L, m_old.left / 4 - 2), std::max(0L, m_old.top / 4 - 2), std::min((LONG)td.Width, m_old.right / 4 + 3), std::min((LONG)td.Height, m_old.bottom / 4 + 3)};
            context->RSSetScissorRects(1, &part);
        }
        painter.Down(view);
        painter.End();
        m_all = false;
        m_old = {};
        return m_view.Get();
    }

   private:
    ComPtr<ID3D11Texture2D> m_texture;
    ComPtr<ID3D11ShaderResourceView> m_view;
    ComPtr<ID3D11RenderTargetView> m_target;
    bool m_all = true;  // Or only `m_old` of the source has changed.
    RECT m_old{};
};
