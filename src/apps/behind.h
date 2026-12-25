// What shows through the list at the side of our apps: the wallpaper, so soft
// that only its colors are left, and calm enough to read on. Like on a Mac, it
// stays with the desktop while the window is moved.
#pragma once
#include <thread>

#include "../core/settings.h"
#include "../glass/wallpaper.h"

class Behind {
   public:
    static constexpr int kW = 192, kH = 108;

    // Only one for all windows. `ready` is told when there's another picture.
    static std::shared_ptr<Behind> Shared() {
        static std::weak_ptr<Behind> all;
        auto one = all.lock();
        if (!one) {
            all = one = std::make_shared<Behind>();
        }
        return one;
    }

    // Loads it anew if the wallpaper has changed. Then `window` gets `message`.
    void Refresh(std::shared_ptr<Behind> self, HWND window, UINT message) {
        if (m_loading.exchange(true)) {
            return;
        }
        std::thread([self, window, message] {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            const std::wstring stamp = WallpaperStamp();
            bool changed;
            {
                std::lock_guard lock(self->m_mutex);
                changed = stamp != self->m_stamp || self->m_pixels.empty();
            }
            if (changed) {
                std::vector<uint32_t> pixels = Soften(LoadWallpaper(kW, kH));
                std::lock_guard lock(self->m_mutex);
                self->m_pixels = std::move(pixels);
                self->m_stamp = stamp;
                self->m_number++;
            }
            self->m_loading = false;
            if (SUCCEEDED(com)) {
                CoUninitialize();
            }
            if (changed) {
                PostMessageW(window, message, 0, 0);
            }
        }).detach();
    }

    // Null until it's there.
    ID3D11ShaderResourceView* View(ID3D11Device* device, bool dark) {
        std::lock_guard lock(m_mutex);
        if (m_pixels.empty()) {
            return nullptr;
        }
        if (!m_view || m_device != device || m_dark != dark || m_shown != m_number) {
            std::vector<uint32_t> calm(m_pixels.size());
            for (size_t i = 0; i < calm.size(); i++) {
                calm[i] = Calm(m_pixels[i], dark);
            }
            D3D11_TEXTURE2D_DESC td{};
            td.Width = kW, td.Height = kH;
            td.MipLevels = td.ArraySize = td.SampleDesc.Count = 1;
            td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            td.Usage = D3D11_USAGE_IMMUTABLE;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            const D3D11_SUBRESOURCE_DATA data{calm.data(), kW * 4, 0};
            ComPtr<ID3D11Texture2D> texture;
            m_view = nullptr;
            if (SUCCEEDED(device->CreateTexture2D(&td, &data, &texture))) {
                device->CreateShaderResourceView(texture.Get(), nullptr, &m_view);
            }
            m_device = device, m_dark = dark, m_shown = m_number;
        }
        return m_view.Get();
    }

    // Its colors stay, but it never gets so light or dark that text on it is
    // hard to read.
    static uint32_t Calm(uint32_t pixel, bool dark) {
        const float c[3] = {(pixel >> 16 & 255) / 255.0f, (pixel >> 8 & 255) / 255.0f, (pixel & 255) / 255.0f};
        const float light = 0.30f * c[0] + 0.59f * c[1] + 0.11f * c[2];
        const float base = dark ? 0.115f + 0.075f * light : 0.885f + 0.055f * light, keep = dark ? 0.24f : 0.17f;
        uint32_t out = 0xFF;
        for (float v : c) {
            out = out << 8 | (uint32_t)std::lround(std::clamp(base + (v - light) * keep, 0.0f, 1.0f) * 255);
        }
        return out;
    }

   private:
    // A box, three times in each direction, is nearly like a real blur.
    static std::vector<uint32_t> Soften(std::vector<uint32_t> pixels) {
        std::vector<uint32_t> line(std::max(kW, kH));
        auto pass = [&](int start, int step, int n, int r) {
            int sum[3] = {};
            auto at = [&](int i) { return line[std::clamp(i, 0, n - 1)]; };
            for (int i = 0; i < n; i++) {
                line[i] = pixels[start + i * step];
            }
            for (int i = -r; i <= r; i++) {
                for (int k = 0; k < 3; k++) sum[k] += at(i) >> (k * 8) & 255;
            }
            for (int i = 0; i < n; i++) {
                const int size = 2 * r + 1;
                pixels[start + i * step] = 0xFF000000u | (uint32_t)(sum[2] / size) << 16 | (uint32_t)(sum[1] / size) << 8 | (uint32_t)(sum[0] / size);
                for (int k = 0; k < 3; k++) sum[k] += (int)(at(i + r + 1) >> (k * 8) & 255) - (int)(at(i - r) >> (k * 8) & 255);
            }
        };
        if (pixels.size() != (size_t)kW * kH) {
            return {};
        }
        for (int i = 0; i < 3; i++) {
            for (int y = 0; y < kH; y++) pass(y * kW, 1, kW, 8);
            for (int x = 0; x < kW; x++) pass(x, kW, kH, 8);
        }
        return pixels;
    }

    std::mutex m_mutex;
    std::atomic<bool> m_loading = false;
    std::vector<uint32_t> m_pixels;
    std::wstring m_stamp;
    int m_number = 0, m_shown = -1;
    bool m_dark = false;
    ID3D11Device* m_device = nullptr;
    ComPtr<ID3D11ShaderResourceView> m_view;
};
