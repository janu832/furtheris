// Files that go between a phone and this computer: who's there, what was offered, and
// what has come so far. The server asks it from its threads, the shell from its own.
//
// Nothing is written before someone here said yes, and a phone only ever gets what was
// chosen here for that phone. It can't look at folders, or ask for a file by its name.
#pragma once
#include <bcrypt.h>

#include <functional>
#include <map>

#include "../core/json.h"
#include "cipher.h"

namespace airdrop {

inline constexpr int kThumb = 96;                  // Pictures are sent as plain pixels, so nothing here has to read a file of a stranger.
inline constexpr size_t kPiece = 2 << 20;          // Of a file, in one request.
inline constexpr size_t kMostFiles = 500;

inline std::string Random(size_t size) {
    std::string bytes(size, '\0');
    if (BCryptGenRandom(nullptr, (PUCHAR)bytes.data(), (ULONG)size, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        Log(L"AirDrop: no random numbers");
        std::abort();  // Keys that can be guessed would be worse.
    }
    return bytes;
}
inline std::string Hex(const std::string& bytes) {
    std::string out;
    for (const unsigned char c : bytes) {
        out += "0123456789abcdef"[c >> 4], out += "0123456789abcdef"[c & 15];
    }
    return out;
}
inline std::string FromHex(const std::string& text) {
    std::string out;
    auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    for (size_t i = 0; i + 1 < text.size(); i += 2) {
        const int a = digit(text[i]), b = digit(text[i + 1]);
        if (a < 0 || b < 0) {
            return "";
        }
        out += (char)(a << 4 | b);
    }
    return out;
}
// For JSON.
inline std::string Quoted(const std::wstring& text) {
    std::string out = "\"";
    for (const char c : Utf8(text)) {
        if (c == '"' || c == '\\') {
            out += '\\', out += c;
        } else if ((unsigned char)c < 32) {
            out += ' ';
        } else {
            out += c;
        }
    }
    return out + "\"";
}

// Without what can't be seen, or turns the reading around: "exe.jpg" that is "gpj.exe".
inline std::wstring Visible(const std::wstring& text, size_t most) {
    std::wstring out;
    for (const wchar_t c : text) {
        const bool hidden = c < 32 || (c >= 0x7F && c < 0xA0) || c == 0xAD || c == 0x61C || (c >= 0x200B && c <= 0x200F) || (c >= 0x2028 && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F) || c == 0xFEFF || (c >= 0xFFF0 && c <= 0xFFFF);
        if (!hidden) {
            out += c;
        }
    }
    if (out.size() > most) {
        out.resize(out[most - 1] >= 0xD800 && out[most - 1] < 0xDC00 ? most - 1 : most);
    }
    while (!out.empty() && out.back() == L' ') out.pop_back();
    while (!out.empty() && out.front() == L' ') out.erase(out.begin());
    return out;
}
// A name for a file, whatever the other side called it. Never a path.
inline std::wstring SafeName(const std::wstring& given) {
    std::wstring name = Visible(given.substr(given.find_last_of(L"\\/") == std::wstring::npos ? 0 : given.find_last_of(L"\\/") + 1), 4000);
    for (wchar_t& c : name) {
        if (wcschr(L"<>:\"|?*", c)) {
            c = L'_';
        }
    }
    size_t dot = name.find_last_of(L'.');
    if (name.size() > 120) {
        // The end tells what it is.
        const std::wstring end = dot != std::wstring::npos && name.size() - dot <= 12 ? name.substr(dot) : L"";
        name = Visible(name.substr(0, 120 - end.size()), 120) + end;
    }
    while (!name.empty() && (name.back() == L'.' || name.back() == L' ')) name.pop_back();
    while (!name.empty() && (name.front() == L'.' || name.front() == L' ')) name.erase(name.begin());
    if (name.empty()) {
        return T(L"Plik");
    }
    // Names of devices, also with something after a dot.
    std::wstring stem = name.substr(0, name.find(L'.'));
    while (!stem.empty() && stem.back() == L' ') stem.pop_back();
    static constexpr PCWSTR kDevices[] = {L"CON", L"PRN", L"AUX", L"NUL", L"CONIN$", L"CONOUT$", L"CLOCK$"};
    const bool port = stem.size() == 4 && (_wcsnicmp(stem.c_str(), L"COM", 3) == 0 || _wcsnicmp(stem.c_str(), L"LPT", 3) == 0) && (iswdigit(stem[3]) || wcschr(L"\u00B9\u00B2\u00B3", stem[3]));
    if (port || std::any_of(std::begin(kDevices), std::end(kDevices), [&](PCWSTR device) { return _wcsicmp(device, stem.c_str()) == 0; })) {
        name = L"_" + name;
    }
    return name;
}

struct File {
    std::wstring name;
    unsigned long long size = 0;
    std::wstring path;  // Of what's sent, and where it is once it came.
};
using Thumb = std::shared_ptr<const std::vector<uint32_t>>;  // kThumb wide and high.

struct Device {
    std::string id;
    std::wstring name, kind;
    double seen = 0;
    bool here = false;
};

struct Transfer {
    enum State { kAsking, kGoing, kDone, kDeclined, kStopped, kFailed };
    int id = 0;
    bool in = false;  // To this computer.
    std::string device;
    std::wstring with;  // What it's called.
    std::vector<File> files;
    unsigned long long total = 0, done = 0;
    State state = kAsking;
    Thumb thumb;
    double since = 0, moved = 0, ended = 0, speed = 0;
    std::wstring why;

    bool Over() const { return state > kGoing; }
    float Part() const { return total ? (float)std::min(1.0, (double)done / total) : state == kDone ? 1.0f : 0.0f; }
    int SecondsLeft() const { return speed > 1 && done ? (int)std::ceil((total - std::min(done, total)) / speed) : -1; }
};

class Hub {
   public:
    std::wstring folder;    // Where it goes. Set before the server starts.
    std::wstring computer;  // What the phone sees.

    ~Hub() { Clear(); }

    // ---- For the shell ----

    unsigned Serial() const { return m_serial; }
    std::vector<Device> Devices() const {
        std::lock_guard lock(m_mutex);
        std::vector<Device> all;
        for (auto& [id, device] : m_devices) {
            all.push_back(device);
            all.back().here = Seconds() - device.seen < kNear;
        }
        return all;
    }
    std::vector<Transfer> Transfers() const {
        std::lock_guard lock(m_mutex);
        std::vector<Transfer> all;
        for (auto& [id, job] : m_jobs) all.push_back(job->t);
        return all;
    }
    bool Find(int id, Transfer& found) const {
        std::lock_guard lock(m_mutex);
        const auto at = m_jobs.find(id);
        if (at == m_jobs.end()) return false;
        found = at->second->t;
        return true;
    }
    bool Used() const {
        std::lock_guard lock(m_mutex);
        const double now = Seconds();
        return std::any_of(m_devices.begin(), m_devices.end(), [&](auto& one) { return now - one.second.seen < kNear; }) || std::any_of(m_jobs.begin(), m_jobs.end(), [](auto& one) { return !one.second->t.Over(); });
    }

    void Answer(int id, bool yes) {
        std::lock_guard lock(m_mutex);
        const auto at = m_jobs.find(id);
        if (at == m_jobs.end() || !at->second->t.in || at->second->t.state != Transfer::kAsking) {
            return;
        }
        Transfer& t = at->second->t;
        if (yes) {
            ULARGE_INTEGER free{};
            if (GetDiskFreeSpaceExW(folder.c_str(), &free, nullptr, nullptr) && free.QuadPart < t.total + (64ull << 20)) {
                End(*at->second, Transfer::kFailed, T(L"Za mało miejsca na dysku"));
                return;
            }
        }
        yes ? Begin(t) : End(*at->second, Transfer::kDeclined);
    }
    void Stop(int id) {
        std::shared_ptr<Job> job;
        {
            std::lock_guard lock(m_mutex);
            const auto at = m_jobs.find(id);
            if (at == m_jobs.end() || at->second->t.Over()) return;
            job = at->second;
            End(*job, Transfer::kStopped);
        }
        Drop(*job);
    }
    // To one phone, which is asked first. The number of it, or 0.
    int Offer(const std::string& device, std::vector<File> files, Thumb thumb) {
        std::lock_guard lock(m_mutex);
        const auto at = m_devices.find(device);
        if (at == m_devices.end() || files.empty() || files.size() > kMostFiles) {
            return 0;
        }
        return Add(false, at->second, std::move(files), std::move(thumb));
    }
    // Once nobody looks at it any more.
    void Remove(int id) {
        std::lock_guard lock(m_mutex);
        if (const auto at = m_jobs.find(id); at != m_jobs.end() && at->second->t.Over()) {
            m_jobs.erase(at);
            m_serial++;
        }
    }
    // Every now and then: those that nobody answers, or that broke off.
    void Look() {
        std::vector<std::shared_ptr<Job>> broken;
        {
            std::lock_guard lock(m_mutex);
            const double now = Seconds();
            for (auto& [id, job] : m_jobs) {
                if (job->t.state == Transfer::kAsking && now - job->t.since > kAnswer) {
                    End(*job, job->t.in ? Transfer::kDeclined : Transfer::kFailed, T(L"Nikt nie odpowiedział"));
                } else if (job->t.state == Transfer::kGoing && now - job->t.moved > kSilence) {
                    End(*job, Transfer::kFailed, T(L"Połączenie z telefonem przerwane"));
                    broken.push_back(job);
                }
            }
            // What the phone was told, and nobody here looks at.
            std::erase_if(m_jobs, [&](auto& one) { return one.second->t.Over() && now - one.second->t.ended > 60; });
            for (auto& [id, device] : m_devices) {
                const bool here = now - device.seen < kNear;
                if (here != device.here) device.here = here, m_serial++;
            }
        }
        for (auto& job : broken) Drop(*job);
    }
    // Everyone has to scan again.
    void Clear() {
        std::map<int, std::shared_ptr<Job>> jobs;
        {
            std::lock_guard lock(m_mutex);
            jobs.swap(m_jobs);
            for (auto& [id, job] : jobs) {
                if (!job->t.Over()) job->t.state = Transfer::kStopped;
            }
            m_sessions.clear();
            m_devices.clear();
            m_serial++;
        }
        for (auto& [id, job] : jobs) Drop(*job);
    }

    // ---- For the server ----

    void SetKey(const Key& key) {
        std::lock_guard lock(m_mutex);
        m_key = key;
    }
    bool Knows(const std::string& session) const {
        std::lock_guard lock(m_mutex);
        return m_sessions.contains(session);
    }
    // The first thing a phone says, with the key from the picture. It gets a key of its own.
    bool Hello(const std::string& sealed, std::string& answer) {
        std::lock_guard lock(m_mutex);
        std::string plain;
        if (m_key.size() != 32 || !Open(m_key, sealed, plain)) {
            return false;
        }
        const Json said = Json::Read(plain);
        const std::string id = said["id"].text;
        if (id.size() != 32 || FromHex(id).size() != 16) {
            return false;
        }
        if (m_sessions.size() >= 32) {
            m_sessions.erase(std::min_element(m_sessions.begin(), m_sessions.end(), [](auto& a, auto& b) { return a.second->used < b.second->used; }));
        }
        auto session = std::make_shared<Session>();
        session->device = id, session->key = Random(32), session->used = Seconds();
        session->name = Visible(said["name"].Text(), 32), session->kind = Visible(said["kind"].Text(), 16);
        const std::string number = Hex(Random(16));
        m_sessions[number] = session;
        answer = Seal(m_key, Random(12), "{\"s\":\"" + number + "\",\"k\":\"" + Hex(session->key) + "\"}");
        return true;
    }
    // Everything else. False if it isn't from who it says.
    bool Handle(const std::string& number, const std::string& sealed, std::string& answer) {
        std::shared_ptr<Session> session;
        {
            std::lock_guard lock(m_mutex);
            if (const auto at = m_sessions.find(number); at != m_sessions.end()) session = at->second;
        }
        std::string plain;
        // From the phone, the nonce is a number that only grows. Nothing counts twice.
        if (!session || sealed.size() < 28 || sealed.compare(0, 4, std::string("\1\0\0\0", 4)) != 0 || !Open(session->key, sealed, plain)) {
            return false;
        }
        uint64_t count = 0;
        for (int i = 0; i < 8; i++) count |= (uint64_t)(uint8_t)sealed[4 + i] << 8 * i;
        {
            std::lock_guard lock(m_mutex);
            if (!session->Take(count)) return false;
            session->used = Seconds();
            Device& device = m_devices[session->device];
            if (device.name != session->name || !device.here) {
                device.here = true;
                m_serial++;
            }
            device.id = session->device, device.name = session->name, device.kind = session->kind, device.seen = session->used;
        }
        const size_t line = plain.find('\n');
        const Json said = Json::Read(plain.substr(0, line));
        const std::string_view bytes = line == std::string::npos ? std::string_view() : std::string_view(plain).substr(line + 1);
        std::string nonce = sealed.substr(0, 12);
        nonce[0] = 2;
        answer = Seal(session->key, nonce, Do(session->device, said, bytes));
        return true;
    }

   private:
    static constexpr double kNear = 8, kAnswer = 120, kSilence = 45;

    struct Session {
        std::string device;
        std::wstring name, kind;
        Key key;
        double used = 0;
        uint64_t last = 0, before = 0;  // The highest number, and which of the 64 below it have come.
        bool Take(uint64_t count) {
            if (count > last) {
                const uint64_t by = count - last;
                before = by > 64 ? 0 : (by == 64 ? 0 : before << by) | (last ? 1ull << (by - 1) : 0ull);
                last = count;
                return true;
            }
            const uint64_t back = last - count;
            if (!count || back == 0 || back > 64 || (before >> (back - 1) & 1)) return false;
            before |= 1ull << (back - 1);
            return true;
        }
    };
    struct Job {
        Transfer t;         // Under m_mutex.
        std::mutex mutex;   // For what's below. Never taken before m_mutex is let go.
        HANDLE file = INVALID_HANDLE_VALUE;
        std::wstring part;  // Where the one that's coming is until it's whole.
        size_t index = 0;
        unsigned long long at = 0;
        bool dropped = false;
        ~Job() { if (file != INVALID_HANDLE_VALUE) CloseHandle(file); }
    };

    int Add(bool in, const Device& device, std::vector<File> files, Thumb thumb) {
        auto job = std::make_shared<Job>();
        Transfer& t = job->t;
        t.id = m_next++, t.in = in, t.device = device.id, t.with = device.name, t.thumb = std::move(thumb);
        t.since = t.moved = Seconds();
        for (auto& file : files) t.total += file.size;
        t.files = std::move(files);
        m_jobs[t.id] = job;
        m_serial++;
        Log(Format(L"AirDrop %d: %s, %zu files, %llu bytes", t.id, in ? L"in" : L"out", t.files.size(), t.total));
        return t.id;
    }
    void Begin(Transfer& t) {
        t.state = Transfer::kGoing;
        t.since = t.moved = Seconds();
        m_serial++;
    }
    void End(Job& job, Transfer::State state, const std::wstring& why = L"") {
        job.t.state = state, job.t.why = why, job.t.ended = Seconds();
        m_serial++;
        Log(Format(L"AirDrop %d: over, %d %s", job.t.id, state, why.c_str()));
    }
    // Without m_mutex.
    static void Drop(Job& job) {
        std::lock_guard lock(job.mutex);
        job.dropped = true;
        if (job.file != INVALID_HANDLE_VALUE) {
            CloseHandle(job.file);
            job.file = INVALID_HANDLE_VALUE;
        }
        if (!job.part.empty()) {
            DeleteFileW(job.part.c_str());
            job.part.clear();
        }
    }
    void Moved(Transfer& t, unsigned long long done) {
        const double now = Seconds();
        if (done > t.done) {
            const double speed = (done - t.done) / std::max(0.001, now - t.moved);
            t.speed = t.speed ? t.speed * 0.85 + speed * 0.15 : speed;
            t.done = done;
        }
        t.moved = now;
        m_serial++;
    }
    std::shared_ptr<Job> Going(const std::string& device, const Json& said, bool in) const {
        std::lock_guard lock(m_mutex);
        const auto at = m_jobs.find(said["id"].Whole());
        return at != m_jobs.end() && at->second->t.device == device && at->second->t.in == in && at->second->t.state == Transfer::kGoing ? at->second : nullptr;
    }

    std::string Do(const std::string& device, const Json& said, std::string_view bytes) {
        const std::string& what = said["do"].text;
        if (what == "look") return State(device);
        if (what == "offer") return Offered(device, said, bytes);
        if (what == "put") return Put(device, said, bytes);
        if (what == "get") return Get(device, said);
        if (what == "bye") {
            std::lock_guard lock(m_mutex);
            if (const auto at = m_devices.find(device); at != m_devices.end()) at->second.seen = 0;
            return "{}";
        }
        std::shared_ptr<Job> job;
        std::string answer = "{}";
        {
            std::lock_guard lock(m_mutex);
            const auto at = m_jobs.find(said["id"].Whole());
            if (at == m_jobs.end() || at->second->t.device != device) return "{}";
            Job& one = *at->second;
            Transfer& t = one.t;
            if (what == "thumb" && t.thumb && !t.in) {
                answer += '\n';
                for (const uint32_t c : *t.thumb) answer += (char)(c >> 16), answer += (char)(c >> 8), answer += (char)c;
            } else if (what == "answer" && !t.in && t.state == Transfer::kAsking) {
                said["yes"].Is() ? Begin(t) : End(one, Transfer::kDeclined);
            } else if (what == "got" && !t.in && t.state == Transfer::kGoing) {
                t.done = t.total;
                End(one, Transfer::kDone);
                job = at->second;
            } else if (what == "stop" && !t.Over()) {
                End(one, Transfer::kStopped);
                job = at->second;
            }
        }
        if (job) Drop(*job);
        return answer;
    }

    static PCSTR NameOf(Transfer::State state) {
        static constexpr PCSTR kNames[] = {"asking", "going", "done", "declined", "stopped", "failed"};
        return kNames[state];
    }
    std::string State(const std::string& device) const {
        std::lock_guard lock(m_mutex);
        std::string out = "{\"computer\":" + Quoted(computer) + ",\"all\":[";
        bool first = true;
        for (auto& [id, job] : m_jobs) {
            const Transfer& t = job->t;
            if (t.device != device) continue;
            out += std::string(first ? "" : ",") + "{\"id\":" + std::to_string(id) + ",\"in\":" + (t.in ? "true" : "false") + ",\"state\":\"" + NameOf(t.state) + "\",\"done\":" + std::to_string(t.done) + ",\"total\":" + std::to_string(t.total);
            if (!t.in) {
                out += std::string(",\"thumb\":") + (t.thumb ? "true" : "false") + ",\"files\":[";
                for (size_t i = 0; i < t.files.size(); i++) {
                    out += std::string(i ? "," : "") + "{\"name\":" + Quoted(t.files[i].name) + ",\"size\":" + std::to_string(t.files[i].size) + "}";
                }
                out += "]";
            }
            out += "}";
            first = false;
        }
        return out + "]}";
    }

    std::string Offered(const std::string& device, const Json& said, std::string_view bytes) {
        std::vector<File> files;
        const Json& all = said["files"];
        if (!all.Size() || all.Size() > kMostFiles) return "{\"error\":\"many\"}";
        for (size_t i = 0; i < all.Size(); i++) {
            const double size = all[i]["size"].Number(-1);
            if (!(size >= 0 && size <= 1e13)) return "{\"error\":\"size\"}";
            files.push_back({SafeName(all[i]["name"].Text()), (unsigned long long)size});
        }
        Thumb thumb;
        if (bytes.size() == (size_t)kThumb * kThumb * 3) {
            std::vector<uint32_t> pixels((size_t)kThumb * kThumb);
            for (size_t i = 0; i < pixels.size(); i++) {
                pixels[i] = 0xFF000000 | (uint32_t)(uint8_t)bytes[3 * i] << 16 | (uint32_t)(uint8_t)bytes[3 * i + 1] << 8 | (uint8_t)bytes[3 * i + 2];
            }
            thumb = std::make_shared<const std::vector<uint32_t>>(std::move(pixels));
        }
        std::lock_guard lock(m_mutex);
        // One at a time, so that nobody can fill the screen with questions.
        if (std::any_of(m_jobs.begin(), m_jobs.end(), [&](auto& one) { return one.second->t.device == device && one.second->t.in && !one.second->t.Over(); })) {
            return "{\"error\":\"busy\"}";
        }
        const auto at = m_devices.find(device);
        return at == m_devices.end() ? "{\"error\":\"gone\"}" : "{\"id\":" + std::to_string(Add(true, at->second, std::move(files), std::move(thumb))) + "}";
    }

    // The next piece of what comes. The answer says where to go on, also after one got lost.
    std::string Put(const std::string& device, const Json& said, std::string_view bytes) {
        const std::shared_ptr<Job> job = Going(device, said, true);
        if (!job) return "{\"over\":true}";
        std::unique_lock lock(job->mutex);
        const std::vector<File>& files = job->t.files;  // Only changed below, under job->mutex.
        auto where = [&] { return "{\"file\":" + std::to_string(job->index) + ",\"at\":" + std::to_string(job->at) + "}"; };
        auto fail = [&](PCWSTR why) {
            const DWORD error = GetLastError();
            lock.unlock();
            Log(Format(L"AirDrop %d: %s, %u", job->t.id, why, error));
            {
                std::lock_guard all(m_mutex);
                if (!job->t.Over()) End(*job, Transfer::kFailed, error == ERROR_DISK_FULL ? T(L"Za mało miejsca na dysku") : T(L"Nie udało się zapisać pliku"));
            }
            Drop(*job);
            return std::string("{\"over\":true}");
        };
        if (job->dropped || job->index >= files.size()) return "{\"over\":true}";
        if (said["file"].Number(-1) != (double)job->index || said["at"].Number(-1) != (double)job->at) return where();
        const unsigned long long size = files[job->index].size;
        if (bytes.size() > size - job->at || (bytes.empty() && size)) return "{\"over\":true}";
        if (job->file == INVALID_HANDLE_VALUE) {
            CreateDirectoryW(folder.c_str(), nullptr);
            job->part = folder + L"\\" + Wide(Hex(Random(8))) + L".furtheris-part";
            job->file = CreateFileW(job->part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (job->file == INVALID_HANDLE_VALUE) {
                job->part.clear();
                return fail(L"no file");
            }
        }
        DWORD written = 0;
        if (!bytes.empty() && (!WriteFile(job->file, bytes.data(), (DWORD)bytes.size(), &written, nullptr) || written != bytes.size())) {
            return fail(L"can't write");
        }
        job->at += written;
        std::wstring path;
        const size_t index = job->index;
        if (job->at == size) {
            CloseHandle(job->file);
            job->file = INVALID_HANDLE_VALUE;
            // From somewhere else: Windows asks before it runs a program with that.
            WriteFileText(job->part + L":Zone.Identifier", "[ZoneTransfer]\r\nZoneId=3\r\n", false);
            if (path = Keep(job->part, files[index].name); path.empty()) {
                return fail(L"can't rename");
            }
            job->part.clear();
            job->index++, job->at = 0;
        }
        const std::string answer = where();
        SetThreadExecutionState(ES_SYSTEM_REQUIRED);  // The computer doesn't go to sleep in the middle of it.
        std::lock_guard all(m_mutex);
        if (!path.empty()) job->t.files[index].path = path;
        Moved(job->t, job->t.done + written);
        if (job->index >= job->t.files.size() && !job->t.Over()) End(*job, Transfer::kDone);
        return answer;
    }
    // Nothing that's there already is written over.
    std::wstring Keep(const std::wstring& part, const std::wstring& name) const {
        const size_t dot = name.find_last_of(L'.');
        const std::wstring stem = name.substr(0, dot), end = dot == std::wstring::npos ? L"" : name.substr(dot);
        for (int i = 1; i < 1000; i++) {
            const std::wstring path = folder + L"\\" + (i == 1 ? name : stem + Format(L" %d", i) + end);
            if (MoveFileExW(part.c_str(), path.c_str(), 0)) return path;
            if (const DWORD error = GetLastError(); error != ERROR_ALREADY_EXISTS && error != ERROR_FILE_EXISTS && error != ERROR_ACCESS_DENIED) return L"";
        }
        return L"";
    }

    std::string Get(const std::string& device, const Json& said) {
        const std::shared_ptr<Job> job = Going(device, said, false);
        const int index = said["file"].Whole();
        if (!job || index < 0 || index >= (int)job->t.files.size()) return "{\"over\":true}";
        const File& file = job->t.files[index];
        const double from = said["at"].Number(-1);
        if (!(from >= 0 && from <= (double)file.size)) return "{\"over\":true}";
        const auto at = (unsigned long long)from;
        std::string answer = "{}\n";
        const size_t head = answer.size(), want = (size_t)std::min<unsigned long long>(kPiece, file.size - at);
        {
            std::lock_guard lock(job->mutex);
            if (job->dropped) return "{\"over\":true}";
            if (job->file == INVALID_HANDLE_VALUE || job->index != (size_t)index) {
                if (job->file != INVALID_HANDLE_VALUE) CloseHandle(job->file);
                job->file = CreateFileW(file.path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
                job->index = (size_t)index;
            }
            LARGE_INTEGER to{};
            to.QuadPart = (LONGLONG)at;
            DWORD read = 0;
            answer.resize(head + want);
            if (job->file == INVALID_HANDLE_VALUE || !SetFilePointerEx(job->file, to, nullptr, FILE_BEGIN) || !ReadFile(job->file, answer.data() + head, (DWORD)want, &read, nullptr) || read != want) {
                answer.clear();
            }
        }
        std::unique_lock lock(m_mutex);
        if (answer.empty()) {
            // It's gone, or another one than when it was chosen.
            if (!job->t.Over()) End(*job, Transfer::kFailed, T(L"Nie można odczytać pliku"));
            lock.unlock();
            Drop(*job);
            return "{\"over\":true}";
        }
        unsigned long long done = at + want;
        for (int i = 0; i < index; i++) done += job->t.files[i].size;
        Moved(job->t, done);
        SetThreadExecutionState(ES_SYSTEM_REQUIRED);
        return answer;
    }

    mutable std::mutex m_mutex;
    Key m_key;
    std::map<std::string, std::shared_ptr<Session>> m_sessions;
    std::map<std::string, Device> m_devices;
    std::map<int, std::shared_ptr<Job>> m_jobs;
    int m_next = 1;
    std::atomic<unsigned> m_serial = 1;
};

}  // namespace airdrop
