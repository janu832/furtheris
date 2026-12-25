// Who listens and who looks, asked of the devices themselves. What Windows writes
// down about it (see `microphone::User`) isn't there for every app.
#pragma once
#include <audiopolicy.h>
#include <mmdeviceapi.h>

#include <map>
#include <mutex>
#include <set>

#include "../core/base.h"

namespace listeners {

inline std::wstring PathOf(DWORD pid) {
    WCHAR path[1024] = L"";
    DWORD size = ARRAYSIZE(path);
    if (HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        QueryFullProcessImageNameW(process, 0, path, &size);
        CloseHandle(process);
    }
    return path;
}

// The paths of the apps that record right now, from any microphone.
inline std::set<std::wstring> Hearing(IMMDeviceEnumerator* devices) {
    std::set<std::wstring> paths;
    ComPtr<IMMDeviceCollection> all;
    UINT count = 0;
    if (!devices || FAILED(devices->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &all)) || FAILED(all->GetCount(&count))) {
        return paths;
    }
    for (UINT i = 0; i < count; i++) {
        ComPtr<IMMDevice> device;
        ComPtr<IAudioSessionManager2> manager;
        ComPtr<IAudioSessionEnumerator> sessions;
        int n = 0;
        if (FAILED(all->Item(i, &device)) || FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, (void**)manager.GetAddressOf())) ||
            FAILED(manager->GetSessionEnumerator(&sessions)) || FAILED(sessions->GetCount(&n))) {
            continue;
        }
        for (int k = 0; k < n; k++) {
            ComPtr<IAudioSessionControl> control;
            ComPtr<IAudioSessionControl2> more;
            AudioSessionState now = AudioSessionStateExpired;
            DWORD pid = 0;
            if (SUCCEEDED(sessions->GetSession(k, &control)) && SUCCEEDED(control->GetState(&now)) && now == AudioSessionStateActive && SUCCEEDED(control.As(&more)) &&
                SUCCEEDED(more->GetProcessId(&pid)) && pid && pid != GetCurrentProcessId()) {
                if (std::wstring path = PathOf(pid); !path.empty()) {
                    paths.insert(std::move(path));
                }
            }
        }
    }
    return paths;
}

// ---- Cameras: Windows tells when one starts or stops ----

struct ISensorProcess : IUnknown {
    virtual HRESULT WINAPI GetProcessId(ULONG*) = 0;
    virtual HRESULT WINAPI GetStreamingState(BOOL*) = 0;
};
struct ISensorReport : IUnknown {
    virtual HRESULT WINAPI GetFriendlyName(PWSTR, ULONG, ULONG*) = 0;
    virtual HRESULT WINAPI GetSymbolicLink(PWSTR, ULONG, ULONG*) = 0;
    virtual HRESULT WINAPI GetProcessCount(ULONG*) = 0;
    virtual HRESULT WINAPI GetProcessActivity(ULONG, ISensorProcess**) = 0;
};
struct ISensorReports : IUnknown {
    virtual HRESULT WINAPI GetCount(ULONG*) = 0;
    virtual HRESULT WINAPI GetActivityReport(ULONG, ISensorReport**) = 0;
};
struct ISensorMonitor : IUnknown {
    virtual HRESULT WINAPI Start() = 0;
    virtual HRESULT WINAPI Stop() = 0;
};
inline constexpr GUID kSensorCallback{0xde5072ee, 0xdbe3, 0x46dc, {0x8a, 0x87, 0xb6, 0xf6, 0x31, 0x19, 0x47, 0x51}};

class Cameras : public IUnknown {
   public:
    // From a thread with COM. Without cameras, or without that part of Windows, it stays silent.
    static ComPtr<Cameras> Watch() {
        ComPtr<Cameras> self;
        self.Attach(new Cameras);
        const HMODULE part = LoadLibraryExW(L"mfsensorgroup.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        const auto create = part ? (HRESULT(WINAPI*)(IUnknown*, ISensorMonitor**))(void*)GetProcAddress(part, "MFCreateSensorActivityMonitor") : nullptr;
        if (!create || FAILED(create(self.Get(), &self->m_monitor)) || FAILED(self->m_monitor->Start())) {
            self->m_monitor = nullptr;
        }
        return self;
    }
    void Stop() {
        if (m_monitor) {
            m_monitor->Stop();
            m_monitor = nullptr;
        }
    }
    std::set<std::wstring> Seeing() {
        std::set<std::wstring> paths;
        std::lock_guard lock(m_mutex);
        for (auto& [camera, all] : m_users) {
            for (DWORD pid : all) {
                if (std::wstring path = PathOf(pid); !path.empty()) {
                    paths.insert(std::move(path));
                }
            }
        }
        return paths;
    }

    HRESULT WINAPI QueryInterface(REFIID id, void** out) override {
        if (id != __uuidof(IUnknown) && id != kSensorCallback) {
            *out = nullptr;
            return E_NOINTERFACE;
        }
        *out = this;
        AddRef();
        return S_OK;
    }
    ULONG WINAPI AddRef() override { return ++m_count; }
    ULONG WINAPI Release() override {
        const ULONG left = --m_count;
        if (!left) {
            delete this;
        }
        return left;
    }
    virtual HRESULT WINAPI OnActivitiesReport(ISensorReports* reports) {
        ULONG count = 0;
        if (!reports || FAILED(reports->GetCount(&count))) {
            return S_OK;
        }
        for (ULONG i = 0; i < count; i++) {
            ComPtr<ISensorReport> report;
            WCHAR link[1024] = L"";
            ULONG length = 0, processes = 0;
            if (FAILED(reports->GetActivityReport(i, &report)) || FAILED(report->GetSymbolicLink(link, ARRAYSIZE(link), &length)) || FAILED(report->GetProcessCount(&processes))) {
                continue;
            }
            std::set<DWORD> users;
            for (ULONG k = 0; k < processes; k++) {
                ComPtr<ISensorProcess> one;
                BOOL streaming = FALSE;
                ULONG pid = 0;
                if (SUCCEEDED(report->GetProcessActivity(k, &one)) && SUCCEEDED(one->GetStreamingState(&streaming)) && streaming && SUCCEEDED(one->GetProcessId(&pid))) {
                    users.insert(pid);
                }
            }
            std::lock_guard lock(m_mutex);
            m_users[link] = std::move(users);
        }
        return S_OK;
    }

   private:
    virtual ~Cameras() = default;
    std::atomic<ULONG> m_count = 1;
    ComPtr<ISensorMonitor> m_monitor;
    std::mutex m_mutex;
    std::map<std::wstring, std::set<DWORD>> m_users;  // For each camera.
};

}  // namespace listeners
