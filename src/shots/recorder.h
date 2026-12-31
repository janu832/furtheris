// Records the screen into an .mp4 with what Windows has for that. The picture is taken
// and made smaller by the graphics card. If that can't be done, the processor does it.
#pragma once
#include <codecapi.h>
#include <d3d10.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <functional>
#include <thread>

#include "options.h"
#include "picture.h"
#include "sound.h"

namespace shots {

// Not every Windows has these (the "N" ones don't), so they're only looked for when they're needed.
struct Media {
#define MEDIA_CALL(name) decltype(&::name) name = nullptr
    MEDIA_CALL(MFStartup);
    MEDIA_CALL(MFShutdown);
    MEDIA_CALL(MFCreateAttributes);
    MEDIA_CALL(MFCreateMediaType);
    MEDIA_CALL(MFCreateSample);
    MEDIA_CALL(MFCreateMemoryBuffer);
    MEDIA_CALL(MFCreateDXGIDeviceManager);
    MEDIA_CALL(MFCreateVideoSampleAllocatorEx);
    MEDIA_CALL(MFCreateSinkWriterFromURL);
#undef MEDIA_CALL

    static const Media* Get() {
        static const Media media = [] {
            Media m;
            const HMODULE plat = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), write = LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            auto find = [](HMODULE lib, const char* name, auto& to) { to = lib ? (std::remove_reference_t<decltype(to)>)(void*)GetProcAddress(lib, name) : nullptr; };
#define MEDIA_CALL(lib, name) find(lib, #name, m.name)
            MEDIA_CALL(plat, MFStartup);
            MEDIA_CALL(plat, MFShutdown);
            MEDIA_CALL(plat, MFCreateAttributes);
            MEDIA_CALL(plat, MFCreateMediaType);
            MEDIA_CALL(plat, MFCreateSample);
            MEDIA_CALL(plat, MFCreateMemoryBuffer);
            MEDIA_CALL(plat, MFCreateDXGIDeviceManager);
            MEDIA_CALL(plat, MFCreateVideoSampleAllocatorEx);
            MEDIA_CALL(write, MFCreateSinkWriterFromURL);
#undef MEDIA_CALL
            return m;
        }();
        return media.MFStartup && media.MFShutdown && media.MFCreateAttributes && media.MFCreateMediaType && media.MFCreateSample && media.MFCreateMemoryBuffer && media.MFCreateSinkWriterFromURL ? &media : nullptr;
    }
};

// The colors that videos have: brightness for each pixel, and color for each four.
// `from` is 0xXXRRGGBB, and both sizes are even.
inline void ToNv12(const uint32_t* from, int width, int height, BYTE* to, int pitch) {
    for (int y = 0; y < height; y++) {
        const uint32_t* p = from + (size_t)y * width;
        BYTE* out = to + (size_t)y * pitch;
        for (int x = 0; x < width; x++) {
            const int r = p[x] >> 16 & 255, g = p[x] >> 8 & 255, b = p[x] & 255;
            out[x] = (BYTE)((11966 * r + 40254 * g + 4064 * b + 32768 + (16 << 16)) >> 16);  // BT.709
        }
    }
    for (int y = 0; y < height; y += 2) {
        const uint32_t *p = from + (size_t)y * width, *q = p + width;
        BYTE* out = to + (size_t)(height + y / 2) * pitch;
        for (int x = 0; x < width; x += 2) {
            int r = 0, g = 0, b = 0;
            for (uint32_t c : {p[x], p[x + 1], q[x], q[x + 1]}) {
                r += c >> 16 & 255, g += c >> 8 & 255, b += c & 255;
            }
            out[x] = (BYTE)((-6596 * r - 22189 * g + 28785 * b + (128 << 18) + (1 << 17)) >> 18);
            out[x + 1] = (BYTE)((28785 * r - 26145 * g - 2640 * b + (128 << 18) + (1 << 17)) >> 18);
        }
    }
}

// How big the video is: even, and not more than what can be played everywhere.
inline SIZE VideoSize(SIZE part, LONG most = 4096) {
    const double k = std::min(1.0, (double)most / std::max({part.cx, part.cy, 1L}));
    return {std::max(2L, (LONG)(part.cx * k) & ~1L), std::max(2L, (LONG)(part.cy * k) & ~1L)};
}
inline UINT BitRate(SIZE size, int fps) { return (UINT)std::clamp((double)size.cx * size.cy * fps * 0.11, 2.5e6, 60e6); }

// A black circle around the pointer while a button is held.
class ClickRing {
   public:
    void Draw(HDC to, POINT corner, float scale) {
        if (!((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON)) & 0x8000)) {
            return;
        }
        const int size = (int)std::lround(44 * scale) | 1;
        if (!m_sheet) {
            m_sheet = std::make_unique<Sheet>(size, size);
            for (int i = 0; m_sheet->bits && i < size * size; i++) {
                const float d = std::hypot(i % size - size / 2.0f + 0.5f, i / size - size / 2.0f + 0.5f), r = 18 * scale, w = 1.6f * scale;
                const float a = std::clamp(w - std::fabs(d - r) + 0.5f, 0.0f, 1.0f) * 0.85f + std::clamp(r - d + 0.5f, 0.0f, 1.0f) * 0.12f;
                m_sheet->bits[i] = (uint32_t)std::lround(std::min(a, 1.0f) * 255) << 24;
            }
        }
        POINT at;
        GetCursorPos(&at);
        GdiAlphaBlend(to, at.x - corner.x - size / 2, at.y - corner.y - size / 2, size, size, m_sheet->dc, 0, 0, size, size, {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA});
    }

   private:
    std::unique_ptr<Sheet> m_sheet;
};

// Gives one picture after the other to the video.
class Source {
   public:
    virtual ~Source() = default;
    virtual HRESULT Start() = 0;
    virtual IMFDXGIDeviceManager* Manager() { return nullptr; }
    virtual int Fps() const = 0;
    // Before the writer begins, but once it knows what it gets.
    virtual HRESULT Prepare(IMFMediaType* type) = 0;
    // Waits until `until` (100 ns), and then makes a picture of the screen as it is then.
    // S_FALSE if there's none this time.
    virtual HRESULT Next(long long until, const RECT& part, ComPtr<IMFSample>& sample) = 0;

    SIZE size{};
    bool clicks = false;
    float scale = 1;

   protected:
    void DrawOver(HDC dc, POINT corner) {
        if (clicks) {
            m_ring.Draw(dc, corner, scale);
        }
        DrawPointer(dc, corner, false);
    }
    ClickRing m_ring;
};

inline void SleepUntil(long long until) {
    const long long left = (until - Ticks()) / 10000;
    if (left > 0) {
        Sleep((DWORD)left);
    }
}

// By the processor. Everything can be recorded with it, but slower.
class PlainSource : public Source {
   public:
    HRESULT Start() override { return S_OK; }
    int Fps() const override { return 30; }
    HRESULT Prepare(IMFMediaType*) override { return S_OK; }
    HRESULT Next(long long until, const RECT& part, ComPtr<IMFSample>& sample) override {
        SleepUntil(until);
        if (!m_sheet) {
            m_sheet = std::make_unique<Sheet>(size.cx, size.cy);
        }
        if (!m_sheet->bits) {
            return E_OUTOFMEMORY;
        }
        // Nothing is there for a moment, like when Windows asks for a password. The last picture stays.
        const int w = part.right - part.left, h = part.bottom - part.top;
        if (w - size.cx < 2 && h - size.cy < 2) {
            CopyScreen(m_sheet->dc, {part.left, part.top, part.left + size.cx, part.top + size.cy});
            DrawOver(m_sheet->dc, {part.left, part.top});
        } else {
            HDC screen = GetDC(nullptr);
            SetStretchBltMode(m_sheet->dc, HALFTONE);
            StretchBlt(m_sheet->dc, 0, 0, size.cx, size.cy, screen, part.left, part.top, w, h, SRCCOPY);
            ReleaseDC(nullptr, screen);
        }
        GdiFlush();
        const Media& mf = *Media::Get();
        const DWORD bytes = size.cx * size.cy * 3 / 2;
        ComPtr<IMFMediaBuffer> buffer;
        BYTE* to = nullptr;
        HRESULT hr = mf.MFCreateMemoryBuffer(bytes, &buffer);
        if (SUCCEEDED(hr)) hr = buffer->Lock(&to, nullptr, nullptr);
        if (FAILED(hr)) {
            return hr;
        }
        ToNv12(m_sheet->bits, size.cx, size.cy, to, size.cx);
        buffer->Unlock();
        buffer->SetCurrentLength(bytes);
        hr = mf.MFCreateSample(sample.ReleaseAndGetAddressOf());
        if (SUCCEEDED(hr)) hr = sample->AddBuffer(buffer.Get());
        return hr;
    }

   private:
    std::unique_ptr<Sheet> m_sheet;
};

// By the graphics card: the picture never leaves it.
class CardSource : public Source {
   public:
    explicit CardSource(HMONITOR monitor) : m_monitor(monitor) {}

    HRESULT Start() override {
        const Media& mf = *Media::Get();
        if (!mf.MFCreateDXGIDeviceManager || !mf.MFCreateVideoSampleAllocatorEx) {
            return E_NOTIMPL;
        }
        ComPtr<IDXGIFactory1> factory;
        ComPtr<IDXGIAdapter1> adapter;
        HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
        for (UINT i = 0; SUCCEEDED(hr) && !m_output && factory->EnumAdapters1(i, &adapter) == S_OK; i++) {
            ComPtr<IDXGIOutput> output;
            for (UINT j = 0; !m_output && adapter->EnumOutputs(j, &output) == S_OK; j++) {
                DXGI_OUTPUT_DESC desc;
                if (SUCCEEDED(output->GetDesc(&desc)) && desc.Monitor == m_monitor) {
                    output.As(&m_output);
                    m_screen = desc.DesktopCoordinates;
                }
            }
            if (m_output) {
                break;
            }
        }
        if (!m_output) {
            return FAILED(hr) ? hr : DXGI_ERROR_NOT_FOUND;
        }
        hr = D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &m_device, nullptr, &m_context);
        ComPtr<ID3D10Multithread> threads;
        if (SUCCEEDED(hr)) hr = m_context.As(&threads);
        if (FAILED(hr) && m_device) hr = m_device.As(&threads);
        if (SUCCEEDED(hr)) {
            threads->SetMultithreadProtected(TRUE);  // The encoder uses it too.
        }
        UINT token = 0;
        if (SUCCEEDED(hr)) hr = mf.MFCreateDXGIDeviceManager(&token, &m_manager);
        if (SUCCEEDED(hr)) hr = m_manager->ResetDevice(m_device.Get(), token);
        if (SUCCEEDED(hr)) hr = m_device.As(&m_video);
        if (SUCCEEDED(hr)) hr = m_context.As(&m_videoContext);
        if (SUCCEEDED(hr)) hr = Duplicate();
        if (SUCCEEDED(hr)) hr = MakePictures();
        return hr;
    }
    IMFDXGIDeviceManager* Manager() override { return m_manager.Get(); }
    int Fps() const override { return 60; }

    HRESULT Prepare(IMFMediaType* type) override {
        const Media& mf = *Media::Get();
        HRESULT hr = E_FAIL;
        for (UINT bind : {(UINT)(D3D11_BIND_RENDER_TARGET | D3D11_BIND_VIDEO_ENCODER), (UINT)D3D11_BIND_RENDER_TARGET}) {
            ComPtr<IMFAttributes> wishes;
            m_samples = nullptr;
            hr = mf.MFCreateVideoSampleAllocatorEx(IID_PPV_ARGS(&m_samples));
            if (SUCCEEDED(hr)) hr = m_samples->SetDirectXManager(m_manager.Get());
            if (SUCCEEDED(hr)) hr = mf.MFCreateAttributes(&wishes, 2);
            if (SUCCEEDED(hr)) hr = wishes->SetUINT32(kBindFlags, bind);
            if (SUCCEEDED(hr)) hr = wishes->SetUINT32(kUsage, D3D11_USAGE_DEFAULT);
            if (SUCCEEDED(hr)) hr = m_samples->InitializeSampleAllocatorEx(3, 16, wishes.Get(), type);
            if (SUCCEEDED(hr)) {
                break;
            }
        }
        return hr;
    }

    HRESULT Next(long long until, const RECT& part, ComPtr<IMFSample>& sample) override {
        // What changes until then. Only the last of it is kept.
        for (;;) {
            const long long left = (until - Ticks()) / 10000;
            if (left <= 0 && m_has) {
                break;
            }
            const HRESULT hr = Look((DWORD)std::clamp(left, 0LL, 50LL));
            if (FAILED(hr)) {
                return hr;
            }
            if (!m_has && Ticks() - until > 20000000) {
                return DXGI_ERROR_WAIT_TIMEOUT;  // Two seconds without any picture.
            }
        }
        HRESULT hr = Compose();
        if (SUCCEEDED(hr)) hr = m_samples->AllocateSample(sample.ReleaseAndGetAddressOf());
        if (hr == MF_E_SAMPLEALLOCATOR_EMPTY) {
            return S_FALSE;  // The encoder is behind.
        }
        ComPtr<IMFMediaBuffer> buffer;
        ComPtr<IMFDXGIBuffer> dxgi;
        ComPtr<ID3D11Texture2D> texture;
        UINT slice = 0;
        if (SUCCEEDED(hr)) hr = sample->GetBufferByIndex(0, &buffer);
        if (SUCCEEDED(hr)) hr = buffer.As(&dxgi);
        if (SUCCEEDED(hr)) hr = dxgi->GetResource(IID_PPV_ARGS(&texture));
        if (SUCCEEDED(hr)) hr = dxgi->GetSubresourceIndex(&slice);
        if (SUCCEEDED(hr)) hr = Convert(part, texture.Get(), slice);
        if (SUCCEEDED(hr)) {
            // Some encoders take one without a length for an empty one.
            ComPtr<IMF2DBuffer> flat;
            DWORD length = 0;
            if (SUCCEEDED(buffer.As(&flat)) && SUCCEEDED(flat->GetContiguousLength(&length))) {
                buffer->SetCurrentLength(length);
            }
        }
        return hr;
    }

   private:
    // These have a name only in newer headers.
    static constexpr GUID kBindFlags{0xeacf97ad, 0x065c, 0x4408, {0xbe, 0xe3, 0xfd, 0xcb, 0xfd, 0x12, 0x8b, 0xe2}}, kUsage{0xe85fe442, 0x2ca3, 0x486e, {0xa9, 0xc7, 0x10, 0x9d, 0xda, 0x60, 0x98, 0x80}};

    HRESULT Duplicate() {
        m_copy = nullptr;
        const HRESULT hr = m_output->DuplicateOutput(m_device.Get(), &m_copy);
        if (SUCCEEDED(hr)) {
            DXGI_OUTDUPL_DESC desc;
            m_copy->GetDesc(&desc);
            m_turned = desc.Rotation;
        }
        return hr;
    }
    HRESULT MakePictures() {
        const LONG w = m_screen.right - m_screen.left, h = m_screen.bottom - m_screen.top;
        const bool aside = m_turned == DXGI_MODE_ROTATION_ROTATE90 || m_turned == DXGI_MODE_ROTATION_ROTATE270;
        if (m_turned != DXGI_MODE_ROTATION_IDENTITY && m_turned != DXGI_MODE_ROTATION_UNSPECIFIED) {
            Log(Format(L"Recording: the screen is turned, %d%s", (int)m_turned, aside ? L", on its side" : L""));
            return E_NOTIMPL;  // The pointer would have to be turned too. The processor does it.
        }
        D3D11_TEXTURE2D_DESC td{};
        td.Width = w, td.Height = h;
        td.MipLevels = td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        HRESULT hr = m_device->CreateTexture2D(&td, nullptr, &m_clean);
        td.MiscFlags = D3D11_RESOURCE_MISC_GDI_COMPATIBLE;
        if (SUCCEEDED(hr)) hr = m_device->CreateTexture2D(&td, nullptr, &m_whole);
        D3D11_VIDEO_PROCESSOR_CONTENT_DESC content{};
        content.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
        content.InputFrameRate = content.OutputFrameRate = {60, 1};
        content.InputWidth = w, content.InputHeight = h;
        content.OutputWidth = size.cx, content.OutputHeight = size.cy;
        content.Usage = D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;
        if (SUCCEEDED(hr)) hr = m_video->CreateVideoProcessorEnumerator(&content, &m_kinds);
        if (SUCCEEDED(hr)) hr = m_video->CreateVideoProcessor(m_kinds.Get(), 0, &m_processor);
        const D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC in{0, D3D11_VPIV_DIMENSION_TEXTURE2D, {{0, 0}}};
        if (SUCCEEDED(hr)) hr = m_video->CreateVideoProcessorInputView(m_whole.Get(), m_kinds.Get(), &in, &m_input);
        if (SUCCEEDED(hr)) {
            // All of 0-255 in, the 16-235 of BT.709 out.
            D3D11_VIDEO_PROCESSOR_COLOR_SPACE from{}, to{};
            from.RGB_Range = 0, from.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255;
            to.YCbCr_Matrix = 1, to.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_16_235;
            m_videoContext->VideoProcessorSetStreamColorSpace(m_processor.Get(), 0, &from);
            m_videoContext->VideoProcessorSetOutputColorSpace(m_processor.Get(), &to);
            m_videoContext->VideoProcessorSetStreamFrameFormat(m_processor.Get(), 0, D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE);
            // Or some drivers make it "nicer", with other colors.
            m_videoContext->VideoProcessorSetStreamAutoProcessingMode(m_processor.Get(), 0, FALSE);
        }
        return hr;
    }

    // Waits for something new on the screen, and keeps it.
    HRESULT Look(DWORD wait) {
        if (!m_copy) {
            Sleep(std::min<DWORD>(wait, 15));
            if (GetTickCount64() < m_retryAt) {
                return S_OK;
            }
            m_retryAt = GetTickCount64() + 100;
            // While Windows asks for a password, or a game changes the screen, the last picture stays.
            if (FAILED(Duplicate())) {
                return m_device->GetDeviceRemovedReason();
            }
        }
        DXGI_OUTDUPL_FRAME_INFO info;
        ComPtr<IDXGIResource> resource;
        const HRESULT hr = m_copy->AcquireNextFrame(wait, &info, &resource);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
            return S_OK;
        }
        if (FAILED(hr)) {
            m_copy = nullptr;
            return m_device->GetDeviceRemovedReason();
        }
        ComPtr<ID3D11Texture2D> frame;
        if ((info.LastPresentTime.QuadPart || !m_has) && SUCCEEDED(resource.As(&frame))) {
            D3D11_TEXTURE2D_DESC now, own;
            frame->GetDesc(&now);
            m_clean->GetDesc(&own);
            if (now.Width == own.Width && now.Height == own.Height && now.Format == own.Format) {
                m_context->CopyResource(m_clean.Get(), frame.Get());
                m_has = true;
            } else if (!m_has) {
                m_copy->ReleaseFrame();
                return E_NOTIMPL;
            }
        }
        m_copy->ReleaseFrame();
        return S_OK;
    }

    // The pointer on top of it.
    HRESULT Compose() {
        m_context->CopyResource(m_whole.Get(), m_clean.Get());
        ComPtr<IDXGISurface1> surface;
        HDC dc = nullptr;
        if (SUCCEEDED(m_whole.As(&surface)) && SUCCEEDED(surface->GetDC(FALSE, &dc))) {
            DrawOver(dc, {m_screen.left, m_screen.top});
            surface->ReleaseDC(nullptr);
        }
        return m_device->GetDeviceRemovedReason();
    }

    HRESULT Convert(const RECT& part, ID3D11Texture2D* to, UINT slice) {
        D3D11_TEXTURE2D_DESC desc;
        to->GetDesc(&desc);
        D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC out{};
        if (desc.ArraySize > 1) {
            out.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2DARRAY;
            out.Texture2DArray = {0, slice, 1};
        } else {
            out.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
        }
        ComPtr<ID3D11VideoProcessorOutputView> view;
        const HRESULT hr = m_video->CreateVideoProcessorOutputView(to, m_kinds.Get(), &out, &view);
        if (FAILED(hr)) {
            return hr;
        }
        RECT from = part;
        OffsetRect(&from, -m_screen.left, -m_screen.top);
        // Without this an odd size would be made a pixel smaller, and everything soft.
        if (from.right - from.left - size.cx == 1) from.right--;
        if (from.bottom - from.top - size.cy == 1) from.bottom--;
        const RECT all{0, 0, size.cx, size.cy};
        m_videoContext->VideoProcessorSetStreamSourceRect(m_processor.Get(), 0, TRUE, &from);
        m_videoContext->VideoProcessorSetStreamDestRect(m_processor.Get(), 0, TRUE, &all);
        m_videoContext->VideoProcessorSetOutputTargetRect(m_processor.Get(), TRUE, &all);
        D3D11_VIDEO_PROCESSOR_STREAM stream{};
        stream.Enable = TRUE;
        stream.pInputSurface = m_input.Get();
        return m_videoContext->VideoProcessorBlt(m_processor.Get(), view.Get(), 0, 1, &stream);
    }

    const HMONITOR m_monitor;
    RECT m_screen{};
    bool m_has = false;
    ULONGLONG m_retryAt = 0;
    DXGI_MODE_ROTATION m_turned = DXGI_MODE_ROTATION_IDENTITY;
    ComPtr<IDXGIOutput1> m_output;
    ComPtr<IDXGIOutputDuplication> m_copy;
    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext> m_context;
    ComPtr<ID3D11VideoDevice> m_video;
    ComPtr<ID3D11VideoContext> m_videoContext;
    ComPtr<ID3D11VideoProcessorEnumerator> m_kinds;
    ComPtr<ID3D11VideoProcessor> m_processor;
    ComPtr<ID3D11VideoProcessorInputView> m_input;
    ComPtr<ID3D11Texture2D> m_clean, m_whole;
    ComPtr<IMFDXGIDeviceManager> m_manager;
    ComPtr<IMFVideoSampleAllocatorEx> m_samples;
};

struct Wish {
    HMONITOR monitor = nullptr;
    RECT part{};            // On the desktop.
    HWND window = nullptr;  // Followed, if it's one window.
    bool clicks = false, sound = true;
    std::wstring microphone, file;
};

class ScreenRecorder {
   public:
    ~ScreenRecorder() { Stop(); }

    void Start(const Wish& wish, std::function<void()> ended) {
        m_wish = wish;
        m_ended = std::move(ended);
        m_thread = std::thread([this] {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            Run();
            CoUninitialize();
            m_ended();
        });
    }
    // Waits until the file is there. Returns whether there's something in it.
    bool Stop() {
        m_stop = true;
        if (m_thread.joinable()) {
            m_thread.join();
        }
        return m_good;
    }
    HRESULT Result() const { return m_result; }

   private:
    void Run() {
        const Media* mf = Media::Get();
        if (!mf || FAILED(mf->MFStartup(MF_VERSION, MFSTARTUP_FULL))) {
            Log(L"Recording: this Windows has no Media Foundation");
            m_result = E_NOTIMPL;
            return;
        }
        timeBeginSoon(true);
        for (int plain = 0; plain < 2 && !m_stop; plain++) {
            std::unique_ptr<Source> source;
            plain ? source = std::make_unique<PlainSource>() : source = std::make_unique<CardSource>(m_wish.monitor);
            m_frames = m_missed = 0;
            m_result = Record(*mf, *source);
            Log(Format(L"Recording by the %s: %d pictures, %d left out, %d x %d, 0x%08X", plain ? L"processor" : L"graphics card", m_frames, m_missed, source->size.cx, source->size.cy, m_result));
            // What's there is kept, also if it broke off. But some encoders only say after a
            // few pictures that they can't do it.
            if (m_good && (plain || SUCCEEDED(m_result) || m_frames >= source->Fps())) {
                break;
            }
            m_good = false;
            DeleteFileW(m_wish.file.c_str());
        }
        timeBeginSoon(false);
        mf->MFShutdown();
    }
    // Sleeping is only exact enough with this.
    static void timeBeginSoon(bool on) {
        static const HMODULE lib = LoadLibraryExW(L"winmm.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (auto call = lib ? (UINT(WINAPI*)(UINT))(void*)GetProcAddress(lib, on ? "timeBeginPeriod" : "timeEndPeriod") : nullptr) {
            call(1);
        }
    }

    static HRESULT VideoType(const Media& mf, const GUID& kind, SIZE size, int fps, ComPtr<IMFMediaType>& type) {
        HRESULT hr = mf.MFCreateMediaType(&type);
        if (SUCCEEDED(hr)) hr = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        if (SUCCEEDED(hr)) hr = type->SetGUID(MF_MT_SUBTYPE, kind);
        if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        if (SUCCEEDED(hr)) hr = type->SetUINT64(MF_MT_FRAME_SIZE, (UINT64)size.cx << 32 | (UINT32)size.cy);
        if (SUCCEEDED(hr)) hr = type->SetUINT64(MF_MT_FRAME_RATE, (UINT64)fps << 32 | 1);
        if (SUCCEEDED(hr)) hr = type->SetUINT64(MF_MT_PIXEL_ASPECT_RATIO, 1ull << 32 | 1);
        // Told, so that players don't have to guess the colors.
        if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
        if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
        if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
        if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
        return hr;
    }
    static HRESULT SoundType(const Media& mf, const GUID& kind, ComPtr<IMFMediaType>& type) {
        HRESULT hr = mf.MFCreateMediaType(&type);
        if (SUCCEEDED(hr)) hr = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        if (SUCCEEDED(hr)) hr = type->SetGUID(MF_MT_SUBTYPE, kind);
        if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kRate);
        if (SUCCEEDED(hr)) hr = type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
        return hr;
    }

    HRESULT Record(const Media& mf, Source& source) {
        source.size = VideoSize({m_wish.part.right - m_wish.part.left, m_wish.part.bottom - m_wish.part.top});
        source.clicks = m_wish.clicks;
        UINT dpi = 96, same = 96;
        GetDpiForMonitor(m_wish.monitor, MDT_EFFECTIVE_DPI, &dpi, &same);
        source.scale = dpi / 96.0f;
        const SIZE size = source.size;
        const int fps = source.Fps();
        HRESULT hr = source.Start();
        if (FAILED(hr)) {
            return hr;
        }
        ComPtr<IMFAttributes> wishes;
        ComPtr<IMFSinkWriter> writer;
        hr = mf.MFCreateAttributes(&wishes, 4);
        if (SUCCEEDED(hr)) hr = wishes->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
        if (SUCCEEDED(hr) && source.Manager()) {
            hr = wishes->SetUnknown(MF_SINK_WRITER_D3D_MANAGER, source.Manager());
            // The pictures on the card are counted anyway.
            if (SUCCEEDED(hr)) hr = wishes->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
        }
        if (SUCCEEDED(hr)) hr = mf.MFCreateSinkWriterFromURL(m_wish.file.c_str(), nullptr, wishes.Get(), &writer);
        ComPtr<IMFMediaType> out, in;
        DWORD video = 0, audio = 0;
        if (SUCCEEDED(hr)) hr = VideoType(mf, MFVideoFormat_H264, size, fps, out);
        if (SUCCEEDED(hr)) hr = out->SetUINT32(MF_MT_AVG_BITRATE, BitRate(size, fps));
        if (SUCCEEDED(hr)) hr = out->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
        if (SUCCEEDED(hr)) hr = writer->AddStream(out.Get(), &video);
        if (SUCCEEDED(hr)) hr = VideoType(mf, MFVideoFormat_NV12, size, fps, in);
        if (SUCCEEDED(hr)) hr = source.Prepare(in.Get());
        if (SUCCEEDED(hr)) hr = writer->SetInputMediaType(video, in.Get(), nullptr);
        const bool sound = m_wish.sound || !m_wish.microphone.empty();
        if (SUCCEEDED(hr) && sound) {
            ComPtr<IMFMediaType> aac, pcm;
            hr = SoundType(mf, MFAudioFormat_AAC, aac);
            if (SUCCEEDED(hr)) hr = aac->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);
            if (SUCCEEDED(hr)) hr = writer->AddStream(aac.Get(), &audio);
            if (SUCCEEDED(hr)) hr = SoundType(mf, MFAudioFormat_PCM, pcm);
            if (SUCCEEDED(hr)) hr = pcm->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
            if (SUCCEEDED(hr)) hr = pcm->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, kRate * 4);
            if (SUCCEEDED(hr)) hr = writer->SetInputMediaType(audio, pcm.Get(), nullptr);
        }
        if (SUCCEEDED(hr)) hr = writer->BeginWriting();
        if (FAILED(hr)) {
            return hr;
        }
        const long long start = Ticks() + 200000;
        std::atomic<long long> end = 0;
        std::thread hears;
        if (sound) {
            hears = std::thread([&] {
                CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                Hear(mf, *writer.Get(), audio, start, end);
                CoUninitialize();
            });
        }
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
        const long long each = 10000000 / fps;
        RECT part = m_wish.part;
        long long last = -1;
        for (long long n = 0; !m_stop;) {
            if (m_wish.window) {
                Follow(part);
            }
            ComPtr<IMFSample> sample;
            hr = source.Next(start + n * each, part, sample);
            if (FAILED(hr)) {
                break;
            }
            if (hr == S_OK) {
                hr = sample->SetSampleTime(n * each);
                if (SUCCEEDED(hr)) hr = sample->SetSampleDuration(each);
                if (SUCCEEDED(hr)) hr = writer->WriteSample(video, sample.Get());
                if (FAILED(hr)) {
                    break;
                }
                m_frames++;
                last = n;
            } else {
                m_missed++;
                writer->SendStreamTick(video, n * each);
            }
            // If it took too long, those in between are left out, and the time stays right.
            const long long due = (Ticks() - start) / each;
            if (due > n + 1) {
                m_missed += (int)(due - n - 1);
            }
            n = std::max(n + 1, due);
            if (n % (fps * 5) < 2 && IsFull()) {
                hr = HRESULT_FROM_WIN32(ERROR_DISK_FULL);
                break;
            }
        }
        end = std::max(1LL, (last + 1) * each);
        if (hears.joinable()) {
            hears.join();
        }
        const HRESULT done = m_frames ? writer->Finalize() : E_ABORT;
        m_good = SUCCEEDED(done);
        return FAILED(hr) ? hr : done;
    }

    // Enough has to be left for the end of the file, and for Windows.
    bool IsFull() const {
        ULARGE_INTEGER left;
        const std::wstring folder = m_wish.file.substr(0, m_wish.file.rfind(L'\\'));
        return GetDiskFreeSpaceExW(folder.c_str(), &left, nullptr, nullptr) && left.QuadPart < 200ull << 20;
    }

    // A window can be moved meanwhile, but not out of the screen.
    void Follow(RECT& part) const {
        if (!IsWindow(m_wish.window) || IsIconic(m_wish.window)) {
            return;
        }
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        GetMonitorInfoW(m_wish.monitor, &info);
        const RECT frame = FrameOf(m_wish.window), &all = info.rcMonitor;
        const LONG w = part.right - part.left, h = part.bottom - part.top;
        const LONG x = std::clamp(frame.left, all.left, std::max(all.left, all.right - w)), y = std::clamp(frame.top, all.top, std::max(all.top, all.bottom - h));
        part = {x, y, x + w, y + h};
    }

    void Hear(const Media& mf, IMFSinkWriter& writer, DWORD stream, long long start, const std::atomic<long long>& end) {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
        std::vector<std::unique_ptr<Listener>> all;
        if (m_wish.sound) {
            all.push_back(std::make_unique<Listener>(L""));
        }
        if (!m_wish.microphone.empty()) {
            all.push_back(std::make_unique<Listener>(m_wish.microphone));
        }
        Mix mix;
        for (bool over = false; !over;) {
            Sleep(10);
            for (auto& one : all) {
                one->Read(mix, start);
            }
            // The last bit is still on its way.
            long long until = (Ticks() - start) * kRate / 10000000 - kRate / 5;
            if (const long long to = end) {
                over = until >= to * kRate / 10000000;
                until = std::min(until, to * kRate / 10000000);
            }
            if (until - mix.From() < (over ? 1 : kRate / 50)) {
                continue;
            }
            const long long at = mix.From() * 10000000 / kRate;
            const std::vector<short> sound = mix.Take(until);
            const DWORD bytes = (DWORD)(sound.size() * 2);
            ComPtr<IMFMediaBuffer> buffer;
            ComPtr<IMFSample> sample;
            BYTE* to = nullptr;
            HRESULT hr = mf.MFCreateMemoryBuffer(bytes, &buffer);
            if (SUCCEEDED(hr)) hr = buffer->Lock(&to, nullptr, nullptr);
            if (SUCCEEDED(hr)) {
                memcpy(to, sound.data(), bytes);
                buffer->Unlock();
                buffer->SetCurrentLength(bytes);
                hr = mf.MFCreateSample(&sample);
            }
            if (SUCCEEDED(hr)) hr = sample->AddBuffer(buffer.Get());
            if (SUCCEEDED(hr)) hr = sample->SetSampleTime(at);
            if (SUCCEEDED(hr)) hr = sample->SetSampleDuration((long long)(sound.size() / 2) * 10000000 / kRate);
            if (SUCCEEDED(hr)) hr = writer.WriteSample(stream, sample.Get());
            if (FAILED(hr)) {
                Log(Format(L"Recording: the sound can't be written, 0x%08X", hr));
                return;
            }
        }
    }

    Wish m_wish;
    std::function<void()> m_ended;
    std::thread m_thread;
    std::atomic<bool> m_stop = false, m_good = false;
    HRESULT m_result = S_OK;
    int m_frames = 0, m_missed = 0;
};

}  // namespace shots
