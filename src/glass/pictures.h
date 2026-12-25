// What Furtheris's windows show, shared with the glass cursor. They can't be seen
// in a capture of the screen, so without it the cursor would show what's
// behind them.
#pragma once
#include "../core/base.h"

namespace pictures {

inline constexpr PCWSTR kHandle = L"FurtherisPicture", kSerial = L"FurtherisPictureSerial";
// What's further down in the list is above the others. The first one is an ordinary
// window, that others can cover.
inline constexpr PCWSTR kWindow = L"FurtherisSettings";
inline constexpr PCWSTR kClasses[] = {kWindow, L"FurtherisDock", L"FurtherisMenuBar", L"FurtherisSearch", L"FurtherisControls", L"FurtherisApps", L"FurtherisNotifications", L"FurtherisIsland", L"FurtherisSwitcher", L"FurtherisBanner", L"FurtherisWidgets", L"FurtherisFolder", L"FurtherisTray", L"FurtherisMessage", L"FurtherisPopup"};
inline std::atomic<bool> g_wanted = false;

// The copy a window gives away.
struct Shared {
    HWND window = nullptr;
    ComPtr<ID3D11Texture2D> texture;
    INT_PTR serial = 0;

    ~Shared() { Stop(); }

    void Stop() {
        if (texture) {
            RemovePropW(window, kHandle);
            RemovePropW(window, kSerial);
            texture = nullptr;
        }
    }

    void Update(ID3D11Device* device, ID3D11DeviceContext* context, HWND from, ID3D11Texture2D* source, const RECT& area) {
        if (!g_wanted) {
            Stop();
            return;
        }
        if (!texture) {
            D3D11_TEXTURE2D_DESC td{};
            td.Width = area.right - area.left, td.Height = area.bottom - area.top;
            td.MipLevels = td.ArraySize = 1;
            td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            td.SampleDesc.Count = 1;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
            td.MiscFlags = D3D11_RESOURCE_MISC_SHARED;
            ComPtr<IDXGIResource> resource;
            HANDLE handle = nullptr;
            if (FAILED(device->CreateTexture2D(&td, nullptr, &texture)) || FAILED(texture.As(&resource)) ||
                FAILED(resource->GetSharedHandle(&handle))) {
                texture = nullptr;
                return;
            }
            window = from;
            SetPropW(window, kHandle, handle);
        }
        const D3D11_BOX box{(UINT)area.left, (UINT)area.top, 0, (UINT)area.right, (UINT)area.bottom, 1};
        context->CopySubresourceRegion(texture.Get(), 0, 0, 0, 0, source, 0, &box);
        context->Flush();
        SetPropW(window, kSerial, (HANDLE)++serial);
    }
};

}  // namespace pictures
