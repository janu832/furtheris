// How much memory all of Furtheris takes, like Task Manager counts it.
#pragma once
#include <psapi.h>

#include "base.h"

namespace memory {

inline size_t Of(HANDLE process) {
    // The newest version of this structure, which older headers don't have.
    struct Counters {
        PROCESS_MEMORY_COUNTERS_EX old;
        SIZE_T PrivateWorkingSetSize;
        ULONG64 SharedCommitUsage;
    } counters{};
    counters.old.cb = sizeof(counters);
    if (K32GetProcessMemoryInfo(process, (PROCESS_MEMORY_COUNTERS*)&counters, sizeof(counters)) && counters.PrivateWorkingSetSize) {
        return counters.PrivateWorkingSetSize;
    }
    PROCESS_MEMORY_COUNTERS_EX plain{};
    plain.cb = sizeof(plain);
    return K32GetProcessMemoryInfo(process, (PROCESS_MEMORY_COUNTERS*)&plain, sizeof(plain)) ? plain.PrivateUsage : 0;
}

// Of every process that was started from the same file.
inline size_t OfFurtheris() {
    WCHAR own[MAX_PATH] = L"", other[MAX_PATH];
    GetModuleFileNameW(nullptr, own, MAX_PATH);
    std::vector<DWORD> ids(4096);
    DWORD bytes = 0;
    size_t sum = 0;
    if (!K32EnumProcesses(ids.data(), (DWORD)(ids.size() * sizeof(DWORD)), &bytes)) {
        return Of(GetCurrentProcess());
    }
    for (DWORD i = 0; i < bytes / sizeof(DWORD); i++) {
        if (HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, ids[i])) {
            DWORD size = MAX_PATH;
            if (QueryFullProcessImageNameW(process, 0, other, &size) && lstrcmpiW(own, other) == 0) {
                sum += Of(process);
            }
            CloseHandle(process);
        }
    }
    return sum ? sum : Of(GetCurrentProcess());
}

}  // namespace memory
