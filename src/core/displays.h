// Which screens show what: the same, more room, or only one of them. Like Win+P.
#pragma once
#include "base.h"

namespace displays {

enum Mode { kUnknown, kOnly, kDuplicate, kExtend, kSecond };

struct State {
    int count = 0;  // Screens that are connected, also those that are off.
    Mode mode = kUnknown;
    std::vector<std::wstring> names;
    bool operator==(const State&) const = default;
};

inline bool Ask(UINT32 what, std::vector<DISPLAYCONFIG_PATH_INFO>& paths, DISPLAYCONFIG_TOPOLOGY_ID* topology) {
    for (int i = 0; i < 4; i++) {  // They can change in between.
        UINT32 n = 0, m = 0;
        if (GetDisplayConfigBufferSizes(what, &n, &m) != ERROR_SUCCESS) {
            return false;
        }
        paths.resize(n);
        std::vector<DISPLAYCONFIG_MODE_INFO> modes(m);
        const LONG error = QueryDisplayConfig(what, &n, paths.data(), &m, modes.data(), topology);
        if (error == ERROR_SUCCESS) {
            paths.resize(n);
            return true;
        }
        if (error != ERROR_INSUFFICIENT_BUFFER) {
            return false;
        }
    }
    return false;
}

// Takes a few milliseconds.
inline State Get() {
    State s;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    if (Ask(QDC_ALL_PATHS, paths, nullptr)) {
        std::vector<std::pair<long long, UINT32>> seen;
        for (const auto& path : paths) {
            const auto& target = path.targetInfo;
            const std::pair<long long, UINT32> id{(long long)target.adapterId.HighPart << 32 | target.adapterId.LowPart, target.id};
            if (!target.targetAvailable || std::find(seen.begin(), seen.end(), id) != seen.end()) {
                continue;
            }
            seen.push_back(id);
            DISPLAYCONFIG_TARGET_DEVICE_NAME name{};
            name.header = {DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME, sizeof(name), target.adapterId, target.id};
            s.names.push_back(DisplayConfigGetDeviceInfo(&name.header) == ERROR_SUCCESS ? name.monitorFriendlyDeviceName : L"");
        }
        s.count = (int)seen.size();
    }
    DISPLAYCONFIG_TOPOLOGY_ID topology{};
    if (Ask(QDC_DATABASE_CURRENT, paths, &topology)) {
        s.mode = topology == DISPLAYCONFIG_TOPOLOGY_INTERNAL ? kOnly : topology == DISPLAYCONFIG_TOPOLOGY_CLONE ? kDuplicate : topology == DISPLAYCONFIG_TOPOLOGY_EXTEND ? kExtend : topology == DISPLAYCONFIG_TOPOLOGY_EXTERNAL ? kSecond : kUnknown;
    }
    return s;
}

// It takes a second or two, so not on the thread of a window.
inline bool Set(Mode mode) {
    const UINT32 what = mode == kOnly ? SDC_TOPOLOGY_INTERNAL : mode == kDuplicate ? SDC_TOPOLOGY_CLONE : mode == kExtend ? SDC_TOPOLOGY_EXTEND : mode == kSecond ? SDC_TOPOLOGY_EXTERNAL : 0;
    const LONG error = what ? SetDisplayConfig(0, nullptr, 0, nullptr, SDC_APPLY | what) : ERROR_INVALID_PARAMETER;
    Log(Format(L"Screens: %d, %d", mode, (int)error));
    return error == ERROR_SUCCESS;
}

}  // namespace displays
