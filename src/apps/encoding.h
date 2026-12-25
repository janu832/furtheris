// Text files: finds out how one is encoded, and writes it back in the same way.
#pragma once
#include "../core/base.h"

struct TextFormat {
    enum Encoding { Utf8Plain, Utf8Bom, Utf16Le, Utf16Be, Ansi } encoding = Utf8Plain;
    enum Eol { CrLf, Lf, Cr } eol = CrLf;

    PCWSTR EolText() const { return eol == CrLf ? L"\r\n" : eol == Lf ? L"\n" : L"\r"; }
    PCWSTR EolName() const { return eol == CrLf ? L"Windows (CRLF)" : eol == Lf ? L"Unix (LF)" : L"Mac (CR)"; }
    static PCWSTR Name(Encoding e) {
        static const PCWSTR names[] = {L"UTF-8", L"UTF-8 z BOM", L"UTF-16 LE", L"UTF-16 BE", L"ANSI"};
        return names[e];
    }
};

inline std::wstring DecodeText(const std::string& bytes, TextFormat& format) {
    std::wstring text;
    const auto* b = (const unsigned char*)bytes.data();
    const size_t n = bytes.size();
    if (n >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) {
        format.encoding = TextFormat::Utf8Bom;
        text = Wide(bytes.substr(3));
    } else if (n >= 2 && ((b[0] == 0xFF && b[1] == 0xFE) || (b[0] == 0xFE && b[1] == 0xFF))) {
        const bool big = b[0] == 0xFE;
        format.encoding = big ? TextFormat::Utf16Be : TextFormat::Utf16Le;
        for (size_t i = 2; i + 1 < n; i += 2) {
            text += (wchar_t)(big ? b[i] << 8 | b[i + 1] : b[i + 1] << 8 | b[i]);
        }
    } else if (n == 0 || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), (int)n, nullptr, 0) > 0) {
        format.encoding = TextFormat::Utf8Plain;
        text = Wide(bytes);
    } else {
        format.encoding = TextFormat::Ansi;
        int w = MultiByteToWideChar(CP_ACP, 0, bytes.data(), (int)n, nullptr, 0);
        text.resize(w);
        MultiByteToWideChar(CP_ACP, 0, bytes.data(), (int)n, text.data(), w);
    }
    const size_t end = text.find_first_of(L"\r\n");
    format.eol = end == std::wstring::npos                                ? TextFormat::CrLf
                 : text[end] == L'\n'                                      ? TextFormat::Lf
                 : end + 1 < text.size() && text[end + 1] == L'\n' ? TextFormat::CrLf
                                                                   : TextFormat::Cr;
    return text;
}

// `lossy` is set if some characters don't exist in the encoding.
inline std::string EncodeText(const std::wstring& text, TextFormat::Encoding encoding, bool& lossy) {
    lossy = false;
    switch (encoding) {
        case TextFormat::Utf8Bom:
            return "\xEF\xBB\xBF" + Utf8(text);
        case TextFormat::Utf16Le:
        case TextFormat::Utf16Be: {
            const bool big = encoding == TextFormat::Utf16Be;
            std::string out = big ? "\xFE\xFF" : "\xFF\xFE";
            for (wchar_t c : text) {
                const char lo = (char)(c & 0xFF), hi = (char)(c >> 8);
                out += big ? hi : lo;
                out += big ? lo : hi;
            }
            return out;
        }
        case TextFormat::Ansi: {
            BOOL used = FALSE;
            int n = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, text.data(), (int)text.size(), nullptr, 0, nullptr, &used);
            std::string out(n, '\0');
            WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, text.data(), (int)text.size(), out.data(), n, nullptr, &used);
            lossy = used != FALSE;
            return out;
        }
        default:
            return Utf8(text);
    }
}

// Through a temporary file, so that a crash can't leave half of a document.
inline bool SaveBytes(const std::wstring& path, const std::string& bytes, std::wstring& error) {
    const std::wstring temporary = path + L".furtheris-tmp";
    HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD failed = file == INVALID_HANDLE_VALUE ? GetLastError() : 0;
    if (!failed) {
        for (size_t at = 0; at < bytes.size() && !failed;) {
            DWORD written = 0;
            if (!WriteFile(file, bytes.data() + at, (DWORD)std::min<size_t>(bytes.size() - at, 1 << 24), &written, nullptr)) {
                failed = GetLastError();
            }
            at += written;
        }
        if (!failed && !FlushFileBuffers(file)) {
            failed = GetLastError();
        }
        CloseHandle(file);
        if (!failed) {
            // Keeps the permissions and other properties of the old file.
            if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
                if (!ReplaceFileW(path.c_str(), temporary.c_str(), nullptr, REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr)) {
                    failed = GetLastError();
                }
            } else if (!MoveFileExW(temporary.c_str(), path.c_str(), 0)) {
                failed = GetLastError();
            }
        }
        if (failed) {
            DeleteFileW(temporary.c_str());
        }
    }
    if (failed) {
        PWSTR message = nullptr;
        FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, failed,
                       0, (PWSTR)&message, 0, nullptr);
        error = message ? message : L"";
        LocalFree(message);
    }
    return failed == 0;
}
