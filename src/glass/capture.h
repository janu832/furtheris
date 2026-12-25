// Screen capture with Desktop Duplication. Taken over from Refractive Glass
// Cursor by janu832.
#pragma once
#include "../core/base.h"

static bool Intersects(const RECT& a, const RECT& b) {
    RECT r;
    return IntersectRect(&r, &a, &b) != FALSE;
}

// If the monitor is in HDR mode, returns what an scRGB color has to be
// multiplied by for SDR white to be 1. Otherwise returns 0.
static float HdrWhiteScale(IDXGIOutput* output) {
    ComPtr<IDXGIOutput6> output6;
    DXGI_OUTPUT_DESC1 desc;
    if (FAILED(output->QueryInterface(IID_PPV_ARGS(&output6))) ||
        FAILED(output6->GetDesc1(&desc)) ||
        desc.ColorSpace != DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020) {
        return 0;
    }

    UINT32 pathCount = 0, modeCount = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount,
                                    &modeCount) == ERROR_SUCCESS) {
        std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
        std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
        if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(),
                               &modeCount, modes.data(),
                               nullptr) == ERROR_SUCCESS) {
            paths.resize(pathCount);
            for (const auto& path : paths) {
                DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
                name.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME,
                               sizeof(name), path.sourceInfo.adapterId,
                               path.sourceInfo.id};
                if (DisplayConfigGetDeviceInfo(&name.header) != ERROR_SUCCESS ||
                    wcscmp(name.viewGdiDeviceName, desc.DeviceName) != 0) {
                    continue;
                }
                // DISPLAYCONFIG_SDR_WHITE_LEVEL, 1000 = 80 nits.
                struct {
                    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
                    ULONG level;
                } white{};
                white.header = {(DISPLAYCONFIG_DEVICE_INFO_TYPE)11,
                                sizeof(white), path.targetInfo.adapterId,
                                path.targetInfo.id};
                if (DisplayConfigGetDeviceInfo(&white.header) ==
                        ERROR_SUCCESS &&
                    white.level > 0) {
                    return 1000.0f / white.level;
                }
            }
        }
    }
    return 80.0f / 200.0f;
}

// One monitor, captured with Desktop Duplication into a texture of our own.
struct Screen {
    ComPtr<IDXGIOutput> output;
    HMONITOR monitor;
    RECT rect;

    ComPtr<IDXGIOutputDuplication> duplication;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    D3D11_TEXTURE2D_DESC desc{};
    DXGI_MODE_ROTATION rotation = DXGI_MODE_ROTATION_IDENTITY;
    float whiteScale = 1;
    bool complete = false;  // The texture has a picture of the whole screen.
    ULONGLONG retryAt = 0;
    HRESULT lastError = S_OK;
    std::vector<BYTE> metadata;
    bool whole = false;  // The next picture is copied as a whole.

    void Stop() {
        duplication = nullptr;
        complete = false;
        retryAt = 0;
    }

    // Screen pixels -> texture coordinates. Captures aren't rotated along with
    // the monitor.
    void GetUv(float m[4], float t[2]) const {
        float w = 1.0f / (rect.right - rect.left);
        float h = 1.0f / (rect.bottom - rect.top);
        switch (rotation) {
            case DXGI_MODE_ROTATION_ROTATE90:
                m[0] = 0, m[1] = h, m[2] = -w, m[3] = 0;
                t[0] = 0, t[1] = 1;
                break;
            case DXGI_MODE_ROTATION_ROTATE180:
                m[0] = -w, m[1] = 0, m[2] = 0, m[3] = -h;
                t[0] = 1, t[1] = 1;
                break;
            case DXGI_MODE_ROTATION_ROTATE270:
                m[0] = 0, m[1] = -h, m[2] = w, m[3] = 0;
                t[0] = 1, t[1] = 0;
                break;
            default:
                m[0] = w, m[1] = 0, m[2] = 0, m[3] = h;
                t[0] = 0, t[1] = 0;
                break;
        }
    }

    RECT ToTexture(const RECT& r) const {
        float m[4], t[2];
        GetUv(m, t);
        auto map = [&](LONG x, LONG y) {
            float dx = (float)(x - rect.left), dy = (float)(y - rect.top);
            return V2{(m[0] * dx + m[1] * dy + t[0]) * desc.Width,
                      (m[2] * dx + m[3] * dy + t[1]) * desc.Height};
        };
        V2 a = map(r.left, r.top), b = map(r.right, r.bottom);
        return {(LONG)std::floor(std::min(a.x, b.x)),
                (LONG)std::floor(std::min(a.y, b.y)),
                (LONG)std::ceil(std::max(a.x, b.x)),
                (LONG)std::ceil(std::max(a.y, b.y))};
    }

    HRESULT Start(ID3D11Device* device) {
        float hdrScale = HdrWhiteScale(output.Get());
        ComPtr<IDXGIOutput5> output5;
        ComPtr<IDXGIOutput1> output1;
        output.As(&output5);
        HRESULT hr = output.As(&output1);
        if (FAILED(hr)) {
            return hr;
        }

        hr = E_FAIL;
        if (hdrScale > 0 && output5) {
            const DXGI_FORMAT formats[] = {DXGI_FORMAT_R16G16B16A16_FLOAT};
            hr = output5->DuplicateOutput1(device, 0, 1, formats, &duplication);
        }
        if (FAILED(hr)) {
            hr = output1->DuplicateOutput(device, &duplication);
        }
        if (FAILED(hr) && output5) {
            // Some PCs only support the newer way.
            const DXGI_FORMAT formats[] = {DXGI_FORMAT_B8G8R8A8_UNORM};
            hr = output5->DuplicateOutput1(device, 0, 1, formats, &duplication);
        }
        if (FAILED(hr)) {
            return hr;
        }

        DXGI_OUTDUPL_DESC dd;
        duplication->GetDesc(&dd);
        rotation = dd.Rotation;
        whiteScale = hdrScale > 0 ? hdrScale : 1.0f;
        complete = false;
        m_emptyFrames = 0;
        return S_OK;
    }

    // Returns a bit for each of `areas` that may have changed.
    unsigned Update(ID3D11Device* device,
                    ID3D11DeviceContext* context,
                    const std::vector<RECT>& areas) {
        if (!duplication) {
            ULONGLONG now = GetTickCount64();
            if (now < retryAt) {
                return 0;
            }
            HRESULT hr = Start(device);
            if (FAILED(hr)) {
                if (hr != lastError) {
                    Log(Format(L"Capture: 0x%08X", hr));
                    lastError = hr;
                }
                retryAt = now + 500;
                return false;
            }
            lastError = S_OK;
        }

        DXGI_OUTDUPL_FRAME_INFO info;
        ComPtr<IDXGIResource> resource;
        HRESULT hr =
            duplication->AcquireNextFrame(complete ? 0 : 50, &info, &resource);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
            return false;
        }
        if (FAILED(hr)) {
            // Usually DXGI_ERROR_ACCESS_LOST: a new mode, a full-screen app, or
            // the secure desktop.
            Stop();
            return false;
        }

        unsigned changed = 0;
        ComPtr<ID3D11Texture2D> frame;
        if (SUCCEEDED(resource.As(&frame)) &&
            (!complete || info.LastPresentTime.QuadPart != 0)) {
            changed = Copy(device, context, frame.Get(), info, areas);
        }
        duplication->ReleaseFrame();
        return changed;
    }

   private:
    unsigned Copy(ID3D11Device* device,
                  ID3D11DeviceContext* context,
                  ID3D11Texture2D* frame,
                  const DXGI_OUTDUPL_FRAME_INFO& info,
                  const std::vector<RECT>& areas) {
        D3D11_TEXTURE2D_DESC fd;
        frame->GetDesc(&fd);
        if (!texture || fd.Width != desc.Width || fd.Height != desc.Height ||
            fd.Format != desc.Format) {
            desc = fd;
            desc.MipLevels = desc.ArraySize = 1;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            desc.CPUAccessFlags = 0;
            desc.MiscFlags = 0;
            texture = nullptr;
            view = nullptr;
            complete = false;
            if (FAILED(device->CreateTexture2D(&desc, nullptr, &texture)) ||
                FAILED(device->CreateShaderResourceView(texture.Get(), nullptr,
                                                        &view))) {
                texture = nullptr;
                return false;
            }
        }

        // Copy only what changed. For a moved area, that's where it moved to.
        std::vector<RECT>& rects = m_rects;
        rects.clear();
        bool partial = complete && !std::exchange(whole, false) && info.TotalMetadataBufferSize > 0;
        if (partial) {
            metadata.resize(info.TotalMetadataBufferSize);
            UINT used = 0;
            HRESULT hr = duplication->GetFrameMoveRects(
                (UINT)metadata.size(),
                (DXGI_OUTDUPL_MOVE_RECT*)metadata.data(), &used);
            if (SUCCEEDED(hr)) {
                auto* moves = (const DXGI_OUTDUPL_MOVE_RECT*)metadata.data();
                for (UINT i = 0; i < used / sizeof(*moves); i++) {
                    rects.push_back(moves[i].DestinationRect);
                }
                hr = duplication->GetFrameDirtyRects(
                    (UINT)metadata.size(), (RECT*)metadata.data(), &used);
            }
            if (SUCCEEDED(hr)) {
                auto* dirty = (const RECT*)metadata.data();
                rects.insert(rects.end(), dirty, dirty + used / sizeof(RECT));
            }
            partial = SUCCEEDED(hr);
        }

        if (!partial) {
            context->CopySubresourceRegion(texture.Get(), 0, 0, 0, 0, frame, 0,
                                           nullptr);
            // The first frames can come before there's a picture in them.
            complete = complete || info.LastPresentTime.QuadPart != 0 ||
                       ++m_emptyFrames >= 20;
            return ~0u;
        }

        m_areas.clear();
        for (const RECT& area : areas) {
            m_areas.push_back(ToTexture(area));
        }
        const RECT bounds{0, 0, (LONG)desc.Width, (LONG)desc.Height};
        unsigned changed = 0;
        for (const RECT& rect : rects) {
            RECT r;
            if (!IntersectRect(&r, &rect, &bounds)) {
                continue;
            }
            D3D11_BOX box{(UINT)r.left,  (UINT)r.top,    0,
                          (UINT)r.right, (UINT)r.bottom, 1};
            context->CopySubresourceRegion(texture.Get(), 0, r.left, r.top, 0,
                                           frame, 0, &box);
            for (size_t i = 0; i < m_areas.size(); i++) {
                changed |= Intersects(r, m_areas[i]) ? 1u << i : 0;
            }
        }
        return changed;
    }

    std::vector<RECT> m_rects, m_areas;
    int m_emptyFrames = 0;
};
