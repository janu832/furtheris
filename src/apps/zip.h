// Reading and writing ZIP files. Names in any language, files bigger than 4 GB,
// and nothing ever ends up outside of the folder that was asked for.
#pragma once
#include "../core/deflate.h"
#include "file_model.h"

namespace zip {

// A file that's read as if all of it was in memory.
class Mapped {
   public:
    const BYTE* data = nullptr;
    unsigned long long size = 0;
    bool ok = false;

    explicit Mapped(const std::wstring& path) {
        m_file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        LARGE_INTEGER s{};
        if (m_file == INVALID_HANDLE_VALUE || !GetFileSizeEx(m_file, &s)) {
            return;
        }
        size = s.QuadPart;
        ok = size == 0;
        if (size && (m_map = CreateFileMappingW(m_file, nullptr, PAGE_READONLY, 0, 0, nullptr))) {
            data = (const BYTE*)MapViewOfFile(m_map, FILE_MAP_READ, 0, 0, 0);
            ok = data != nullptr;
        }
    }
    ~Mapped() {
        if (data) UnmapViewOfFile(data);
        if (m_map) CloseHandle(m_map);
        if (m_file != INVALID_HANDLE_VALUE) CloseHandle(m_file);
    }
    Mapped(const Mapped&) = delete;

   private:
    HANDLE m_file = INVALID_HANDLE_VALUE, m_map = nullptr;
};

class Output {
   public:
    unsigned long long at = 0;
    explicit Output(const std::wstring& path) { m_file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr); }
    ~Output() {
        if (*this) CloseHandle(m_file);
    }
    Output(const Output&) = delete;
    explicit operator bool() const { return m_file != INVALID_HANDLE_VALUE; }
    HANDLE Handle() const { return m_file; }
    bool Write(const void* data, size_t size) {
        while (size) {
            DWORD done = 0;
            if (!WriteFile(m_file, data, (DWORD)std::min<size_t>(size, 1 << 24), &done, nullptr) || !done) {
                return false;
            }
            data = (const BYTE*)data + done, size -= done, at += done;
        }
        return true;
    }
    bool Seek(unsigned long long to) {
        LARGE_INTEGER p;
        p.QuadPart = (LONGLONG)to;
        at = to;
        return SetFilePointerEx(m_file, p, nullptr, FILE_BEGIN);
    }

   private:
    HANDLE m_file;
};

struct Bytes : std::vector<BYTE> {
    Bytes& Put(unsigned long long value, int size) {
        for (int i = 0; i < size; i++) push_back((BYTE)(value >> 8 * i));
        return *this;
    }
};

class Writer {
   public:
    explicit Writer(const std::wstring& path) : m_out(path) {}
    explicit operator bool() const { return (bool)m_out; }

    // A file, or a folder with everything in it. `name` is what it's called inside.
    bool Add(const std::wstring& path, const std::wstring& name, int depth = 0) {
        WIN32_FILE_ATTRIBUTE_DATA info{};
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &info) || depth > 60) {
            return false;
        }
        const bool folder = info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY;
        if (!One(path, folder ? name + L"/" : name, info, folder)) {
            return false;
        }
        if (!folder || (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
            return true;  // Links to other folders could go in circles.
        }
        std::vector<std::wstring> inside;
        files::Each(path, [&](const WIN32_FIND_DATAW& data) {
            inside.push_back(data.cFileName);
            return true;
        });
        return std::all_of(inside.begin(), inside.end(), [&](auto& one) { return Add(files::Join(path, one), name + L"/" + one, depth + 1); });
    }
    bool Finish() {
        const unsigned long long from = m_out.at;
        Bytes end;
        for (const Entry& e : m_all) {
            const bool big = e.size >= kBig || e.packed >= kBig || e.offset >= kBig;
            Bytes b;
            b.Put(0x02014b50, 4).Put(45, 2).Put(45, 2).Put(0x800, 2).Put(e.method, 2).Put(e.time, 4).Put(e.crc, 4).Put(big ? kBig : e.packed, 4).Put(big ? kBig : e.size, 4);
            b.Put(e.name.size(), 2).Put(big ? 28 : 0, 2).Put(0, 2).Put(0, 2).Put(0, 2).Put(e.folder ? 16 : 0, 4).Put(big ? kBig : e.offset, 4);
            b.insert(b.end(), e.name.begin(), e.name.end());
            if (big) {
                b.Put(1, 2).Put(24, 2).Put(e.size, 8).Put(e.packed, 8).Put(e.offset, 8);
            }
            if (!m_out.Write(b.data(), b.size())) {
                return false;
            }
        }
        const unsigned long long size = m_out.at - from, count = m_all.size();
        if (count >= 0xFFFF || from >= kBig || size >= kBig) {
            const unsigned long long at = m_out.at;
            end.Put(0x06064b50, 4).Put(44, 8).Put(45, 2).Put(45, 2).Put(0, 4).Put(0, 4).Put(count, 8).Put(count, 8).Put(size, 8).Put(from, 8);
            end.Put(0x07064b50, 4).Put(0, 4).Put(at, 8).Put(1, 4);
        }
        end.Put(0x06054b50, 4).Put(0, 4).Put(std::min(count, 0xFFFFull), 2).Put(std::min(count, 0xFFFFull), 2).Put(std::min(size, kBig), 4).Put(std::min(from, kBig), 4).Put(0, 2);
        return m_out.Write(end.data(), end.size());
    }

   private:
    static constexpr unsigned long long kBig = 0xFFFFFFFF;
    struct Entry {
        std::string name;
        DWORD time = 0, crc = 0;
        int method = 0;
        bool folder = false;
        unsigned long long size = 0, packed = 0, offset = 0;
    };

    bool One(const std::wstring& path, const std::wstring& name, const WIN32_FILE_ATTRIBUTE_DATA& info, bool folder) {
        Entry e;
        e.name = Utf8(name), e.folder = folder, e.offset = m_out.at;
        FILETIME local;
        WORD date = 0, time = 0;
        FileTimeToLocalFileTime(&info.ftLastWriteTime, &local);
        FileTimeToDosDateTime(&local, &date, &time);
        e.time = (DWORD)date << 16 | time;
        std::unique_ptr<Mapped> in;
        if (!folder) {
            in = std::make_unique<Mapped>(path);
            if (!in->ok) {
                return false;
            }
            e.size = in->size;
        }
        const bool big = e.size >= 0xF0000000;
        auto head = [&] {
            Bytes b;
            b.Put(0x04034b50, 4).Put(big ? 45 : 20, 2).Put(0x800, 2).Put(e.method, 2).Put(e.time, 4).Put(e.crc, 4).Put(big ? kBig : e.packed, 4).Put(big ? kBig : e.size, 4);
            b.Put(e.name.size(), 2).Put(big ? 20 : 0, 2);
            b.insert(b.end(), e.name.begin(), e.name.end());
            if (big) {
                b.Put(1, 2).Put(16, 2).Put(e.size, 8).Put(e.packed, 8);
            }
            return m_out.Write(b.data(), b.size());
        };
        e.method = e.size ? 8 : 0;
        if (!head()) {
            return false;
        }
        if (e.size) {
            const unsigned long long from = m_out.at;
            e.crc = deflate::Crc(0, in->data, in->size);
            if (!deflate::Packer::Pack(in->data, in->size, [&](const uint8_t* data, size_t size) { return m_out.Write(data, size); })) {
                return false;
            }
            const unsigned long long end = m_out.at;
            e.packed = end - from;
            // Now that it's known.
            if (!m_out.Seek(e.offset) || !head() || !m_out.Seek(end)) {
                return false;
            }
        }
        m_all.push_back(std::move(e));
        return true;
    }

    Output m_out;
    std::vector<Entry> m_all;
};

class Reader {
   public:
    struct Entry {
        std::wstring name;
        unsigned long long size = 0, packed = 0, offset = 0;
        DWORD crc = 0, time = 0;
        int method = 0, flags = 0;
        bool folder = false;
    };
    std::vector<Entry> all;
    bool ok = false;  // Everything in it can be read here.

    explicit Reader(const std::wstring& path) : m_in(path) {
        const unsigned long long size = m_in.size;
        if (!m_in.ok || size < 22) {
            return;
        }
        // Its end says where the list is. There may be some words after it.
        unsigned long long end = size - 22;
        const unsigned long long least = size > 66000 ? size - 66000 : 0;
        while (Get(end, 4) != 0x06054b50) {
            if (end == least) {
                return;
            }
            end--;
        }
        unsigned long long count = Get(end + 10, 2), at = Get(end + 16, 4);
        if (end >= 20 && Get(end - 20, 4) == 0x07064b50) {
            const unsigned long long more = Get(end - 12, 8);
            if (Get(more, 4) == 0x06064b50) {
                count = Get(more + 32, 8), at = Get(more + 48, 8);
            }
        }
        for (unsigned long long i = 0; i < count; i++) {
            if (Get(at, 4) != 0x02014b50) {
                return;
            }
            Entry e;
            e.flags = (int)Get(at + 8, 2), e.method = (int)Get(at + 10, 2), e.time = (DWORD)Get(at + 12, 4), e.crc = (DWORD)Get(at + 16, 4);
            e.packed = Get(at + 20, 4), e.size = Get(at + 24, 4), e.offset = Get(at + 42, 4);
            const unsigned long long n = Get(at + 28, 2), extra = Get(at + 30, 2), words = Get(at + 32, 2), from = at + 46;
            if (from + n + extra + words > size) {
                return;
            }
            const std::string raw((const char*)m_in.data + from, (size_t)n);
            std::string unicode;
            for (unsigned long long x = from + n; x + 4 <= from + n + extra;) {
                const unsigned long long id = Get(x, 2), length = Get(x + 2, 2);
                unsigned long long p = x + 4;
                if (id == 1) {
                    for (auto* value : {&e.size, &e.packed, &e.offset}) {
                        if (*value == 0xFFFFFFFF && p + 8 <= x + 4 + length) {
                            *value = Get(p, 8), p += 8;
                        }
                    }
                } else if (id == 0x7075 && length > 5 && p + 5 < size) {
                    unicode.assign((const char*)m_in.data + p + 5, (size_t)std::min(length - 5, size - p - 5));
                }
                x += 4 + length;
            }
            e.name = !unicode.empty() ? Wide(unicode) : (e.flags & 0x800) || IsUtf8(raw) ? Wide(raw) : Old(raw);
            std::replace(e.name.begin(), e.name.end(), L'\\', L'/');
            e.folder = e.name.ends_with(L'/');
            if ((e.flags & 1) || (e.method != 0 && e.method != 8)) {
                return;  // With a password, or packed in a way that's rare.
            }
            all.push_back(std::move(e));
            at = from + n + extra + words;
        }
        ok = true;
    }

    // Into a folder that's there and empty.
    HRESULT Unpack(const std::wstring& into) const {
        for (const Entry& e : all) {
            std::wstring at = into;
            const std::vector<std::wstring> parts = Safe(e.name);
            if (parts.empty()) {
                continue;
            }
            for (size_t i = 0; i < parts.size(); i++) {
                at = files::Join(at, parts[i]);
                if (i + 1 < parts.size() || e.folder) {
                    CreateDirectoryW(Long(at).c_str(), nullptr);
                }
            }
            if (e.folder) {
                continue;
            }
            const unsigned long long head = e.offset;
            if (Get(head, 4) != 0x04034b50) {
                return HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT);
            }
            const unsigned long long from = head + 30 + Get(head + 26, 2) + Get(head + 28, 2);
            if (from > m_in.size || e.packed > m_in.size - from) {
                return HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT);
            }
            Output out(Long(at));
            if (!out) {
                return HRESULT_FROM_WIN32(GetLastError());
            }
            DWORD crc = 0;
            unsigned long long written = 0;
            bool full = false;
            auto keep = [&](const uint8_t* data, size_t size) {
                crc = deflate::Crc(crc, data, size);
                written += size;
                if (written > e.size) {
                    return false;  // More than it said, so it's broken or worse.
                }
                full = !out.Write(data, size);
                return !full;
            };
            const bool good = e.method == 0 ? (e.packed == e.size && (!e.size || keep(m_in.data + from, (size_t)e.size))) : deflate::Unpacker::Unpack(m_in.data + from, (size_t)e.packed, keep);
            if (full) {
                return HRESULT_FROM_WIN32(ERROR_DISK_FULL);
            }
            if (!good || crc != e.crc || written != e.size) {
                return HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT);
            }
            FILETIME local, utc;
            if (DosDateTimeToFileTime((WORD)(e.time >> 16), (WORD)e.time, &local) && LocalFileTimeToFileTime(&local, &utc)) {
                SetFileTime(out.Handle(), nullptr, nullptr, &utc);
            }
        }
        return S_OK;
    }

    // Its folders and its name, without what isn't allowed or leads outside.
    static std::vector<std::wstring> Safe(const std::wstring& name) {
        std::vector<std::wstring> parts;
        for (size_t at = 0; at <= name.size();) {
            const size_t end = std::min(name.find(L'/', at), name.size());
            std::wstring part = name.substr(at, end - at);
            for (wchar_t& c : part) {
                if (c < 32 || wcschr(L"<>:\"|?*\\", c)) {
                    c = L'_';
                }
            }
            while (!part.empty() && (part.back() == L'.' || part.back() == L' ')) {
                part.pop_back();
            }
            if (!part.empty()) {
                parts.push_back(part);
            }
            at = end + 1;
        }
        return parts;
    }

   private:
    unsigned long long Get(unsigned long long at, int size) const {
        unsigned long long value = 0;
        for (int i = 0; i < size && at < m_in.size && m_in.size - at >= (unsigned)size; i++) {
            value |= (unsigned long long)m_in.data[at + i] << 8 * i;
        }
        return value;
    }
    static std::wstring Long(const std::wstring& path) { return path.size() > 240 && !path.starts_with(L"\\\\") ? L"\\\\?\\" + path : path; }
    static bool IsUtf8(const std::string& s) { return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0) > 0; }
    static std::wstring Old(const std::string& s) {
        std::wstring out(s.size(), L'\0');
        out.resize(MultiByteToWideChar(CP_OEMCP, 0, s.data(), (int)s.size(), out.data(), (int)out.size()));
        return out;
    }
    Mapped m_in;
};

}  // namespace zip
