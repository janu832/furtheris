// Looks whether there's a newer version among the releases on GitHub. It's only
// installed when someone clicks that, and only if it's exactly the file that GitHub
// says it is.
#pragma once
#include <bcrypt.h>

#include "json.h"
#include "net.h"

namespace updates {

inline constexpr PCWSTR kLatest = L"https://api.github.com/repos/janu832/furtheris/releases/latest";

inline std::wstring Small(std::wstring text) {
    CharLowerBuffW(text.data(), (DWORD)text.size());
    return text;
}

struct Release {
    std::wstring version, address, digest, page;
    unsigned long long size = 0;
    explicit operator bool() const { return !version.empty(); }
};

// "v0.16.2" and "0.16": compared number by number.
inline std::vector<int> Numbers(const std::wstring& version) {
    std::vector<int> all;
    for (size_t at = version.starts_with(L"v") ? 1 : 0; at < version.size() && iswdigit(version[at]);) {
        all.push_back(_wtoi(version.c_str() + at));
        at = version.find(L'.', at);
        at = at == std::wstring::npos ? version.size() : at + 1;
    }
    while (!all.empty() && all.back() == 0) {
        all.pop_back();
    }
    return all;
}
inline bool IsNewer(const std::wstring& a, const std::wstring& than) { return Numbers(a) > Numbers(than); }

// Nothing if there's no program in it, or nothing to check it with.
inline Release Read(const std::string& text) {
    const Json json = Json::Read(text), &assets = json["assets"];
    Release r;
    if (json["draft"].Is() || json["prerelease"].Is()) {
        return r;
    }
    for (size_t i = 0; i < assets.Size(); i++) {
        const Json& a = assets[i];
        const std::wstring name = Small(a["name"].Text()), address = a["browser_download_url"].Text(), digest = a["digest"].Text();
        if (name.starts_with(L"furtheris") && name.ends_with(L".exe") && address.starts_with(L"https://github.com/janu832/furtheris/releases/download/") && digest.starts_with(L"sha256:") && digest.size() == 7 + 64) {
            r = {json["tag_name"].Text(), address, digest.substr(7), json["html_url"].Text(), (unsigned long long)std::max(0.0, a["size"].Number())};
            break;
        }
    }
    if (Numbers(r.version).empty()) {
        r = {};
    }
    return r;
}
inline Release Latest() {
    const net::Answer answer = net::Get(kLatest, 1 << 20, L"application/vnd.github+json");
    return answer.Ok() ? Read(answer.body) : Release{};
}

class Sha256 {
   public:
    Sha256() {
        if (BCryptOpenAlgorithmProvider(&m_kind, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0) {
            BCryptCreateHash(m_kind, &m_hash, nullptr, 0, nullptr, 0, 0);
        }
    }
    ~Sha256() {
        if (m_hash) BCryptDestroyHash(m_hash);
        if (m_kind) BCryptCloseAlgorithmProvider(m_kind, 0);
    }
    void Add(const void* data, size_t size) { BCryptHashData(m_hash, (PUCHAR)data, (ULONG)size, 0); }
    std::wstring Done() {
        UCHAR sum[32]{};
        if (!m_hash || BCryptFinishHash(m_hash, sum, sizeof(sum), 0) != 0) {
            return L"";
        }
        std::wstring text;
        for (UCHAR c : sum) {
            text += Format(L"%02x", c);
        }
        return text;
    }

   private:
    BCRYPT_ALG_HANDLE m_kind = nullptr;
    BCRYPT_HASH_HANDLE m_hash = nullptr;
};

// Returns the path of the new program, or nothing. `progress` gets 0..1.
inline std::wstring Download(const Release& release, const std::function<void(float)>& progress) {
    const std::wstring folder = DataFolder() + L"\\update", path = folder + L"\\Furtheris-" + release.version + L".exe";
    CreateDirectoryW(folder.c_str(), nullptr);
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return L"";
    }
    Sha256 sum;
    unsigned long long got = 0;
    const int status = net::Fetch(release.address, [&](const char* data, size_t size, unsigned long long) {
        DWORD written = 0;
        got += size;
        sum.Add(data, size);
        if (progress && release.size) {
            progress((float)((double)got / release.size));
        }
        return got <= (100ULL << 20) && WriteFile(file, data, (DWORD)size, &written, nullptr) && written == size;
    });
    CloseHandle(file);
    if (status == 200 && sum.Done() == Small(release.digest)) {
        return path;
    }
    Log(Format(L"An update that isn't what it should be: %d, %llu bytes", status, got));
    DeleteFileW(path.c_str());
    return L"";
}

}  // namespace updates
