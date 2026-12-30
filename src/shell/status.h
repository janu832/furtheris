// Sound, network and battery, watched on a thread of its own.
#pragma once
#include "../core/join.h"
#include "../core/base.h"
#include "listeners.h"

#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <netioapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <shlwapi.h>
#include <tlhelp32.h>

#include <condition_variable>
#include <thread>

struct Status {
    float volume = -1;  // 0..1, or -1 without speakers.
    bool muted = false;
    enum Net { Offline, Wired, Wifi } net = Offline;
    int battery = -1;   // Percent, or -1 for a PC without one.
    bool charging = false, onBattery = false;
    std::wstring speakers;    // Where the sound goes.
    std::wstring microphone;  // The app that listens now, or empty.
    std::wstring camera;      // And the one that sees.
    int focus = -1;           // Whether notifications are quiet: 0 or 1, or -1 if it isn't known.

    bool operator==(const Status&) const = default;
};

// Windows writes down which app started and stopped to listen.
namespace microphone {

inline std::atomic<bool> g_pretend = false;  // Something to look at.

// These take the microphone all the time to pass it on, so they say nothing.
inline bool IsMixer(const std::wstring& name) {
    for (PCWSTR part : {L"voicemeeter", L"vbcable", L"nvidia broadcast", L"sonar", L"krisp", L"equalizer", L"wavelink", L"rtx voice"}) {
        if (StrStrIW(name.c_str(), part)) {
            return true;
        }
    }
    return false;
}
// "C:#Apps#Some App.exe" to a path.
inline std::wstring PathOf(std::wstring key) {
    std::replace(key.begin(), key.end(), L'#', L'\\');
    return key;
}
// "Microsoft.WindowsCamera_8wekyb3d8bbwe" to "Windows Camera".
inline std::wstring NameOfPackage(std::wstring family) {
    family = family.substr(0, family.find(L'_'));
    family = family.substr(family.rfind(L'.') + 1);
    std::wstring name;
    for (size_t i = 0; i < family.size(); i++) {
        if (i && iswupper(family[i]) && iswlower(family[i - 1])) {
            name += L' ';
        }
        name += family[i];
    }
    return name;
}
inline std::wstring NameOfFile(const std::wstring& path) {
    DWORD ignored = 0;
    std::vector<BYTE> data(GetFileVersionInfoSizeW(path.c_str(), &ignored));
    struct Translation {
        WORD language, page;
    }* translation = nullptr;
    UINT size = 0;
    PWSTR text = nullptr;
    if (!data.empty() && GetFileVersionInfoW(path.c_str(), 0, (DWORD)data.size(), data.data()) &&
        VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", (void**)&translation, &size) && size >= sizeof(Translation) &&
        VerQueryValueW(data.data(), Format(L"\\StringFileInfo\\%04x%04x\\FileDescription", translation->language, translation->page).c_str(), (void**)&text, &size) &&
        size > 1 && *text) {
        return text;
    }
    std::wstring name = PathFindFileNameW(path.c_str());
    return name.substr(0, name.rfind(L'.'));
}
inline bool Runs(const std::wstring& path) {
    const PCWSTR name = PathFindFileNameW(path.c_str());
    HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    for (BOOL more = all != INVALID_HANDLE_VALUE && Process32FirstW(all, &entry); more && !found; more = Process32NextW(all, &entry)) {
        found = _wcsicmp(entry.szExeFile, name) == 0;
    }
    if (all != INVALID_HANDLE_VALUE) {
        CloseHandle(all);
    }
    return found;
}

inline std::wstring User(PCWSTR what = L"microphone") {
    const std::wstring root = std::wstring(L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\") + what;
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    // An app that crashed never said that it stopped. Nothing from before the start counts.
    const ULONGLONG started = ((ULONGLONG)now.dwHighDateTime << 32 | now.dwLowDateTime) - GetTickCount64() * 10000;
    for (const bool files : {true, false}) {
        HKEY key;
        const std::wstring place = files ? root + L"\\NonPackaged" : root;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, place.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) {
            continue;
        }
        std::wstring found;
        WCHAR name[512];
        DWORD length = ARRAYSIZE(name);
        for (DWORD i = 0; found.empty() && RegEnumKeyExW(key, i, name, &length, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS; i++, length = ARRAYSIZE(name)) {
            ULONGLONG start = 0, stop = 1;
            DWORD size = sizeof(start);
            if (RegGetValueW(key, name, L"LastUsedTimeStart", RRF_RT_REG_QWORD, nullptr, &start, &size) != ERROR_SUCCESS || (size = sizeof(stop)) == 0 ||
                RegGetValueW(key, name, L"LastUsedTimeStop", RRF_RT_REG_QWORD, nullptr, &stop, &size) != ERROR_SUCCESS || stop != 0 || start < started ||
                IsMixer(name)) {
                continue;
            }
            const std::wstring path = PathOf(name);
            if (!files) {
                found = NameOfPackage(name);
            } else if (Runs(path)) {
                found = NameOfFile(path);
            }
            if (IsMixer(found)) {
                found.clear();
            }
        }
        RegCloseKey(key);
        if (!found.empty()) {
            return found;
        }
    }
    return {};
}

}  // namespace microphone

class StatusWatcher {
   public:
    void Start() {
        m_thread = std::thread([this] { Run(); });
    }
    void Stop() {
        {
            std::lock_guard lock(m_mutex);
            m_stop = true;
        }
        m_wake.notify_all();
        if (m_thread.joinable()) {
            JoinThread(m_thread);
        }
    }
    Status Get() {
        std::lock_guard lock(m_mutex);
        return m_status;
    }
    void SetVolume(float volume) {
        std::lock_guard lock(m_mutex);
        m_wanted = std::clamp(volume, 0.0f, 1.0f);
        m_status.volume = m_wanted;
        m_status.muted = false;
        m_wake.notify_all();
    }
    void ToggleMute() {
        std::lock_guard lock(m_mutex);
        m_toggleMute = !m_toggleMute;
        m_status.muted = !m_status.muted;
        m_wake.notify_all();
    }

   private:
    void Run() {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        {
            ComPtr<IMMDeviceEnumerator> devices;
            ComPtr<IAudioEndpointVolume> speakers;
            CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices));
            ULONGLONG slowAt = 0;
            const ComPtr<listeners::Cameras> cameras = g_studio ? nullptr : listeners::Cameras::Watch();
            std::map<std::wstring, std::wstring> names;
            // The first app that isn't there only to pass the sound on.
            auto first = [&](const std::set<std::wstring>& paths) -> std::wstring {
                for (auto& path : paths) {
                    std::wstring& name = names[path];
                    if (name.empty()) {
                        name = microphone::NameOfFile(path);
                    }
                    if (!microphone::IsMixer(path) && !microphone::IsMixer(name) && !path.ends_with(L"\\svchost.exe") && !path.ends_with(L"\\audiodg.exe")) {
                        return name;
                    }
                }
                return {};
            };
            std::unique_lock lock(m_mutex);
            while (!m_stop) {
                const float wanted = m_wanted;
                const bool toggle = m_toggleMute;
                m_wanted = -1;
                m_toggleMute = false;
                Status s = m_status;
                lock.unlock();

                if (GetTickCount64() >= slowAt) {
                    slowAt = GetTickCount64() + 2000;
                    // The default speakers can change at any time.
                    ComPtr<IMMDevice> device;
                    speakers = nullptr;
                    if (devices && SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, &device))) {
                        device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, (void**)speakers.GetAddressOf());
                    }
                    s.speakers = NameOf(device.Get());
                    if (microphone::g_pretend || g_studio) {
                        s.microphone = microphone::g_pretend ? L"Discord" : L"", s.camera = L"";
                    } else {
                        const std::wstring hears = first(listeners::Hearing(devices.Get())), sees = cameras ? first(cameras->Seeing()) : L"";
                        const std::wstring heard = microphone::User(), seen = microphone::User(L"webcam");
                        const Status was = s;
                        s.microphone = hears.empty() ? heard : hears, s.camera = sees.empty() ? seen : sees;
                        if (s.microphone != was.microphone || s.camera != was.camera) {
                            Log(Format(L"Microphone: \"%s\" / \"%s\", camera: \"%s\" / \"%s\"", hears.c_str(), heard.c_str(), sees.c_str(), seen.c_str()));
                        }
                    }
                    s.focus = g_studio ? 0 : Focus();
                    s.net = Network();
                    SYSTEM_POWER_STATUS power;
                    s.battery = -1;
                    s.charging = s.onBattery = false;
                    if (GetSystemPowerStatus(&power) && !(power.BatteryFlag & 128) && power.BatteryLifePercent <= 100) {
                        s.battery = power.BatteryLifePercent;
                        s.charging = power.ACLineStatus == 1;
                        s.onBattery = power.ACLineStatus == 0;
                    }
                }
                if (speakers && !g_film) {
                    if (wanted >= 0) {
                        speakers->SetMasterVolumeLevelScalar(wanted, nullptr);
                        speakers->SetMute(FALSE, nullptr);
                    }
                    BOOL muted = FALSE;
                    float volume = 0;
                    if (toggle && SUCCEEDED(speakers->GetMute(&muted))) {
                        speakers->SetMute(!muted, nullptr);
                    }
                    if (SUCCEEDED(speakers->GetMasterVolumeLevelScalar(&volume)) && SUCCEEDED(speakers->GetMute(&muted))) {
                        s.volume = volume;
                        s.muted = muted;
                    }
                } else if (g_studio) {
                    s.volume = wanted >= 0 ? wanted : s.volume >= 0 ? s.volume : 0.62f;
                    s.muted = toggle ? !s.muted : wanted < 0 && s.muted;
                    s.speakers = L"Speakers";
                } else {
                    s.volume = -1;
                    s.muted = false;
                }

                lock.lock();
                // Not over something that was asked for in the meantime.
                if (m_wanted < 0 && !m_toggleMute) {
                    m_status = s;
                    m_wake.wait_for(lock, std::chrono::milliseconds(g_asleep ? 2000 : 250));
                }
            }
            if (cameras) {
                cameras->Stop();
            }
        }
        CoUninitialize();
    }

    // What Windows calls "do not disturb". It says so to its own parts, and to
    // everyone who knows the number of that message.
    static int Focus() {
        static const auto query = (LONG(WINAPI*)(const ULONGLONG*, const void*, const void*, ULONG*, void*, ULONG*))(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryWnfStateData");
        const ULONGLONG name = 0x0D83063EA3BF1C75;  // WNF_SHEL_QUIETHOURS_ACTIVE_PROFILE_CHANGED
        ULONG stamp = 0, size = sizeof(DWORD);
        DWORD value = 0;
        if (!query || query(&name, nullptr, nullptr, &stamp, &value, &size) < 0 || size < sizeof(value)) {
            return -1;
        }
        return value != 0;
    }

    static std::wstring NameOf(IMMDevice* device) {
        ComPtr<IPropertyStore> store;
        PROPVARIANT name;
        PropVariantInit(&name);
        std::wstring text;
        if (device && SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store)) && SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &name)) &&
            name.vt == VT_LPWSTR) {
            text = name.pwszVal;
        }
        PropVariantClear(&name);
        return text;
    }

    // The adapter that would be used to reach the internet. Asking for the
    // name of a Wi-Fi network needs access to the location, so we don't.
    static Status::Net Network() {
        DWORD index = 0;
        MIB_IF_ROW2 row{};
        if (GetBestInterface(0x08080808, &index) != NO_ERROR) {
            return Status::Offline;
        }
        row.InterfaceIndex = index;
        if (GetIfEntry2(&row) != NO_ERROR || row.OperStatus != IfOperStatusUp) {
            return Status::Offline;
        }
        return row.Type == IF_TYPE_IEEE80211 ? Status::Wifi : Status::Wired;
    }

    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_stop = false;
    Status m_status;
    float m_wanted = -1;
    bool m_toggleMute = false;
};
