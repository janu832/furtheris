// Work that Windows may do slowly, or with a question of its own: opening something,
// emptying the Recycle Bin. On a thread of its own, so that nothing on the screen waits.
#pragma once
#include <shellapi.h>

#include <functional>
#include <thread>

#include "base.h"

namespace away {

inline void Do(std::function<void()> work) {
    std::thread([work = std::move(work)] {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        work();
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
    }).detach();
}

inline void Open(const std::wstring& what, const std::wstring& arguments = L"") {
    Do([what, arguments] {
        SHELLEXECUTEINFOW info{sizeof(info)};
        info.fMask = SEE_MASK_NOASYNC;  // As the thread ends right after it.
        info.lpFile = what.c_str(), info.lpParameters = arguments.empty() ? nullptr : arguments.c_str();
        info.nShow = SW_SHOWNORMAL;
        if (!ShellExecuteExW(&info)) {
            Log(Format(L"Couldn't open %s: error %u", what.c_str(), GetLastError()));
        }
    });
}

}  // namespace away
