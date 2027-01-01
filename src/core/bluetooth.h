// Bluetooth: what's paired, how full the batteries are, connecting, pairing and
// forgetting, and what AirPods nearby say. Knows nothing of our windows, so the
// settings can use it too. What's marked as slow belongs on a thread of its own, with
// COM. `Watcher` does all of it for the shell.
#pragma once
#include "../shell/controls.h"
#include "airpods.h"
#include "base.h"

#include <initguid.h>

#include <bluetoothapis.h>
#include <devicetopology.h>
#include <functiondiscoverykeys_devpkey.h>
#include <ks.h>
#include <mmdeviceapi.h>
#include <setupapi.h>

#include <condition_variable>
#include <functional>
#include <map>
#include <set>
#include <thread>

namespace bluetooth {

enum class Kind { kOther, kHeadphones, kSpeaker, kPhone, kComputer, kMouse, kKeyboard, kGamepad, kWatch };

struct Device {
    uint64_t address = 0;
    std::wstring name;
    Kind kind = Kind::kOther;
    bool connected = false, paired = false;
    bool lowEnergy = false;    // Only that. It connects by itself, and nobody can ask it to.
    int battery = -1;          // Percent, when Windows knows it.
    uint16_t vendor = 0, product = 0;
    GUID container{};          // The same one for all parts of it, like its loudspeaker.
    bool IsAudio() const { return kind == Kind::kHeadphones || kind == Kind::kSpeaker; }
    bool IsApple() const { return vendor == airpods::kApple && product >> 8 == 0x20; }
    // Also if Windows doesn't tell the number, as they're nearly always called like that.
    bool IsPods() const { return IsApple() || (IsAudio() && (name.find(L"AirPods") != std::wstring::npos || name.find(L"Beats") != std::wstring::npos)); }
    bool operator==(const Device& o) const {
        return address == o.address && name == o.name && kind == o.kind && connected == o.connected && paired == o.paired && battery == o.battery && product == o.product;
    }
};

// ---- What Windows writes about it ----

// "BTHENUM\DEV_A1B2C3D4E5F6\7&..." or "...&0&A1B2C3D4E5F6_C00000000". 0 if there's none.
inline uint64_t AddressIn(const std::wstring& id) {
    auto hex = [](wchar_t c) { return c >= L'0' && c <= L'9' ? c - L'0' : c >= L'A' && c <= L'F' ? c - L'A' + 10 : c >= L'a' && c <= L'f' ? c - L'a' + 10 : -1; };
    for (size_t i = 0; i + 12 <= id.size(); i++) {
        uint64_t value = 0;
        size_t n = 0;
        while (i + n < id.size() && hex(id[i + n]) >= 0) {
            value = value << 4 | (uint64_t)hex(id[i + n]);
            n++;
        }
        const wchar_t before = i ? id[i - 1] : 0, after = i + n < id.size() ? id[i + n] : 0;
        // A part of a GUID is as long, but stands between "-" and "}".
        if (n == 12 && (before == L'_' || before == L'&') && (after == L'\\' || after == L'_' || after == 0 || after == L'#') && value) {
            return value;
        }
        i += n;
    }
    return 0;
}
// "_VID&0001004C_PID&200E" to the maker and the kind. The first four say who gave out the number.
inline bool NumbersIn(const std::wstring& id, uint16_t& vendor, uint16_t& product) {
    const PCWSTR v = StrStrIW(id.c_str(), L"VID&"), p = StrStrIW(id.c_str(), L"PID&");
    if (!v || !p) {
        return false;
    }
    unsigned long from = wcstoul(v + 4, nullptr, 16);
    vendor = (uint16_t)from, product = (uint16_t)wcstoul(p + 4, nullptr, 16);
    return from >> 16 <= 2;
}
inline Kind KindOf(ULONG classOfDevice, const std::wstring& name) {
    auto has = [&](std::initializer_list<PCWSTR> parts) {
        return std::any_of(parts.begin(), parts.end(), [&](PCWSTR part) { return StrStrIW(name.c_str(), part) != nullptr; });
    };
    const ULONG major = classOfDevice >> 8 & 31, minor = classOfDevice >> 2 & 63;
    if (major == 1) return Kind::kComputer;
    if (major == 2) return Kind::kPhone;
    if (major == 4) return minor == 5 || minor == 7 || minor == 8 || minor == 10 || (minor >= 11 && minor <= 16) ? Kind::kSpeaker : Kind::kHeadphones;
    if (major == 5) return (minor & 15) == 1 || (minor & 15) == 2 ? Kind::kGamepad : minor & 16 ? Kind::kKeyboard : minor & 32 ? Kind::kMouse : Kind::kOther;
    if (major == 7) return Kind::kWatch;
    // Those with low energy don't say it in a number.
    if (has({L"AirPods", L"Beats", L"Buds", L"Headphone", L"Headset", L"WH-1000", L"WF-1000"})) return Kind::kHeadphones;
    if (has({L"Speaker", L"Soundbar", L"SoundLink"})) return Kind::kSpeaker;
    if (has({L"iPhone", L"Galaxy S", L"Pixel "})) return Kind::kPhone;
    if (has({L"Keyboard", L"Klawiatura", L"Keys", L"Keychron"})) return Kind::kKeyboard;
    if (has({L"Mouse", L"Mysz", L"MX Master", L"MX Anywhere", L"Trackpad"})) return Kind::kMouse;
    if (has({L"Controller", L"Gamepad", L"Xbox"})) return Kind::kGamepad;
    if (has({L"Watch", L"Band"})) return Kind::kWatch;
    return Kind::kOther;
}

template <class F>
inline F* Find(PCWSTR library, PCSTR name) {
    const HMODULE module = LoadLibraryExW(library, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return module ? (F*)(void*)GetProcAddress(module, name) : nullptr;
}
#define FURTHERIS_BT(name) static const auto name = bluetooth::Find<decltype(::name)>(L"bthprops.cpl", #name)

inline constexpr DEVPROPKEY kKeyName{{0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14};
inline constexpr DEVPROPKEY kKeyContainer{{0x8c7ed206, 0x3f8a, 0x4827, {0xb3, 0xab, 0xae, 0x9e, 0x1f, 0xae, 0xfc, 0x6c}}, 2};
inline constexpr DEVPROPKEY kKeyConnected{{0x83da6326, 0x97a6, 0x4088, {0x94, 0x53, 0xa1, 0x92, 0x3f, 0x57, 0x3b, 0x29}}, 15};
inline constexpr DEVPROPKEY kKeyBattery{{0x104ea319, 0x6ee2, 0x4701, {0xbd, 0x47, 0x8d, 0xdb, 0xf4, 0x25, 0xbb, 0xe5}}, 2};

// Adds what the list of devices of Windows knows: those with low energy, numbers and batteries.
inline void AddDetails(std::vector<Device>& list) {
    static const auto open = Find<decltype(SetupDiGetClassDevsW)>(L"setupapi.dll", "SetupDiGetClassDevsW");
    static const auto next = Find<decltype(SetupDiEnumDeviceInfo)>(L"setupapi.dll", "SetupDiEnumDeviceInfo");
    static const auto idOf = Find<decltype(SetupDiGetDeviceInstanceIdW)>(L"setupapi.dll", "SetupDiGetDeviceInstanceIdW");
    static const auto property = Find<decltype(SetupDiGetDevicePropertyW)>(L"setupapi.dll", "SetupDiGetDevicePropertyW");
    static const auto close = Find<decltype(SetupDiDestroyDeviceInfoList)>(L"setupapi.dll", "SetupDiDestroyDeviceInfoList");
    if (!open || !next || !idOf || !property || !close) {
        return;
    }
    for (PCWSTR bus : {L"BTHENUM", L"BTHLE"}) {
        const bool low = bus[3] == L'L';
        const HDEVINFO all = open(nullptr, bus, nullptr, DIGCF_ALLCLASSES);
        if (all == INVALID_HANDLE_VALUE) {
            continue;
        }
        SP_DEVINFO_DATA one{};
        one.cbSize = sizeof(one);
        for (DWORD i = 0; next(all, i, &one); i++) {
            WCHAR id[400] = L"";
            if (!idOf(all, &one, id, ARRAYSIZE(id), nullptr)) {
                continue;
            }
            const uint64_t address = AddressIn(id);
            auto at = std::find_if(list.begin(), list.end(), [&](const Device& d) { return d.address == address; });
            auto read = [&](const DEVPROPKEY& key, DEVPROPTYPE wanted, void* to, DWORD size) {
                DEVPROPTYPE type = 0;
                DWORD needed = 0;
                return property(all, &one, &key, &type, (PBYTE)to, size, &needed, 0) && type == wanted;
            };
            if (!address || (at == list.end() && (!low || !StrStrIW(id, L"\\DEV_")))) {
                continue;
            }
            if (at == list.end()) {
                Device d;
                WCHAR name[250] = L"";
                if (!read(kKeyName, DEVPROP_TYPE_STRING, name, sizeof(name) - 2) || !*name) {
                    continue;
                }
                DEVPROP_BOOLEAN connected = 0;
                read(kKeyConnected, DEVPROP_TYPE_BOOLEAN, &connected, sizeof(connected));
                d.address = address, d.name = name, d.kind = KindOf(0, name), d.lowEnergy = d.paired = true, d.connected = connected != 0;
                list.push_back(d);
                at = list.end() - 1;
            }
            BYTE percent = 0;
            if (read(kKeyBattery, DEVPROP_TYPE_BYTE, &percent, sizeof(percent)) && percent <= 100 && at->connected) {
                at->battery = percent;
            }
            if (at->container == GUID{}) {
                read(kKeyContainer, DEVPROP_TYPE_GUID, &at->container, sizeof(GUID));
            }
            uint16_t vendor = 0, product = 0;
            if (!at->product && NumbersIn(id, vendor, product)) {
                at->vendor = vendor, at->product = product;
            }
        }
        close(all);
    }
}

inline Device FromInfo(const BLUETOOTH_DEVICE_INFO& info) {
    Device d;
    d.address = info.Address.ullLong;
    d.name = info.szName;
    d.kind = KindOf(info.ulClassofDevice, d.name);
    d.connected = info.fConnected != FALSE;
    d.paired = info.fAuthenticated || info.fRemembered;
    return d;
}

// `seconds` more than 0 asks around for that long, and gives those that aren't paired too.
inline std::vector<Device> Ask(int seconds) {
    std::vector<Device> list;
    FURTHERIS_BT(BluetoothFindFirstDevice);
    FURTHERIS_BT(BluetoothFindNextDevice);
    FURTHERIS_BT(BluetoothFindDeviceClose);
    if (!BluetoothFindFirstDevice || !BluetoothFindNextDevice || !BluetoothFindDeviceClose) {
        return list;
    }
    BLUETOOTH_DEVICE_SEARCH_PARAMS search{};
    search.dwSize = sizeof(search);
    search.fReturnAuthenticated = search.fReturnRemembered = search.fReturnConnected = TRUE;
    search.fReturnUnknown = search.fIssueInquiry = seconds > 0;
    search.cTimeoutMultiplier = (UCHAR)std::clamp((int)std::lround(seconds / 1.28), 1, 48);
    BLUETOOTH_DEVICE_INFO info{};
    info.dwSize = sizeof(info);
    if (const HBLUETOOTH_DEVICE_FIND find = BluetoothFindFirstDevice(&search, &info)) {
        do {
            list.push_back(FromInfo(info));
            info = {};
            info.dwSize = sizeof(info);
        } while (BluetoothFindNextDevice(find, &info));
        BluetoothFindDeviceClose(find);
    }
    return list;
}
inline void Sort(std::vector<Device>& list) {
    std::stable_sort(list.begin(), list.end(), [](const Device& a, const Device& b) {
        return a.connected != b.connected ? a.connected : CompareStringOrdinal(a.name.c_str(), -1, b.name.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    });
}

// What's paired with this computer: connected ones first, then by name. A few ms.
inline std::vector<Device> Paired() {
    std::vector<Device> list = Ask(0);
    std::erase_if(list, [](const Device& d) { return !d.paired; });
    AddDetails(list);
    std::erase_if(list, [](const Device& d) { return d.name.empty(); });
    Sort(list);
    return list;
}

inline bool IsConnected(uint64_t address) {
    FURTHERIS_BT(BluetoothGetDeviceInfo);
    BLUETOOTH_DEVICE_INFO info{};
    info.dwSize = sizeof(info);
    info.Address.ullLong = address;
    return BluetoothGetDeviceInfo && BluetoothGetDeviceInfo(nullptr, &info) == ERROR_SUCCESS && info.fConnected;
}

// ---- The radio ----

// 0 = off, 1 = on, -1 = there's none. The first call is slow.
class Radio {
   public:
    int State() {
        int value = 0;
        if (!m_radio) {
            Look();
        }
        if (m_radio && FAILED(Modern::Call(m_radio.Get(), 9, &value))) {
            m_radio = nullptr;  // It was pulled out.
        }
        return !m_radio || !value ? -1 : value == 1;
    }
    void Forget() { m_radio = nullptr; }
    bool Set(bool on) { return State() >= 0 && Modern::Finish(m_radio.Get(), 6, on ? 1 : 2) != nullptr; }

   private:
    void Look() {
        static const GUID statics{0x5fb6a12e, 0x67cb, 0x46ae, {0xaa, 0xe9, 0x65, 0x91, 0x9f, 0x86, 0xef, 0xf4}};
        Modern& modern = Modern::Get();
        ComPtr<IUnknown> factory;
        if (!modern || FAILED(modern.Factory(L"Windows.Devices.Radios.Radio", statics, &factory))) {
            return;
        }
        const ComPtr<IUnknown> all = Modern::Wait(factory.Get(), 6);  // GetRadiosAsync
        UINT32 n = 0;
        Modern::Call(all.Get(), 7, &n);
        for (UINT32 i = 0; i < n && !m_radio; i++) {
            ComPtr<IUnknown> one;
            int kind = 0;
            if (SUCCEEDED(Modern::Call(all.Get(), 6, i, one.GetAddressOf())) && SUCCEEDED(Modern::Call(one.Get(), 11, &kind)) && kind == 3) {
                m_radio = one;
            }
        }
    }
    ComPtr<IUnknown> m_radio;
};

// ---- Connecting ----

// Asks its loudspeaker and its microphone, as only the driver of the sound can do that.
// That's also how the list of Windows does it. Returns how many were asked.
inline int AskSound(const Device& device, bool connect) {
    static const GUID kSet{0x7fa06c40, 0xb8f6, 0x4c7e, {0x85, 0x56, 0xe8, 0xc3, 0x3a, 0x12, 0xe5, 0x4d}};  // KSPROPSETID_BtAudio
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDeviceCollection> all;
    UINT count = 0;
    int asked = 0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) ||
        FAILED(devices->EnumAudioEndpoints(eAll, DEVICE_STATE_ACTIVE | DEVICE_STATE_UNPLUGGED, &all)) || FAILED(all->GetCount(&count))) {
        return 0;
    }
    std::set<std::wstring> done;
    for (UINT i = 0; i < count; i++) {
        ComPtr<IMMDevice> endpoint, filter;
        ComPtr<IDeviceTopology> topology;
        ComPtr<IConnector> connector;
        ComPtr<IKsControl> control;
        ComPtr<IPropertyStore> store;
        PWSTR text = nullptr;
        if (FAILED(all->Item(i, &endpoint)) || FAILED(endpoint->Activate(__uuidof(IDeviceTopology), CLSCTX_ALL, nullptr, (void**)topology.GetAddressOf())) ||
            FAILED(topology->GetConnector(0, &connector)) || FAILED(connector->GetDeviceIdConnectedTo(&text)) || !text) {
            continue;
        }
        const std::wstring id = text;
        CoTaskMemFree(text);
        if (!StrStrIW(id.c_str(), L"bth")) {
            continue;
        }
        bool its = AddressIn(id) == device.address;
        if (!its && !AddressIn(id) && SUCCEEDED(endpoint->OpenPropertyStore(STGM_READ, &store))) {
            // The one for calls doesn't have the address in its name.
            PROPERTYKEY key;
            memcpy(&key, &kKeyContainer, sizeof(key));
            PROPVARIANT value;
            PropVariantInit(&value);
            its = device.container != GUID{} && SUCCEEDED(store->GetValue(key, &value)) && value.vt == VT_CLSID && *value.puuid == device.container;
            PropVariantClear(&value);
        }
        if (!its || !done.insert(id).second || FAILED(devices->GetDevice(id.c_str(), &filter)) ||
            FAILED(filter->Activate(__uuidof(IKsControl), CLSCTX_ALL, nullptr, (void**)control.GetAddressOf()))) {
            continue;
        }
        KSPROPERTY what{};
        what.Set = kSet;
        what.Id = connect ? 0 : 1;  // KSPROPERTY_ONESHOT_RECONNECT, _DISCONNECT
        what.Flags = KSPROPERTY_TYPE_GET;
        ULONG got = 0;
        const HRESULT hr = control->KsProperty(&what, sizeof(what), nullptr, 0, &got);
        Log(Format(L"Bluetooth sound, %s: 0x%08X", connect ? L"connect" : L"disconnect", hr));
        asked += SUCCEEDED(hr);
    }
    return asked;
}

// Slow: waits until it's there, up to ten seconds. Only for what plays or records
// sound; mice and phones connect when they want to.
inline bool Connect(const Device& device) {
    if (IsConnected(device.address)) {
        return true;
    }
    for (int i = 0; i < 2; i++) {
        if (!AskSound(device, true)) {
            return false;
        }
        for (int wait = 0; wait < 25; wait++) {
            Sleep(200);
            if (IsConnected(device.address)) {
                return true;
            }
        }
    }
    return false;
}

inline bool Disconnect(const Device& device) {
    if (device.lowEnergy) {
        return false;
    }
    if (device.IsAudio()) {
        AskSound(device, false);
    }
    FURTHERIS_BT(BluetoothFindFirstRadio);
    FURTHERIS_BT(BluetoothFindRadioClose);
    BLUETOOTH_FIND_RADIO_PARAMS search{sizeof(search)};
    HANDLE radio = nullptr;
    for (int i = 0; i < 25; i++) {
        if (!IsConnected(device.address)) {
            return true;
        }
        if (i == 3 && BluetoothFindFirstRadio && BluetoothFindRadioClose) {
            // The rest of it too, like the remote control or the calls.
            if (const HBLUETOOTH_RADIO_FIND find = BluetoothFindFirstRadio(&search, &radio)) {
                DWORD got = 0;
                uint64_t address = device.address;
                DeviceIoControl(radio, 0x41000C, &address, sizeof(address), nullptr, 0, &got, nullptr);  // IOCTL_BTH_DISCONNECT_DEVICE
                CloseHandle(radio);
                BluetoothFindRadioClose(find);
            }
        }
        Sleep(200);
    }
    return false;
}

// ---- The newer part of Windows, that tells by calling back ----

// `Told` gets the object that it's about. Any thread may call it.
class Listener : public IUnknown {
   public:
    using Told = std::function<void(IUnknown*)>;
    static ComPtr<Listener> Make(const GUID& id, Told told) {
        ComPtr<Listener> self;
        self.Attach(new Listener(id, std::move(told)));
        return self;
    }
    // Nothing comes after this, even if a call is on its way.
    void Mute() {
        std::lock_guard lock(m_mutex);
        m_told = nullptr;
    }
    HRESULT WINAPI QueryInterface(REFIID id, void** out) override {
        static const GUID agile{0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};
        if (id != __uuidof(IUnknown) && id != m_id && id != agile) {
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
    virtual HRESULT WINAPI Invoke(IUnknown*, IUnknown* what) {
        std::lock_guard lock(m_mutex);
        if (m_told && what) {
            m_told(what);
        }
        return S_OK;
    }

   private:
    Listener(const GUID& id, Told told) : m_id(id), m_told(std::move(told)) {}
    virtual ~Listener() = default;
    const GUID m_id;
    std::recursive_mutex m_mutex;
    Told m_told;
    std::atomic<ULONG> m_count = 1;
};

// Hears what devices with low energy say all the time. From a thread with COM.
class Scanner {
   public:
    // From another thread: its number, the strength in dBm, and what follows the number of the maker.
    using Heard = std::function<void(int strength, const uint8_t* data, size_t size)>;

    ~Scanner() { Stop(); }
    bool Start(Heard heard) {
        static const GUID kWatcher{0xa6ac336f, 0xf3d3, 0x4297, {0x8d, 0x6c, 0xc8, 0x1e, 0xa6, 0x62, 0x3f, 0x40}};
        static const GUID kReceived{0x90eb4eca, 0xd465, 0x5ea0, {0xa6, 0x1c, 0x03, 0x3c, 0x8c, 0x5e, 0xce, 0xf2}};
        Stop();
        Modern& modern = Modern::Get();
        ComPtr<IUnknown> any;
        if (!modern || FAILED(modern.Activate(L"Windows.Devices.Bluetooth.Advertisement.BluetoothLEAdvertisementWatcher", &any)) || !any ||
            FAILED(any->QueryInterface(kWatcher, (void**)m_watcher.ReleaseAndGetAddressOf()))) {
            m_watcher = nullptr;
            return false;
        }
        m_listener = Listener::Make(kReceived, [heard = std::move(heard)](IUnknown* what) { Take(what, heard); });
        if (FAILED(Modern::Call(m_watcher.Get(), 19, (IUnknown*)m_listener.Get(), &m_token)) || FAILED(Modern::Call(m_watcher.Get(), 17))) {
            Stop();
            return false;
        }
        return true;
    }
    void Stop() {
        if (m_listener) {
            m_listener->Mute();
        }
        if (m_watcher) {
            Modern::Call(m_watcher.Get(), 20, m_token);
            Modern::Call(m_watcher.Get(), 18);
        }
        m_watcher = nullptr;
        m_listener = nullptr;
        m_token = 0;
    }
    bool Runs() const {
        int status = 0;
        return m_watcher && SUCCEEDED(Modern::Call(m_watcher.Get(), 10, &status)) && status <= 1;
    }

   private:
    static void Take(IUnknown* what, const Heard& heard) {
        static const GUID kBytes{0x905a0fef, 0xbc53, 0x11df, {0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda}};
        ComPtr<IUnknown> said, all;
        INT16 strength = 0;
        UINT32 count = 0;
        if (FAILED(Modern::Call(what, 6, &strength)) || FAILED(Modern::Call(what, 10, said.GetAddressOf())) ||
            FAILED(Modern::Call(said.Get(), 13, (UINT16)airpods::kApple, all.GetAddressOf())) || FAILED(Modern::Call(all.Get(), 7, &count))) {
            return;
        }
        for (UINT32 i = 0; i < count && i < 8; i++) {
            ComPtr<IUnknown> one, data, bytes;
            UINT32 size = 0;
            uint8_t* at = nullptr;
            if (SUCCEEDED(Modern::Call(all.Get(), 6, i, one.GetAddressOf())) && SUCCEEDED(Modern::Call(one.Get(), 8, data.GetAddressOf())) &&
                SUCCEEDED(Modern::Call(data.Get(), 7, &size)) && size && SUCCEEDED(data->QueryInterface(kBytes, (void**)bytes.GetAddressOf())) &&
                SUCCEEDED(Modern::Call(bytes.Get(), 3, &at)) && at) {
                heard(strength, at, size);
            }
        }
    }
    ComPtr<IUnknown> m_watcher;
    ComPtr<Listener> m_listener;
    INT64 m_token = 0;
};

// The part of a device that pairs and forgets.
inline ComPtr<IUnknown> PairingOf(uint64_t address, bool lowEnergy) {
    static const GUID statics{0x0991df51, 0x57db, 0x4725, {0xbb, 0xd7, 0x84, 0xf6, 0x43, 0x27, 0xec, 0x2c}}, second{0x0133f954, 0xb156, 0x4dd0, {0xb1, 0xf5, 0xc1, 0x1b, 0xc3, 0x1a, 0x51, 0x63}};
    static const GUID lowStatics{0xc8cf1a19, 0xf0b6, 0x4bf0, {0x86, 0x89, 0x41, 0x30, 0x3d, 0xe2, 0xd9, 0xf4}}, lowSecond{0x26f062b3, 0x7aee, 0x4d31, {0xba, 0xba, 0xb1, 0xb9, 0x77, 0x5f, 0x59, 0x16}};
    static const GUID information2{0xf156a638, 0x7997, 0x48d9, {0xa1, 0x0c, 0x26, 0x9d, 0x46, 0x53, 0x3f, 0x48}};
    static const GUID pairing2{0xf68612fd, 0x0aee, 0x4328, {0x85, 0xcc, 0x1c, 0x74, 0x2b, 0xb1, 0x79, 0x0d}};
    Modern& modern = Modern::Get();
    ComPtr<IUnknown> factory, full, information, more, pairing, result;
    if (!modern || FAILED(modern.Factory(lowEnergy ? L"Windows.Devices.Bluetooth.BluetoothLEDevice" : L"Windows.Devices.Bluetooth.BluetoothDevice", lowEnergy ? lowStatics : statics, &factory))) {
        return nullptr;
    }
    const ComPtr<IUnknown> device = Modern::Wait(factory.Get(), lowEnergy ? 7 : 8, (UINT64)address);  // FromBluetoothAddressAsync
    if (!device || FAILED(device->QueryInterface(lowEnergy ? lowSecond : second, (void**)full.GetAddressOf())) || FAILED(Modern::Call(full.Get(), 6, information.GetAddressOf())) || !information ||
        FAILED(information->QueryInterface(information2, (void**)more.GetAddressOf())) || FAILED(Modern::Call(more.Get(), 7, pairing.GetAddressOf())) || !pairing ||
        FAILED(pairing->QueryInterface(pairing2, (void**)result.GetAddressOf()))) {
        return nullptr;
    }
    return result;
}

// Slow. For what doesn't ask for a number: headphones, loudspeakers, mice.
inline bool Pair(uint64_t address, bool lowEnergy = false) {
    static const GUID kRequested{0xfa65231f, 0x4178, 0x5de1, {0xb2, 0xcc, 0x03, 0xe2, 0x2d, 0x77, 0x02, 0xb4}};
    const ComPtr<IUnknown> pairing = PairingOf(address, lowEnergy);
    ComPtr<IUnknown> custom;
    if (!pairing || FAILED(Modern::Call(pairing.Get(), 7, custom.GetAddressOf())) || !custom) {
        return false;
    }
    const ComPtr<Listener> yes = Listener::Make(kRequested, [](IUnknown* asked) { Modern::Call(asked, 9); });  // Accept
    INT64 token = 0;
    if (FAILED(Modern::Call(custom.Get(), 9, (IUnknown*)yes.Get(), &token))) {
        return false;
    }
    const int patience = std::exchange(Modern::patience, 3000);
    const ComPtr<IUnknown> result = Modern::Wait(custom.Get(), 6, (UINT32)1);  // PairAsync, only to be confirmed
    Modern::patience = patience;
    Modern::Call(custom.Get(), 10, token);
    yes->Mute();
    int status = -1;
    const bool done = result && SUCCEEDED(Modern::Call(result.Get(), 6, &status)) && (status == 0 || status == 3);  // Or it was already.
    Log(Format(L"Bluetooth pairing: %d", status));
    return done;
}
// Slow. Forgets it, so that it has to be paired again.
inline bool Remove(const Device& device) {
    const ComPtr<IUnknown> pairing = PairingOf(device.address, device.lowEnergy);
    const ComPtr<IUnknown> result = pairing ? Modern::Wait(pairing.Get(), 9) : nullptr;  // UnpairAsync
    int status = -1;
    if (result && SUCCEEDED(Modern::Call(result.Get(), 6, &status)) && (status == 0 || status == 1)) {
        return true;
    }
    FURTHERIS_BT(BluetoothRemoveDevice);
    BLUETOOTH_ADDRESS address{};
    address.ullLong = device.address;
    return !device.lowEnergy && BluetoothRemoveDevice && BluetoothRemoveDevice(&address) == ERROR_SUCCESS;
}

// Slow, as long as said: those that aren't paired and say that they're ready for it.
inline std::vector<Device> Nearby(int seconds) {
    std::vector<Device> list = Ask(std::max(1, seconds));
    std::erase_if(list, [](const Device& d) { return d.paired || d.name.empty(); });
    Sort(list);
    return list;
}

// ---- All of it, watched for the shell ----

struct State {
    enum Joining { kNothing, kLooking, kPairing, kFailed };
    int radio = -1;  // Like Radio::State.
    std::vector<Device> devices;
    airpods::Seen pods;
    std::map<uint64_t, bool> busy;     // Being connected, or with false disconnected.
    std::map<uint64_t, double> failed; // When.
    Joining joining = kNothing;        // New AirPods.

    // The ones that `pods` is about, if they're paired with this computer.
    const Device* Pods() const {
        const Device* best = nullptr;
        for (auto& d : devices) {
            if (pods.model && d.IsPods() && Fits(d, pods.model) && (!best || d.connected > best->connected)) {
                best = &d;
            }
        }
        return best;
    }
    const Device* Find(uint64_t address) const {
        const auto at = std::find_if(devices.begin(), devices.end(), [&](const Device& d) { return d.address == address; });
        return at == devices.end() ? nullptr : &*at;
    }
    static bool Fits(const Device& d, uint16_t model) {
        return d.product && d.IsApple() ? d.product == model : airpods::ShapeOf(0, d.name) == airpods::Of(model).shape;
    }
};

class Watcher {
   public:
    void Start() {
        std::lock_guard lock(m_inner->mutex);
        if (!m_inner->runs) {
            m_inner->runs = true;
            m_inner->stop = false;
            std::thread(Run, m_inner).detach();
        }
    }
    void Stop() {
        std::unique_lock lock(m_inner->mutex);
        m_inner->stop = true;
        m_inner->wake.notify_all();
        m_inner->ended.wait_for(lock, std::chrono::milliseconds(1500), [&] { return !m_inner->runs; });
    }
    State Get() const {
        std::lock_guard lock(m_inner->mutex);
        return m_inner->state;
    }
    unsigned Serial() const { return m_inner->serial; }  // Another one when something's new.
    bool TakeOpened() {
        std::lock_guard lock(m_inner->mutex);
        return m_inner->tracker.TakeOpened();
    }
    void Look(bool closely) {  // While someone sees the list.
        std::lock_guard lock(m_inner->mutex);
        if (m_inner->closely != closely) {
            m_inner->closely = closely;
            m_inner->wake.notify_all();
        }
    }
    void Rest(bool on) {  // Nobody's there, or a game needs everything.
        std::lock_guard lock(m_inner->mutex);
        if (m_inner->rests != on) {
            m_inner->rests = on;
            m_inner->wake.notify_all();
        }
    }
    void Changed() {  // Something was plugged in or out.
        std::lock_guard lock(m_inner->mutex);
        m_inner->again = true;
        m_inner->wake.notify_all();
    }
    void Toggle() {
        std::lock_guard lock(m_inner->mutex);
        if (m_inner->pretends) {
            m_inner->state.radio = !m_inner->state.radio;
            m_inner->serial++;
        } else if (m_inner->state.radio >= 0) {
            m_inner->wanted = m_inner->state.radio = !m_inner->state.radio;
            m_inner->serial++;
            m_inner->wake.notify_all();
        }
    }
    void Connect(uint64_t address, bool on) {
        std::lock_guard lock(m_inner->mutex);
        const Device* found = m_inner->state.Find(address);
        if (!found || m_inner->state.busy.count(address)) {
            return;
        }
        m_inner->state.busy[address] = on;
        m_inner->state.failed.erase(address);
        m_inner->serial++;
        if (m_inner->pretends) {
            return;
        }
        std::thread([inner = m_inner, device = *found, on] {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            const double from = Seconds();
            const bool done = on ? bluetooth::Connect(device) : Disconnect(device);
            Log(Format(L"Bluetooth %s: %d, %.1f s", on ? L"connect" : L"disconnect", done, Seconds() - from));
            Finished(*inner, device.address, on, done);
            if (SUCCEEDED(com)) {
                CoUninitialize();
            }
        }).detach();
    }
    // For AirPods that this computer doesn't know yet: waits until they can be found, and takes them.
    void Join() {
        std::lock_guard lock(m_inner->mutex);
        if (m_inner->state.joining == State::kLooking || m_inner->state.joining == State::kPairing) {
            return;
        }
        m_inner->state.joining = State::kLooking;
        m_inner->serial++;
        if (!m_inner->pretends) {
            std::thread(JoinNew, m_inner, ++m_inner->join, m_inner->state.pods.model).detach();
        }
    }
    void Leave() {
        std::lock_guard lock(m_inner->mutex);
        if (m_inner->state.joining != State::kNothing) {
            m_inner->join++;
            m_inner->state.joining = State::kNothing;
            m_inner->serial++;
        }
    }

    // Something to look at where there's none of it.
    void Pretend(State state) {
        std::lock_guard lock(m_inner->mutex);
        m_inner->pretends = true;
        m_inner->state = std::move(state);
        m_inner->serial++;
    }
    static State Example() {
        State s;
        s.radio = 1;
        Device pods, phone, mouse;
        pods.address = 1, pods.name = L"AirPods Pro", pods.kind = Kind::kHeadphones, pods.vendor = airpods::kApple, pods.product = 0x2014, pods.paired = true;
        phone.address = 2, phone.name = L"iPhone", phone.kind = Kind::kPhone, phone.paired = true;
        mouse.address = 3, mouse.name = L"MX Master 3S", mouse.kind = Kind::kMouse, mouse.paired = mouse.connected = mouse.lowEnergy = true, mouse.battery = 85;
        s.devices = {mouse, pods, phone};
        s.pods = {0x2014, {80, false}, {80, false}, {50, false}, false, false, true, true};
        return s;
    }

   private:
    struct Inner {
        std::mutex mutex;
        std::condition_variable wake, ended;
        State state;
        airpods::Tracker tracker;
        std::atomic<unsigned> serial = 0;
        int wanted = -1;
        unsigned join = 0;
        bool runs = false, stop = false, closely = false, rests = false, again = false, pretends = false;
        double ignoredAt = -100;
    };

    static void Finished(Inner& inner, uint64_t address, bool on, bool done) {
        std::lock_guard lock(inner.mutex);
        inner.state.busy.erase(address);
        if (done) {
            for (auto& d : inner.state.devices) {
                if (d.address == address) {
                    d.connected = on;
                }
            }
        } else {
            inner.state.failed[address] = Seconds();
        }
        inner.serial++;
        inner.again = true;
        inner.wake.notify_all();
    }

    static void JoinNew(std::shared_ptr<Inner> inner, unsigned number, uint16_t model) {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const double until = Seconds() + 60;
        auto say = [&](State::Joining now) {
            std::lock_guard lock(inner->mutex);
            if (inner->join != number) {
                return false;
            }
            inner->state.joining = now;
            inner->serial++;
            inner->again |= now == State::kNothing;
            inner->wake.notify_all();
            return true;
        };
        auto wanted = [&] {
            std::lock_guard lock(inner->mutex);
            return inner->join == number && !inner->stop;
        };
        bool done = false;
        while (!done && wanted() && Seconds() < until) {
            const double from = Seconds();
            std::vector<Device> found = Nearby(4);
            std::erase_if(found, [](const Device& d) { return !d.IsPods(); });
            // The kind that was seen comes first, in case someone else pairs theirs just now.
            std::stable_sort(found.begin(), found.end(), [&](const Device& a, const Device& b) { return State::Fits(a, model) > State::Fits(b, model); });
            if (!found.empty() && wanted()) {
                say(State::kPairing);
                const uint64_t address = found[0].address;
                if (Pair(address)) {
                    // Windows connects them by itself, as soon as it has made its loudspeaker.
                    for (int i = 0; i < 60 && !done && wanted(); i++) {
                        Sleep(250);
                        done = IsConnected(address);
                        if (!done && i % 16 == 15) {
                            const std::vector<Device> all = Paired();
                            const auto at = std::find_if(all.begin(), all.end(), [&](const Device& d) { return d.address == address; });
                            if (at != all.end()) {
                                AskSound(*at, true);
                            }
                        }
                    }
                    break;
                }
                say(State::kLooking);
            }
            if (Seconds() - from < 1) {
                Sleep(1000);  // Without a radio it comes back at once.
            }
        }
        say(done ? State::kNothing : State::kFailed);
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
    }

    static void Run(std::shared_ptr<Inner> inner) {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        {
            Radio radio;
            Scanner scanner;
            double radioAt = 0, devicesAt = 0, scannerAt = 0, listenedAt = 0;
            int was = -2;
            std::vector<Device> devices;
            std::map<uint64_t, bool> said;
            std::unique_lock lock(inner->mutex);
            while (!inner->stop) {
                const bool closely = inner->closely, rests = inner->rests && !closely, again = std::exchange(inner->again, false);
                const int wanted = std::exchange(inner->wanted, -1);
                lock.unlock();

                const double now = Seconds();
                if (wanted >= 0) {
                    const bool done = radio.Set(wanted == 1);
                    Log(Format(L"Bluetooth %s: %d", wanted ? L"on" : L"off", done));
                    radioAt = 0;
                }
                if (again && was < 0) {
                    radioAt = 0;
                }
                // Without a radio it's looked for less often, as that takes longer.
                int state = was;
                if (now >= radioAt) {
                    state = radio.State();
                    radioAt = now + (state < 0 ? (rests ? 120 : 30) : closely ? 1 : 4);
                }
                if (state != was) {
                    Log(Format(L"Bluetooth radio: %d", state));
                    was = state;
                    devicesAt = scannerAt = 0;
                }
                if (state < 0) {
                    devices.clear();
                } else if (now >= devicesAt || again) {
                    devices = Paired();
                    devicesAt = now + (rests ? 20 : closely ? 1.5 : 3);
                }
                for (auto& d : devices) {
                    if (const auto had = said.find(d.address); d.IsPods() && (had == said.end() || had->second != d.connected)) {
                        said[d.address] = d.connected;
                        Log(Format(L"AirPods of this computer: %04X, connected %d, battery %d", d.product, d.connected, d.battery));
                    }
                }
                // Also while they play: their case can be opened then too. It only listens, like
                // Windows does all the time for things that want to be paired.
                const bool listen = state == 1 && !rests;
                if (!listen) {
                    if (scanner.Runs()) {
                        scanner.Stop();
                    }
                } else if (!scanner.Runs() && now >= scannerAt) {
                    scannerAt = now + 10;
                    const bool started = scanner.Start([weak = std::weak_ptr(inner)](int strength, const uint8_t* data, size_t size) {
                        airpods::Packet packet;
                        if (const auto to = airpods::Read(data, size, packet) ? weak.lock() : nullptr) {
                            Heard(*to, packet, strength);
                        }
                    });
                    if (now - listenedAt > 600 || !started) {
                        Log(Format(L"Bluetooth listens: %d", started));
                        listenedAt = now;
                    }
                }

                lock.lock();
                if (inner->pretends) {
                    break;
                }
                State& s = inner->state;
                bool changed = false;
                if (inner->wanted < 0 && s.radio != state) {
                    s.radio = state;
                    changed = true;
                }
                if (s.devices != devices) {
                    s.devices = devices;
                    changed = true;
                }
                std::set<uint16_t> paired;
                for (auto& d : devices) {
                    for (auto& model : airpods::kModels) {
                        if (d.IsPods() && State::Fits(d, model.id)) {
                            paired.insert(model.id);
                        }
                    }
                    if (d.IsApple()) {
                        paired.insert(d.product);
                    }
                }
                inner->tracker.paired = std::move(paired);
                changed |= std::erase_if(s.failed, [&](auto& f) { return now - f.second > 5; }) > 0;
                inner->tracker.Look(Seconds());
                changed |= s.pods != inner->tracker.Now();
                s.pods = inner->tracker.Now();
                if (changed) {
                    inner->serial++;
                }
                if (!inner->stop && !inner->again && inner->wanted < 0) {
                    inner->wake.wait_for(lock, std::chrono::milliseconds(state < 0 ? 5000 : rests ? 5000 : 1000));
                }
            }
            lock.unlock();
            scanner.Stop();
        }
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
        std::lock_guard lock(inner->mutex);
        inner->runs = false;
        inner->ended.notify_all();
    }
    static void Heard(Inner& inner, const airpods::Packet& packet, int strength) {
        std::lock_guard lock(inner.mutex);
        const bool open = inner.state.pods.open;
        const uint16_t model = inner.state.pods.model;
        const double now = Seconds();
        const auto verdict = inner.tracker.Take(packet, strength, now);
        if (verdict != airpods::Tracker::kUsed && packet.open && now - inner.ignoredAt > 20) {
            inner.ignoredAt = now;
            Log(Format(L"AirPods %04X, %d dBm: open, but %s", packet.model, strength, verdict == airpods::Tracker::kFar ? L"too far away" : L"others are nearer"));
        }
        if (inner.state.pods != inner.tracker.Now()) {
            inner.state.pods = inner.tracker.Now();
            const airpods::Seen& p = inner.state.pods;
            if (p.open != open || p.model != model) {
                Log(Format(L"AirPods %04X, %d dBm: %d %d %d, case %s, mine %d", p.model, strength, p.left.percent, p.right.percent, p.box.percent, p.open ? L"open" : L"closed", p.mine));
            }
            inner.serial++;
        }
    }

    std::shared_ptr<Inner> m_inner = std::make_shared<Inner>();
};

}  // namespace bluetooth
