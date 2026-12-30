// What was copied lately. Only kept in memory, and nothing that an app marks as
// secret, like password managers do.
#pragma once
#include <deque>

#include "../core/settings.h"

class Clips {
   public:
    struct Clip {
        std::wstring text;
        SYSTEMTIME when{};
    };
    static constexpr size_t kMost = 60;

    void Start(HWND window) {
        if (!m_window && AddClipboardFormatListener(window)) {
            m_window = window;
        }
    }
    void Stop() {
        if (m_window) {
            RemoveClipboardFormatListener(m_window);
            m_window = nullptr;
        }
        m_all.clear();
    }
    bool IsOn() const { return m_window != nullptr; }

    // After WM_CLIPBOARDUPDATE.
    void Look() {
        static const UINT ignore = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing"), viewer = RegisterClipboardFormatW(L"Clipboard Viewer Ignore"),
                          history = RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
        if (!IsClipboardFormatAvailable(CF_UNICODETEXT) || IsClipboardFormatAvailable(ignore) || IsClipboardFormatAvailable(viewer) || !Open()) {
            return;
        }
        bool wanted = true;
        if (HANDLE data = GetClipboardData(history)) {
            if (const DWORD* allowed = (const DWORD*)GlobalLock(data)) {
                wanted = *allowed != 0;
                GlobalUnlock(data);
            }
        }
        std::wstring text;
        if (HANDLE data = wanted ? GetClipboardData(CF_UNICODETEXT) : nullptr) {
            if (const wchar_t* at = (const wchar_t*)GlobalLock(data)) {
                const size_t most = std::min<size_t>(GlobalSize(data) / sizeof(wchar_t), 200000);
                text.assign(at, wcsnlen(at, most));
                GlobalUnlock(data);
            }
        }
        CloseClipboard();
        Add(std::move(text));
    }
    void Add(std::wstring text) {
        if (text.find_first_not_of(L" \t\r\n") == std::wstring::npos) {
            return;
        }
        std::erase_if(m_all, [&](const Clip& clip) { return clip.text == text; });
        Clip clip{std::move(text)};
        GetLocalTime(&clip.when);
        m_all.push_front(std::move(clip));
        if (m_all.size() > kMost) {
            m_all.pop_back();
        }
        // A few whole books at most.
        size_t letters = 0;
        for (size_t i = 0; i < m_all.size(); i++) {
            if ((letters += m_all[i].text.size()) > 1500000 && i >= 5) {
                m_all.erase(m_all.begin() + i, m_all.end());
            }
        }
    }
    const std::deque<Clip>& All() const { return m_all; }

    // On one line, with single spaces.
    static std::wstring Line(const std::wstring& text, size_t most = 160) {
        std::wstring line;
        for (wchar_t c : text) {
            const bool space = c == L' ' || c == L'\t' || c == L'\r' || c == L'\n';
            if (space ? !line.empty() && line.back() != L' ' : true) {
                line += space ? L' ' : c;
            }
            if (line.size() >= most) {
                return line + L"…";
            }
        }
        return line;
    }

   private:
    bool Open() {
        for (int i = 0; i < 4; i++) {
            if (OpenClipboard(m_window)) {
                return true;
            }
            Sleep(5);  // Someone else has it for a moment.
        }
        return false;
    }
    HWND m_window = nullptr;
    std::deque<Clip> m_all;
};
