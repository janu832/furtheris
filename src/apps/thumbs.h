// Icons and thumbnails of files. Windows makes them, in another thread, and
// only for what's on the screen right now.
#pragma once
#include <shobjidl.h>
#include <wincodec.h>

#include <condition_variable>
#include <map>
#include <set>
#include <thread>

#include "file_ops.h"

class Thumbs {
   public:
    struct Picture {
        ComPtr<ID3D11ShaderResourceView> view;
        int width = 0, height = 0;
        double used = 0;
    };

    void Start(HWND window, UINT message) {
        m_state = std::make_shared<State>();
        m_state->window = window;
        m_state->message = message;
        std::thread(Work, m_state).detach();
    }
    ~Thumbs() {
        if (m_state) {
            std::lock_guard lock(m_state->mutex);
            m_state->quit = true;
            m_state->wake.notify_all();
        }
    }

    static bool IsImage(const std::wstring& e) {
        static const std::set<std::wstring> all{L"jpg", L"jpeg", L"png", L"gif", L"bmp", L"webp", L"heic", L"heif", L"avif",
                                                L"tif", L"tiff", L"jfif", L"svg", L"dng", L"cr2", L"nef", L"arw", L"psd"};
        return all.contains(e);
    }
    static bool IsVideo(const std::wstring& e) {
        static const std::set<std::wstring> all{L"mp4", L"mov", L"mkv", L"avi", L"webm", L"wmv", L"m4v", L"mpg", L"mpeg", L"3gp"};
        return all.contains(e);
    }
    static bool HasThumbnail(const std::wstring& e) {
        return IsImage(e) || IsVideo(e) || e == L"pdf" || e == L"mp3" || e == L"flac" || e == L"m4a";
    }

    // Asks for it if it isn't there yet. Then there's a plain icon first.
    const Picture* Get(ID3D11Device* device, const FileEntry& file, int size, bool thumbnail) {
        const std::wstring e = file.Extension();
        const bool own = e == L"exe" || e == L"lnk" || e == L"ico" || e == L"url" || e == L"scr" || e == L"cur" || file.path.starts_with(L"shell:");
        const std::wstring plain = own ? L"" : Format(L"*%d.", size) + e;
        if (thumbnail && HasThumbnail(e)) {
            const std::wstring key = Format(L"%d:%08X:", size, file.time.dwLowDateTime) + file.path;
            if (const Picture* picture = Find(key)) {
                return picture;
            }
            Want({key, file.path, size, true}, device);
            return Find(plain);
        }
        const std::wstring key = own ? Format(L"%d:", size) + file.path : plain;
        const Picture* picture = Find(key);
        if (!picture) {
            Want({key, file.path, size, false}, device);
        }
        return picture;
    }

    // Around everything that's drawn: what isn't seen anymore isn't loaded.
    void Begin() { m_wanted.clear(); }
    void End() {
        std::lock_guard lock(m_state->mutex);
        m_state->jobs = m_wanted;
        m_state->wake.notify_one();
    }

    // In the window's thread. Returns whether there's something new.
    bool Arrived() {
        std::vector<Loaded> done;
        {
            std::lock_guard lock(m_state->mutex);
            done.swap(m_state->done);
        }
        for (auto& loaded : done) {
            if (!m_device) {
                continue;  // The surface was lost meanwhile, so it's asked for again.
            }
            Picture picture;
            picture.width = loaded.width, picture.height = loaded.height;
            picture.used = Seconds();
            if (loaded.width) {
                D3D11_TEXTURE2D_DESC td{};
                td.Width = loaded.width, td.Height = loaded.height;
                td.MipLevels = td.ArraySize = 1;
                td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
                td.SampleDesc.Count = 1;
                td.Usage = D3D11_USAGE_IMMUTABLE;
                td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                D3D11_SUBRESOURCE_DATA data{loaded.pixels.data(), (UINT)loaded.width * 4, 0};
                ComPtr<ID3D11Texture2D> texture;
                if (SUCCEEDED(m_device->CreateTexture2D(&td, &data, &texture))) {
                    m_device->CreateShaderResourceView(texture.Get(), nullptr, &picture.view);
                }
            }
            m_bytes += (size_t)picture.width * picture.height * 4;
            Picture& place = m_pictures[loaded.key];
            m_bytes -= (size_t)place.width * place.height * 4;
            place = std::move(picture);
        }
        Trim();
        return !done.empty();
    }

    void Clear() {
        m_pictures.clear();
        m_bytes = 0;
        m_device = nullptr;
    }

   private:
    struct Job {
        std::wstring key, path;
        int size;
        bool thumbnail;
    };
    struct Loaded {
        std::wstring key;
        int width = 0, height = 0;
        std::vector<uint32_t> pixels;
    };
    struct State {
        std::mutex mutex;
        std::condition_variable wake;
        std::vector<Job> jobs;
        std::vector<Loaded> done;
        bool quit = false;
        HWND window = nullptr;
        UINT message = 0;
    };

    const Picture* Find(const std::wstring& key) {
        const auto at = m_pictures.find(key);
        if (at == m_pictures.end()) {
            return nullptr;
        }
        at->second.used = Seconds();
        return &at->second;
    }
    void Want(Job job, ID3D11Device* device) {
        m_device = device;
        m_wanted.push_back(std::move(job));
    }

    // Keeps the newest ones, up to 40 MB.
    void Trim() {
        while (m_bytes > (40u << 20) && m_pictures.size() > 1) {
            auto oldest = m_pictures.begin();
            for (auto at = m_pictures.begin(); at != m_pictures.end(); ++at) {
                if (at->second.used < oldest->second.used) {
                    oldest = at;
                }
            }
            if (Seconds() - oldest->second.used < 1) {
                break;  // On the screen.
            }
            m_bytes -= (size_t)oldest->second.width * oldest->second.height * 4;
            m_pictures.erase(oldest);
        }
    }

    static Loaded Load(const Job& job) {
        Loaded loaded;
        loaded.key = job.key;
        if (!FromShell(job, loaded) && job.thumbnail && !FromFile(job, loaded)) {
            loaded.width = loaded.height = 0;
        }
        return loaded;
    }

    // Reads the picture itself, if Windows has no thumbnail for it.
    static bool FromFile(const Job& job, Loaded& loaded) {
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICBitmapScaler> scaler;
        ComPtr<IWICFormatConverter> converter;
        UINT w = 0, h = 0;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
            FAILED(wic->CreateDecoderFromFilename(job.path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) ||
            FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) || !w || !h) {
            return false;
        }
        const float scale = std::min(1.0f, (float)job.size / std::max(w, h));
        const UINT sw = std::max(1u, (UINT)(w * scale)), sh = std::max(1u, (UINT)(h * scale));
        if (FAILED(wic->CreateBitmapScaler(&scaler)) || FAILED(scaler->Initialize(frame.Get(), sw, sh, WICBitmapInterpolationModeFant)) ||
            FAILED(wic->CreateFormatConverter(&converter)) ||
            FAILED(converter->Initialize(scaler.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) {
            return false;
        }
        loaded.pixels.assign((size_t)sw * sh, 0);
        loaded.width = sw, loaded.height = sh;
        return SUCCEEDED(converter->CopyPixels(nullptr, sw * 4, sw * sh * 4, (BYTE*)loaded.pixels.data()));
    }

    static bool FromShell(const Job& job, Loaded& loaded) {
        ComPtr<IShellItem> item = ops::ItemOf(job.path);
        ComPtr<IShellItemImageFactory> factory;
        HBITMAP bitmap = nullptr;
        const SIZE size{job.size, job.size};
        if (!item || FAILED(item.As(&factory)) ||
            (FAILED(factory->GetImage(size, job.thumbnail ? SIIGBF_RESIZETOFIT : SIIGBF_ICONONLY, &bitmap)) &&
             FAILED(factory->GetImage(size, SIIGBF_ICONONLY, &bitmap)))) {
            return false;
        }
        BITMAP bm{};
        GetObjectW(bitmap, sizeof(bm), &bm);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), bm.bmWidth, -bm.bmHeight, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        loaded.pixels.resize((size_t)bm.bmWidth * bm.bmHeight);
        HDC dc = GetDC(nullptr);
        if (GetDIBits(dc, bitmap, 0, bm.bmHeight, loaded.pixels.data(), &info, DIB_RGB_COLORS)) {
            loaded.width = bm.bmWidth, loaded.height = bm.bmHeight;
        }
        ReleaseDC(nullptr, dc);
        DeleteObject(bitmap);
        if (!loaded.width || std::none_of(loaded.pixels.begin(), loaded.pixels.end(), [](uint32_t c) { return c; })) {
            loaded.width = loaded.height = 0;
            return false;
        }
        if (std::none_of(loaded.pixels.begin(), loaded.pixels.end(), [](uint32_t c) { return c >> 24; })) {
            for (uint32_t& c : loaded.pixels) {
                c |= 0xFF000000;  // A photo, which has no alpha.
            }
        }
        Premultiply(loaded.pixels);
        return true;
    }

    static void Work(std::shared_ptr<State> state) {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        std::set<std::wstring> had;  // Not again and again if one can't be made.
        std::unique_lock lock(state->mutex);
        while (!state->quit) {
            std::erase_if(state->jobs, [&](const Job& job) { return had.contains(job.key); });
            if (state->jobs.empty()) {
                state->wake.wait(lock);
                had.clear();
                for (auto& loaded : state->done) {
                    had.insert(loaded.key);
                }
                continue;
            }
            const Job job = state->jobs.front();
            state->jobs.erase(state->jobs.begin());
            lock.unlock();
            Loaded loaded = Load(job);
            lock.lock();
            had.insert(job.key);
            state->done.push_back(std::move(loaded));
            if (state->done.size() == 1) {
                PostMessageW(state->window, state->message, 0, 0);
            }
        }
        lock.unlock();
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
    }

    std::shared_ptr<State> m_state;
    std::map<std::wstring, Picture> m_pictures;
    std::vector<Job> m_wanted;
    ID3D11Device* m_device = nullptr;
    size_t m_bytes = 0;
};
