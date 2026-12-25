// What Furtheris and its part inside of another app both know.
#pragma once
#include <windows.h>

#include <string>

namespace inside {

// {6E0B3E0A-3B53-4C7E-9C1B-5D1B7A6F2C41}
inline constexpr GUID kTap{0x6e0b3e0a, 0x3b53, 0x4c7e, {0x9c, 0x1b, 0x5d, 0x1b, 0x7a, 0x6f, 0x2c, 0x41}};

// Exists while we're in the process. Set, everything goes back to normal.
// Furtheris holds this mutex as long as it runs.
inline constexpr PCWSTR kHere = L"Local\\FurtherisIsHere";

inline std::wstring StopName(DWORD pid) {
    return L"Local\\FurtherisInsideStop-" + std::to_wstring(pid);
}

// After that, our look comes back.
inline std::wstring GoName(DWORD pid) {
    return L"Local\\FurtherisInsideGo-" + std::to_wstring(pid);
}

// Tells which build of our part is inside, by the name of its file.
inline std::wstring BuildName(DWORD pid, const std::wstring& file) {
    const std::wstring name = file.substr(file.find_last_of(L'\\') + 1);
    return L"Local\\FurtherisInsideBuild-" + std::to_wstring(pid) + L"-" + name.substr(0, name.find(L'.'));
}

// A new window that's held back until it has our look. That takes a moment.
inline constexpr PCWSTR kVeiled = L"FurtherisVeiled";

}  // namespace inside
