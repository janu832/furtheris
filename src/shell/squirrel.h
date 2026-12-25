// Apps that update themselves with Squirrel, like Discord: each version is in a
// folder of its own ("app-1.0.9275"), and the one before gets deleted. So they're
// known by the folder above, and started by what's in it.
#pragma once
#include "../core/base.h"

#include <shlwapi.h>

namespace squirrel {

struct App {
    std::wstring home, version, name;  // "…\Discord\", "app-1.0.9275", "Discord.exe".
};

// Only by what the path looks like.
inline bool Split(const std::wstring& path, App& app) {
    const size_t end = path.rfind(L'\\');
    const size_t start = end == std::wstring::npos || end == 0 ? end : path.rfind(L'\\', end - 1);
    if (start == std::wstring::npos || path.size() < 5 || _wcsicmp(path.c_str() + path.size() - 4, L".exe") != 0) {
        return false;
    }
    app = {path.substr(0, start + 1), path.substr(start + 1, end - start - 1), path.substr(end + 1)};
    return app.version.size() > 4 && _wcsnicmp(app.version.c_str(), L"app-", 4) == 0 && iswdigit(app.version[4]);
}
inline bool Is(const std::wstring& path, App& app) { return Split(path, app) && PathFileExistsW((app.home + L"Update.exe").c_str()); }

// The same app in the newest version that's there.
inline std::wstring Newest(const std::wstring& path) {
    App app;
    if (!Is(path, app)) {
        return path;
    }
    std::wstring best;
    WIN32_FIND_DATAW found;
    const HANDLE find = FindFirstFileW((app.home + L"app-*").c_str(), &found);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = found.cFileName;
            if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && (best.empty() || StrCmpLogicalW(name.c_str(), best.c_str()) > 0) &&
                PathFileExistsW((app.home + name + L"\\" + app.name).c_str())) {
                best = name;
            }
        } while (FindNextFileW(find, &found));
        FindClose(find);
    }
    return best.empty() ? path : app.home + best + L"\\" + app.name;
}

}  // namespace squirrel
