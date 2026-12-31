// What's heard, and what the microphone hears, put together for a recording.
#pragma once
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <mmdeviceapi.h>

#include "../core/base.h"

namespace shots {

inline constexpr int kRate = 48000;

// Sounds from more than one place, by when they were heard. A place is counted from the
// start of the recording. Where nobody has put anything, it's silent.
class Mix {
   public:
    // Pairs of left and right.
    void Add(long long at, const short* pairs, int count) {
        for (int i = std::max(0LL, m_from - at); i < count; i++) {
            const size_t to = (size_t)(at + i - m_from) * 2;
            if (to + 2 > m_sum.size()) {
                m_sum.resize(std::max(to + 2, (size_t)(at + count - m_from) * 2));
            }
            m_sum[to] += pairs ? pairs[i * 2] : 0;
            m_sum[to + 1] += pairs ? pairs[i * 2 + 1] : 0;
        }
    }
    // All of it before `until`, which then can't be changed anymore.
    std::vector<short> Take(long long until) {
        std::vector<short> out((size_t)std::max(0LL, until - m_from) * 2);
        for (size_t i = 0; i < std::min(out.size(), m_sum.size()); i++) {
            out[i] = (short)std::clamp(m_sum[i], -32768, 32767);
        }
        m_sum.erase(m_sum.begin(), m_sum.begin() + std::min(out.size(), m_sum.size()));
        m_from += out.size() / 2;
        return out;
    }
    long long From() const { return m_from; }

   private:
    long long m_from = 0;
    std::vector<int> m_sum;
};

// Follows one stream: what comes next goes right behind what came before, though the
// clock says it's a bit off. Only a real gap makes a gap.
class Follower {
   public:
    long long Next(long long told, int count) {
        if (m_next < 0 || std::llabs(told - m_next) > kRate / 20) {
            m_next = told;
        }
        const long long at = m_next;
        m_next += count;
        return at;
    }

   private:
    long long m_next = -1;
};

struct Microphone {
    std::wstring id, name;
};
inline std::vector<Microphone> Microphones() {
    std::vector<Microphone> all;
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDeviceCollection> list;
    UINT count = 0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) || FAILED(devices->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &list)) ||
        FAILED(list->GetCount(&count))) {
        return all;
    }
    for (UINT i = 0; i < count; i++) {
        ComPtr<IMMDevice> device;
        ComPtr<IPropertyStore> store;
        PWSTR id = nullptr;
        PROPVARIANT name;
        PropVariantInit(&name);
        if (SUCCEEDED(list->Item(i, &device)) && SUCCEEDED(device->GetId(&id)) && SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store)) &&
            SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &name)) && name.vt == VT_LPWSTR) {
            all.push_back({id, name.pwszVal});
        }
        CoTaskMemFree(id);
        PropVariantClear(&name);
    }
    return all;
}

// 100 ns, as the sound card tells the time.
inline long long Ticks() {
    static const double frequency = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return (double)f.QuadPart;
    }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (long long)(now.QuadPart / frequency * 1e7);
}

// One microphone, or all that's played.
class Listener {
   public:
    // `id` is empty for what's played.
    explicit Listener(std::wstring id) : m_id(std::move(id)) {}

    // `start` is when the recording has begun.
    void Read(Mix& mix, long long start) {
        if (!m_capture && !Open()) {
            return;
        }
        UINT32 count = 0;
        HRESULT hr;
        while (SUCCEEDED(hr = m_capture->GetNextPacketSize(&count)) && count) {
            BYTE* data = nullptr;
            DWORD flags = 0;
            UINT64 position = 0, when = 0;
            hr = m_capture->GetBuffer(&data, &count, &flags, &position, &when);
            if (FAILED(hr)) {
                break;
            }
            if (flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR) {
                when = Ticks();
            }
            const long long at = m_follower.Next((long long)((double)((long long)when - start) * kRate / 1e7), (int)count);
            if (at + count > 0) {
                mix.Add(at, flags & AUDCLNT_BUFFERFLAGS_SILENT ? nullptr : (const short*)data, (int)count);
            }
            m_capture->ReleaseBuffer(count);
        }
        if (FAILED(hr)) {
            // Another output was chosen, or it was pulled out.
            Log(Format(L"Recording: sound stopped, 0x%08X", hr));
            Close();
        }
    }

   private:
    bool Open() {
        if (GetTickCount64() < m_retryAt) {
            return false;
        }
        m_retryAt = GetTickCount64() + 1000;
        const bool played = m_id.empty();
        ComPtr<IMMDeviceEnumerator> devices;
        ComPtr<IMMDevice> device;
        HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices));
        if (SUCCEEDED(hr)) hr = played ? devices->GetDefaultAudioEndpoint(eRender, eConsole, &device) : devices->GetDevice(m_id.c_str(), &device);
        if (SUCCEEDED(hr)) hr = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)m_client.ReleaseAndGetAddressOf());
        // Windows makes it the same for all of them.
        const WAVEFORMATEX format{WAVE_FORMAT_PCM, 2, kRate, kRate * 4, 4, 16, 0};
        const DWORD flags = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY | (played ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0);
        if (SUCCEEDED(hr)) hr = m_client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 5000000, 0, &format, nullptr);
        if (SUCCEEDED(hr)) hr = m_client->GetService(IID_PPV_ARGS(&m_capture));
        if (SUCCEEDED(hr)) hr = m_client->Start();
        if (FAILED(hr)) {
            if (hr != m_told) {
                Log(Format(L"Recording: no sound from %s, 0x%08X", played ? L"the speakers" : L"the microphone", hr));
                m_told = hr;
            }
            Close();
            return false;
        }
        m_follower = {};
        return true;
    }
    void Close() {
        m_capture = nullptr;
        m_client = nullptr;
    }

    const std::wstring m_id;
    ComPtr<IAudioClient> m_client;
    ComPtr<IAudioCaptureClient> m_capture;
    Follower m_follower;
    ULONGLONG m_retryAt = 0;
    HRESULT m_told = S_OK;
};

}  // namespace shots
