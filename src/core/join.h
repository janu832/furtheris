// Waiting for a thread that may be asking one of our windows something, like what it's
// called. Only who made the window can answer, so it still does while it waits.
#pragma once
#include <thread>

#include "base.h"

inline void JoinThread(std::thread& thread) {
    if (!thread.joinable()) {
        return;
    }
    HANDLE handle = (HANDLE)thread.native_handle();
    while (MsgWaitForMultipleObjects(1, &handle, FALSE, INFINITE, QS_SENDMESSAGE) == WAIT_OBJECT_0 + 1) {
        MSG msg;
        PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
    }
    thread.join();
}
