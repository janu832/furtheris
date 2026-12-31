// The notifications of Windows, read from where Windows itself keeps them. It
// lets no app without a package ask for them, but the file is the user's own.
// Nothing in it is ever changed.
#pragma once
#include "../core/join.h"
#include "../core/lang.h"

#include <shlwapi.h>
#include <shobjidl.h>

#include <condition_variable>
#include <map>
#include <set>
#include <thread>

namespace notifications {

// How Windows tells an app that its notification was clicked.
MIDL_INTERFACE("53E31837-6600-4A81-9395-75CFFE746F94") INotificationActivationCallback : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Activate(PCWSTR app, PCWSTR arguments, const void* input, ULONG count) = 0;
};

struct Button {
    std::wstring text, arguments, type;
};
struct Note {
    long long order = 0;
    long long time = 0;  // A FILETIME.
    std::wstring app;    // Its AppUserModelID.
    std::wstring name, title, body, launch, type, logo;
    std::vector<Button> buttons;
    bool waits = false;  // Someone calls, or an alarm: Windows shows it for longer.
};

// ---- What an app sent, in the XML of toasts ----

struct Tag {
    std::wstring name;
    std::map<std::wstring, std::wstring> values;
    std::wstring text;
    int depth = 0;
};

inline std::wstring Decoded(std::wstring_view text) {
    std::wstring out;
    for (size_t i = 0; i < text.size(); i++) {
        const size_t end = text[i] == L'&' ? text.find(L';', i) : std::wstring_view::npos;
        if (end == std::wstring_view::npos || end - i > 10) {
            out += text[i];
            continue;
        }
        const std::wstring what(text.substr(i + 1, end - i - 1));
        if (what == L"amp") out += L'&';
        else if (what == L"lt") out += L'<';
        else if (what == L"gt") out += L'>';
        else if (what == L"quot") out += L'"';
        else if (what == L"apos") out += L'\'';
        else if (what.size() > 1 && what[0] == L'#') {
            const unsigned code = what[1] == L'x' ? wcstoul(what.c_str() + 2, nullptr, 16) : wcstoul(what.c_str() + 1, nullptr, 10);
            if (code >= 0x10000 && code < 0x110000) {
                out += (wchar_t)(0xD800 + ((code - 0x10000) >> 10));
                out += (wchar_t)(0xDC00 + ((code - 0x10000) & 0x3FF));
            } else if (code >= 32 || code == 10) {
                out += (wchar_t)code;
            }
        } else {
            out += text.substr(i, end - i + 1);
        }
        i = end;
    }
    return out;
}

// All tags in their order. Only as much XML as toasts have.
inline std::vector<Tag> Parse(const std::wstring& xml) {
    std::vector<Tag> tags;
    std::vector<int> open;
    for (size_t at = 0; at < xml.size();) {
        if (xml[at] != L'<') {
            const size_t end = std::min(xml.find(L'<', at), xml.size());
            if (!open.empty()) {
                tags[open.back()].text += Decoded(std::wstring_view(xml).substr(at, end - at));
            }
            at = end;
            continue;
        }
        if (xml.compare(at, 9, L"<![CDATA[") == 0) {
            const size_t end = std::min(xml.find(L"]]>", at), xml.size());
            if (!open.empty()) {
                tags[open.back()].text += xml.substr(at + 9, end - std::min(end, at + 9));
            }
            at = end + 3;
            continue;
        }
        if (xml.compare(at, 4, L"<!--") == 0) {
            at = std::min(xml.find(L"-->", at), xml.size()) + 3;
            continue;
        }
        // A quote may have a > in it.
        size_t end = at + 1;
        for (wchar_t quote = 0; end < xml.size() && (quote || xml[end] != L'>'); end++) {
            quote = quote ? (xml[end] == quote ? 0 : quote) : xml[end] == L'"' || xml[end] == L'\'' ? xml[end] : 0;
        }
        const std::wstring inside = xml.substr(at + 1, end - at - 1);
        at = end + 1;
        if (inside.empty() || inside[0] == L'?' || inside[0] == L'!') {
            continue;
        }
        if (inside[0] == L'/') {
            if (!open.empty()) {
                open.pop_back();
            }
            continue;
        }
        Tag tag;
        size_t i = 0;
        auto space = [](wchar_t c) { return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n'; };
        while (i < inside.size() && !space(inside[i]) && inside[i] != L'/') {
            tag.name += inside[i++];
        }
        while (i < inside.size()) {
            while (i < inside.size() && (space(inside[i]) || inside[i] == L'/')) {
                i++;
            }
            const size_t equals = inside.find(L'=', i);
            if (equals == std::wstring::npos) {
                break;
            }
            std::wstring key = inside.substr(i, equals - i);
            while (!key.empty() && space(key.back())) {
                key.pop_back();
            }
            size_t from = equals + 1;
            while (from < inside.size() && space(inside[from])) {
                from++;
            }
            if (from >= inside.size() || (inside[from] != L'"' && inside[from] != L'\'')) {
                break;
            }
            const size_t to = std::min(inside.find(inside[from], from + 1), inside.size());
            tag.values[key] = Decoded(std::wstring_view(inside).substr(from + 1, to - from - 1));
            i = to + 1;
        }
        tag.depth = (int)open.size();
        tags.push_back(std::move(tag));
        if (inside.back() != L'/') {
            open.push_back((int)tags.size() - 1);
        }
    }
    return tags;
}

inline std::wstring Line(std::wstring text) {
    const size_t a = text.find_first_not_of(L" \t\r\n"), b = text.find_last_not_of(L" \t\r\n");
    return a == std::wstring::npos ? L"" : text.substr(a, b - a + 1);
}

// Returns false if there's nothing to show.
inline bool Read(const std::wstring& xml, Note& note) {
    int lines = 0;
    bool binding = false;
    for (Tag& tag : Parse(xml)) {
        auto value = [&](PCWSTR key) {
            const auto found = tag.values.find(key);
            return found == tag.values.end() ? std::wstring() : found->second;
        };
        if (tag.name == L"toast") {
            note.launch = value(L"launch");
            note.type = value(L"activationType");
            const std::wstring kind = value(L"scenario");
            note.waits = kind == L"incomingCall" || kind == L"alarm" || kind == L"reminder" || value(L"duration") == L"long";
        } else if (tag.name == L"binding") {
            binding = true;
        } else if (tag.name == L"text" && binding) {
            const std::wstring text = Line(tag.text);
            if (text.empty() || value(L"placement") == L"attribution") {
                continue;
            }
            if (lines++ == 0) {
                note.title = text;
            } else {
                note.body += (note.body.empty() ? L"" : L"\n") + text;
            }
        } else if (tag.name == L"image" && value(L"placement") == L"appLogoOverride") {
            const std::wstring source = value(L"src");
            WCHAR path[MAX_PATH] = L"";
            DWORD size = MAX_PATH;
            if (source.starts_with(L"file:") && SUCCEEDED(PathCreateFromUrlW(source.c_str(), path, &size, 0))) {
                note.logo = path;
            } else if (source.size() > 2 && source[1] == L':') {
                note.logo = source;
            }
            if (note.logo.starts_with(L"\\\\")) {
                note.logo.clear();  // Nothing from the network.
            }
        } else if (tag.name == L"action") {
            Button button{value(L"content"), value(L"arguments"), value(L"activationType")};
            // Those that need an answer typed in, or a menu, stay with Windows.
            if (!button.text.empty() && button.type != L"system" && value(L"hint-inputId").empty() && value(L"placement") != L"contextMenu") {
                note.buttons.push_back(std::move(button));
            }
        }
    }
    if (note.title.empty()) {
        note.title = std::exchange(note.body, {});
    }
    return !note.title.empty();
}

// ---- The database ----

// SQLite comes with Windows.
struct Sqlite {
    int (*open)(const char*, void**, int, const char*) = nullptr;
    int (*close)(void*) = nullptr;
    int (*prepare)(void*, const char*, int, void**, const char**) = nullptr;
    int (*step)(void*) = nullptr;
    int (*finalize)(void*) = nullptr;
    int (*bind)(void*, int, long long) = nullptr;
    long long (*number)(void*, int) = nullptr;
    const void* (*blob)(void*, int) = nullptr;
    int (*bytes)(void*, int) = nullptr;
    int (*wait)(void*, int) = nullptr;

    static const Sqlite& Get() {
        static const Sqlite sqlite;
        return sqlite;
    }
    explicit operator bool() const { return open && close && prepare && step && finalize && bind && number && blob && bytes && wait; }

   private:
    Sqlite() {
        if (HMODULE m = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
            auto get = [&](auto& f, const char* name) { f = (std::remove_reference_t<decltype(f)>)(void*)GetProcAddress(m, name); };
            get(open, "sqlite3_open_v2"), get(close, "sqlite3_close"), get(prepare, "sqlite3_prepare_v2"), get(step, "sqlite3_step");
            get(finalize, "sqlite3_finalize"), get(bind, "sqlite3_bind_int64"), get(number, "sqlite3_column_int64");
            get(blob, "sqlite3_column_blob"), get(bytes, "sqlite3_column_bytes"), get(wait, "sqlite3_busy_timeout");
        }
    }
};

inline std::wstring Database() {
    PWSTR path = nullptr;
    std::wstring result;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path))) {
        result = std::wstring(path) + L"\\Microsoft\\Windows\\Notifications\\wpndatabase.db";
    }
    CoTaskMemFree(path);
    return result;
}
inline long long Now() {
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    return (long long)now.dwHighDateTime << 32 | now.dwLowDateTime;
}

// The newest first. Returns whether the file could be read.
inline bool Load(const std::wstring& file, std::vector<Note>& notes) {
    const Sqlite& s = Sqlite::Get();
    notes.clear();
    if (!s) {
        return false;
    }
    constexpr int kReadOnly = 1, kRow = 100, kDone = 101;
    void *db = nullptr, *query = nullptr;
    int state = s.open(Utf8(file).c_str(), &db, kReadOnly, nullptr);
    if (state == 0) {
        s.wait(db, 300);
        state = s.prepare(db,
                          "SELECT n.[Order], n.ArrivalTime, h.PrimaryId, n.Payload, "
                          "(SELECT AssetValue FROM HandlerAssets a WHERE a.HandlerId = h.RecordId AND a.AssetKey = 'DisplayName') "
                          "FROM Notification n JOIN NotificationHandler h ON h.RecordId = n.HandlerId "
                          "WHERE n.Type = 'toast' AND n.PayloadType = 'Xml' AND (n.ExpiryTime = 0 OR n.ExpiryTime > ?1) "
                          "ORDER BY n.ArrivalTime DESC LIMIT 200",
                          -1, &query, nullptr);
    }
    if (state == 0) {
        s.bind(query, 1, Now());
        auto text = [&](int column) {
            const auto* data = (const char*)s.blob(query, column);
            const int size = s.bytes(query, column);
            return data && size > 0 ? Wide(std::string(data, size)) : std::wstring();
        };
        while ((state = s.step(query)) == kRow) {
            Note note;
            note.order = s.number(query, 0), note.time = s.number(query, 1);
            note.app = text(2), note.name = text(4);
            if (Read(text(3), note)) {
                notes.push_back(std::move(note));
            }
        }
    }
    if (query) {
        s.finalize(query);
    }
    if (db) {
        s.close(db);
    }
    return state == kDone;
}

// ---- Opening what one is about ----

// The part of an app from outside of the Store that takes clicks.
inline bool Activator(const std::wstring& app, CLSID& id) {
    WCHAR text[64] = L"";
    DWORD size = sizeof(text);
    const std::wstring key = L"Software\\Classes\\AppUserModelId\\" + app;
    for (HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE}) {
        size = sizeof(text);
        if (RegGetValueW(root, key.c_str(), L"CustomActivator", RRF_RT_REG_SZ, nullptr, text, &size) == ERROR_SUCCESS && SUCCEEDED(CLSIDFromString(text, &id))) {
            return true;
        }
    }
    // Most have it in their shortcut in the Start menu.
    ComPtr<IShellItem2> item;
    PROPERTYKEY activator{{0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}}, 26};
    return SUCCEEDED(SHCreateItemFromParsingName((L"shell:AppsFolder\\" + app).c_str(), nullptr, IID_PPV_ARGS(&item))) && SUCCEEDED(item->GetCLSID(activator, &id));
}

// For a click on a note, or on one of its buttons.
inline void Open(const std::wstring& app, const std::wstring& type, const std::wstring& arguments) {
    AllowSetForegroundWindow(ASFW_ANY);
    std::thread([app, type, arguments] {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        HRESULT hr = E_FAIL;
        const std::wstring folder = L"shell:AppsFolder\\" + app;
        if (type == L"protocol") {
            // An address, and never a program or a file.
            const size_t colon = arguments.find(L':');
            if (colon != std::wstring::npos && colon > 1 && _wcsnicmp(arguments.c_str(), L"file:", 5) != 0) {
                hr = (INT_PTR)ShellExecuteW(nullptr, L"open", arguments.c_str(), nullptr, nullptr, SW_SHOWNORMAL) > 32 ? S_OK : E_FAIL;
            }
        } else {
            CLSID id;
            if (Activator(app, id)) {
                ComPtr<INotificationActivationCallback> target;
                hr = CoCreateInstance(id, nullptr, CLSCTX_LOCAL_SERVER, GUID{0x53E31837, 0x6600, 0x4A81, {0x93, 0x95, 0x75, 0xCF, 0xFE, 0x74, 0x6F, 0x94}}, (void**)target.GetAddressOf());
                if (SUCCEEDED(hr)) {
                    CoAllowSetForegroundWindow(target.Get(), nullptr);
                    hr = target->Activate(app.c_str(), arguments.c_str(), nullptr, 0);
                }
            } else if (app.find(L'!') != std::wstring::npos && type != L"background") {
                ComPtr<IApplicationActivationManager> manager;
                DWORD pid = 0;
                hr = CoCreateInstance(CLSID_ApplicationActivationManager, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&manager));
                if (SUCCEEDED(hr)) {
                    CoAllowSetForegroundWindow(manager.Get(), nullptr);
                    hr = manager->ActivateApplication(app.c_str(), arguments.c_str(), AO_NONE, &pid);
                }
            }
        }
        if (FAILED(hr) && type != L"background") {
            ShellExecuteW(nullptr, nullptr, folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
    }).detach();
}

// ---- Watching ----

// What was put away here. Windows keeps its own list, so it's only hidden from ours.
class Hidden {
   public:
    void Load() {
        m_ones.clear();
        const std::string text = ReadFileText(File());
        for (size_t at = 0; at < text.size();) {
            const size_t end = std::min(text.find('\n', at), text.size());
            if (const long long n = _atoi64(text.substr(at, end - at).c_str())) {
                at == 0 ? (void)(m_until = n) : (void)m_ones.insert(n);
            }
            at = end + 1;
        }
    }
    bool Has(const Note& note) const { return note.time <= m_until || m_ones.contains(note.order); }
    void Add(const std::vector<long long>& orders) {
        m_ones.insert(orders.begin(), orders.end());
        while (m_ones.size() > 1000) {
            m_ones.erase(m_ones.begin());  // Long gone in Windows too.
        }
        Save();
    }
    void All(long long until) {
        m_until = std::max(m_until, until);
        m_ones.clear();
        Save();
    }

   private:
    static std::wstring File() { return DataFolder() + L"\\notifications.txt"; }
    void Save() const {
        std::string text = std::to_string(std::max(1LL, m_until)) + "\n";
        for (long long one : m_ones) {
            text += std::to_string(one) + "\n";
        }
        WriteFileText(File(), text, false);
    }
    long long m_until = 0;
    std::set<long long> m_ones;
};

// Looks for new ones on a thread of its own, when the file has changed.
class Watcher {
   public:
    ~Watcher() { Stop(); }
    void Start() {
        if (m_thread.joinable()) {
            return;
        }
        m_stop = false;
        m_thread = std::thread([this] {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            const std::wstring file = Database();
            unsigned long long last = 0;
            bool told = false;
            std::unique_lock lock(m_mutex);
            while (!m_stop) {
                lock.unlock();
                const unsigned long long stamp = Stamp(file) + Stamp(file + L"-wal");
                std::vector<Note> notes;
                bool read = false;
                if (stamp != last) {
                    read = Load(file, notes);
                    if (!read && !std::exchange(told, true)) {
                        Log(L"The notifications of Windows can't be read");
                    }
                    if (read) {
                        last = stamp;
                    }
                }
                lock.lock();
                if (read) {
                    m_notes = std::move(notes);
                    m_serial++;
                }
                m_wake.wait_for(lock, std::chrono::milliseconds(g_asleep ? 3000 : 500));
            }
        });
    }
    void Stop() {
        {
            std::lock_guard lock(m_mutex);
            m_stop = true;
        }
        m_wake.notify_all();
        if (m_thread.joinable()) {
            JoinThread(m_thread);
        }
    }
    // Something to look at where there's none of it.
    void Pretend(std::vector<Note> notes) {
        std::lock_guard lock(m_mutex);
        m_notes = std::move(notes);
        m_serial++;
    }
    unsigned Serial() const { return m_serial; }
    std::vector<Note> Get() {
        std::lock_guard lock(m_mutex);
        return m_notes;
    }

   private:
    static unsigned long long Stamp(const std::wstring& file) {
        // Asked of the file itself: the folder only hears of changes when it's closed.
        BY_HANDLE_FILE_INFORMATION data{};
        const HANDLE one = CreateFileW(file.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (one != INVALID_HANDLE_VALUE) {
            GetFileInformationByHandle(one, &data);
            CloseHandle(one);
        }
        return ((unsigned long long)data.ftLastWriteTime.dwHighDateTime << 32 | data.ftLastWriteTime.dwLowDateTime) + data.nFileSizeLow;
    }
    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_stop = false;
    std::vector<Note> m_notes;
    std::atomic<unsigned> m_serial = 0;
};

// "Teraz", "5 min", "14:05", "wczoraj" or a date.
inline std::wstring When(long long time, long long now) {
    const long long minutes = (now - time) / 600000000LL;
    if (minutes < 1) {
        return T(L"teraz");
    }
    if (minutes < 60) {
        return Format(L"%d min", (int)minutes);
    }
    auto local = [](long long t) {
        FILETIME utc{(DWORD)t, (DWORD)(t >> 32)}, here;
        SYSTEMTIME st{};
        FileTimeToLocalFileTime(&utc, &here);
        FileTimeToSystemTime(&here, &st);
        return st;
    };
    const SYSTEMTIME then = local(time), today = local(now), before = local(now - 864000000000LL);
    WCHAR text[64] = L"";
    if (then.wDay == today.wDay && then.wMonth == today.wMonth && then.wYear == today.wYear) {
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &then, nullptr, text, ARRAYSIZE(text));
    } else if (then.wDay == before.wDay && then.wMonth == before.wMonth) {
        return T(L"wczoraj");
    } else {
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &then, L"d MMM", text, ARRAYSIZE(text), nullptr);
    }
    return text;
}

}  // namespace notifications
