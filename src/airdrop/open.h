// Asks the shell to open its AirDrop window, with files that are to be sent.
#pragma once
#include "../core/base.h"

namespace airdrop {

inline constexpr ULONG_PTR kOpenFiles = 0x41445250;  // Of a WM_COPYDATA. One path in each line.

inline bool OpenWindow(const std::vector<std::wstring>& paths) {
    const HWND dock = FindWindowW(L"FurtherisDock", nullptr);
    if (!dock) {
        return false;
    }
    std::wstring lines;
    for (auto& path : paths) {
        lines += path + L"\n";
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(dock, &pid);
    AllowSetForegroundWindow(pid);
    COPYDATASTRUCT data{kOpenFiles, (DWORD)(lines.size() * sizeof(wchar_t)), lines.data()};
    DWORD_PTR result = 0;
    return SendMessageTimeoutW(dock, WM_COPYDATA, 0, (LPARAM)&data, SMTO_ABORTIFHUNG, 3000, &result) && result;
}
inline std::vector<std::wstring> PathsOf(const COPYDATASTRUCT& data) {
    const std::wstring lines((const wchar_t*)data.lpData, data.cbData / sizeof(wchar_t));
    std::vector<std::wstring> paths;
    for (size_t at = 0, end; at < lines.size(); at = end + 1) {
        end = std::min(lines.find(L'\n', at), lines.size());
        if (end > at) {
            paths.push_back(lines.substr(at, end - at));
        }
    }
    return paths;
}

}  // namespace airdrop
