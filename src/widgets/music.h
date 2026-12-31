// What plays now, from any app that tells Windows about it: the browser,
// Spotify and so on. Asked on a thread that only runs while someone wants to know.
#pragma once
#include <wincodec.h>

#include "../shell/controls.h"

// The cover, square.
struct Cover {
    UINT size = 0;
    std::vector<uint32_t> pixels;  // BGRX, from the top.
    float color[3] = {0.5f, 0.5f, 0.5f};
};

struct MusicState {
    bool there = false, playing = false, seekable = false;
    std::wstring title, artist;
    double position = 0, length = 0;  // Seconds. No length for a radio.
    double measuredAt = 0;            // By `Seconds()`.
    std::shared_ptr<const Cover> cover;

    double Now(double now) const {
        const double at = position + (playing ? now - measuredAt : 0);
        // Spotify doesn't tell when a song that's repeated starts again. But right after the
        // end it may just be the next one that isn't known yet.
        if (playing && length > 0 && at > length + 1.5) {
            return std::fmod(at, length);
        }
        return std::clamp(at, 0.0, length > 0 ? length : 1e9);
    }
};

namespace music {

inline std::wstring TimeText(double seconds) {
    const int t = (int)std::max(0.0, seconds);
    return t >= 3600 ? Format(L"%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60) : Format(L"%d:%02d", t / 60, t % 60);
}

// The color that stands out in a picture: vivid pixels count more.
inline void MainColor(Cover& cover) {
    double sum[3] = {}, weight = 0;
    for (size_t i = 0; i < cover.pixels.size(); i += 7) {
        const uint32_t p = cover.pixels[i];
        const double c[3] = {(p >> 16 & 255) / 255.0, (p >> 8 & 255) / 255.0, (p & 255) / 255.0};
        const double high = std::max({c[0], c[1], c[2]}), low = std::min({c[0], c[1], c[2]});
        const double w = 0.02 + (high - low) * high;
        for (int k = 0; k < 3; k++) {
            sum[k] += c[k] * w;
        }
        weight += w;
    }
    for (int k = 0; weight > 0 && k < 3; k++) {
        cover.color[k] = (float)(sum[k] / weight);
    }
}

// Cuts the middle out of any picture that Windows can read.
inline std::shared_ptr<const Cover> ReadCover(IStream* stream) {
    constexpr UINT kMost = 640;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapClipper> clipper;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> converter;
    UINT w = 0, h = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
        FAILED(wic->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) || FAILED(decoder->GetFrame(0, &frame)) ||
        FAILED(frame->GetSize(&w, &h)) || !w || !h) {
        return nullptr;
    }
    const UINT side = std::min(w, h);
    const WICRect middle{(INT)(w - side) / 2, (INT)(h - side) / 2, (INT)side, (INT)side};
    auto cover = std::make_shared<Cover>();
    cover->size = std::min(side, kMost);
    cover->pixels.resize((size_t)cover->size * cover->size);
    if (FAILED(wic->CreateBitmapClipper(&clipper)) || FAILED(clipper->Initialize(frame.Get(), &middle)) || FAILED(wic->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(clipper.Get(), cover->size, cover->size, WICBitmapInterpolationModeFant)) || FAILED(wic->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(scaler.Get(), GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) ||
        FAILED(converter->CopyPixels(nullptr, cover->size * 4, (UINT)cover->pixels.size() * 4, (BYTE*)cover->pixels.data()))) {
        return nullptr;
    }
    MainColor(*cover);
    return cover;
}

}  // namespace music

class Music {
   public:
    enum Command { kPrevious, kPlay, kNext };

    void Start() {
        std::lock_guard lock(m_state->mutex);
        m_state->open = true;
        if (!m_state->running) {
            m_state->running = true;
            std::thread(Run, m_state).detach();
        }
    }
    void Stop() {
        std::lock_guard lock(m_state->mutex);
        m_state->open = false;
        m_state->wake.notify_all();
    }
    // Something to look at where there's none of it.
    void Pretend(std::shared_ptr<const Cover> cover) {
        std::lock_guard lock(m_state->mutex);
        if (g_studio) {
            ComPtr<IStream> stream;
            if (!cover && SUCCEEDED(SHCreateStreamOnFileEx((DataFolder() + L"\\cover.png").c_str(), STGM_READ, 0, FALSE, nullptr, &stream))) {
                cover = music::ReadCover(stream.Get());
            }
            m_state->now = {true, true, true, L"Slow Water", L"Nova Harbor", 83, 214, Seconds(), std::move(cover)};
            m_state->serial++;
            return;
        }
        m_state->now = {true, true, true, L"Zażółć gęślą jaźń", L"Przykładowy zespół", 83, 214, Seconds(), std::move(cover)};
        m_state->serial++;
    }
    // Goes up with every change.
    unsigned Serial() const { return m_state->serial; }
    MusicState Get() const {
        std::lock_guard lock(m_state->mutex);
        return m_state->now;
    }

    void Do(Command command) {
        std::lock_guard lock(m_state->mutex);
        Ask([command](IUnknown* session) { return Modern::Finish(session, command == kPlay ? 20 : command == kNext ? 16 : 17) != nullptr; });
        if (command == kPlay) {
            // It looks done at once.
            MusicState& s = m_state->now;
            const double now = Seconds();
            s.position = s.Now(now), s.measuredAt = now;
            s.playing = !s.playing;
            m_state->holdUntil = now + 2;
            m_state->serial++;
        }
    }
    void Seek(double seconds) {
        std::lock_guard lock(m_state->mutex);
        m_state->now.position = seconds;
        m_state->now.measuredAt = Seconds();
        m_state->holdUntil = Seconds() + 2;
        m_state->serial++;
        Ask([seconds](IUnknown* session) { return Modern::Finish(session, 24, (long long)(seconds * 1e7)) != nullptr; });
    }

   private:
    struct State {
        std::mutex mutex;
        std::condition_variable wake;
        MusicState now;
        std::atomic<unsigned> serial = 1;
        ComPtr<IUnknown> session;
        double holdUntil = 0;  // What was asked for is shown until then.
        bool open = false, running = false, hurry = false;
    };

    // With the lock held.
    template <class F>
    void Ask(F&& what) {
        if (!m_state->session) {
            return;
        }
        std::thread([state = m_state, session = m_state->session, what]() mutable {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            const bool done = what(session.Get());
            if (!done) {
                Log(L"Music: the app didn't do it");
            }
            session = nullptr;
            {
                std::lock_guard lock(state->mutex);
                state->hurry = true;
                if (!done) {
                    state->holdUntil = 0;
                }
                state->wake.notify_all();
            }
            if (SUCCEEDED(com)) {
                CoUninitialize();
            }
        }).detach();
    }

    static ComPtr<IStream> Picture(IUnknown* facts) {
        static const GUID randomAccess{0x905a0fe1, 0xbc53, 0x11df, {0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda}};
        static const auto over = [] {
            HMODULE m = LoadLibraryExW(L"shcore.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            return m ? (HRESULT(WINAPI*)(IUnknown*, REFIID, void**))(void*)GetProcAddress(m, "CreateStreamOverRandomAccessStream") : nullptr;
        }();
        ComPtr<IUnknown> reference, stream;
        ComPtr<IStream> result;
        if (!over || FAILED(Modern::Call(facts, 15, reference.GetAddressOf())) || !reference) {  // Thumbnail
            return nullptr;
        }
        const ComPtr<IUnknown> opened = Modern::Wait(reference.Get(), 6);  // OpenReadAsync
        if (!opened || FAILED(opened->QueryInterface(randomAccess, (void**)stream.GetAddressOf())) || FAILED(over(stream.Get(), IID_PPV_ARGS(&result)))) {
            return nullptr;
        }
        return result;
    }

    static void Run(std::shared_ptr<State> state) {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        {
            Modern& modern = Modern::Get();
            ComPtr<IUnknown> media, session;
            if (modern) {
                static const GUID statics{0x2050c4ee, 0x11a0, 0x57de, {0xae, 0xd7, 0xc9, 0x7c, 0x70, 0x33, 0x82, 0x45}};
                ComPtr<IUnknown> factory;
                if (SUCCEEDED(modern.Factory(L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager", statics, &factory))) {
                    media = Modern::Wait(factory.Get(), 6);  // RequestAsync
                }
            }
            std::wstring song;
            int looks = 0;  // For its cover, which can come after the title.
            std::shared_ptr<const Cover> cover;
            std::unique_lock lock(state->mutex);
            while (state->open && media) {
                state->hurry = false;
                lock.unlock();
                MusicState now;
                session = nullptr;
                if (SUCCEEDED(Modern::Call(media.Get(), 6, session.GetAddressOf())) && session) {
                    ComPtr<IUnknown> playback, line, controls;
                    int status = 0;
                    BYTE jumps = 0;
                    if (SUCCEEDED(Modern::Call(session.Get(), 9, playback.GetAddressOf()))) {
                        Modern::Call(playback.Get(), 7, &status);
                        if (SUCCEEDED(Modern::Call(playback.Get(), 6, controls.GetAddressOf()))) {
                            Modern::Call(controls.Get(), 20, &jumps);  // IsPlaybackPositionEnabled
                        }
                    }
                    now.playing = status == 4;
                    if (SUCCEEDED(Modern::Call(session.Get(), 8, line.GetAddressOf())) && line) {
                        long long start = 0, end = 0, position = 0, updated = 0;
                        Modern::Call(line.Get(), 6, &start), Modern::Call(line.Get(), 7, &end);
                        Modern::Call(line.Get(), 10, &position), Modern::Call(line.Get(), 11, &updated);
                        FILETIME time;
                        GetSystemTimeAsFileTime(&time);
                        const double since = (((long long)time.dwHighDateTime << 32 | time.dwLowDateTime) - updated) / 1e7;
                        now.length = std::max(0.0, (end - start) / 1e7);
                        now.position = (position - start) / 1e7 + (now.playing && updated > 0 && since > 0 && since < 86400 ? since : 0);
                        now.seekable = now.length > 0 && jumps;
                    }
                    now.measuredAt = Seconds();
                    if (ComPtr<IUnknown> facts = Modern::Wait(session.Get(), 7)) {
                        now.title = modern.Text(facts.Get(), 6);
                        now.artist = modern.Text(facts.Get(), 9);
                        const std::wstring its = now.title + L"\n" + now.artist;
                        if (its != song) {
                            song = its;
                            looks = 0;
                        }
                        if (looks < 4) {
                            looks++;
                            std::shared_ptr<const Cover> found;
                            if (ComPtr<IStream> stream = Picture(facts.Get())) {
                                found = music::ReadCover(stream.Get());
                            }
                            if (!found ? looks == 4 : !cover || found->pixels != cover->pixels) {
                                cover = found;
                            }
                        }
                    }
                    now.there = !now.title.empty() || status == 4 || status == 5;
                }
                if (!now.there) {
                    cover = nullptr;
                    song.clear();
                }
                now.cover = cover;

                lock.lock();
                state->session = session;
                MusicState& was = state->now;
                if (Seconds() < state->holdUntil) {
                    now.playing = was.playing;
                    now.position = was.position, now.measuredAt = was.measuredAt;
                }
                const double at = Seconds();
                if (now.there != was.there || now.playing != was.playing || now.title != was.title || now.artist != was.artist || now.cover != was.cover || now.seekable != was.seekable ||
                    now.length != was.length || std::fabs(now.Now(at) - was.Now(at)) > 0.7) {
                    was = now;
                    state->serial++;
                }
                state->wake.wait_for(lock, std::chrono::milliseconds(now.playing || looks < 4 ? 1000 : 1800), [&] { return !state->open || state->hurry; });
            }
            state->session = nullptr;
            state->running = false;
        }
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
    }

    std::shared_ptr<State> m_state = std::make_shared<State>();
};
