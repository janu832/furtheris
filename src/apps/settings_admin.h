// The few settings that belong to the whole computer. Windows only lets an
// administrator change them, so we start once more, Windows asks, and that one
// does just the one thing it was told and ends.
#pragma once
#include "../core/base.h"

#include <netfw.h>
#include <netioapi.h>
#include <shellapi.h>

namespace admin {

inline constexpr PCWSTR kMode = L"--system-change";
inline constexpr PCWSTR kUpdates = L"SOFTWARE\\Microsoft\\WindowsUpdate\\UX\\Settings";

// What Windows takes as the name of a computer.
inline bool IsComputerName(const std::wstring& name) {
    return !name.empty() && name.size() <= 15 && name.front() != L'-' && name.back() != L'-' &&
           std::all_of(name.begin(), name.end(), [](wchar_t c) { return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'-'; }) &&
           !std::all_of(name.begin(), name.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; });
}
// "1.1.1.1, 8.8.8.8". Empty for those that the router gives.
inline bool AreAddresses(const std::wstring& text) {
    if (text.empty()) {
        return true;
    }
    int parts = 0, digits = 0, value = 0;
    for (size_t i = 0; i <= text.size(); i++) {
        const wchar_t c = i < text.size() ? text[i] : L',';
        if (c >= L'0' && c <= L'9') {
            value = value * 10 + (c - L'0');
            if (++digits > 3 || value > 255) {
                return false;
            }
        } else if (c == L'.' || c == L',') {
            if (!digits || (c == L'.' ? parts > 2 : parts != 3)) {
                return false;
            }
            parts = c == L'.' ? parts + 1 : 0;
            digits = value = 0;
        } else if (c != L' ' || digits) {
            return false;
        }
    }
    return true;
}
// "2026-12-31 21:15"
inline bool ReadTime(const std::wstring& text, SYSTEMTIME& t) {
    int y = 0, mo = 0, d = 0, h = 0, mi = 0;
    wchar_t rest = 0;
    t = {};
    if (swscanf(text.c_str(), L"%d-%d-%d %d:%d%lc", &y, &mo, &d, &h, &mi, &rest) != 5 || y < 2000 || y > 2099 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59) {
        return false;
    }
    t.wYear = (WORD)y, t.wMonth = (WORD)mo, t.wDay = (WORD)d, t.wHour = (WORD)h, t.wMinute = (WORD)mi;
    FILETIME file;
    return SystemTimeToFileTime(&t, &file) != FALSE;  // Not the 31st of April.
}

inline DWORD Put(PCWSTR key, PCWSTR name, DWORD value) { return RegSetKeyValueW(HKEY_LOCAL_MACHINE, key, name, REG_DWORD, &value, sizeof(value)); }
inline DWORD Put(PCWSTR key, PCWSTR name, const std::wstring& value) {
    return RegSetKeyValueW(HKEY_LOCAL_MACHINE, key, name, REG_SZ, value.c_str(), (DWORD)(value.size() + 1) * sizeof(WCHAR));
}

inline DWORD Service(PCWSTR name, DWORD start, bool run) {
    SC_HANDLE all = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    SC_HANDLE one = all ? OpenServiceW(all, name, SERVICE_CHANGE_CONFIG | SERVICE_START | SERVICE_STOP) : nullptr;
    DWORD error = one ? ERROR_SUCCESS : GetLastError();
    if (one) {
        if (!ChangeServiceConfigW(one, SERVICE_NO_CHANGE, start, SERVICE_NO_CHANGE, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)) {
            error = GetLastError();
        }
        SERVICE_STATUS status;
        run ? StartServiceW(one, 0, nullptr) : ControlService(one, SERVICE_CONTROL_STOP, &status);
        CloseServiceHandle(one);
    }
    if (all) {
        CloseServiceHandle(all);
    }
    return error;
}

inline DWORD Firewall(bool on) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    HRESULT hr;
    {
        static const CLSID kPolicy{0xe2b3c97f, 0x6ae1, 0x41ac, {0x81, 0x7a, 0xf6, 0xf9, 0x21, 0x66, 0xd7, 0xdd}};
        ComPtr<INetFwPolicy2> policy;
        hr = CoCreateInstance(kPolicy, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&policy));
        for (NET_FW_PROFILE_TYPE2 profile : {NET_FW_PROFILE2_DOMAIN, NET_FW_PROFILE2_PRIVATE, NET_FW_PROFILE2_PUBLIC}) {
            if (SUCCEEDED(hr)) {
                hr = policy->put_FirewallEnabled(profile, on ? VARIANT_TRUE : VARIANT_FALSE);
            }
        }
    }
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
    return SUCCEEDED(hr) ? ERROR_SUCCESS : ERROR_ACCESS_DENIED;
}

inline DWORD Dns(const std::wstring& adapter, std::wstring servers) {
    struct DnsSettings {  // DNS_INTERFACE_SETTINGS
        ULONG version;
        ULONG64 flags;
        PWSTR domain, server, search;
        ULONG registration, adapterName, multicast, queryAdapterName;
        PWSTR profileServer;
    } settings{1, 2 /* the servers */, nullptr, nullptr, nullptr, 0, 0, 0, 0, nullptr};
    GUID id;
    HMODULE module = LoadLibraryExW(L"iphlpapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto set = module ? (DWORD(WINAPI*)(GUID, const DnsSettings*))(void*)GetProcAddress(module, "SetInterfaceDnsSettings") : nullptr;
    if (!set || !AreAddresses(servers) || FAILED(CLSIDFromString(adapter.c_str(), &id))) {
        return ERROR_INVALID_PARAMETER;
    }
    std::erase(servers, L' ');
    settings.server = servers.data();
    return set(id, &settings);
}

// In the one that Windows has let through. `what` is one of these and nothing else.
inline DWORD Do(const std::wstring& what, const std::wstring& value, const std::wstring& more) {
    const bool on = value == L"1";
    if (what == L"name") {
        return IsComputerName(value) && SetComputerNameExW(ComputerNamePhysicalDnsHostname, value.c_str()) ? ERROR_SUCCESS : ERROR_INVALID_PARAMETER;
    }
    if (what == L"time") {
        SYSTEMTIME t;
        // Twice, as the first one still counts with the summer time of before.
        return ReadTime(value, t) && SetLocalTime(&t) && SetLocalTime(&t) ? ERROR_SUCCESS : ERROR_INVALID_PARAMETER;
    }
    if (what == L"autotime") {
        const DWORD error = Put(L"SYSTEM\\CurrentControlSet\\Services\\W32Time\\Parameters", L"Type", on ? L"NTP" : L"NoSync");
        Service(L"W32Time", on ? SERVICE_AUTO_START : SERVICE_DEMAND_START, false);
        if (on) {
            Sleep(600);
            Service(L"W32Time", SERVICE_AUTO_START, true);
        }
        return error;
    }
    if (what == L"autozone") {
        return Put(L"SYSTEM\\CurrentControlSet\\Services\\tzautoupdate", L"Start", on ? 3 : 4);
    }
    if (what == L"firewall") {
        return Firewall(on);
    }
    if (what == L"startsound") {
        Put(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Authentication\\LogonUI\\BootAnimation", L"DisableStartupSound", on ? 0 : 1);
        return Put(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\EditionOverrides", L"UserSetting_DisableStartupSound", on ? 0 : 1);
    }
    if (what == L"dns") {
        return Dns(value, more);
    }
    if (what == L"hours") {
        const int from = _wtoi(value.c_str()), to = _wtoi(more.c_str());
        if (from < 0 || from > 23 || to < 0 || to > 23 || from == to || (to - from + 24) % 24 > 18) {
            return ERROR_INVALID_PARAMETER;
        }
        Put(kUpdates, L"SmartActiveHoursState", 0);
        Put(kUpdates, L"ActiveHoursStart", (DWORD)from);
        return Put(kUpdates, L"ActiveHoursEnd", (DWORD)to);
    }
    if (what == L"pause") {
        const int days = _wtoi(value.c_str());
        if (days < 0 || days > 35) {
            return ERROR_INVALID_PARAMETER;
        }
        constexpr PCWSTR starts[] = {L"PauseUpdatesStartTime", L"PauseFeatureUpdatesStartTime", L"PauseQualityUpdatesStartTime"};
        constexpr PCWSTR ends[] = {L"PauseUpdatesExpiryTime", L"PauseFeatureUpdatesEndTime", L"PauseQualityUpdatesEndTime"};
        if (!days) {
            for (int i = 0; i < 3; i++) {
                RegDeleteKeyValueW(HKEY_LOCAL_MACHINE, kUpdates, starts[i]);
                RegDeleteKeyValueW(HKEY_LOCAL_MACHINE, kUpdates, ends[i]);
            }
            return ERROR_SUCCESS;
        }
        auto stamp = [](int after) {
            FILETIME file;
            SYSTEMTIME t;
            GetSystemTimeAsFileTime(&file);
            ULARGE_INTEGER n{{file.dwLowDateTime, file.dwHighDateTime}};
            n.QuadPart += after * 864000000000ull;
            file = {n.LowPart, n.HighPart};
            FileTimeToSystemTime(&file, &t);
            return Format(L"%04d-%02d-%02dT%02d:%02d:%02dZ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        };
        DWORD error = ERROR_SUCCESS;
        for (int i = 0; i < 3; i++) {
            error = std::max(error, Put(kUpdates, starts[i], stamp(0)));
            error = std::max(error, Put(kUpdates, ends[i], stamp(days)));
        }
        return error;
    }
    if (what == L"starter" && more.size() > 1) {
        // The first letter tells which list it's in.
        constexpr PCWSTR kRoot = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\";
        const std::wstring key = std::wstring(kRoot) + (more[0] == L'f' ? L"StartupFolder" : more[0] == L'3' ? L"Run32" : L"Run");
        BYTE state[12]{(BYTE)(on ? 2 : 3)};
        if (!on) {
            GetSystemTimeAsFileTime((FILETIME*)(state + 4));
        }
        return RegSetKeyValueW(HKEY_LOCAL_MACHINE, key.c_str(), more.c_str() + 1, REG_BINARY, state, sizeof(state));
    }
    return ERROR_INVALID_FUNCTION;
}

// Asks Windows, and then does it. Takes as long as the answer. False also when the answer was no.
inline bool Ask(HWND window, const std::wstring& what, const std::wstring& value, const std::wstring& more = L"") {
    if ((value + more).find(L'"') != std::wstring::npos || more.ends_with(L'\\') || value.ends_with(L'\\')) {
        return false;
    }
    WCHAR self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    const std::wstring line = std::wstring(kMode) + L" " + what + L" \"" + value + L"\" \"" + more + L"\"";
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    info.hwnd = window;
    info.lpVerb = L"runas";
    info.lpFile = self;
    info.lpParameters = line.c_str();
    info.nShow = SW_HIDE;
    if (!ShellExecuteExW(&info) || !info.hProcess) {
        return false;
    }
    DWORD error = ERROR_TIMEOUT;
    if (WaitForSingleObject(info.hProcess, 30000) == WAIT_OBJECT_0) {
        GetExitCodeProcess(info.hProcess, &error);
    }
    CloseHandle(info.hProcess);
    if (error) {
        Log(L"System change " + what + Format(L": %u", error));
    }
    return error == ERROR_SUCCESS;
}

}  // namespace admin
