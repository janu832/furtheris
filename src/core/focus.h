// "Do not disturb" of Windows, for an hour, until the evening or until it's turned
// off. Windows has no documented way to change it: this is the object behind the bell
// of its own notifications. How long it lasts is kept by us, in focus.txt, and the
// shell turns it off when the time has come.
#pragma once
#include "base.h"

#include <ctime>
#include <thread>

namespace focus {

// 0 or 1, or -1 if it isn't known.
inline int Read() {
    static const auto query = (LONG(WINAPI*)(const ULONGLONG*, const void*, const void*, ULONG*, void*, ULONG*))(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryWnfStateData");
    const ULONGLONG name = 0x0D83063EA3BF1C75;  // WNF_SHEL_QUIETHOURS_ACTIVE_PROFILE_CHANGED
    ULONG stamp = 0, size = sizeof(DWORD);
    DWORD value = 0;
    if (!query || query(&name, nullptr, nullptr, &stamp, &value, &size) < 0 || size < sizeof(value)) {
        return -1;
    }
    return value != 0;
}

inline std::wstring File() { return DataFolder() + L"\\focus.txt"; }
// When it ends by itself, or 0 if it doesn't.
inline time_t Until() { return (time_t)_strtoi64(ReadFileText(File(), 64).c_str(), nullptr, 10); }

// The object of Windows. It's in another process that may be slow to answer, so never on
// the thread of a window.
inline bool Write(bool on) {
    static const GUID kind{0xF53321FA, 0x34F8, 0x4B7F, {0xB9, 0xA3, 0x36, 0x18, 0x77, 0xCB, 0x94, 0xCF}};
    static const GUID its{0x6BFF4732, 0x81EC, 0x4FFB, {0xAE, 0x67, 0xB6, 0xC1, 0xBC, 0x29, 0x63, 0x1F}};
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HRESULT hr;
    {
        ComPtr<IUnknown> settings;
        hr = CoCreateInstance(kind, nullptr, CLSCTX_LOCAL_SERVER, its, (void**)settings.GetAddressOf());
        if (SUCCEEDED(hr)) {
            using Put = HRESULT(STDMETHODCALLTYPE*)(IUnknown*, PCWSTR);  // put_UserSelectedProfile
            hr = (*(Put**)settings.Get())[4](settings.Get(), on ? L"Microsoft.QuietHoursProfile.PriorityOnly" : L"Microsoft.QuietHoursProfile.Unrestricted");
        }
    }
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
    Log(Format(L"Do not disturb: %d, %08X", on, (unsigned)hr));
    return SUCCEEDED(hr);
}

inline std::atomic<int> g_wanted = -1;     // Until Windows has done it.
inline std::atomic<ULONGLONG> g_askedAt = 0;

// What to show: what was asked for counts for a moment, as Windows takes one.
inline int Now() {
    const int wanted = g_wanted;
    const int now = Read();
    if (wanted >= 0 && now != wanted && GetTickCount64() - g_askedAt < 3000) {
        return wanted;
    }
    return now;
}
// `until` is a time, or 0 for until it's turned off. Returns at once.
inline void Set(bool on, time_t until = 0) {
    WriteFileText(File(), on && until ? std::to_string((long long)until) : "", false);
    g_askedAt = GetTickCount64();
    g_wanted = on;
    std::thread([on] { Write(on); }).detach();
}

inline time_t InAnHour(time_t now) { return now + 3600; }
// Today at seven in the evening, or tomorrow at seven in the morning when that's over.
inline time_t Later(time_t now, bool& evening) {
    tm t = *localtime(&now);
    evening = t.tm_hour < 18;
    if (!evening) {
        t.tm_mday++;
    } else if (t.tm_hour < 4) {
        evening = false;  // It's still the night.
    }
    t.tm_hour = evening ? 19 : 7, t.tm_min = t.tm_sec = 0, t.tm_isdst = -1;
    return mktime(&t);
}

// Now and then, by the shell only: ends it when it's time.
inline void Look() {
    static ULONGLONG next = 0;
    if (GetTickCount64() < next) {
        return;
    }
    next = GetTickCount64() + 1000;
    const time_t until = Until();
    if (!until || GetTickCount64() - g_askedAt < 5000) {
        return;
    }
    const int now = Read();
    if (now == 0) {
        WriteFileText(File(), "", false);  // It was turned off somewhere else.
    } else if (now == 1 && time(nullptr) >= until) {
        Set(false);
    }
}

}  // namespace focus
