// When Furtheris ends, its windows of files would stay without it. Each opens the
// same folder in File Explorer then, and goes away.
#pragma once
#include "system_dialog.h"

namespace handback {

inline constexpr PCWSTR kWindows = L"FurtherisFiles";
// Exists while another Furtheris takes over: that one shows our windows again.
inline constexpr PCWSTR kReplacing = L"Local\\FurtherisReplacing";

// Sent to a window of files.
inline UINT Message() {
    static const UINT message = RegisterWindowMessageW(L"FurtherisFilesToWindows");
    return message;
}

// Whether another one runs, or is about to. That one lets go of the first name only
// after it has the second, so there's no moment without any if they're asked in this order.
inline bool IsReplaced() {
    for (PCWSTR name : {kReplacing, L"Local\\FurtherisRunning"}) {
        if (const HANDLE other = OpenMutexW(SYNCHRONIZE, FALSE, name)) {
            CloseHandle(other);
            return true;
        }
    }
    return false;
}

inline void All() {
    // Nothing is opened while Windows ends.
    if (g_film || GetSystemMetrics(SM_SHUTTINGDOWN)) {
        return;
    }
    // The dialogs that our pickers were shown for have to be there again first.
    dialogs::UnhideAll();
    std::vector<HWND> windows;
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, kWindows, nullptr));) {
        windows.push_back(w);
    }
    AllowSetForegroundWindow(ASFW_ANY);
    // The one in front comes last, so that it's in front again.
    for (size_t i = windows.size(); i-- > 0;) {
        PostMessageW(windows[i], Message(), 0, 0);
    }
}

}  // namespace handback
