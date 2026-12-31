// Folders and files: reading, sorting, searching. No windows here.
#pragma once
#include "../core/lang.h"

#include <propkey.h>
#include <shlwapi.h>
#include <shobjidl.h>

#include <functional>

struct FileEntry {
    std::wstring name;  // As it's shown.
    std::wstring path;
    bool folder = false, hidden = false, drive = false;
    unsigned long long size = 0;
    FILETIME time{};   // When it was changed.
    FILETIME added{};  // When it was changed or came here, the later of both.
    std::vector<BYTE> id;  // Only in the bin: what Windows knows it by. `from` is where it was.
    std::wstring from;
    unsigned long long total = 0, free = 0;  // Of a drive.

    std::wstring Extension() const {
        const size_t dot = name.find_last_of(L'.');
        std::wstring e = folder || dot == std::wstring::npos || dot == 0 ? L"" : name.substr(dot + 1);
        CharLowerBuffW(e.data(), (DWORD)e.size());
        return e;
    }
};

enum class SortBy { Name, Time, Type, Size };

namespace files {

inline constexpr PCWSTR kHome = L"furtheris:home";  // All drives.
inline constexpr PCWSTR kBin = L"furtheris:bin";    // The recycle bin.

inline bool IsReal(const std::wstring& path) { return !path.starts_with(L"furtheris:"); }

inline std::wstring Join(const std::wstring& folder, const std::wstring& name) {
    return folder + (folder.ends_with(L'\\') ? L"" : L"\\") + name;
}

inline std::wstring NameOf(const std::wstring& path) {
    if (path == kHome) {
        return T(L"Ten komputer");
    }
    if (path == kBin) {
        return T(L"Kosz");
    }
    std::wstring p = path;
    while (p.size() > 3 && p.back() == L'\\') {
        p.pop_back();
    }
    const size_t at = p.find_last_of(L'\\');
    return at == std::wstring::npos || at + 1 == p.size() ? p : p.substr(at + 1);
}

inline std::wstring ParentOf(std::wstring path) {
    if (!IsReal(path)) {
        return L"";
    }
    while (path.size() > 3 && path.back() == L'\\') {
        path.pop_back();
    }
    if (path.size() <= 3) {
        return kHome;  // C:\ is in there.
    }
    const size_t at = path.find_last_of(L'\\');
    if (path.starts_with(L"\\\\") && (at <= 2 || path.find(L'\\', 2) == at)) {
        return kHome;  // \\server\share
    }
    return at == 2 ? path.substr(0, 3) : path.substr(0, at);
}

// What File Explorer has to be started with to show the same. `chosen` may be empty.
inline std::wstring ForExplorer(const std::wstring& folder, const std::wstring& chosen) {
    if (!IsReal(folder)) {
        return folder == kBin ? L"shell:RecycleBinFolder" : L"shell:MyComputerFolder";
    }
    if (!chosen.empty() && StrCmpIW(ParentOf(chosen).c_str(), ParentOf(Join(folder, L"x")).c_str()) == 0) {
        return L"/select,\"" + chosen + L"\"";
    }
    return folder.ends_with(L'\\') ? folder : L"\"" + folder + L"\"";  // Not "C:\", as \" could be read as a quote.
}

// From the top down to `path`.
inline std::vector<std::wstring> Trail(std::wstring path) {
    std::vector<std::wstring> trail;
    for (int i = 0; i < 64 && !path.empty(); i++) {
        trail.insert(trail.begin(), path);
        path = ParentOf(path);
    }
    return trail;
}

inline std::wstring FormatSize(unsigned long long bytes) {
    static const PCWSTR units[] = {L"B", L"KB", L"MB", L"GB", L"TB"};
    double value = (double)bytes;
    int unit = 0;
    while (value >= 1000 && unit < 4) {
        value /= 1024;
        unit++;
    }
    std::wstring text = unit == 0 || value >= 100 ? Format(L"%.0f", value) : value >= 10 ? Format(L"%.1f", value) : Format(L"%.2f", value);
    if (IsPolish()) {
        std::replace(text.begin(), text.end(), L'.', L',');
    }
    return text + L" " + units[unit];
}

// "1 element", "3 elementy", "12 elementów"
inline std::wstring Count(size_t n, PCWSTR one, PCWSTR few, PCWSTR many) {
    const size_t a = n % 10, b = n % 100;
    return Format(L"%zu ", n) + (n == 1 ? one : a >= 2 && a <= 4 && (b < 12 || b > 14) ? few : many);
}

inline std::wstring FormatTime(const FILETIME& time) {
    SYSTEMTIME utc, local;
    WCHAR date[64] = L"", clock[32] = L"";
    if (!time.dwHighDateTime || !FileTimeToSystemTime(&time, &utc) || !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local)) {
        return L"";
    }
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &local, L"d MMM yyyy", date, ARRAYSIZE(date), nullptr);
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &local, nullptr, clock, ARRAYSIZE(clock));
    return std::wstring(date) + L", " + clock;
}

inline FileEntry FromFind(const std::wstring& folder, const WIN32_FIND_DATAW& found) {
    FileEntry e;
    e.name = found.cFileName;
    e.path = Join(folder, e.name);
    e.folder = (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    e.hidden = (found.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) != 0;
    e.size = e.folder ? 0 : (unsigned long long)found.nFileSizeHigh << 32 | found.nFileSizeLow;
    e.time = found.ftLastWriteTime;
    e.added = CompareFileTime(&found.ftCreationTime, &found.ftLastWriteTime) > 0 ? found.ftCreationTime : found.ftLastWriteTime;
    return e;
}

inline bool IsProtected(const WIN32_FIND_DATAW& found) {
    const DWORD both = FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM;
    return (found.dwFileAttributes & both) == both;
}
inline bool IsDots(const WIN32_FIND_DATAW& found) {
    return wcscmp(found.cFileName, L".") == 0 || wcscmp(found.cFileName, L"..") == 0;
}

// Calls `f` for each file until it returns false. Returns an error code.
template <class F>
inline DWORD Each(const std::wstring& folder, F&& f) {
    WIN32_FIND_DATAW found;
    HANDLE find = FindFirstFileExW(Join(folder, L"*").c_str(), FindExInfoBasic, &found, FindExSearchNameMatch, nullptr,
                                   FIND_FIRST_EX_LARGE_FETCH);
    if (find == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND ? 0 : error;
    }
    do {
        if (!IsDots(found) && !f(found)) {
            break;
        }
    } while (FindNextFileW(find, &found));
    FindClose(find);
    return 0;
}

inline std::vector<FileEntry> Drives() {
    std::vector<FileEntry> list;
    WCHAR names[512] = L"";
    GetLogicalDriveStringsW(ARRAYSIZE(names) - 1, names);
    for (PCWSTR at = names; *at; at += wcslen(at) + 1) {
        const UINT type = GetDriveTypeW(at);
        if (type == DRIVE_NO_ROOT_DIR || (g_film && *at != L'C')) {
            continue;
        }
        FileEntry e;
        e.path = at;
        e.folder = e.drive = true;
        WCHAR label[MAX_PATH] = L"";
        ULARGE_INTEGER available{}, total{}, free{};
        // Not for a network that may take long to answer.
        if (type != DRIVE_REMOTE) {
            GetVolumeInformationW(at, label, MAX_PATH, nullptr, nullptr, nullptr, nullptr, 0);
        }
        GetDiskFreeSpaceExW(at, &available, &total, &free);
        e.total = total.QuadPart;
        e.free = available.QuadPart;
        const std::wstring letter(at, 2);
        e.name = (label[0] ? std::wstring(label) : type == DRIVE_CDROM ? T(L"Napęd DVD") : type == DRIVE_REMOTE ? T(L"Dysk sieciowy") : T(L"Dysk lokalny")) +
                 L" (" + letter + L")";
        list.push_back(std::move(e));
    }
    return list;
}

// Needs COM.
inline DWORD ReadBin(std::vector<FileEntry>& list) {
    static const PROPERTYKEY kFrom{{0x9B174B33, 0x40FF, 0x11D2, {0xA2, 0x7E, 0x00, 0xC0, 0x4F, 0xC3, 0x08, 0x71}}, 2};
    static const PROPERTYKEY kWhen{{0x9B174B33, 0x40FF, 0x11D2, {0xA2, 0x7E, 0x00, 0xC0, 0x4F, 0xC3, 0x08, 0x71}}, 3};
    ComPtr<IShellItem> bin, one;
    ComPtr<IEnumShellItems> all;
    if (FAILED(SHGetKnownFolderItem(FOLDERID_RecycleBinFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&bin))) ||
        FAILED(bin->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&all)))) {
        return ERROR_NOT_SUPPORTED;
    }
    auto text = [](IShellItem* item, SIGDN kind) {
        PWSTR p = nullptr;
        std::wstring s;
        if (SUCCEEDED(item->GetDisplayName(kind, &p)) && p) {
            s = p;
        }
        CoTaskMemFree(p);
        return s;
    };
    while (all->Next(1, one.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
        FileEntry e;
        ComPtr<IShellItem2> facts;
        PIDLIST_ABSOLUTE id = nullptr;
        SFGAOF flags = 0;
        e.name = text(one.Get(), SIGDN_NORMALDISPLAY);
        e.name.erase(0, e.name.find_last_of(L'\\') + 1);  // Some versions of Windows say where it was, too.
        e.path = text(one.Get(), SIGDN_DESKTOPABSOLUTEPARSING);
        e.folder = SUCCEEDED(one->GetAttributes(SFGAO_FOLDER | SFGAO_STREAM, &flags)) && (flags & SFGAO_FOLDER) && !(flags & SFGAO_STREAM);
        if (SUCCEEDED(one.As(&facts))) {
            PWSTR from = nullptr;
            if (SUCCEEDED(facts->GetString(kFrom, &from)) && from) {
                e.from = from;
            }
            CoTaskMemFree(from);
            facts->GetFileTime(kWhen, &e.time);
            facts->GetUInt64(PKEY_Size, &e.size);
            e.added = e.time;
        }
        // The name can come without what tells the kind of the file.
        const size_t dot = e.path.find_last_of(L'.');
        if (!e.folder && dot != std::wstring::npos && e.path.find(L'\\', dot) == std::wstring::npos &&
            !StrStrIW(e.name.c_str(), e.path.substr(dot).c_str())) {
            e.name += e.path.substr(dot);
        }
        if (SUCCEEDED(SHGetIDListFromObject(one.Get(), &id))) {
            e.id.assign((const BYTE*)id, (const BYTE*)id + ILGetSize(id));
            ILFree(id);
        }
        list.push_back(std::move(e));
    }
    return 0;
}

inline DWORD Read(const std::wstring& folder, bool hidden, std::vector<FileEntry>& list) {
    if (folder == kBin) {
        return ReadBin(list);
    }
    if (folder == kHome) {
        list = Drives();
        return 0;
    }
    return Each(folder, [&](const WIN32_FIND_DATAW& found) {
        if (hidden ? true : !(found.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) && !IsProtected(found)) {
            list.push_back(FromFind(folder, found));
        }
        return true;
    });
}

inline void Sort(std::vector<FileEntry>& list, SortBy by, bool down) {
    std::stable_sort(list.begin(), list.end(), [&](const FileEntry& a, const FileEntry& b) {
        if (a.folder != b.folder) {
            return a.folder;  // Always first.
        }
        int order = 0;
        switch (by) {
            case SortBy::Time:
                order = CompareFileTime(&a.time, &b.time);
                break;
            case SortBy::Size:
                order = a.size < b.size ? -1 : a.size > b.size;
                break;
            case SortBy::Type:
                order = StrCmpLogicalW(a.Extension().c_str(), b.Extension().c_str());
                break;
            case SortBy::Name:
                break;
        }
        if (order == 0) {
            order = StrCmpLogicalW(a.name.c_str(), b.name.c_str());
            return by == SortBy::Name && down ? order > 0 : order < 0;
        }
        return down ? order > 0 : order < 0;
    });
}

// Files of about the same age, the newest first, like Windows shows downloads.
struct Group {
    int from;  // The first one in the list.
    int age;
};

// 0 = today, 1 = yesterday, 2 = this week, 3 = last week, 4 = this month,
// 5 = last month, 6 = this year, 7 = before.
inline int AgeOf(const FILETIME& time, const FILETIME& now) {
    auto local = [](const FILETIME& t, SYSTEMTIME& day) {
        SYSTEMTIME utc{};
        FILETIME back{};
        FileTimeToSystemTime(&t, &utc);
        SystemTimeToTzSpecificLocalTime(nullptr, &utc, &day);
        SystemTimeToFileTime(&day, &back);
        return (long long)(((unsigned long long)back.dwHighDateTime << 32 | back.dwLowDateTime) / 864000000000ull);
    };
    SYSTEMTIME a{}, b{};
    const long long day = local(time, a), today = local(now, b), monday = today - (b.wDayOfWeek + 6) % 7;
    const int months = (b.wYear - a.wYear) * 12 + b.wMonth - a.wMonth;
    return day >= today ? 0 : day == today - 1 ? 1 : day >= monday ? 2 : day >= monday - 7 ? 3 : months == 0 ? 4 : months == 1 ? 5 : a.wYear == b.wYear ? 6 : 7;
}
inline PCWSTR AgeName(int age) {
    const PCWSTR names[] = {T(L"Dzisiaj"), T(L"Wczoraj"), T(L"W tym tygodniu"), T(L"W zeszłym tygodniu"), T(L"W tym miesiącu"),
                            T(L"W zeszłym miesiącu"), T(L"W tym roku"), T(L"Dawniej")};
    return names[std::clamp(age, 0, 7)];
}
// Puts the newest first, and tells where each group starts.
inline std::vector<Group> GroupByAge(std::vector<FileEntry>& list, const FILETIME& now) {
    std::stable_sort(list.begin(), list.end(), [](const FileEntry& a, const FileEntry& b) {
        const LONG order = CompareFileTime(&a.added, &b.added);
        return order ? order > 0 : StrCmpLogicalW(a.name.c_str(), b.name.c_str()) < 0;
    });
    std::vector<Group> groups;
    for (int i = 0; i < (int)list.size(); i++) {
        const int age = AgeOf(list[i].added, now);
        if (groups.empty() || groups.back().age != age) {
            groups.push_back({i, age});
        }
    }
    return groups;
}

inline std::wstring Fold(std::wstring s) {
    CharLowerBuffW(s.data(), (DWORD)s.size());
    return s;
}

// All words have to be in the name, in any order.
inline bool MatchesName(const std::wstring& name, const std::wstring& query) {
    const std::wstring in = Fold(name), all = Fold(query);
    for (size_t at = 0; at < all.size();) {
        const size_t end = std::min(all.find(L' ', at), all.size());
        if (end > at && in.find(all.substr(at, end - at)) == std::wstring::npos) {
            return false;
        }
        at = end + 1;
    }
    return true;
}

// Looks through all folders below, the closest ones first. `keep` is asked
// often whether to go on, and `found` gets results in parts.
inline void Search(const std::wstring& root, const std::wstring& query, bool hidden, const std::function<bool()>& keep,
                   const std::function<void(std::vector<FileEntry>&&)>& found, size_t limit = 3000) {
    std::vector<std::wstring> level;
    if (root == kHome) {
        for (auto& drive : Drives()) {
            level.push_back(drive.path);
        }
    } else {
        level.push_back(root);
    }
    std::vector<FileEntry> part;
    size_t count = 0;
    ULONGLONG sent = GetTickCount64();
    while (!level.empty() && count < limit) {
        std::vector<std::wstring> next;
        for (auto& folder : level) {
            if (!keep()) {
                return;
            }
            Each(folder, [&](const WIN32_FIND_DATAW& data) {
                if (IsProtected(data) || (!hidden && (data.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN))) {
                    return true;
                }
                if (MatchesName(data.cFileName, query)) {
                    part.push_back(FromFind(folder, data));
                    count++;
                }
                // Links could lead around in circles.
                if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                    next.push_back(Join(folder, data.cFileName));
                }
                return count < limit;
            });
            if (!part.empty() && GetTickCount64() - sent > 120) {
                sent = GetTickCount64();
                found(std::move(part));
                part = {};
            }
            if (count >= limit) {
                break;
            }
        }
        level = std::move(next);
    }
    if (!part.empty()) {
        found(std::move(part));
    }
}

// A name that isn't taken yet: "Nowy folder", "Nowy folder 2"...
inline std::wstring FreeName(const std::wstring& folder, const std::wstring& name) {
    const size_t dot = name.find_last_of(L'.');
    const std::wstring stem = dot == std::wstring::npos || dot == 0 ? name : name.substr(0, dot);
    const std::wstring end = name.substr(stem.size());
    std::wstring candidate = name;
    for (int i = 2; GetFileAttributesW(Join(folder, candidate).c_str()) != INVALID_FILE_ATTRIBUTES && i < 10000; i++) {
        candidate = stem + Format(L" %d", i) + end;
    }
    return candidate;
}

// Why a name can't be used, or empty.
inline std::wstring ProblemWith(const std::wstring& name) {
    if (name.find_first_not_of(L" .") == std::wstring::npos) {
        return L"Nazwa nie może być pusta.";
    }
    if (name.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos) {
        return L"Nazwa nie może zawierać znaków \\ / : * ? \" < > |";
    }
    if (name.back() == L' ' || name.back() == L'.') {
        return L"Nazwa nie może kończyć się spacją ani kropką.";
    }
    return L"";
}

}  // namespace files
