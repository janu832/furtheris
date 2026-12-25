// Brightness, radios and music, on a thread that only runs while the control
// center is open.
#pragma once
#include "../core/base.h"

#include <inspectable.h>
#include <wbemidl.h>

#include <condition_variable>
#include <thread>

struct ControlsState {
    float brightness = -1;     // 0..1, or -1 if it can't be changed.
    int wifi = -1, bluetooth = -1;  // -1 = there's none, 0 = off, 1 = on.
    bool hasMedia = false, playing = false;
    std::wstring title, artist;
    bool operator==(const ControlsState&) const = default;
};

// Just enough of the newer Windows API, called by the place of each method in
// its interface. Loaded only when it's there.
class Modern {
   public:
    static Modern& Get() {
        static Modern modern;
        return modern;
    }
    static inline thread_local int patience = 300;  // How long Finish waits, in 10 ms.
    explicit operator bool() const { return m_factory && m_create && m_delete && m_buffer; }

    HRESULT Factory(PCWSTR name, const GUID& id, IUnknown** out) {
        void* text = nullptr;
        HRESULT hr = m_create(name, (UINT32)wcslen(name), &text);
        if (SUCCEEDED(hr)) {
            hr = m_factory(text, id, (void**)out);
            m_delete(text);
        }
        return hr;
    }

    // Something new of that kind.
    HRESULT Activate(PCWSTR name, IUnknown** out) {
        static const GUID any{0x00000035, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};  // IActivationFactory
        ComPtr<IUnknown> factory;
        HRESULT hr = Factory(name, any, factory.GetAddressOf());
        return FAILED(hr) ? hr : Call(factory.Get(), 6, out);
    }
    void* MakeText(const std::wstring& text) {
        void* made = nullptr;
        m_create(text.c_str(), (UINT32)text.size(), &made);
        return made;
    }
    void FreeText(void* text) { m_delete(text); }

    template <class... A>
    static HRESULT Call(IUnknown* object, int method, A... arguments) {
        using F = HRESULT(STDMETHODCALLTYPE*)(IUnknown*, A...);
        return object ? (*(F**)object)[method](object, arguments...) : E_POINTER;
    }
    // Calls something that takes a while. Gives the operation when it's done.
    template <class... A>
    static ComPtr<IUnknown> Finish(IUnknown* object, int method, A... arguments) {
        ComPtr<IUnknown> operation, info;
        if (FAILED(Call(object, method, arguments..., operation.GetAddressOf())) || !operation) {
            return nullptr;
        }
        static const GUID asyncInfo{0x00000036, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
        if (FAILED(operation->QueryInterface(asyncInfo, (void**)info.GetAddressOf()))) {
            return nullptr;
        }
        int status = 0;
        for (int i = 0; i < patience && SUCCEEDED(Call(info.Get(), 7, &status)) && status == 0; i++) {
            Sleep(i < 20 ? 1 : 10);
        }
        return status == 1 ? operation : nullptr;
    }
    // Only for what gives an object, not a number.
    template <class... A>
    static ComPtr<IUnknown> Wait(IUnknown* object, int method, A... arguments) {
        ComPtr<IUnknown> result;
        if (ComPtr<IUnknown> operation = Finish(object, method, arguments...)) {
            Call(operation.Get(), 8, result.GetAddressOf());
        }
        return result;
    }
    std::wstring Text(IUnknown* object, int method) {
        void* text = nullptr;
        std::wstring result;
        if (SUCCEEDED(Call(object, method, &text)) && text) {
            UINT32 length = 0;
            PCWSTR p = m_buffer(text, &length);
            result.assign(p, length);
            m_delete(text);
        }
        return result;
    }

   private:
    Modern() {
        if (HMODULE m = LoadLibraryExW(L"combase.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
            m_factory = (decltype(m_factory))(void*)GetProcAddress(m, "RoGetActivationFactory");
            m_create = (decltype(m_create))(void*)GetProcAddress(m, "WindowsCreateString");
            m_delete = (decltype(m_delete))(void*)GetProcAddress(m, "WindowsDeleteString");
            m_buffer = (decltype(m_buffer))(void*)GetProcAddress(m, "WindowsGetStringRawBuffer");
        }
    }
    HRESULT(WINAPI* m_factory)(void*, REFIID, void**) = nullptr;
    HRESULT(WINAPI* m_create)(PCWSTR, UINT32, void**) = nullptr;
    HRESULT(WINAPI* m_delete)(void*) = nullptr;
    PCWSTR(WINAPI* m_buffer)(void*, UINT32*) = nullptr;
};

class Controls {
   public:
    enum Command { kWifi, kBluetooth, kPlay, kNext, kPrevious };

    void Start(HMONITOR monitor) {
        std::lock_guard lock(m_state->mutex);
        m_state->monitor = monitor;
        m_state->open = true;
        if (!m_state->running) {
            m_state->running = true;
            std::thread(Run, m_state).detach();
        }
        m_state->wake.notify_all();
    }
    void Stop() {
        std::lock_guard lock(m_state->mutex);
        m_state->open = false;
        m_state->wake.notify_all();
    }
    // Something to look at where there's none of it.
    void Pretend() {
        std::lock_guard lock(m_state->mutex);
        m_state->now = {0.7f, 1, 0, true, true, L"Zażółć gęślą jaźń", L"Przykładowy zespół"};
    }
    ControlsState Get() {
        std::lock_guard lock(m_state->mutex);
        return m_state->now;
    }
    void SetBrightness(float value) {
        std::lock_guard lock(m_state->mutex);
        m_state->wanted = m_state->now.brightness = std::clamp(value, 0.0f, 1.0f);
        m_state->wake.notify_all();
    }
    void Do(Command command) {
        std::lock_guard lock(m_state->mutex);
        if (command == kPlay || command == kNext || command == kPrevious) {
            // At once, and not after what's being looked up right now.
            if (m_state->session) {
                std::thread([session = m_state->session, command]() mutable {
                    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                    const double from = Seconds();
                    const bool done = Modern::Finish(session.Get(), command == kPlay ? 20 : command == kNext ? 16 : 17) != nullptr;
                    Log(Format(L"Media command: %.0f ms, %d", (Seconds() - from) * 1000, done));
                    session = nullptr;
                    if (SUCCEEDED(com)) {
                        CoUninitialize();
                    }
                }).detach();
            }
            if (command == kPlay) {
                m_state->now.playing = !m_state->now.playing;
                m_state->playing = m_state->now.playing;
                m_state->playingUntil = Seconds() + 2;
            }
            m_state->wake.notify_all();
            return;
        }
        m_state->commands.push_back(command);
        // It looks done at once.
        ControlsState& s = m_state->now;
        if (command == kWifi) s.wifi = !s.wifi;
        if (command == kBluetooth) s.bluetooth = !s.bluetooth;
        m_state->wake.notify_all();
    }

   private:
    struct State {
        std::mutex mutex;
        std::condition_variable wake;
        ControlsState now;
        float wanted = -1;
        std::vector<Command> commands;
        ComPtr<IUnknown> session;  // What plays now.
        bool playing = false;      // What was asked for, shown until then.
        double playingUntil = 0;
        HMONITOR monitor = nullptr;
        bool open = false, running = false;
    };

    // The screen of a laptop, or a monitor that can be asked by its cable.
    class Brightness {
       public:
        void Start(HMONITOR monitor) {
            if (Laptop()) {
                return;
            }
            if (HMODULE m = LoadLibraryExW(L"dxva2.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
                auto count = (BOOL(WINAPI*)(HMONITOR, DWORD*))(void*)GetProcAddress(m, "GetNumberOfPhysicalMonitorsFromHMONITOR");
                auto list = (BOOL(WINAPI*)(HMONITOR, DWORD, Physical*))(void*)GetProcAddress(m, "GetPhysicalMonitorsFromHMONITOR");
                m_get = (decltype(m_get))(void*)GetProcAddress(m, "GetMonitorBrightness");
                m_set = (decltype(m_set))(void*)GetProcAddress(m, "SetMonitorBrightness");
                m_destroy = (decltype(m_destroy))(void*)GetProcAddress(m, "DestroyPhysicalMonitor");
                DWORD n = 0;
                if (count && list && m_get && m_set && m_destroy && count(monitor, &n) && n > 0 && n < 9) {
                    m_monitors.resize(n);
                    if (!list(monitor, n, m_monitors.data())) {
                        m_monitors.clear();
                    }
                }
            }
        }
        ~Brightness() {
            for (auto& monitor : m_monitors) {
                m_destroy(monitor.handle);
            }
        }
        float Read() {
            if (m_wmi) {
                VARIANT value;
                VariantInit(&value);
                float result = -1;
                if (ComPtr<IWbemClassObject> object = First(L"SELECT CurrentBrightness FROM WmiMonitorBrightness WHERE Active=TRUE");
                    object && SUCCEEDED(object->Get(L"CurrentBrightness", 0, &value, nullptr, nullptr))) {
                    result = (value.vt == VT_UI1 ? value.bVal : value.lVal) / 100.0f;
                }
                VariantClear(&value);
                return result;
            }
            for (auto& monitor : m_monitors) {
                DWORD low = 0, now = 0, high = 0;
                if (m_get(monitor.handle, &low, &now, &high) && high > low) {
                    m_low = low, m_high = high;
                    return (float)(now - low) / (high - low);
                }
            }
            return -1;
        }
        void Write(float value) {
            if (m_wmi) {
                ComPtr<IWbemClassObject> object = First(L"SELECT * FROM WmiMonitorBrightnessMethods WHERE Active=TRUE"), type, in, call;
                VARIANT path, argument;
                VariantInit(&path);
                BSTR className = SysAllocString(L"WmiMonitorBrightnessMethods"), method = SysAllocString(L"WmiSetBrightness");
                if (object && SUCCEEDED(object->Get(L"__PATH", 0, &path, nullptr, nullptr)) &&
                    SUCCEEDED(m_wmi->GetObject(className, 0, nullptr, &type, nullptr)) &&
                    SUCCEEDED(type->GetMethod(method, 0, &in, nullptr)) && SUCCEEDED(in->SpawnInstance(0, &call))) {
                    argument.vt = VT_I4;
                    argument.lVal = 0;
                    call->Put(L"Timeout", 0, &argument, 0);
                    argument.vt = VT_UI1;
                    argument.bVal = (BYTE)std::lround(value * 100);
                    call->Put(L"Brightness", 0, &argument, 0);
                    m_wmi->ExecMethod(path.bstrVal, method, 0, nullptr, call.Get(), nullptr, nullptr);
                }
                SysFreeString(className);
                SysFreeString(method);
                VariantClear(&path);
                return;
            }
            for (auto& monitor : m_monitors) {
                m_set(monitor.handle, m_low + (DWORD)std::lround(value * (m_high - m_low)));
            }
        }

       private:
#pragma pack(push, 1)
        struct Physical {
            HANDLE handle;
            WCHAR name[128];
        };
#pragma pack(pop)

        bool Laptop() {
            ComPtr<IWbemLocator> locator;
            BSTR place = SysAllocString(L"ROOT\\WMI");
            const HRESULT hr = CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&locator));
            if (SUCCEEDED(hr) && SUCCEEDED(locator->ConnectServer(place, nullptr, nullptr, nullptr, 0, nullptr, nullptr, &m_wmi))) {
                CoSetProxyBlanket(m_wmi.Get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
                                  RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
            }
            SysFreeString(place);
            if (m_wmi && Read() < 0) {
                m_wmi = nullptr;
            }
            return m_wmi != nullptr;
        }
        ComPtr<IWbemClassObject> First(PCWSTR query) {
            BSTR language = SysAllocString(L"WQL"), text = SysAllocString(query);
            ComPtr<IEnumWbemClassObject> all;
            ComPtr<IWbemClassObject> object;
            ULONG n = 0;
            if (SUCCEEDED(m_wmi->ExecQuery(language, text, WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &all))) {
                all->Next(2000, 1, &object, &n);
            }
            SysFreeString(language);
            SysFreeString(text);
            return n ? object : nullptr;
        }

        ComPtr<IWbemServices> m_wmi;
        std::vector<Physical> m_monitors;
        DWORD m_low = 0, m_high = 100;
        BOOL(WINAPI* m_get)(HANDLE, DWORD*, DWORD*, DWORD*) = nullptr;
        BOOL(WINAPI* m_set)(HANDLE, DWORD) = nullptr;
        BOOL(WINAPI* m_destroy)(HANDLE) = nullptr;
    };

    static void Run(std::shared_ptr<State> state) {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        {
            Modern& modern = Modern::Get();
            ComPtr<IUnknown> radios, media, session;
            Brightness brightness;
            HMONITOR monitor;
            {
                std::lock_guard lock(state->mutex);
                monitor = state->monitor;
            }
            if (modern) {
                static const GUID radioStatics{0x5fb6a12e, 0x67cb, 0x46ae, {0xaa, 0xe9, 0x65, 0x91, 0x9f, 0x86, 0xef, 0xf4}};
                static const GUID mediaStatics{0x2050c4ee, 0x11a0, 0x57de, {0xae, 0xd7, 0xc9, 0x7c, 0x70, 0x33, 0x82, 0x45}};
                ComPtr<IUnknown> factory;
                if (SUCCEEDED(modern.Factory(L"Windows.Devices.Radios.Radio", radioStatics, &factory))) {
                    radios = Modern::Wait(factory.Get(), 6);  // GetRadiosAsync
                }
                factory = nullptr;
                if (SUCCEEDED(modern.Factory(L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager", mediaStatics, &factory))) {
                    media = Modern::Wait(factory.Get(), 6);  // RequestAsync
                }
            }
            auto radio = [&](int kind) {
                ComPtr<IUnknown> found;
                UINT32 n = 0;
                Modern::Call(radios.Get(), 7, &n);
                for (UINT32 i = 0; radios && i < n && !found; i++) {
                    ComPtr<IUnknown> one;
                    int its = 0;
                    if (SUCCEEDED(Modern::Call(radios.Get(), 6, i, one.GetAddressOf())) && SUCCEEDED(Modern::Call(one.Get(), 11, &its)) && its == kind) {
                        found = one;
                    }
                }
                return found;
            };
            auto isOn = [&](int kind) {
                ComPtr<IUnknown> one = radio(kind);
                int value = 0;
                return one && SUCCEEDED(Modern::Call(one.Get(), 9, &value)) && value ? value == 1 : -1;
            };
            brightness.Start(monitor);
            float light = brightness.Read();

            std::unique_lock lock(state->mutex);
            while (state->open) {
                const float wanted = state->wanted;
                const std::vector<Command> commands = std::move(state->commands);
                state->wanted = -1;
                state->commands.clear();
                lock.unlock();

                if (wanted >= 0) {
                    brightness.Write(wanted);
                    light = wanted;
                }
                for (Command command : commands) {
                    const int kind = command == kWifi ? 1 : 3;
                    if (ComPtr<IUnknown> one = radio(kind)) {
                        Modern::Finish(one.Get(), 6, isOn(kind) == 1 ? 2 : 1);  // SetStateAsync
                    }
                }
                ControlsState now;
                now.brightness = light;
                now.wifi = isOn(1);
                now.bluetooth = isOn(3);
                session = nullptr;
                if (media && SUCCEEDED(Modern::Call(media.Get(), 6, session.GetAddressOf())) && session) {
                    {
                        std::lock_guard again(state->mutex);
                        state->session = session;
                    }
                    ComPtr<IUnknown> playback;
                    int status = 0;
                    if (SUCCEEDED(Modern::Call(session.Get(), 9, playback.GetAddressOf()))) {
                        Modern::Call(playback.Get(), 7, &status);
                    }
                    if (ComPtr<IUnknown> facts = Modern::Wait(session.Get(), 7)) {
                        now.title = modern.Text(facts.Get(), 6);
                        now.artist = modern.Text(facts.Get(), 9);
                    }
                    now.hasMedia = !now.title.empty() || status == 4 || status == 5;
                    now.playing = status == 4;
                }

                lock.lock();
                if (state->wanted < 0 && state->commands.empty()) {
                    if (!session) {
                        state->session = nullptr;
                    }
                    if (Seconds() < state->playingUntil) {
                        now.playing = state->playing;
                    }
                    state->now = now;
                    state->wake.wait_for(lock, std::chrono::milliseconds(700));
                } else {
                    // What was asked for meanwhile comes first.
                    now.brightness = state->now.brightness;
                }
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
