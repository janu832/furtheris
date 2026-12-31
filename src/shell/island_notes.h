// What apps say, on the island as it comes: like the banners of Windows, which
// aren't seen in the meantime.
#pragma once
#include "island_cards.h"
#include "notifications.h"
#include "status.h"

// The window that Windows shows its banners in. It belongs to a part of Windows and
// stays there, so it's only made invisible, and clicks go through it.
namespace toast_window {

// Its title is all that tells it from other windows of the same process. In a
// language that isn't here it stays as it is, and the banner is seen twice.
inline bool IsIt(HWND window) {
    WCHAR title[64] = L"";
    GetWindowTextW(window, title, ARRAYSIZE(title));
    for (PCWSTR name : {L"New notification", L"Nowe powiadomienie", L"Neue Benachrichtigung", L"Nouvelle notification", L"Nueva notificación", L"Nuova notifica", L"Nova notificação", L"Nieuwe melding"}) {
        if (_wcsicmp(title, name) == 0) {
            DWORD pid = 0;
            GetWindowThreadProcessId(window, &pid);
            const std::wstring path = listeners::PathOf(pid);
            return path.empty() || StrStrIW(path.c_str(), L"\\ShellExperienceHost.exe") || StrStrIW(path.c_str(), L"\\ShellHost.exe") || StrStrIW(path.c_str(), L"\\explorer.exe");
        }
    }
    return false;
}
inline constexpr PCWSTR kMark = L"FurtherisToast";

inline void Hide(bool hide) {
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"Windows.UI.Core.CoreWindow", nullptr));) {
        const bool ours = GetPropW(w, kMark) != nullptr;
        if (ours == hide || (hide && !IsIt(w))) {
            continue;
        }
        const LONG_PTR style = GetWindowLongPtrW(w, GWL_EXSTYLE);
        bool done;
        if (hide) {
            // The mark says too what it had before, or nobody could put it back.
            if (!SetPropW(w, kMark, (HANDLE)(UINT_PTR)(1 | (style & WS_EX_LAYERED ? 2 : 0)))) {
                continue;
            }
            SetWindowLongPtrW(w, GWL_EXSTYLE, style | WS_EX_LAYERED | WS_EX_TRANSPARENT);
            done = SetLayeredWindowAttributes(w, 0, 0, LWA_ALPHA);
        } else {
            const UINT_PTR had = (UINT_PTR)GetPropW(w, kMark);
            done = SetLayeredWindowAttributes(w, 0, 255, LWA_ALPHA);
            SetWindowLongPtrW(w, GWL_EXSTYLE, had & 2 ? style & ~(LONG_PTR)WS_EX_TRANSPARENT : style & ~(LONG_PTR)(WS_EX_TRANSPARENT | WS_EX_LAYERED));
            RemovePropW(w, kMark);
        }
        Log(Format(L"The banners of Windows: %s, %d", hide ? L"hidden" : L"seen", done));
    }
}

}  // namespace toast_window

class NoteCards {
   public:
    std::function<void(IslandCard)> show;
    std::function<void(const std::wstring& id)> remove;
    std::function<void(long long order)> put;  // It was looked at, so it's nothing new any more.

    // Loads the picture of the app on a thread of its own, and then it's shown by `Look`.
    void Add(std::vector<notifications::Note> notes) {
        // The latest of each app, and not more than anyone can read.
        std::sort(notes.begin(), notes.end(), [](auto& a, auto& b) { return a.time > b.time; });
        std::set<std::wstring> apps;
        std::vector<notifications::Note> news;
        for (auto& note : notes) {
            if (apps.size() < 3 && apps.insert(note.app).second) {
                news.push_back(std::move(note));
            }
        }
        std::reverse(news.begin(), news.end());
        if (news.empty()) {
            return;
        }
        std::thread([made = m_made, news = std::move(news)]() mutable {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            for (auto& note : news) {
                std::shared_ptr<IconImage> icon;
                {
                    std::lock_guard lock(made->mutex);
                    if (const auto had = made->icons.find(note.app); had != made->icons.end()) {
                        icon = had->second;
                    }
                }
                if (!icon) {
                    ComPtr<IShellItem> item;
                    if (SUCCEEDED(SHCreateItemFromParsingName((L"shell:AppsFolder\\" + note.app).c_str(), nullptr, IID_PPV_ARGS(&item)))) {
                        icon = LoadIconOf(item.Get(), 96);
                    }
                }
                std::lock_guard lock(made->mutex);
                if (icon) {
                    icon->keep = true;
                    made->icons[note.app] = icon;
                }
                made->ready.push_back({std::move(note), std::move(icon)});
            }
            if (SUCCEEDED(com)) {
                CoUninitialize();
            }
        }).detach();
    }
    void Look() {
        std::vector<Ready> ready;
        {
            std::lock_guard lock(m_made->mutex);
            ready.swap(m_made->ready);
        }
        for (auto& one : ready) {
            show(CardOf(one.note, one.icon));
        }
    }

    IslandCard CardOf(const notifications::Note& note, std::shared_ptr<IconImage> icon) const {
        IslandCard card;
        card.id = L"note:" + note.app;
        card.title = note.title, card.text = note.body;
        card.picture = std::move(icon);
        card.lines = 2;
        card.rank = IslandCard::kNote;
        for (size_t i = 0; i < note.buttons.size() && i < 2; i++) {
            card.buttons.push_back({note.buttons[i].text});
        }
        card.below = true;
        card.seconds = note.waits ? 25 : card.buttons.empty() ? 5 : 7;  // As long as in Windows.
        auto open = [this, id = card.id, note](int button) {
            remove(id);
            put(note.order);
            if (button < 0) {
                notifications::Open(note.app, note.type, note.launch);
            } else if (button < (int)note.buttons.size()) {
                notifications::Open(note.app, note.buttons[button].type, note.buttons[button].arguments);
            }
        };
        card.onButton = open;
        card.onClick = [open] { open(-1); };
        card.onClose = [this, order = note.order] { put(order); };
        return card;
    }

   private:
    struct Ready {
        notifications::Note note;
        std::shared_ptr<IconImage> icon;
    };
    struct Made {
        std::mutex mutex;
        std::vector<Ready> ready;
        std::map<std::wstring, std::shared_ptr<IconImage>> icons;
    };
    std::shared_ptr<Made> m_made = std::make_shared<Made>();
};
