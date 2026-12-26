// Shows ours where Windows would show its own: Files for a window of File
// Explorer, and a picker for the dialog in which an app opens or saves a file.
// Both are only watched from outside, nothing gets into other apps.
#pragma once
#include <condition_variable>
#include <deque>
#include <thread>

#include <exdisp.h>
#include <shldisp.h>

#include "../core/join.h"
#include "../apps/system_dialog.h"
#include "../core/settings.h"
#include "taskbar.h"
#include "windows.h"

namespace guards {

struct Place {
    std::wstring path;
    std::vector<std::wstring> chosen;
    bool found = false;
    int tabs = 0;
};

inline std::wstring Take(BSTR text) {
    std::wstring s = text ? std::wstring(text, SysStringLen(text)) : L"";
    SysFreeString(text);
    return s;
}

// What a window of File Explorer shows, asked like a script would do it.
inline Place PlaceOf(HWND window) {
    Place place;
    ComPtr<IShellWindows> all;
    long count = 0;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&all))) || FAILED(all->get_Count(&count))) {
        return place;
    }
    for (long i = 0; i < count; i++) {
        VARIANT index{};
        index.vt = VT_I4;
        index.lVal = i;
        ComPtr<IDispatch> one, document;
        ComPtr<IWebBrowserApp> browser;
        SHANDLE_PTR its = 0;
        if (FAILED(all->Item(index, &one)) || !one || FAILED(one.As(&browser)) || FAILED(browser->get_HWND(&its)) || (HWND)its != window) {
            continue;
        }
        place.tabs++;
        if (place.found || FAILED(browser->get_Document(&document)) || !document) {
            continue;
        }
        ComPtr<IShellFolderViewDual> view;
        ComPtr<Folder> folder;
        ComPtr<Folder2> newer;
        ComPtr<FolderItem> self;
        BSTR path = nullptr;
        if (FAILED(document.As(&view)) || FAILED(view->get_Folder(&folder)) || !folder || FAILED(folder.As(&newer)) ||
            FAILED(newer->get_Self(&self)) || !self || FAILED(self->get_Path(&path))) {
            continue;
        }
        place.path = Take(path);
        place.found = true;
        ComPtr<FolderItems> items;
        long n = 0;
        if (SUCCEEDED(view->SelectedItems(&items)) && items && SUCCEEDED(items->get_Count(&n))) {
            for (long k = 0; k < std::min(n, 50l); k++) {
                VARIANT at{};
                at.vt = VT_I4;
                at.lVal = k;
                ComPtr<FolderItem> item;
                if (SUCCEEDED(items->Item(at, &item)) && item && SUCCEEDED(item->get_Path(&path))) {
                    place.chosen.push_back(Take(path));
                }
            }
        }
    }
    return place;
}

// What our Files can show of that. Empty for what only Windows has.
inline std::wstring Ours(const std::wstring& path) {
    static const std::pair<PCWSTR, PCWSTR> known[] = {{L"::{20D04FE0-3AEA-1069-A2D8-08002B30309D}", L"furtheris:home"},   // This PC
                                                      {L"::{F874310E-B6B7-47DC-BC84-B9E6B38F5903}", L"furtheris:start"},  // Home
                                                      {L"::{679F85CB-0220-4080-B29B-5540CC05AAB6}", L"furtheris:start"},  // Quick access
                                                      {L"::{645FF040-5081-101B-9F08-00AA002F954E}", L"furtheris:bin"}};
    for (auto& [id, own] : known) {
        if (StrCmpIW(path.c_str(), id) == 0) {
            return own;
        }
    }
    return !path.starts_with(L"::") && PathIsDirectoryW(path.c_str()) ? path : L"";
}

class Guards {
   public:
    void Start() {
        m_thread = std::thread([this] { Run(); });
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
        dialogs::UnhideAll();
    }

    // The windows of File Explorer that are open already.
    void Adopt() {
        if (!g_settings.files || g_film) {
            return;
        }
        for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"CabinetWClass", nullptr));) {
            if (!OnScreen(w)) {
                dialogs::Hide(w);  // Windows keeps one ready, and shows it later.
            } else if (!GetPropW(w, dialogs::kHidden)) {
                std::lock_guard lock(m_mutex);
                m_old.push_back(w);
                m_wake.notify_all();
            }
        }
    }
    // From the thread that hears of windows, when one is made.
    void Created(HWND window) {
        if (film::Theirs(window)) {
            return;
        }
        if (g_settings.files && dialogs::ClassOf(window) == L"CabinetWClass") {
            dialogs::Hide(window);  // Before it's seen, which can be much later.
        }
        // The inside of a dialog for files is made before the dialog is shown, and
        // others don't have it. So it's never seen, not even for a moment.
        if (g_settings.dialogs && dialogs::ClassOf(window) == L"DUIViewWndClassName") {
            const HWND dialog = GetAncestor(window, GA_PARENT);
            if (dialog && dialogs::ClassOf(dialog) == L"#32770" && GetAncestor(dialog, GA_ROOT) == dialog && !IsWindowVisible(dialog) &&
                !GetPropW(dialog, dialogs::kLeave) && !GetPropW(dialog, dialogs::kHidden)) {
                dialogs::Hide(dialog);
                std::lock_guard lock(m_mutex);
                m_early.push_back({dialog, GetTickCount64()});
            }
        }
    }
    // When one is shown.
    void Shown(HWND window) {
        if (film::Theirs(window)) {
            return;
        }
        if (dialogs::ClassOf(window) == L"CabinetWClass") {
            if (!g_settings.files) {
                dialogs::Unhide(window);
            } else if (OnScreen(window) && !GetPropW(window, dialogs::kLeave) && !GetPropW(window, kQueued)) {
                SetPropW(window, kQueued, (HANDLE)1);
                dialogs::Hide(window);
                Add(window);
            }
            return;
        }
        if (g_settings.dialogs && dialogs::SystemDialog::MayBe(window) && !GetPropW(window, dialogs::kLeave) && !GetPropW(window, kQueued)) {
            SetPropW(window, kQueued, (HANDLE)1);
            DWORD pid = 0;
            GetWindowThreadProcessId(window, &pid);
            HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (process) {
                CloseHandle(process);
                dialogs::Hide(window);
                if (GetPropW(window, dialogs::kHidden)) {  // Not for apps that run as administrator.
                    Add(window);
                }
            }
        }
    }

   private:
    static constexpr PCWSTR kQueued = L"FurtherisQueued";

    static bool OnScreen(HWND window) { return IsWindowVisible(window) && !IsCloaked(window); }
    static void Leave(HWND window) {
        SetPropW(window, dialogs::kLeave, (HANDLE)1);
        RemovePropW(window, kQueued);
        dialogs::Unhide(window);
    }
    void Add(HWND window) {
        std::lock_guard lock(m_mutex);
        m_queue.push_back(window);
        m_wake.notify_all();
    }

    void Run() {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        std::unique_lock lock(m_mutex);
        while (!m_stop) {
            if (!m_old.empty()) {
                const HWND window = m_old.back();
                m_old.pop_back();
                lock.unlock();
                // With tabs it stays, as they would be lost.
                if (const Place place = PlaceOf(window); place.tabs == 1 && !Ours(place.path).empty()) {
                    dialogs::Hide(window);
                    Folder(window);
                } else {
                    Leave(window);
                }
                lock.lock();
                continue;
            }
            if (m_queue.empty()) {
                m_wake.wait_for(lock, std::chrono::milliseconds(m_waiting.empty() && m_early.empty() ? 5000 : 500));
                if (m_queue.empty()) {
                    lock.unlock();
                    Check();
                    lock.lock();
                    continue;
                }
            }
            const HWND window = m_queue.front();
            m_queue.pop_front();
            lock.unlock();
            if (dialogs::ClassOf(window) == L"CabinetWClass") {
                Folder(window);
            } else {
                Dialog(window);
            }
            lock.lock();
        }
        lock.unlock();
        CoUninitialize();
    }

    void Folder(HWND window) {
        const ULONGLONG start = GetTickCount64();
        Place place;
        while (IsWindow(window) && GetTickCount64() - start < 2500) {
            place = PlaceOf(window);
            if (place.found && !place.path.empty()) {
                // One that was kept ready only goes to its folder now, and what was
                // asked to be shown gets chosen a moment later.
                for (int i = 0, same = 0; i < 12 && same < (Ours(place.path) == place.path ? 5 : 10) && place.chosen.empty(); i++) {
                    Sleep(40);
                    const Place again = PlaceOf(window);
                    if (!again.found) {
                        break;
                    }
                    same = again.path == place.path ? same + 1 : 0;
                    place = again;
                }
                break;
            }
            Sleep(30);
        }
        const std::wstring ours = place.found ? Ours(place.path) : L"";
        Log(L"Explorer window: " + (place.found ? place.path : L"?") + Format(L", %zu chosen, %d ms", place.chosen.size(), (int)(GetTickCount64() - start)));
        if (ours.empty()) {
            Leave(window);
            return;
        }
        std::wstring what = ours == L"furtheris:start" ? L"" : L" \"" + ours + (ours.ends_with(L'\\') ? L"\\\"" : L"\"");
        if (!place.chosen.empty() && ours == place.path) {
            what = L" \"/select " + place.chosen[0] + L"\"";
        }
        if (taskbar::Spawn(L"--files" + what)) {
            RemovePropW(window, kQueued);  // It may be kept for the next time.
            PostMessageW(window, WM_CLOSE, 0, 0);
        } else {
            Leave(window);
        }
    }

    void Dialog(HWND window) {
        dialogs::SystemDialog dialog;
        bool ok = false;
        // Some of it comes a moment after the window.
        for (int i = 0; i < 12 && IsWindow(window); i++) {
            ok = dialog.Read(window);
            if (ok && !dialog.address.empty()) {
                break;
            }
            Sleep(25);
        }
        Log(L"Dialog: " + dialog.Describe());
        if (!ok || dialog.strange || !taskbar::Spawn(Format(L"--pick %llu", (unsigned long long)(ULONG_PTR)window))) {
            SetPropW(window, dialogs::kLeave, (HANDLE)1);
            dialogs::Unhide(window);
            return;
        }
        m_waiting.push_back({window, GetTickCount64()});
    }

    // An app must never wait for a dialog that nobody can see.
    void Check() {
        std::vector<HWND> late;
        {
            std::lock_guard lock(m_mutex);
            std::erase_if(m_early, [&](const Waiting& one) {
                if (!IsWindow(one.window) || GetPropW(one.window, kQueued) || GetPropW(one.window, dialogs::kLeave)) {
                    return true;
                }
                if (GetTickCount64() - one.seen < 1000 || !IsWindowVisible(one.window)) {
                    return false;
                }
                late.push_back(one.window);  // Windows didn't tell that it's shown.
                return true;
            });
        }
        for (HWND window : late) {
            Shown(window);
        }
        std::vector<HWND> served;
        for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"FurtherisFiles", nullptr));) {
            served.push_back((HWND)GetPropW(w, dialogs::kPicker));
        }
        std::erase_if(m_waiting, [&](Waiting& one) {
            if (!IsWindow(one.window) || !GetPropW(one.window, dialogs::kHidden)) {
                return true;
            }
            const ULONGLONG now = GetTickCount64();
            if (std::find(served.begin(), served.end(), one.window) != served.end()) {
                one.seen = now;
            }
            if (now - one.seen < 3500) {
                return false;
            }
            Log(L"Dialog: ours is gone");
            RemovePropW(one.window, kQueued);
            SetPropW(one.window, dialogs::kLeave, (HANDLE)1);
            dialogs::Unhide(one.window);
            return true;
        });
    }

    struct Waiting {
        HWND window;
        ULONGLONG seen;
    };
    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<HWND> m_queue, m_old;
    std::vector<Waiting> m_waiting;  // Only used on the thread.
    std::vector<Waiting> m_early;    // Hidden before they were shown.
    bool m_stop = false;
};

}  // namespace guards
