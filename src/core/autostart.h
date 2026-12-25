// Starting together with Windows.
//
// Windows holds back what's in its list of startup apps until the desktop is there
// and has been quiet for a while, which takes seconds. A task that waits for the
// user to sign in starts at once. We stay in the list too: it's where people look
// and turn us off, and it starts us if there's no task.
#pragma once
#include "settings.h"
// After base.h, which has Windows itself.
#include <sddl.h>
#include <taskschd.h>
#include <wtsapi32.h>

#include "legacy.h"

namespace autostart {

inline constexpr PCWSTR kKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline constexpr PCWSTR kApproved = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
inline constexpr PCWSTR kLogon = L"--logon";

inline std::wstring Own() {
    WCHAR path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return path;
}
inline std::wstring Line(const std::wstring& program) { return L"\"" + program + L"\" " + kLogon; }

// ---- The task ----

inline std::wstring UserSid() {
    HANDLE token = nullptr;
    std::wstring result;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        alignas(TOKEN_USER) BYTE data[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
        DWORD size = 0;
        PWSTR text = nullptr;
        if (GetTokenInformation(token, TokenUser, data, sizeof(data), &size) && ConvertSidToStringSidW(((TOKEN_USER*)data)->User.Sid, &text)) {
            result = text;
            LocalFree(text);
        }
        CloseHandle(token);
    }
    return result;
}
// Tasks of all users are in the same folder.
inline std::wstring TaskName() { return L"Furtheris " + UserSid(); }

inline std::wstring ForXml(const std::wstring& text) {
    std::wstring out;
    for (WCHAR c : text) {
        c == L'&' ? out += L"&amp;" : c == L'<' ? out += L"&lt;" : c == L'>' ? out += L"&gt;" : out += c;
    }
    return out;
}
// Tasks have a low priority and end after three days if nothing is said about it.
inline std::wstring TaskText(const std::wstring& program) {
    const std::wstring user = L"<UserId>" + UserSid() + L"</UserId>";
    return L"<?xml version=\"1.0\"?><Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
           L"<RegistrationInfo><Author>Furtheris</Author><Description>Starts Furtheris as soon as you sign in.</Description></RegistrationInfo>"
           L"<Triggers><LogonTrigger><Enabled>true</Enabled>" + user + L"</LogonTrigger></Triggers>"
           L"<Principals><Principal id=\"Author\">" + user + L"<LogonType>InteractiveToken</LogonType><RunLevel>LeastPrivilege</RunLevel></Principal></Principals>"
           L"<Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>"
           L"<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries><AllowHardTerminate>false</AllowHardTerminate>"
           L"<IdleSettings><StopOnIdleEnd>false</StopOnIdleEnd><RestartOnIdle>false</RestartOnIdle></IdleSettings>"
           L"<ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>4</Priority></Settings>"
           L"<Actions Context=\"Author\"><Exec><Command>" + ForXml(program) + L"</Command><Arguments>" + kLogon + L"</Arguments></Exec></Actions></Task>";
}

struct Text {
    BSTR text;
    explicit Text(const std::wstring& s) : text(SysAllocStringLen(s.data(), (UINT)s.size())) {}
    Text(const Text&) = delete;
    ~Text() { SysFreeString(text); }
    operator BSTR() const { return text; }
};

inline ComPtr<ITaskFolder> Tasks() {
    constexpr GUID scheduler{0x0F87369F, 0xA4E5, 0x4CFC, {0xBD, 0x3E, 0x73, 0xE6, 0x15, 0x45, 0x72, 0xDD}};
    constexpr GUID service{0x2FABA4C7, 0x4DA9, 0x4013, {0x96, 0x97, 0x20, 0xCC, 0x3F, 0xD4, 0x0F, 0x85}};
    ComPtr<ITaskService> tasks;
    ComPtr<ITaskFolder> folder;
    VARIANT none{};
    if (SUCCEEDED(CoCreateInstance(scheduler, nullptr, CLSCTX_INPROC_SERVER, service, (void**)tasks.GetAddressOf())) &&
        SUCCEEDED(tasks->Connect(none, none, none, none))) {
        tasks->GetFolder(Text(L"\\"), &folder);
    }
    return folder;
}
// Whether there's one for this program. One that was switched off by hand counts too.
inline bool HasTask(const std::wstring& program) {
    ComPtr<ITaskFolder> folder = Tasks();
    ComPtr<IRegisteredTask> task;
    BSTR text = nullptr;
    if (!folder || FAILED(folder->GetTask(Text(TaskName()), &task)) || !task || FAILED(task->get_Xml(&text)) || !text) {
        return false;
    }
    const bool same = StrStrIW(text, (L"<Command>" + ForXml(program) + L"</Command>").c_str()) && StrStrIW(text, kLogon);
    SysFreeString(text);
    return same;
}
inline bool AddTask(const std::wstring& program) {
    ComPtr<ITaskFolder> folder = Tasks();
    ComPtr<IRegisteredTask> task;
    VARIANT none{};
    const HRESULT hr = folder ? folder->RegisterTask(Text(TaskName()), Text(TaskText(program)), TASK_CREATE_OR_UPDATE, none, none, TASK_LOGON_INTERACTIVE_TOKEN, none, &task) : E_FAIL;
    if (FAILED(hr)) {
        Log(Format(L"No task to start at once: 0x%08X", hr));  // The list still starts us, later.
    }
    return SUCCEEDED(hr);
}
inline void RemoveTask() {
    if (ComPtr<ITaskFolder> folder = Tasks()) {
        folder->DeleteTask(Text(TaskName()), 0);
    }
}

// ---- Both ----

inline void Write(const std::wstring& program) {
    const std::wstring line = Line(program);
    RegSetKeyValueW(HKEY_CURRENT_USER, kKey, L"Furtheris", REG_SZ, line.c_str(), (DWORD)(line.size() + 1) * sizeof(WCHAR));
    if (!HasTask(program)) {
        AddTask(program);
    }
}
inline void Remove() {
    RegDeleteKeyValueW(HKEY_CURRENT_USER, kKey, L"Furtheris");
    RegDeleteKeyValueW(HKEY_CURRENT_USER, kKey, legacy::kName);
    RemoveTask();
}
inline std::wstring Listed(PCWSTR name = L"Furtheris") {
    WCHAR value[MAX_PATH + 40] = L"";
    DWORD size = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER, kKey, name, RRF_RT_REG_SZ, nullptr, value, &size) == ERROR_SUCCESS ? value : L"";
}
// Task Manager and the settings of Windows leave us in the list, and note there that we're off.
inline bool IsAllowed() {
    BYTE state[12]{};
    DWORD size = sizeof(state);
    return RegGetValueW(HKEY_CURRENT_USER, kApproved, L"Furtheris", RRF_RT_REG_BINARY, nullptr, state, &size) != ERROR_SUCCESS || !(state[0] & 1);
}
inline bool IsOn() { return lstrcmpiW(Listed().c_str(), Line(Own()).c_str()) == 0; }
inline void Set(bool on) {
    if (on) {
        Write(Own());
        RegDeleteKeyValueW(HKEY_CURRENT_USER, kApproved, L"Furtheris");
    } else {
        Remove();
    }
}

// A new version takes over from an older one.
inline void Update() {
    const bool was = !Listed(legacy::kName).empty();
    if (was) {
        RegDeleteKeyValueW(HKEY_CURRENT_USER, kKey, legacy::kName);
    }
    if (was || (!Listed().empty() && !IsOn())) {
        Write(Own());
    }
    // Text files that were set to open in the old one.
    constexpr PCWSTR opens = L"Software\\Classes\\Tafla.Text\\shell\\open\\command";
    DWORD size = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, opens, nullptr, RRF_RT_REG_SZ, nullptr, nullptr, &size) == ERROR_SUCCESS) {
        const std::wstring command = L"\"" + Own() + L"\" --notes \"%1\"";
        RegSetKeyValueW(HKEY_CURRENT_USER, opens, nullptr, REG_SZ, command.c_str(), (DWORD)(command.size() + 1) * sizeof(WCHAR));
    }
}

// How long ago the user signed in.
inline double SinceSignIn() {
    PWSTR data = nullptr;
    DWORD size = 0;
    double seconds = -1;
    if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION, WTSSessionInfo, &data, &size) && data && size >= sizeof(WTSINFOW)) {
        LARGE_INTEGER now;
        GetSystemTimeAsFileTime((FILETIME*)&now);
        seconds = (now.QuadPart - ((const WTSINFOW*)data)->LogonTime.QuadPart) / 1e7;
    }
    if (data) {
        WTSFreeMemory(data);
    }
    return seconds;
}

}  // namespace autostart
