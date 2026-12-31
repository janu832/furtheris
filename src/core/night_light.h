// The night light of Windows: whether it's on, how warm it is, and when it comes
// by itself. Windows keeps that in two values of the registry, written like Bond's
// "compact binary", and does what they say as soon as they change. Nothing of it
// is documented. What we don't know in there stays as it was.
#pragma once
#include "base.h"

namespace night_light {

enum Plan { kNever, kSun, kTimes };  // Sun: from sunset to sunrise, for which Windows needs the location.

struct State {
    bool on = false;
    float warmth = 0.47f;  // 0 = like by day, 1 = the warmest.
    Plan plan = kNever;
    int from = 21 * 60, to = 7 * 60;  // Of kTimes, in minutes after midnight.
    int sunset = -1, sunrise = -1;    // What Windows found out, or -1.
    bool operator==(const State&) const = default;
};

inline constexpr int kCold = 6500, kWarm = 1200;  // Kelvin.

using Bytes = std::vector<BYTE>;

// One field: its number, its type and what's written for it.
struct Field {
    int id = 0, type = 0;
    Bytes data;
};
namespace bond {
enum { kStop = 0, kBool = 2, kByte = 3, kLong64 = 6, kStruct = 10, kList = 11, kInt8 = 14, kInt16 = 15, kInt32 = 16, kInt64 = 17 };

struct Reader {
    const Bytes& from;
    size_t at = 0;
    bool good = true;
    BYTE Next() {
        if (at >= from.size()) {
            good = false;
            return 0;
        }
        return from[at++];
    }
    unsigned long long Number() {
        unsigned long long value = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            const BYTE b = Next();
            value |= (unsigned long long)(b & 127) << shift;
            if (!(b & 128)) {
                break;
            }
        }
        return value;
    }
    // Returns whether there was one, and not the end of the struct.
    bool Head(int& id, int& type) {
        const BYTE b = Next();
        type = b & 31, id = b >> 5;
        if (id == 6) {
            id = Next();
        } else if (id == 7) {
            id = Next();
            id |= Next() << 8;
        }
        return good && type > 1;
    }
    void Skip(int type, int deep = 0) {
        switch (type) {
            case kBool: case kByte: case kInt8: Next(); break;
            case 4: case 5: case kLong64: case kInt16: case kInt32: case kInt64: Number(); break;
            case kStruct:
                for (int id, inner; good && Head(id, inner);) {
                    deep > 8 ? void(good = false) : Skip(inner, deep + 1);
                }
                break;
            case kList: {
                const int inner = Next() & 31;
                for (unsigned long long n = Number(); n && good; n--) {
                    deep > 8 ? void(good = false) : Skip(inner, deep + 1);
                }
                break;
            }
            default: good = false;  // Nothing that's ever there.
        }
    }
};
inline void Number(Bytes& to, unsigned long long value) {
    for (; value > 127; value >>= 7) {
        to.push_back((BYTE)(value | 128));
    }
    to.push_back((BYTE)value);
}
inline Bytes Signed(long long value) {
    Bytes data;
    Number(data, (unsigned long long)value << 1 ^ (unsigned long long)(value >> 63));
    return data;
}
inline long long SignedOf(const Bytes& data) {
    Reader r{data};
    const unsigned long long n = r.Number();
    return (long long)(n >> 1) ^ -(long long)(n & 1);
}
}  // namespace bond

// What Windows has written, without what's around it. `time` is when, and has to grow.
struct Record {
    std::vector<Field> fields;
    unsigned long long time = 0;

    const Field* Find(int id) const {
        for (const Field& f : fields) {
            if (f.id == id) {
                return &f;
            }
        }
        return nullptr;
    }
    void Erase(int id) {
        std::erase_if(fields, [&](const Field& f) { return f.id == id; });
    }
    void Set(int id, int type, Bytes data) {
        auto at = std::find_if(fields.begin(), fields.end(), [&](const Field& f) { return f.id >= id; });
        if (at != fields.end() && at->id == id) {
            at->type = type, at->data = std::move(data);
        } else {
            fields.insert(at, {id, type, std::move(data)});
        }
    }

    bool Read(const Bytes& all) {
        // The one around it: { 0: { 0: true }, 1: { 0: time, 1: { 1: [what's in it] } } }
        static constexpr BYTE head[] = {0x43, 0x42, 1, 0, 0x0A, 2, 1, 0, 0x2A, 6};
        if (all.size() < sizeof(head) || memcmp(all.data(), head, sizeof(head)) != 0) {
            return false;
        }
        bond::Reader r{all, sizeof(head)};
        time = r.Number();
        if (r.Next() != 0x2A || r.Next() != 0x2B || r.Next() != 0x0E) {
            return false;
        }
        const size_t size = (size_t)r.Number(), at = r.at;
        if (!r.good || size < 5 || size > all.size() - at || memcmp(all.data() + at, head, 4) != 0) {
            return false;
        }
        const Bytes inner(all.begin() + at, all.begin() + at + size);
        bond::Reader in{inner, 4};
        fields.clear();
        for (int id, type; in.Head(id, type);) {
            const size_t from = in.at;
            in.Skip(type);
            if (!in.good) {
                return false;
            }
            fields.push_back({id, type, Bytes(inner.begin() + from, inner.begin() + in.at)});
        }
        return in.good;
    }
    Bytes Write(unsigned long long now) const {
        Bytes inner{0x43, 0x42, 1, 0};
        for (const Field& f : fields) {
            if (f.id < 6) {
                inner.push_back((BYTE)(f.id << 5 | f.type));
            } else if (f.id < 256) {
                inner.push_back((BYTE)(6 << 5 | f.type)), inner.push_back((BYTE)f.id);
            } else {
                inner.push_back((BYTE)(7 << 5 | f.type)), inner.push_back((BYTE)f.id), inner.push_back((BYTE)(f.id >> 8));
            }
            inner.insert(inner.end(), f.data.begin(), f.data.end());
        }
        inner.push_back(0);
        Bytes all{0x43, 0x42, 1, 0, 0x0A, 2, 1, 0, 0x2A, 6};
        bond::Number(all, std::max(now, time + 2));  // Windows takes back what isn't newer.
        all.insert(all.end(), {0x2A, 0x2B, 0x0E});
        bond::Number(all, inner.size());
        all.insert(all.end(), inner.begin(), inner.end());
        all.insert(all.end(), {0, 0, 0});
        return all;
    }
};

// ---- What's in them ----

enum { kActive = 0, kCause = 10, kChanged = 20 };                                                            // Of the state.
enum { kPlanned = 0, kBySun = 10, kFrom = 20, kTo = 30, kKelvin = 40, kSunset = 50, kSunrise = 60, kPreview = 70 };  // Of the settings.

inline Bytes Clock(int minutes) {
    Bytes data;
    if (minutes / 60 % 24) {
        data.push_back(0x0E), data.push_back((BYTE)(minutes / 60 % 24));
    }
    if (minutes % 60) {
        data.push_back(0x2E), data.push_back((BYTE)(minutes % 60));
    }
    data.push_back(0);
    return data;
}
inline int MinutesOf(const Field* field) {
    if (!field || field->type != bond::kStruct) {
        return 0;
    }
    bond::Reader r{field->data};
    int minutes = 0;
    for (int id, type; r.Head(id, type);) {
        if (type != bond::kInt8) {
            r.Skip(type);
            continue;
        }
        const int value = r.Next();
        minutes += id == 0 ? std::min(value, 23) * 60 : id == 1 ? std::min(value, 59) : 0;
    }
    return minutes;
}
inline int KelvinOf(float warmth) { return (int)std::lround(kCold - (kCold - kWarm) * std::clamp(warmth, 0.0f, 1.0f)); }

inline State Understand(const Record& state, const Record& settings) {
    State s;
    s.on = state.Find(kActive) != nullptr;
    const Field *planned = settings.Find(kPlanned), *sun = settings.Find(kBySun);
    const bool bySun = !sun || sun->data != Bytes{0};
    s.plan = !planned || planned->data == Bytes{0} ? kNever : bySun ? kSun : kTimes;
    if (settings.Find(kFrom) || settings.Find(kTo)) {
        const int from = MinutesOf(settings.Find(kFrom)), to = MinutesOf(settings.Find(kTo));
        if (from != to) {
            s.from = from, s.to = to;
        }
    }
    if (const Field* kelvin = settings.Find(kKelvin)) {
        s.warmth = std::clamp((kCold - (float)bond::SignedOf(kelvin->data)) / (kCold - kWarm), 0.0f, 1.0f);
    }
    if (const int set = MinutesOf(settings.Find(kSunset)), rise = MinutesOf(settings.Find(kSunrise)); set != rise) {
        s.sunset = set, s.sunrise = rise;
    }
    return s;
}

// ---- The registry ----

inline constexpr wchar_t kStateKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\CloudStore\\Store\\DefaultAccount\\Current\\default$windows.data.bluelightreduction.bluelightreductionstate\\windows.data.bluelightreduction.bluelightreductionstate";
inline constexpr wchar_t kSettingsKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\CloudStore\\Store\\DefaultAccount\\Current\\default$windows.data.bluelightreduction.settings\\windows.data.bluelightreduction.settings";

// 0 = not there yet, which is fine, -1 = there but not to be understood, so it's left alone.
inline int Load(PCWSTR key, Record& record) {
    BYTE data[1024];
    DWORD size = sizeof(data);
    const LSTATUS error = RegGetValueW(HKEY_CURRENT_USER, key, L"Data", RRF_RT_REG_BINARY, nullptr, data, &size);
    if (error == ERROR_FILE_NOT_FOUND) {
        return 0;
    }
    return error == ERROR_SUCCESS && record.Read(Bytes(data, data + size)) ? 1 : -1;
}
inline bool Save(PCWSTR key, const Record& record) {
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    const unsigned long long ticks = (unsigned long long)now.dwHighDateTime << 32 | now.dwLowDateTime;
    const Bytes data = record.Write(ticks / 10000000 - 11644473600ull);
    const LSTATUS error = RegSetKeyValueW(HKEY_CURRENT_USER, key, L"Data", REG_BINARY, data.data(), (DWORD)data.size());
    if (error != ERROR_SUCCESS) {
        Log(Format(L"Night light: %d", (int)error));
    }
    return error == ERROR_SUCCESS;
}

// Whether we understand what this Windows has. Without it nothing can be changed.
inline bool IsThere() {
    Record state, settings;
    return Load(kStateKey, state) >= 0 && Load(kSettingsKey, settings) >= 0;
}
inline State Get() {
    Record state, settings;
    if (Load(kStateKey, state) < 0 || Load(kSettingsKey, settings) < 0) {
        return {};
    }
    return Understand(state, settings);
}
inline bool Set(bool on) {
    Record state;
    if (Load(kStateKey, state) < 0) {
        return false;
    }
    if (on) {
        state.Set(kActive, bond::kInt32, {0});
    } else {
        state.Erase(kActive);
    }
    state.Set(kCause, bond::kInt32, bond::Signed(1));  // By hand, and not because it's evening.
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    Bytes when;
    bond::Number(when, (unsigned long long)now.dwHighDateTime << 32 | now.dwLowDateTime);
    state.Set(kChanged, bond::kLong64, std::move(when));
    return Save(kStateKey, state);
}
// `pulling` while the slider is held: then it's shown at once, also when it's off by day.
// It has to be called once more without it, or it would stay like that.
inline bool SetWarmth(float warmth, bool pulling = false) {
    Record settings;
    if (Load(kSettingsKey, settings) < 0) {
        return false;
    }
    settings.Set(kKelvin, bond::kInt16, bond::Signed(KelvinOf(warmth)));
    if (pulling) {
        settings.Set(kPreview, bond::kBool, {1});
    } else {
        settings.Erase(kPreview);
    }
    return Save(kSettingsKey, settings);
}
// Windows may turn it on or off right after that, if it's time for it.
inline bool SetPlan(Plan plan, int from, int to) {
    Record settings;
    if (Load(kSettingsKey, settings) < 0) {
        return false;
    }
    settings.Erase(kPreview);
    if (plan == kNever) {
        settings.Erase(kPlanned);
    } else {
        settings.Set(kPlanned, bond::kBool, {1});
        if (plan == kSun) {
            settings.Erase(kBySun);
        } else {
            settings.Set(kBySun, bond::kBool, {0});
        }
    }
    settings.Set(kFrom, bond::kStruct, Clock(from));
    settings.Set(kTo, bond::kStruct, Clock(to));
    return Save(kSettingsKey, settings);
}
// Without the location Windows falls back to the times.
inline bool KnowsSun() {
    constexpr PCWSTR key = L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\location";
    for (HKEY root : {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER}) {
        wchar_t value[16] = L"";
        DWORD size = sizeof(value);
        if (RegGetValueW(root, key, L"Value", RRF_RT_REG_SZ, nullptr, value, &size) == ERROR_SUCCESS && _wcsicmp(value, L"Allow") != 0) {
            return false;
        }
    }
    return true;
}

}  // namespace night_light
