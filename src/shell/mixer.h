// How loud each app is, on a thread that only runs while someone looks.
#pragma once
#include <audiopolicy.h>

#include "status.h"

struct MixerApp {
    std::wstring key;   // Its path. Empty for the sounds of Windows.
    std::wstring name;
    DWORD pid = 0;
    float volume = 1;
    bool muted = false, active = false;
    bool operator==(const MixerApp&) const = default;
};

class Mixer {
   public:
    ~Mixer() { Stop(); }

    void Start() {
        std::lock_guard lock(m_state->mutex);
        m_state->on = true;
        if (!m_state->running) {
            m_state->running = true;
            std::thread(Run, m_state).detach();
        }
        m_state->wake.notify_all();
    }
    void Stop() {
        std::lock_guard lock(m_state->mutex);
        m_state->on = false;
        m_state->wake.notify_all();
    }
    void Pretend() {
        std::lock_guard lock(m_state->mutex);
        m_state->apps = {{L"", T(L"Dźwięki systemu"), 0, 0.42f, false, false}, {L"music", L"Music", 1, 0.86f, false, true}, {L"browser", L"Browser", 2, 0.55f, false, true}, {L"games", L"Games", 3, 0.30f, true, false}};
        m_state->serial++;
    }
    std::vector<MixerApp> Get() const {
        std::lock_guard lock(m_state->mutex);
        return m_state->apps;
    }
    unsigned Serial() const { return m_state->serial; }

    // It looks done at once.
    void Set(const std::wstring& key, float volume, bool muted) {
        std::lock_guard lock(m_state->mutex);
        for (MixerApp& app : m_state->apps) {
            if (app.key == key) {
                app.volume = volume, app.muted = muted;
            }
        }
        m_state->wanted[key] = {volume, muted};
        m_state->serial++;
        m_state->wake.notify_all();
    }

   private:
    struct State {
        std::mutex mutex;
        std::condition_variable wake;
        std::vector<MixerApp> apps;
        std::map<std::wstring, std::pair<float, bool>> wanted;
        std::atomic<unsigned> serial = 0;
        bool on = false, running = false;
    };

    static std::wstring PathOf(DWORD pid) {
        WCHAR path[1024] = L"";
        DWORD size = ARRAYSIZE(path);
        if (HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
            QueryFullProcessImageNameW(process, 0, path, &size);
            CloseHandle(process);
        }
        return path;
    }

    static void Run(std::shared_ptr<State> state) {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::map<std::wstring, std::wstring> names;
        {
            ComPtr<IMMDeviceEnumerator> devices;
            CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices));
            std::unique_lock lock(state->mutex);
            while (state->on && !g_testDraw && !g_film) {
                const auto wanted = std::exchange(state->wanted, {});
                lock.unlock();

                std::vector<MixerApp> apps;
                ComPtr<IMMDevice> device;
                ComPtr<IAudioSessionManager2> manager;
                ComPtr<IAudioSessionEnumerator> all;
                int count = 0;
                if (devices && SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, &device)) &&
                    SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, (void**)manager.GetAddressOf())) && SUCCEEDED(manager->GetSessionEnumerator(&all))) {
                    all->GetCount(&count);
                }
                for (int i = 0; i < count; i++) {
                    ComPtr<IAudioSessionControl> control;
                    ComPtr<IAudioSessionControl2> more;
                    ComPtr<ISimpleAudioVolume> volume;
                    AudioSessionState now = AudioSessionStateExpired;
                    if (FAILED(all->GetSession(i, &control)) || FAILED(control.As(&more)) || FAILED(control.As(&volume)) || FAILED(control->GetState(&now)) || now == AudioSessionStateExpired) {
                        continue;
                    }
                    MixerApp app;
                    more->GetProcessId(&app.pid);
                    if (more->IsSystemSoundsSession() != S_OK) {
                        app.key = PathOf(app.pid);
                        if (app.key.empty()) {
                            continue;
                        }
                        std::wstring& name = names[app.key];
                        if (name.empty()) {
                            name = microphone::NameOfFile(app.key);
                        }
                        app.name = name;
                    } else {
                        app.name = T(L"Dźwięki systemu");
                    }
                    if (const auto at = wanted.find(app.key); at != wanted.end()) {
                        volume->SetMasterVolume(std::clamp(at->second.first, 0.0f, 1.0f), nullptr);
                        volume->SetMute(at->second.second, nullptr);
                    }
                    BOOL muted = FALSE;
                    volume->GetMasterVolume(&app.volume);
                    volume->GetMute(&muted);
                    app.muted = muted, app.active = now == AudioSessionStateActive;
                    // An app can have several. They're one here.
                    const auto same = std::find_if(apps.begin(), apps.end(), [&](const MixerApp& other) { return other.key == app.key; });
                    if (same == apps.end()) {
                        apps.push_back(std::move(app));
                    } else {
                        same->active |= app.active;
                    }
                }
                // The sounds of Windows first, and then those that are heard now.
                std::stable_sort(apps.begin(), apps.end(), [](auto& a, auto& b) {
                    return std::tuple(!a.key.empty(), !a.active, Lowered(a.name)) < std::tuple(!b.key.empty(), !b.active, Lowered(b.name));
                });

                lock.lock();
                if (state->wanted.empty() && apps != state->apps) {
                    state->apps = std::move(apps);
                    state->serial++;
                }
                if (state->on && state->wanted.empty()) {
                    state->wake.wait_for(lock, std::chrono::milliseconds(700));
                }
            }
            state->running = false;
        }
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
    }
    static std::wstring Lowered(std::wstring s) {
        CharLowerBuffW(s.data(), (DWORD)s.size());
        return s;
    }
    std::shared_ptr<State> m_state = std::make_shared<State>();
};
