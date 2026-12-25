// Asks the internet for something. Only over HTTPS, and only what a part of the
// program that was turned on needs. Never on a thread that draws.
#pragma once
#include <winhttp.h>

#include "base.h"

namespace net {

struct Answer {
    int status = 0;  // 0: there was none.
    std::string body;
    bool Ok() const { return status == 200; }
};

// `more` gets every part of what comes. It stops when that says no.
inline int Fetch(const std::wstring& url, const std::function<bool(const char*, size_t, unsigned long long total)>& more, PCWSTR accept = nullptr) {
    struct Closer {
        HINTERNET h;
        ~Closer() {
            if (h) {
                WinHttpCloseHandle(h);
            }
        }
    };
    URL_COMPONENTS parts{};
    WCHAR host[256] = L"";
    std::vector<WCHAR> path(4096);
    parts.dwStructSize = sizeof(parts);
    parts.lpszHostName = host, parts.dwHostNameLength = ARRAYSIZE(host);
    parts.lpszUrlPath = path.data(), parts.dwUrlPathLength = (DWORD)path.size();
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) {
        return 0;
    }
    const Closer session{WinHttpOpen((std::wstring(L"Furtheris/") + kVersion).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.h) {
        return 0;
    }
    WinHttpSetTimeouts(session.h, 8000, 8000, 10000, 15000);
    // Packed answers would save little, and Windows can't unpack those of Open-Meteo.
    const Closer connection{WinHttpConnect(session.h, host, parts.nPort, 0)};
    const Closer request{connection.h ? WinHttpOpenRequest(connection.h, L"GET", path.data(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr};
    if (!request.h) {
        return 0;
    }
    if (accept) {
        WinHttpAddRequestHeaders(request.h, (std::wstring(L"Accept: ") + accept).c_str(), (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }
    if (!WinHttpSendRequest(request.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request.h, nullptr)) {
        Log(Format(L"Internet: %s, %u", host, GetLastError()));
        return 0;
    }
    DWORD status = 0, size = sizeof(status);
    WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
    unsigned long long total = 0;
    WCHAR length[32] = L"";
    size = sizeof(length);
    if (WinHttpQueryHeaders(request.h, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, length, &size, WINHTTP_NO_HEADER_INDEX)) {
        total = _wcstoui64(length, nullptr, 10);
    }
    std::vector<char> part(1 << 16);
    for (DWORD got = 0; WinHttpReadData(request.h, part.data(), (DWORD)part.size(), &got);) {
        if (!got) {
            return (int)status;
        }
        if (!more(part.data(), got, total)) {
            return 0;
        }
    }
    Log(Format(L"Internet: %s broke off, %u", host, GetLastError()));
    return 0;
}

inline Answer Get(const std::wstring& url, size_t most = 4 << 20, PCWSTR accept = nullptr) {
    Answer answer;
    answer.status = Fetch(url, [&](const char* data, size_t size, unsigned long long) {
        answer.body.append(data, size);
        return answer.body.size() <= most;
    }, accept);
    return answer;
}

// For a part of an address.
inline std::wstring Escape(const std::wstring& text) {
    std::wstring out;
    for (const unsigned char c : Utf8(text)) {
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.' || c == '~') {
            out += (wchar_t)c;
        } else {
            out += Format(L"%%%02X", c);
        }
    }
    return out;
}

}  // namespace net
