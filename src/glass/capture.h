// Screen capture with Desktop Duplication. Taken over from Refractive Glass
// Cursor by janu832.
#pragma once
#include "../core/base.h"
#include "compare.h"
#include "eye.h"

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

// What to look at to see `r` of a screen: in steps, so that it isn't always somewhere
// else, and in one of a few sizes, as there's something to be made for each.
inline RECT LookFor(const RECT& r, LONG w, LONG h) {
    auto fit = [](LONG from, LONG to, LONG all, std::initializer_list<LONG> sizes) {
        from = std::max(0L, from & ~63), to = std::min(all, (to + 63) & ~63);
        LONG size = all;
        for (LONG s : sizes) {
            if (s >= to - from) {
                size = std::min(all, s);
                break;
            }
        }
        from = std::min(from, all - size);
        return std::pair(from, from + size);
    };
    const auto [left, right] = fit(r.left, r.right, w, {384, 768, 1280});
    const auto [top, bottom] = fit(r.top, r.bottom, h, {128, 256, 384, 768});
    return {left, top, right, bottom};
}

// Makes one of those that are close together, if there isn't much between them.
inline void MergeLooks(std::vector<RECT>& looks) {
    auto size = [](const RECT& r) { return (LONGLONG)(r.right - r.left) * (r.bottom - r.top); };
    for (bool again = true; std::exchange(again, false);) {
        for (size_t i = 0; i < looks.size() && !again; i++) {
            for (size_t k = i + 1; k < looks.size() && !again; k++) {
                RECT both;
                UnionRect(&both, &looks[i], &looks[k]);
                if (size(both) <= size(looks[i]) + size(looks[k]) + 200000) {
                    looks[i] = both;
                    looks.erase(looks.begin() + k);
                    again = true;
                }
            }
        }
    }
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
    RECT touched{};      // Of the texture, what may be new since someone emptied this.

    bool calm = true;  // Nothing moves right now, so a look at all of it holds nothing up.
    ULONGLONG wholeEvery = 1500;  // How often it looks past them at the whole screen, in ms.
    LONG minWidth = 128, margin = 8;  // Of what it looks at.
    std::unique_ptr<Eye> eye;  // If our windows can be seen by everyone, it looks past them.

    // The windows to look past, or none for the usual way.
    void LookPast(std::vector<HWND> windows) {
        if (windows.empty() == !eye) {
            if (eye) {
                eye->Hide(std::move(windows));
            }
            return;
        }
        Stop();
        texture = nullptr;
        view = nullptr;
        desc = {};
        eye = windows.empty() ? nullptr : std::make_unique<Eye>();
        if (eye) {
            eye->Hide(std::move(windows));
        }
    }

    void Stop() {
        if (eye) {
            eye->Rest();
            m_asked.clear();
        }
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
        if (eye) {
            return UpdatePast(device, context, areas);
        }
        // What there was no time to wait for.
        const unsigned known = m_late ? m_compare.Late(context, m_late) : 0;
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
            return known;
        }
        if (FAILED(hr)) {
            // Usually DXGI_ERROR_ACCESS_LOST: a new mode, a full-screen app, or
            // the secure desktop.
            Stop();
            return false;
        }

        unsigned changed = known;
        ComPtr<ID3D11Texture2D> frame;
        if (SUCCEEDED(resource.As(&frame)) &&
            (!complete || info.LastPresentTime.QuadPart != 0)) {
            changed |= Copy(device, context, frame.Get(), info, areas);
        }
        duplication->ReleaseFrame();
        return changed;
    }

   private:
    // Our widgets and the windows on the side, which change by themselves all the time.
    // What's behind glass there is looked at when there's glass.
    void FindOurs(ULONGLONG now) {
        if (now - m_oursAt < 2000) {
            return;
        }
        m_oursAt = now;
        m_ours.clear();
        for (PCWSTR name : {L"FurtherisClock", L"FurtherisMusic", L"FurtherisCard", L"FurtherisSide", L"FurtherisCards"}) {
            for (HWND window = nullptr; (window = FindWindowExW(nullptr, window, name, nullptr));) {
                if (RECT r; IsWindowVisible(window) && GetWindowRect(window, &r) && !IsRectEmpty(&r)) {
                    OffsetRect(&r, -rect.left, -rect.top);
                    m_ours.push_back(r);
                }
            }
        }
    }

    // The usual capture still tells where something changes. It has our own windows
    // too, so what they cover is looked at again when they change, which is cheap.
    static constexpr size_t kWhole = Eye::kWhole;
    unsigned UpdatePast(ID3D11Device* device, ID3D11DeviceContext* context, const std::vector<RECT>& areas) {
        const ULONGLONG now = GetTickCount64();
        eye->calm = calm;
        if (Eye::s_failed) {
            complete = false;
            if (now - m_wholeAt > 2000) {
                m_wholeAt = now;
                eye->Look(kWhole, rect, true);
            }
            return 0;
        }
        const LONG w = rect.right - rect.left, h = rect.bottom - rect.top;
        if (!texture) {
            desc = {};
            desc.Width = w, desc.Height = h;
            desc.MipLevels = desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            if (FAILED(device->CreateTexture2D(&desc, nullptr, &texture)) || FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &view))) {
                texture = nullptr;
                return 0;
            }
        }
        // Where something has changed: a bit for each area, and the highest one for elsewhere.
        bool all = false, elsewhere = false;
        std::vector<RECT>& rects = m_rects;
        rects.clear();
        if (!duplication && now >= retryAt && FAILED(Start(device))) {
            retryAt = now + 500;
            duplication = nullptr;
        }
        const bool turned = rotation != DXGI_MODE_ROTATION_IDENTITY;
        rotation = DXGI_MODE_ROTATION_IDENTITY;
        whiteScale = 1;
        if (duplication) {
            DXGI_OUTDUPL_FRAME_INFO info;
            ComPtr<IDXGIResource> resource;
            HRESULT hr = duplication->AcquireNextFrame(0, &info, &resource);
            if (SUCCEEDED(hr)) {
                if (info.LastPresentTime.QuadPart != 0) {
                    UINT used = 0;
                    metadata.resize(std::max<size_t>(info.TotalMetadataBufferSize, 16));
                    all = turned || !info.TotalMetadataBufferSize || FAILED(duplication->GetFrameMoveRects((UINT)metadata.size(), (DXGI_OUTDUPL_MOVE_RECT*)metadata.data(), &used));
                    for (UINT i = 0; !all && i < used / sizeof(DXGI_OUTDUPL_MOVE_RECT); i++) {
                        rects.push_back(((const DXGI_OUTDUPL_MOVE_RECT*)metadata.data())[i].DestinationRect);
                    }
                    all = all || FAILED(duplication->GetFrameDirtyRects((UINT)metadata.size(), (RECT*)metadata.data(), &used));
                    if (!all) {
                        rects.insert(rects.end(), (const RECT*)metadata.data(), (const RECT*)metadata.data() + used / sizeof(RECT));
                    }
                }
                duplication->ReleaseFrame();
            } else if (hr != DXGI_ERROR_WAIT_TIMEOUT) {
                duplication = nullptr;
                retryAt = now + 200;
            }
        } else if (now - m_blindAt > 40) {
            m_blindAt = now;
            all = true;  // Nobody tells, so it's looked at again and again.
        }
        elsewhere = all;

        // Each look waits for the next picture of the screen, so there should be few.
        std::vector<RECT>& looks = m_looks;
        looks.clear();
        for (RECT r : areas) {
            if (IsRectEmpty(&r) || !IntersectRect(&r, &r, &rect)) {
                continue;
            }
            OffsetRect(&r, -rect.left, -rect.top);
            // With more around it, as what's there is needed next when it moves.
            const LONG x = std::max(0L, minWidth - (r.right - r.left)) / 2;
            looks.push_back({r.left - x, r.top - margin, r.right + x, r.bottom + margin});
        }
        MergeLooks(looks);
        for (RECT& r : looks) {
            r = LookFor(r, w, h);
            OffsetRect(&r, rect.left, rect.top);
        }
        m_asked.resize(std::max(m_asked.size(), looks.size()));
        for (size_t i = 0; i < looks.size(); i++) {
            const RECT& r = looks[i];
            RECT mine = r;
            OffsetRect(&mine, -rect.left, -rect.top);
            const bool hit = all || std::any_of(rects.begin(), rects.end(), [&](const RECT& d) { return Intersects(d, mine); });
            if (hit || !EqualRect(&r, &m_asked[i])) {
                m_asked[i] = r;
                eye->Look(i, r);
            }
        }
        FindOurs(now);
        for (const RECT& d : rects) {
            // A clock with seconds would make it look at the whole screen forever.
            if (std::any_of(m_ours.begin(), m_ours.end(), [&](const RECT& o) { return d.left >= o.left && d.top >= o.top && d.right <= o.right && d.bottom <= o.bottom; })) {
                continue;
            }
            elsewhere = elsewhere || std::none_of(looks.begin(), looks.end(), [&](RECT l) {
                OffsetRect(&l, -rect.left, -rect.top);
                return d.left >= l.left && d.top >= l.top && d.right <= l.right && d.bottom <= l.bottom;
            });
        }
        for (size_t i = looks.size(); i < m_asked.size(); i++) {
            m_asked[i] = {};
        }
        // Now and then all of it, for what opens next.
        m_elsewhere |= elsewhere;
        // With a film playing that would go on forever, so less and less of it while nobody
        // moves anything.
        m_calmAt = !calm ? 0 : m_calmAt ? m_calmAt : now;
        const ULONGLONG every = wholeEvery * (m_calmAt && now - m_calmAt > 4000 ? 5 : 1);
        if (!complete ? now - m_wholeAt > 300 : m_elsewhere && calm && now - m_wholeAt > every) {
            m_wholeAt = now;
            m_elsewhere = false;
            eye->Look(kWhole, rect, !complete);
        }

        unsigned changed = 0;
        for (const Eye::Seen& seen : eye->Take()) {
            const LONG cx = seen.at.right - seen.at.left;
            const D3D11_BOX box{(UINT)(seen.at.left - rect.left), (UINT)(seen.at.top - rect.top), 0, (UINT)(seen.at.right - rect.left), (UINT)(seen.at.bottom - rect.top), 1};
            if (box.right > desc.Width || box.bottom > desc.Height) {
                continue;
            }
            context->UpdateSubresource(texture.Get(), 0, &box, seen.pixels.data(), cx * 4, 0);
            const RECT here{(LONG)box.left, (LONG)box.top, (LONG)box.right, (LONG)box.bottom};
            UnionRect(&touched, &touched, &here);
            complete = complete || EqualRect(&seen.at, &rect);
            for (size_t i = 0; i < areas.size() && i < 31; i++) {
                RECT part;
                const bool same = std::any_of(seen.same.begin(), seen.same.end(), [&](const RECT& s) {
                    return IntersectRect(&part, &seen.at, &areas[i]) && part.left >= s.left && part.top >= s.top && part.right <= s.right && part.bottom <= s.bottom;
                });
                changed |= !same && Intersects(seen.at, areas[i]) ? 1u << i : 0;
            }
        }
        return complete ? changed : 0;
    }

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
            touched = {0, 0, (LONG)desc.Width, (LONG)desc.Height};
            return ~0u;
        }

        m_areas.clear();
        for (const RECT& area : areas) {
            m_areas.push_back(ToTexture(area));
        }
        const RECT bounds{0, 0, (LONG)desc.Width, (LONG)desc.Height};
        std::erase_if(rects, [&](RECT& r) { return !IntersectRect(&r, &r, &bounds); });
        // Is there really something new? While it goes on, it's only asked now and then.
        unsigned changed = 0;
        bool ready = false;
        for (size_t i = 0; i < m_areas.size() && i < 31; i++) {
            m_parts.clear();
            for (const RECT& r : rects) {
                if (RECT part; IntersectRect(&part, &r, &m_areas[i])) {
                    m_parts.push_back(part);
                }
            }
            if (m_parts.empty()) {
                continue;
            }
            const bool sure = i >= Compare::kMost || m_parts.size() > 40 || (m_late >> i & 1) || (m_moving[i] > 3 && ++m_moving[i] % 6);
            if (!sure && (ready = ready || m_compare.Begin(device, context, frame, view.Get()))) {
                m_compare.Look(device, context, i, m_parts);
            } else {
                changed |= 1u << i;
            }
        }
        for (const RECT& r : rects) {
            UnionRect(&touched, &touched, &r);
            D3D11_BOX box{(UINT)r.left,  (UINT)r.top,    0,
                          (UINT)r.right, (UINT)r.bottom, 1};
            context->CopySubresourceRegion(texture.Get(), 0, r.left, r.top, 0,
                                           frame, 0, &box);
        }
        if (ready) {
            unsigned late = 0;
            const unsigned asked = m_compare.Asked(), differ = m_compare.End(context, late);
            m_late |= late;
            changed |= differ;
            for (size_t i = 0; i < Compare::kMost; i++) {
                if ((asked & ~late) >> i & 1) {
                    m_moving[i] = differ >> i & 1 ? std::min(m_moving[i] + 1, 1000000) : 0;
                }
            }
        }
        return changed;
    }

    std::vector<RECT> m_rects, m_areas, m_parts;
    Compare m_compare;
    unsigned m_late = 0;             // Places whose answer hasn't come yet.
    int m_moving[Compare::kMost]{};  // How often in a row there was something new.
    int m_emptyFrames = 0;
    std::vector<RECT> m_asked, m_looks, m_ours;
    ULONGLONG m_blindAt = 0, m_wholeAt = 0, m_calmAt = 0, m_oursAt = 0;
    bool m_elsewhere = false;
};
