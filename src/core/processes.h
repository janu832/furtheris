// What runs, and how much of the PC it takes. All of it comes in one answer from
// Windows, also for programs that can't be opened.
#pragma once
#include <map>

#include "base.h"

namespace processes {

struct One {
    DWORD pid = 0, parent = 0;
    std::wstring name;
    long long created = 0;
    long long cpu = 0;        // How long it has worked, in 100 ns.
    long long memory = 0;     // That's only its own, like in the task manager.
    long long read = 0, written = 0;
    DWORD threads = 0;
    // Since the last time.
    float percent = 0;        // Of the whole processor.
    float disk = 0;           // Bytes per second.
};

inline std::vector<One> List() {
    struct Info {
        ULONG next, threads;
        LARGE_INTEGER privateSet;
        ULONG faults, threadsPeak;
        ULONGLONG cycles;
        LARGE_INTEGER created, user, kernel;
        USHORT nameLength, nameMost;
        PWSTR name;
        LONG priority;
        HANDLE pid, parent;
        ULONG handles, session;
        ULONG_PTR key;
        SIZE_T virtualPeak, virtualSize;
        ULONG pageFaults;
        SIZE_T setPeak, set, poolPagedPeak, poolPaged, poolPeak, pool, pagefile, pagefilePeak, privatePages;
        LARGE_INTEGER reads, writes, others, readBytes, writeBytes, otherBytes;
    };
    static const auto query = (LONG(WINAPI*)(int, void*, ULONG, ULONG*))(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation");
    std::vector<One> all;
    std::vector<BYTE> data(1 << 19);
    ULONG size = 0;
    LONG status = -1;
    for (int i = 0; query && i < 6 && (status = query(5, data.data(), (ULONG)data.size(), &size)) < 0; i++) {
        data.resize(std::max<size_t>(data.size() * 2, size + 65536));
    }
    if (status < 0) {
        return all;
    }
    for (size_t at = 0; at + sizeof(Info) <= data.size();) {
        Info info;
        memcpy(&info, data.data() + at, sizeof(info));
        One one;
        one.pid = (DWORD)(ULONG_PTR)info.pid, one.parent = (DWORD)(ULONG_PTR)info.parent;
        one.name = info.name ? std::wstring(info.name, info.nameLength / sizeof(wchar_t)) : L"System";
        one.created = info.created.QuadPart;
        one.cpu = info.user.QuadPart + info.kernel.QuadPart;
        one.memory = info.privateSet.QuadPart ? info.privateSet.QuadPart : (long long)info.set;
        one.read = info.readBytes.QuadPart, one.written = info.writeBytes.QuadPart;
        one.threads = info.threads;
        if (one.pid) {  // Not what isn't used.
            if (!g_film || film::IsPlain(one.name)) {
                all.push_back(std::move(one));
            }
        }
        if (!info.next) {
            break;
        }
        at += info.next;
    }
    return all;
}

// How busy all of the PC is.
class Load {
   public:
    float cpu = 0, memory = 0;  // 0..1.
    long long used = 0, total = 0;

    void Look() {
        FILETIME idle, kernel, user;
        auto number = [](const FILETIME& t) { return (long long)t.dwHighDateTime << 32 | t.dwLowDateTime; };
        if (GetSystemTimes(&idle, &kernel, &user)) {
            const long long i = number(idle), all = number(kernel) + number(user);
            if (m_all && all > m_all) {
                cpu = std::clamp(1 - (float)(i - m_idle) / (all - m_all), 0.0f, 1.0f);
            }
            m_idle = i, m_all = all;
        }
        MEMORYSTATUSEX status{};
        status.dwLength = sizeof(status);
        if (GlobalMemoryStatusEx(&status)) {
            total = (long long)status.ullTotalPhys, used = total - (long long)status.ullAvailPhys;
            memory = total ? (float)((double)used / total) : 0;
        }
    }

   private:
    long long m_idle = 0, m_all = 0;
};

// The list with what has changed since the last time.
class Watch {
   public:
    std::vector<One> all;
    Load load;

    void Look() {
        const double now = Seconds();
        std::vector<One> next = List();
        load.Look();
        SYSTEM_INFO info;
        GetSystemInfo(&info);
        const double passed = (now - m_at) * std::max<DWORD>(1, info.dwNumberOfProcessors) * 1e7;
        for (One& one : next) {
            const auto was = m_was.find(one.pid);
            if (m_at && was != m_was.end() && was->second.created == one.created) {
                one.percent = std::clamp((float)((one.cpu - was->second.cpu) / passed * 100), 0.0f, 100.0f);
                one.disk = std::max(0.0f, (float)((one.read + one.written - was->second.io) / (now - m_at)));
            }
        }
        m_was.clear();
        for (const One& one : next) {
            m_was[one.pid] = {one.created, one.cpu, one.read + one.written};
        }
        m_at = now;
        all = std::move(next);
    }

   private:
    struct Was {
        long long created, cpu, io;
    };
    std::map<DWORD, Was> m_was;
    double m_at = 0;
};

}  // namespace processes
