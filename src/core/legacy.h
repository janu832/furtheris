// This was called Tafla up to 0.9.3. What the user had there goes on here.
#pragma once
#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>

namespace legacy {

inline constexpr WCHAR kDock[] = L"TaflaDock", kRunning[] = L"Local\\TaflaRunning", kName[] = L"Tafla";

inline std::string Renamed(std::string text) {
    // Files that Windows may have written in UTF-16 have the same words with zeros in between.
    for (const bool wide : {false, true}) {
        for (auto [was, is] : {std::pair<std::string, std::string>{"tafla:", "furtheris:"}, {"Tafla.", "Furtheris."}, {"TaflaSettings", "FurtherisSettings"}}) {
            auto spaced = [&](const std::string& s) {
                std::string out;
                for (char c : s) {
                    out += c;
                    if (wide) {
                        out += '\0';
                    }
                }
                return out;
            };
            const std::string from = spaced(was), to = spaced(is);
            for (size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += to.size()) {
                text.replace(at, from.size(), to);
            }
        }
    }
    return text;
}

// Copies the settings, once. The old ones stay, for older versions.
inline void Copy(const std::wstring& from, const std::wstring& to) {
    namespace fs = std::filesystem;
    std::error_code error;
    if (fs::exists(to, error) || !fs::is_directory(from, error)) {
        return;
    }
    // Under another name until it's complete, so that half of it is never used.
    const fs::path part = to + L".new";
    fs::remove_all(part, error);
    fs::create_directories(part, error);
    for (fs::recursive_directory_iterator i(from, fs::directory_options::skip_permission_denied, error), end; !error && i != end; i.increment(error)) {
        const fs::path relative = i->path().lexically_relative(from);
        const std::wstring top = relative.begin()->wstring(), name = relative.filename().wstring();
        std::error_code ignored;
        if (top == L"inside" || top == L"shaders") {
            i.disable_recursion_pending();
            continue;
        }
        if (i->is_directory(ignored)) {
            fs::create_directories(part / relative, ignored);
            continue;
        }
        const std::wstring type = relative.extension().wstring();
        if (type == L".state" || name == L"log.txt" || name == L"log.old.txt" || name.starts_with(L"tafla-")) {
            continue;
        }
        fs::copy_file(i->path(), part / relative, fs::copy_options::overwrite_existing, ignored);
        // Only what's ours: the texts in `notes` belong to the user.
        if (relative.has_parent_path() || (type != L".ini" && type != L".txt")) {
            continue;
        }
        std::ifstream in(part / relative, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), {});
        in.close();
        const std::string now = Renamed(text);
        if (now != text) {
            std::ofstream(part / relative, std::ios::binary | std::ios::trunc) << now;
        }
    }
    fs::rename(part, to, error);
}

}  // namespace legacy
