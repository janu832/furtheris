// Packed files: opened into a folder next to them, and made. ZIP is done here. For
// other kinds there's tar, which Windows has had for years and which knows more
// than its name says.
#pragma once
#include <thread>

#include "../shell/search_model.h"
#include "file_ops.h"
#include "zip.h"

namespace archives {

inline bool Is(const std::wstring& name) {
    const std::wstring low = search::Plain(name);
    for (PCWSTR end : {L".zip", L".7z", L".rar", L".tar", L".gz", L".tgz", L".bz2", L".tbz", L".xz", L".txz", L".zst"}) {
        if (low.ends_with(end)) {
            return true;
        }
    }
    return false;
}
// "photos.tar.gz" is of "photos".
inline std::wstring Stem(std::wstring name) {
    const size_t dot = name.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0) {
        name.resize(dot);
    }
    if (name.size() > 4 && _wcsicmp(name.c_str() + name.size() - 4, L".tar") == 0) {
        name.resize(name.size() - 4);
    }
    return name;
}

inline DWORD Run(const std::wstring& arguments, const std::wstring& folder) {
    WCHAR system[MAX_PATH] = L"";
    GetSystemDirectoryW(system, ARRAYSIZE(system));
    std::wstring command = L"\"" + std::wstring(system) + L"\\tar.exe\" " + arguments;
    STARTUPINFOW start{};
    start.cb = sizeof(start);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, folder.c_str(), &start, &process)) {
        return GetLastError();
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return code;
}
inline bool IsPlain(const std::wstring& text) {
    BOOL lost = FALSE;
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, text.c_str(), -1, nullptr, 0, nullptr, &lost);
    return !lost;
}
inline std::wstring Quoted(const std::wstring& path) { return L"\"" + path + (path.ends_with(L'\\') ? L"\\\"" : L"\""); }

// Nothing that's there is ever written over. A single folder or file inside
// doesn't get another folder around it.
inline HRESULT Unpack(const std::wstring& path, std::wstring& made) {
    const std::wstring folder = files::ParentOf(path), into = files::Join(folder, files::FreeName(folder, Stem(files::NameOf(path))));
    if (!CreateDirectoryW(into.c_str(), nullptr)) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    HRESULT hr = E_FAIL;
    if (zip::Reader reader(path); reader.ok) {
        hr = reader.Unpack(into);
    } else {
        // It only knows letters of the system's language in names of files.
        WCHAR low[1024] = L"", lowInto[1024] = L"";
        GetShortPathNameW(path.c_str(), low, ARRAYSIZE(low)), GetShortPathNameW(into.c_str(), lowInto, ARRAYSIZE(lowInto));
        const bool plain = IsPlain(path) && IsPlain(into);
        hr = Run(L"-xf " + Quoted(plain ? path : low) + L" -C " + Quoted(plain ? into : lowInto), folder) ? E_FAIL : S_OK;
    }
    std::vector<std::wstring> inside;
    files::Each(into, [&](const WIN32_FIND_DATAW& data) {
        inside.push_back(data.cFileName);
        return inside.size() < 2;
    });
    if (inside.empty()) {
        RemoveDirectoryW(into.c_str());
        return hr;
    }
    made = into;
    if (inside.size() == 1) {
        // First under a name of its own, as it may have the name of its folder.
        const std::wstring aside = files::Join(folder, files::FreeName(folder, L"~" + inside[0])), from = files::Join(into, inside[0]);
        if (MoveFileW(from.c_str(), aside.c_str())) {
            RemoveDirectoryW(into.c_str());
            const std::wstring to = files::Join(folder, files::FreeName(folder, inside[0]));
            made = MoveFileW(aside.c_str(), to.c_str()) ? to : aside;
        }
    }
    return hr;
}
inline HRESULT Pack(const std::vector<std::wstring>& paths, PCWSTR name, std::wstring& made) {
    const std::wstring folder = files::ParentOf(paths[0]);
    const std::wstring base = paths.size() == 1 ? files::NameOf(paths[0]) : std::wstring(name);
    made = files::Join(folder, files::FreeName(folder, base + L".zip"));
    bool ok = false;
    {
        zip::Writer writer(made);
        ok = writer && std::all_of(paths.begin(), paths.end(), [&](auto& path) { return writer.Add(path, files::NameOf(path)); }) && writer.Finish();
    }
    if (!ok) {
        DeleteFileW(made.c_str());
        made.clear();
        return E_FAIL;
    }
    return S_OK;
}

// On a thread of its own. The window gets the result like that of other jobs.
inline void Start(std::vector<std::wstring> paths, bool unpack, std::wstring name, HWND window, UINT message) {
    std::thread([=] {
        auto result = std::make_unique<FileResult>();
        for (size_t i = 0; i < (unpack ? paths.size() : 1); i++) {
            std::wstring made;
            const HRESULT hr = unpack ? Unpack(paths[i], made) : Pack(paths, name.c_str(), made);
            result->hr = FAILED(hr) ? hr : result->hr;
            if (!made.empty()) {
                result->created.push_back(made);
            }
        }
        if (PostMessageW(window, message, 0, (LPARAM)result.get())) {
            result.release();
        }
    }).detach();
}

}  // namespace archives
