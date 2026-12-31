// What our settings of Windows read and change. Everything goes through the
// documented parts of Windows where there are any, and only for this user.
#pragma once
#include "../core/base.h"
#include "../core/lang.h"

#include <ws2ipdef.h>
#include <bluetoothapis.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <iphlpapi.h>
#include <mmdeviceapi.h>
#include <powrprof.h>
#include <propvarutil.h>
#include <shlwapi.h>
#include <wlanapi.h>

#include <map>

namespace sys {

// Parts of Windows that aren't always there, or aren't needed often.
template <class F>
inline F* Import(PCWSTR library, PCSTR name) {
    HMODULE module = LoadLibraryExW(library, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return module ? (F*)(void*)GetProcAddress(module, name) : nullptr;
}

inline DWORD Number(HKEY root, PCWSTR key, PCWSTR name, DWORD otherwise) {
    DWORD value = 0, size = sizeof(value);
    return RegGetValueW(root, key, name, RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS ? value : otherwise;
}
inline void SetNumber(HKEY root, PCWSTR key, PCWSTR name, DWORD value) {
    RegSetKeyValueW(root, key, name, REG_DWORD, &value, sizeof(value));
}
inline std::wstring Text(HKEY root, PCWSTR key, PCWSTR name) {
    WCHAR text[1024] = L"";
    DWORD size = sizeof(text);
    return RegGetValueW(root, key, name, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr, text, &size) == ERROR_SUCCESS ? text : L"";
}
inline void Tell(PCWSTR what) {
    DWORD_PTR ignored;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)what, SMTO_ABORTIFHUNG | SMTO_NOTIMEOUTIFNOTHUNG, 200, &ignored);
}
template <class T>
inline T Parameter(UINT what, T otherwise) {
    T value{};
    return SystemParametersInfoW(what, 0, &value, 0) ? value : otherwise;
}
inline void Keep(UINT what, UINT number, void* value) { SystemParametersInfoW(what, number, value, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE); }

// ---- Appearance ----

inline constexpr PCWSTR kPersonal = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";

inline bool IsLight() { return Number(HKEY_CURRENT_USER, kPersonal, L"AppsUseLightTheme", 1) != 0; }
inline void SetLight(bool light) {
    SetNumber(HKEY_CURRENT_USER, kPersonal, L"AppsUseLightTheme", light);
    SetNumber(HKEY_CURRENT_USER, kPersonal, L"SystemUsesLightTheme", light);
    Tell(L"ImmersiveColorSet");
}
inline bool IsClear() { return Number(HKEY_CURRENT_USER, kPersonal, L"EnableTransparency", 1) != 0; }
inline void SetClear(bool on) {
    SetNumber(HKEY_CURRENT_USER, kPersonal, L"EnableTransparency", on);
    Tell(L"ImmersiveColorSet");
}

// ---- Sound ----

struct SoundDevice {
    std::wstring id, name;
    bool current = false;
};

inline ComPtr<IMMDeviceEnumerator> Devices() {
    ComPtr<IMMDeviceEnumerator> devices;
    CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices));
    return devices;
}
inline std::vector<SoundDevice> SoundDevices(EDataFlow flow) {
    std::vector<SoundDevice> list;
    ComPtr<IMMDeviceEnumerator> devices = Devices();
    ComPtr<IMMDeviceCollection> all;
    ComPtr<IMMDevice> current;
    UINT count = 0;
    auto idOf = [](IMMDevice* device) {
        PWSTR id = nullptr;
        std::wstring text = device && SUCCEEDED(device->GetId(&id)) && id ? id : L"";
        CoTaskMemFree(id);
        return text;
    };
    if (!devices || FAILED(devices->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &all)) || FAILED(all->GetCount(&count))) {
        return list;
    }
    devices->GetDefaultAudioEndpoint(flow, eMultimedia, &current);
    const std::wstring now = idOf(current.Get());
    for (UINT i = 0; i < count; i++) {
        ComPtr<IMMDevice> device;
        ComPtr<IPropertyStore> store;
        PROPVARIANT name;
        PropVariantInit(&name);
        if (SUCCEEDED(all->Item(i, &device)) && SUCCEEDED(device->OpenPropertyStore(STGM_READ, &store)) &&
            SUCCEEDED(store->GetValue(PKEY_Device_FriendlyName, &name)) && name.vt == VT_LPWSTR) {
            SoundDevice d{idOf(device.Get()), name.pwszVal};
            d.current = d.id == now;
            list.push_back(d);
        }
        PropVariantClear(&name);
    }
    return list;
}
// The same that the flyout of Windows uses. It has no public name.
inline void UseSoundDevice(const std::wstring& id) {
    static const CLSID kClient{0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}};
    static const IID kPolicy{0xf8679f50, 0x850a, 0x41cf, {0x9c, 0x72, 0x43, 0x0f, 0x29, 0x02, 0x90, 0xc8}};
    ComPtr<IUnknown> policy;
    if (SUCCEEDED(CoCreateInstance(kClient, nullptr, CLSCTX_ALL, kPolicy, (void**)policy.GetAddressOf()))) {
        using SetDefault = HRESULT(STDMETHODCALLTYPE*)(IUnknown*, PCWSTR, ERole);
        for (ERole role : {eConsole, eMultimedia, eCommunications}) {
            (*(SetDefault**)policy.Get())[13](policy.Get(), id.c_str(), role);
        }
    }
}
inline ComPtr<IAudioEndpointVolume> VolumeOf(EDataFlow flow) {
    ComPtr<IMMDeviceEnumerator> devices = Devices();
    ComPtr<IMMDevice> device;
    ComPtr<IAudioEndpointVolume> volume;
    if (devices && SUCCEEDED(devices->GetDefaultAudioEndpoint(flow, eMultimedia, &device))) {
        device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, (void**)volume.GetAddressOf());
    }
    return volume;
}

// ---- Displays ----

struct Mode {
    DWORD w = 0, h = 0, hz = 0;
    bool operator==(const Mode&) const = default;
};
struct Display {
    std::wstring device, name;
    bool primary = false;
    Mode now;
    std::vector<Mode> modes;  // The largest first.
    std::vector<int> scales;  // Percent.
    int scale = 100, recommended = 100;
    LUID adapter{};
    UINT32 source = 0;
};

// Windows' own settings use these, without a name in the documentation.
struct ScaleAnswer {
    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
    INT32 low, now, high;  // Steps from the recommended one.
};
struct ScaleWish {
    DISPLAYCONFIG_DEVICE_INFO_HEADER header;
    INT32 steps;
};
inline constexpr int kScales[] = {100, 125, 150, 175, 200, 225, 250, 300, 350, 400, 450, 500};

inline std::vector<Display> Displays() {
    std::vector<Display> list;
    UINT32 pathCount = 0, modeCount = 0;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) == ERROR_SUCCESS) {
        paths.resize(pathCount), modes.resize(modeCount);
        if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr) != ERROR_SUCCESS) {
            pathCount = 0;
        }
        paths.resize(pathCount);
    }
    DISPLAY_DEVICEW device{};
    device.cb = sizeof(device);
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &device, 0); i++, device.cb = sizeof(device)) {
        if (!(device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)) {
            continue;
        }
        Display d;
        d.device = device.DeviceName;
        d.name = T(L"Monitor");
        d.primary = (device.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) != 0;
        DEVMODEW mode{};
        mode.dmSize = sizeof(mode);
        if (EnumDisplaySettingsExW(d.device.c_str(), ENUM_CURRENT_SETTINGS, &mode, 0)) {
            d.now = {mode.dmPelsWidth, mode.dmPelsHeight, mode.dmDisplayFrequency};
        }
        for (DWORD k = 0; EnumDisplaySettingsExW(d.device.c_str(), k, &mode, 0); k++) {
            const Mode m{mode.dmPelsWidth, mode.dmPelsHeight, mode.dmDisplayFrequency};
            if (mode.dmBitsPerPel == 32 && m.w >= 1024 && std::find(d.modes.begin(), d.modes.end(), m) == d.modes.end()) {
                d.modes.push_back(m);
            }
        }
        std::sort(d.modes.begin(), d.modes.end(), [](const Mode& a, const Mode& b) {
            return a.w * a.h != b.w * b.h ? a.w * a.h > b.w * b.h : a.w != b.w ? a.w > b.w : a.hz > b.hz;
        });
        for (auto& path : paths) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
            source.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(source), path.sourceInfo.adapterId, path.sourceInfo.id};
            if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS || d.device != source.viewGdiDeviceName) {
                continue;
            }
            d.adapter = path.sourceInfo.adapterId;
            d.source = path.sourceInfo.id;
            DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
            target.header = {DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME, sizeof(target), path.targetInfo.adapterId, path.targetInfo.id};
            if (DisplayConfigGetDeviceInfo(&target.header) == ERROR_SUCCESS && target.monitorFriendlyDeviceName[0]) {
                d.name = target.monitorFriendlyDeviceName;
            }
            ScaleAnswer scale{};
            scale.header = {(DISPLAYCONFIG_DEVICE_INFO_TYPE)-3, sizeof(scale), d.adapter, d.source};
            if (DisplayConfigGetDeviceInfo(&scale.header) == ERROR_SUCCESS) {
                const int best = std::abs(scale.low), last = std::min(best + scale.high, (int)ARRAYSIZE(kScales) - 1);
                for (int k = 0; k <= last; k++) {
                    d.scales.push_back(kScales[k]);
                }
                if (best <= last) {
                    d.recommended = kScales[best];
                    d.scale = kScales[std::clamp(best + scale.now, 0, last)];
                }
            }
        }
        list.push_back(std::move(d));
    }
    std::stable_sort(list.begin(), list.end(), [](const Display& a, const Display& b) { return a.primary > b.primary; });
    return list;
}
inline bool SetMode(const std::wstring& device, const Mode& m) {
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    mode.dmPelsWidth = m.w, mode.dmPelsHeight = m.h, mode.dmDisplayFrequency = m.hz;
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY;
    return ChangeDisplaySettingsExW(device.c_str(), &mode, nullptr, CDS_TEST, nullptr) == DISP_CHANGE_SUCCESSFUL &&
           ChangeDisplaySettingsExW(device.c_str(), &mode, nullptr, CDS_UPDATEREGISTRY, nullptr) == DISP_CHANGE_SUCCESSFUL;
}
inline void SetScale(const Display& d, int percent) {
    const auto at = std::find(std::begin(kScales), std::end(kScales), percent), best = std::find(std::begin(kScales), std::end(kScales), d.recommended);
    ScaleWish wish{};
    wish.header = {(DISPLAYCONFIG_DEVICE_INFO_TYPE)-4, sizeof(wish), d.adapter, d.source};
    wish.steps = (INT32)(at - best);
    DisplayConfigSetDeviceInfo(&wish.header);
}

// ---- Network ----

struct Network {
    std::wstring name, profile;  // The profile can be called something else.
    int signal = 0;  // Percent.
    bool secure = false, known = false, connected = false, newest = false;  // Newest: WPA3 only.
    bool phrase = false;  // One password for everyone, unlike in companies.
};
struct Adapter {
    std::wstring name, address, router, dns;
    bool wifi = false;
    unsigned long long speed = 0;
};
struct NetworkState {
    std::vector<Adapter> adapters;
    std::vector<Network> networks;
    bool hasWifi = false, denied = false;  // Denied: Windows wants the location to be allowed first.
};

class Wlan {
   public:
    Wlan() {
        auto open = Import<decltype(WlanOpenHandle)>(L"wlanapi.dll", "WlanOpenHandle");
        auto interfaces = Import<decltype(WlanEnumInterfaces)>(L"wlanapi.dll", "WlanEnumInterfaces");
        m_free = Import<decltype(WlanFreeMemory)>(L"wlanapi.dll", "WlanFreeMemory");
        m_close = Import<decltype(WlanCloseHandle)>(L"wlanapi.dll", "WlanCloseHandle");
        DWORD version = 0;
        WLAN_INTERFACE_INFO_LIST* list = nullptr;
        if (open && interfaces && m_free && m_close && open(2, nullptr, &version, &m_client) == ERROR_SUCCESS &&
            interfaces(m_client, nullptr, &list) == ERROR_SUCCESS && list) {
            if (list->dwNumberOfItems) {
                m_interface = list->InterfaceInfo[0].InterfaceGuid;
                there = true;
            }
            m_free(list);
        }
    }
    ~Wlan() {
        if (m_client) {
            m_close(m_client, nullptr);
        }
    }
    Wlan(const Wlan&) = delete;
    bool there = false;

    void Scan() {
        if (auto scan = Import<decltype(WlanScan)>(L"wlanapi.dll", "WlanScan"); there && scan) {
            scan(m_client, &m_interface, nullptr, nullptr, nullptr);
        }
    }
    DWORD List(std::vector<Network>& networks) {
        auto get = Import<decltype(WlanGetAvailableNetworkList)>(L"wlanapi.dll", "WlanGetAvailableNetworkList");
        WLAN_AVAILABLE_NETWORK_LIST* list = nullptr;
        const DWORD error = there && get ? get(m_client, &m_interface, 0, nullptr, &list) : ERROR_NOT_FOUND;
        if (error != ERROR_SUCCESS || !list) {
            return error;
        }
        for (DWORD i = 0; i < list->dwNumberOfItems; i++) {
            const WLAN_AVAILABLE_NETWORK& one = list->Network[i];
            Network n;
            n.name = Wide(std::string((const char*)one.dot11Ssid.ucSSID, one.dot11Ssid.uSSIDLength));
            n.signal = (int)one.wlanSignalQuality;
            n.secure = one.bSecurityEnabled;
            n.known = one.dwFlags & WLAN_AVAILABLE_NETWORK_HAS_PROFILE;
            n.connected = one.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED;
            n.newest = (int)one.dot11DefaultAuthAlgorithm == 9;  // WPA3-Personal
            n.phrase = one.dot11DefaultAuthAlgorithm == DOT11_AUTH_ALGO_WPA_PSK || one.dot11DefaultAuthAlgorithm == DOT11_AUTH_ALGO_RSNA_PSK || n.newest;
            n.profile = one.strProfileName;
            if (n.name.empty()) {
                continue;
            }
            // The same network is there once with and once without a profile.
            auto same = std::find_if(networks.begin(), networks.end(), [&](const Network& other) { return other.name == n.name; });
            if (same == networks.end()) {
                networks.push_back(n);
            } else {
                same->known |= n.known, same->connected |= n.connected;
                same->signal = std::max(same->signal, n.signal);
                same->profile = same->profile.empty() || n.connected ? n.profile : same->profile;
            }
        }
        m_free(list);
        std::stable_sort(networks.begin(), networks.end(), [](const Network& a, const Network& b) {
            return a.connected != b.connected ? a.connected : a.known != b.known ? a.known : a.signal > b.signal;
        });
        return ERROR_SUCCESS;
    }
    bool Connect(const Network& network, const std::wstring& password) {
        if (!network.known) {
            auto set = Import<decltype(WlanSetProfile)>(L"wlanapi.dll", "WlanSetProfile");
            const std::wstring text = Profile(network, password);
            DWORD reason = 0;
            if (!set || set(m_client, &m_interface, 0, text.c_str(), nullptr, TRUE, nullptr, &reason) != ERROR_SUCCESS) {
                Log(Format(L"WlanSetProfile: %u", reason));
                return false;
            }
        }
        auto connect = Import<decltype(WlanConnect)>(L"wlanapi.dll", "WlanConnect");
        WLAN_CONNECTION_PARAMETERS how{};
        how.wlanConnectionMode = wlan_connection_mode_profile;
        how.strProfile = network.known && !network.profile.empty() ? network.profile.c_str() : network.name.c_str();
        how.dot11BssType = dot11_BSS_type_any;
        return connect && connect(m_client, &m_interface, &how, nullptr) == ERROR_SUCCESS;
    }
    void Disconnect() {
        if (auto disconnect = Import<decltype(WlanDisconnect)>(L"wlanapi.dll", "WlanDisconnect")) {
            disconnect(m_client, &m_interface, nullptr);
        }
    }

    static std::wstring Escape(const std::wstring& text) {
        std::wstring out;
        for (wchar_t c : text) {
            out += c == L'&' ? L"&amp;" : c == L'<' ? L"&lt;" : c == L'>' ? L"&gt;" : c == L'"' ? L"&quot;" : std::wstring(1, c);
        }
        return out;
    }
    static std::wstring Profile(const Network& network, const std::wstring& password) {
        std::wstring name = Escape(network.name), hex;
        for (unsigned char c : Utf8(network.name)) {
            hex += Format(L"%02X", c);
        }
        const std::wstring safety =
            !network.secure ? L"<authEncryption><authentication>open</authentication><encryption>none</encryption><useOneX>false</useOneX></authEncryption>"
                            : std::wstring(L"<authEncryption><authentication>") + (network.newest ? L"WPA3SAE" : L"WPA2PSK") +
                                  L"</authentication><encryption>AES</encryption><useOneX>false</useOneX></authEncryption><sharedKey><keyType>passPhrase</keyType>"
                                  L"<protected>false</protected><keyMaterial>" + Escape(password) + L"</keyMaterial></sharedKey>";
        return L"<?xml version=\"1.0\"?><WLANProfile xmlns=\"http://www.microsoft.com/networking/WLAN/profile/v1\"><name>" + name +
               L"</name><SSIDConfig><SSID><hex>" + hex + L"</hex><name>" + name +
               L"</name></SSID></SSIDConfig><connectionType>ESS</connectionType><connectionMode>auto</connectionMode><MSM><security>" + safety +
               L"</security></MSM></WLANProfile>";
    }

   private:
    HANDLE m_client = nullptr;
    GUID m_interface{};
    decltype(WlanFreeMemory)* m_free = nullptr;
    decltype(WlanCloseHandle)* m_close = nullptr;
};

inline std::vector<Adapter> Adapters() {
    std::vector<Adapter> list;
    ULONG size = 32 << 10;
    std::vector<BYTE> data(size);
    const ULONG flags = GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST;
    ULONG error = GetAdaptersAddresses(AF_INET, flags, nullptr, (IP_ADAPTER_ADDRESSES*)data.data(), &size);
    if (error == ERROR_BUFFER_OVERFLOW) {
        data.resize(size);
        error = GetAdaptersAddresses(AF_INET, flags, nullptr, (IP_ADAPTER_ADDRESSES*)data.data(), &size);
    }
    if (error != NO_ERROR) {
        return list;
    }
    auto text = [](const SOCKET_ADDRESS& address) -> std::wstring {
        if (!address.lpSockaddr || address.lpSockaddr->sa_family != AF_INET) {
            return L"";
        }
        const auto* b = (const BYTE*)&((const sockaddr_in*)address.lpSockaddr)->sin_addr;
        return Format(L"%d.%d.%d.%d", b[0], b[1], b[2], b[3]);
    };
    for (auto* a = (IP_ADAPTER_ADDRESSES*)data.data(); a; a = a->Next) {
        // Only what leads somewhere, not the many that programs make up.
        if (a->OperStatus != IfOperStatusUp || !a->FirstGatewayAddress || !a->FirstUnicastAddress || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) {
            continue;
        }
        Adapter one;
        one.name = a->Description;
        one.wifi = a->IfType == IF_TYPE_IEEE80211;
        one.address = text(a->FirstUnicastAddress->Address);
        one.router = text(a->FirstGatewayAddress->Address);
        for (auto* dns = a->FirstDnsServerAddress; dns; dns = dns->Next) {
            const std::wstring server = text(dns->Address);
            one.dns += server.empty() ? L"" : (one.dns.empty() ? L"" : L", ") + server;
        }
        one.speed = a->TransmitLinkSpeed;
        list.push_back(one);
    }
    return list;
}

// ---- Bluetooth ----

struct NearDevice {
    std::wstring name;
    bool connected = false;
};
inline std::vector<NearDevice> PairedDevices() {
    std::vector<NearDevice> list;
    auto first = Import<decltype(BluetoothFindFirstDevice)>(L"bthprops.cpl", "BluetoothFindFirstDevice");
    auto next = Import<decltype(BluetoothFindNextDevice)>(L"bthprops.cpl", "BluetoothFindNextDevice");
    auto close = Import<decltype(BluetoothFindDeviceClose)>(L"bthprops.cpl", "BluetoothFindDeviceClose");
    BLUETOOTH_DEVICE_SEARCH_PARAMS search{};
    search.dwSize = sizeof(search);
    search.fReturnAuthenticated = search.fReturnRemembered = search.fReturnConnected = TRUE;
    BLUETOOTH_DEVICE_INFO device{};
    device.dwSize = sizeof(device);
    if (HBLUETOOTH_DEVICE_FIND find = first && next && close ? first(&search, &device) : nullptr) {
        do {
            if (device.szName[0]) {
                list.push_back({device.szName, device.fConnected != FALSE});
            }
        } while (next(find, &device));
        close(find);
    }
    std::stable_sort(list.begin(), list.end(), [](const NearDevice& a, const NearDevice& b) { return a.connected > b.connected; });
    return list;
}

// ---- Power ----

// Not from the headers, which only declare them.
inline constexpr GUID kVideo{0x7516b95f, 0xf776, 0x4464, {0x8c, 0x53, 0x06, 0x16, 0x7f, 0x40, 0xcc, 0x99}};
inline constexpr GUID kVideoOff{0x3c0bc021, 0xc8a8, 0x4e07, {0xa9, 0x73, 0x6b, 0x14, 0xcb, 0xcb, 0x2b, 0x7e}};
inline constexpr GUID kSleep{0x238c9fa8, 0x0aad, 0x41ed, {0x83, 0xf4, 0x97, 0xbe, 0x24, 0x2c, 0x8f, 0x20}};
inline constexpr GUID kStandby{0x29f6c1db, 0x86da, 0x48c5, {0x9f, 0xdb, 0xf2, 0xb6, 0x7b, 0x1f, 0x44, 0xda}};

// Seconds, 0 = never. -1 if it can't be told.
inline int PowerSeconds(const GUID& group, const GUID& what, bool battery) {
    auto active = Import<decltype(PowerGetActiveScheme)>(L"powrprof.dll", "PowerGetActiveScheme");
    auto read = Import<decltype(PowerReadACValueIndex)>(L"powrprof.dll", battery ? "PowerReadDCValueIndex" : "PowerReadACValueIndex");
    GUID* scheme = nullptr;
    DWORD value = 0;
    if (!active || !read || active(nullptr, &scheme) != ERROR_SUCCESS) {
        return -1;
    }
    const DWORD error = read(nullptr, scheme, &group, &what, &value);
    LocalFree(scheme);
    return error == ERROR_SUCCESS ? (int)value : -1;
}
inline void SetPowerSeconds(const GUID& group, const GUID& what, bool battery, int seconds) {
    auto active = Import<decltype(PowerGetActiveScheme)>(L"powrprof.dll", "PowerGetActiveScheme");
    auto write = Import<decltype(PowerWriteACValueIndex)>(L"powrprof.dll", battery ? "PowerWriteDCValueIndex" : "PowerWriteACValueIndex");
    auto apply = Import<decltype(PowerSetActiveScheme)>(L"powrprof.dll", "PowerSetActiveScheme");
    GUID* scheme = nullptr;
    if (active && write && apply && active(nullptr, &scheme) == ERROR_SUCCESS) {
        write(nullptr, scheme, &group, &what, (DWORD)seconds);
        apply(nullptr, scheme);
        LocalFree(scheme);
    }
}

// ---- Apps ----

struct Installed {
    std::wstring name, publisher, version, remove;
    unsigned long long size = 0;
};
inline std::vector<Installed> InstalledApps() {
    std::map<std::wstring, Installed> found;
    const struct {
        HKEY root;
        REGSAM view;
    } places[] = {{HKEY_LOCAL_MACHINE, KEY_WOW64_64KEY}, {HKEY_LOCAL_MACHINE, KEY_WOW64_32KEY}, {HKEY_CURRENT_USER, 0}};
    for (auto& place : places) {
        HKEY list = nullptr;
        if (RegOpenKeyExW(place.root, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall", 0, KEY_READ | place.view, &list) != ERROR_SUCCESS) {
            continue;
        }
        WCHAR name[260];
        for (DWORD i = 0, size = 260; RegEnumKeyExW(list, i, name, &size, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS; i++, size = 260) {
            HKEY one = nullptr;
            if (RegOpenKeyExW(list, name, 0, KEY_READ | place.view, &one) != ERROR_SUCCESS) {
                continue;
            }
            Installed app;
            app.name = Text(one, nullptr, L"DisplayName");
            app.remove = Text(one, nullptr, L"UninstallString");
            app.publisher = Text(one, nullptr, L"Publisher");
            app.version = Text(one, nullptr, L"DisplayVersion");
            app.size = (unsigned long long)Number(one, nullptr, L"EstimatedSize", 0) << 10;
            // Parts of other apps, and updates, aren't shown by Windows either.
            if (!app.name.empty() && !app.remove.empty() && !Number(one, nullptr, L"SystemComponent", 0) && Text(one, nullptr, L"ParentKeyName").empty()) {
                found.try_emplace(app.name, app);
            }
            RegCloseKey(one);
        }
        RegCloseKey(list);
    }
    std::vector<Installed> all;
    for (auto& [name, app] : found) {
        all.push_back(app);
    }
    std::sort(all.begin(), all.end(), [](const Installed& a, const Installed& b) { return StrCmpLogicalW(a.name.c_str(), b.name.c_str()) < 0; });
    return all;
}
// Splits "C:\a b\c.exe" /x into the program and the rest.
inline std::pair<std::wstring, std::wstring> SplitCommand(std::wstring line) {
    line.erase(0, line.find_first_not_of(L' '));
    if (line.starts_with(L'"')) {
        const size_t end = std::min(line.find(L'"', 1), line.size());
        const size_t rest = std::min(end + 1, line.size());
        return {line.substr(1, end - 1), line.substr(std::min(line.find_first_not_of(L' ', rest), line.size()))};
    }
    std::wstring lower = line;
    CharLowerBuffW(lower.data(), (DWORD)lower.size());
    size_t end = lower.find(L".exe");
    end = end == std::wstring::npos ? std::min(line.find(L' '), line.size()) : end + 4;
    const size_t rest = line.find_first_not_of(L' ', end);
    return {line.substr(0, end), rest == std::wstring::npos ? L"" : line.substr(rest)};
}
// Starts the app's own uninstaller, which asks and may need an administrator.
inline bool Uninstall(const Installed& app) {
    auto [program, arguments] = SplitCommand(app.remove);
    std::wstring lower = program;
    CharLowerBuffW(lower.data(), (DWORD)lower.size());
    if (lower.ends_with(L"msiexec.exe") || lower == L"msiexec") {
        const size_t at = arguments.find(L"/I");
        if (at != std::wstring::npos) {
            arguments[at + 1] = L'X';
        }
    }
    return (INT_PTR)ShellExecuteW(nullptr, nullptr, program.c_str(), arguments.c_str(), nullptr, SW_SHOWNORMAL) > 32;
}

struct Starter {
    std::wstring name;
    bool on = true, folder = false;
};
inline constexpr PCWSTR kApproved[] = {L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run",
                                       L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\StartupFolder"};
// What starts together with Windows for this user.
inline std::vector<Starter> Starters() {
    std::vector<Starter> list;
    auto isOn = [](const std::wstring& name, bool folder) {
        BYTE state[12]{};
        DWORD size = sizeof(state);
        return RegGetValueW(HKEY_CURRENT_USER, kApproved[folder], name.c_str(), RRF_RT_REG_BINARY, nullptr, state, &size) != ERROR_SUCCESS || !(state[0] & 1);
    };
    HKEY run = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ, &run) == ERROR_SUCCESS) {
        WCHAR name[300];
        for (DWORD i = 0, size = 300; RegEnumValueW(run, i, name, &size, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS; i++, size = 300) {
            if (name[0]) {
                list.push_back({name, isOn(name, false), false});
            }
        }
        RegCloseKey(run);
    }
    PWSTR folder = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Startup, KF_FLAG_DONT_VERIFY, nullptr, &folder)) && folder) {
        WIN32_FIND_DATAW found;
        HANDLE find = FindFirstFileW((std::wstring(folder) + L"\\*").c_str(), &found);
        if (find != INVALID_HANDLE_VALUE) {
            do {
                if (!(found.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN))) {
                    list.push_back({found.cFileName, isOn(found.cFileName, true), true});
                }
            } while (FindNextFileW(find, &found));
            FindClose(find);
        }
    }
    CoTaskMemFree(folder);
    std::sort(list.begin(), list.end(), [](const Starter& a, const Starter& b) { return StrCmpLogicalW(a.name.c_str(), b.name.c_str()) < 0; });
    return list;
}
// Like Task Manager does it: the app stays in the list.
inline void SetStarter(const Starter& starter, bool on) {
    BYTE state[12]{(BYTE)(on ? 2 : 3)};
    if (!on) {
        GetSystemTimeAsFileTime((FILETIME*)(state + 4));
    }
    RegSetKeyValueW(HKEY_CURRENT_USER, kApproved[starter.folder], starter.name.c_str(), REG_BINARY, state, sizeof(state));
}

// ---- About this PC ----

struct About {
    std::wstring computer, user, windows, build, processor, graphics;
    unsigned long long memory = 0;
};
inline About AboutThis() {
    About a;
    WCHAR text[256] = L"";
    DWORD size = ARRAYSIZE(text);
    if (GetComputerNameExW(ComputerNamePhysicalDnsHostname, text, &size)) {
        a.computer = text;
    }
    constexpr PCWSTR kWindows = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    a.windows = Text(HKEY_LOCAL_MACHINE, kWindows, L"ProductName");
    const std::wstring number = Text(HKEY_LOCAL_MACHINE, kWindows, L"CurrentBuild"), version = Text(HKEY_LOCAL_MACHINE, kWindows, L"DisplayVersion");
    // Windows 11 still calls itself 10 in there.
    if (_wtoi(number.c_str()) >= 22000) {
        if (const size_t at = a.windows.find(L"Windows 10"); at != std::wstring::npos) {
            a.windows.replace(at, 10, L"Windows 11");
        }
    }
    a.windows += version.empty() ? L"" : L" " + version;
    a.build = number + Format(L".%u", Number(HKEY_LOCAL_MACHINE, kWindows, L"UBR", 0));
    a.processor = Text(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString");
    a.processor.erase(a.processor.find_last_not_of(L' ') + 1);
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory)) {
        a.memory = memory.ullTotalPhys;
    }
    ComPtr<IDXGIFactory1> factory;
    ComPtr<IDXGIAdapter1> adapter;
    DXGI_ADAPTER_DESC1 desc;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) && factory->EnumAdapters1(0, &adapter) == S_OK && SUCCEEDED(adapter->GetDesc1(&desc))) {
        a.graphics = desc.Description;
    }
    using NameEx = BOOLEAN WINAPI(int, PWSTR, PULONG);
    ULONG length = ARRAYSIZE(text);
    if (auto name = Import<NameEx>(L"secur32.dll", "GetUserNameExW"); name && name(3 /*NameDisplay*/, text, &length) && text[0]) {
        a.user = text;
    } else if (size = ARRAYSIZE(text); GetUserNameW(text, &size)) {
        a.user = text;
    }
    if (g_film) {
        a.computer = L"Alex-PC", a.user = L"Alex";
    }
    return a;
}

}  // namespace sys
