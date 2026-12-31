// Win+E for our file manager, Win+I for our settings of Windows, Win+N for our
// notifications, Win+V for what was copied, Win+Tab for all windows, Alt+Tab, and
// the Windows key for all apps. Windows keeps these shortcuts for itself, so they're taken before Windows sees them.
#pragma once
#include <thread>

#include "../core/join.h"
#include "../shots/open.h"
#include "taskbar.h"

class WinKeys {
   public:
    struct Wanted {
        bool files = false, system = false, start = false, notes = false, clips = false, windows = false, tabs = false, look = false, widgets = false, shots = false;
        bool pose = false;  // Told right before Windows takes a screenshot.
        HWND shell = nullptr;
    };

    ~WinKeys() { Set({}); }

    void Set(const Wanted& w) {
        s_shell = w.shell;
        s_pose = w.pose ? w.shell : nullptr;
        s_files = w.files, s_system = w.system, s_start = w.start, s_notes = w.notes, s_clips = w.clips, s_windows = w.windows, s_tabs = w.tabs, s_look = w.look, s_widgets = w.widgets, s_shots = w.shots;
        const bool on = w.files || w.system || w.start || w.notes || w.clips || w.windows || w.tabs || w.look || w.widgets || w.shots || w.pose;
        if (on == m_thread.joinable()) {
            return;
        }
        if (on) {
            // A thread that does nothing else, so that typing never waits.
            HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            m_thread = std::thread([this, ready] {
                MSG msg;
                PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
                m_id = GetCurrentThreadId();
                SetEvent(ready);
                SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
                HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, Hook, GetModuleHandleW(nullptr), 0);
                while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
                    if (msg.message == WM_APP + 1) {
                        static constexpr PCWSTR what[] = {L"bar", L"record", L"screen", L"part"};
                        shots::Open(what[msg.wParam & 3]);
                    } else if (msg.message == WM_APP) {
                        taskbar::Start(msg.wParam == 'E' ? L"--files" : L"--system");
                    }
                }
                if (hook) {
                    UnhookWindowsHookEx(hook);
                }
            });
            WaitForSingleObject(ready, 2000);
            CloseHandle(ready);
        } else {
            PostThreadMessageW(m_id, WM_QUIT, 0, 0);
            JoinThread(m_thread);
        }
    }

    // The Windows key alone, and others. They arrive as shortcuts that nothing
    // else uses, as only who gets a shortcut may come to the front. The last one
    // is for when Alt is let go of after Alt+Tab.
    static constexpr WORD kStart = 0x9E, kNotes = 0x9D, kClips = 0x9C, kWindows = 0x9B, kChosen = 0x9A, kLook = 0x99, kWidgets = 0x98;
    // For the shell's window: a screenshot, and a step (or 0 to stop) of Alt+Tab.
    static constexpr UINT kPose = WM_APP + 41, kTab = WM_APP + 42;
    static inline std::atomic<bool> s_start = false, s_notes = false, s_clips = false, s_windows = false, s_tabs = false, s_look = false, s_widgets = false;
    static inline std::atomic<HWND> s_pose = nullptr, s_shell = nullptr;

   private:
    // Marks what's sent from here.
    static constexpr ULONG_PTR kOurs = 0x46757274;
    static bool Send(std::initializer_list<std::pair<WORD, bool>> keys) {
        INPUT input[6]{};
        UINT n = 0;
        for (auto [key, up] : keys) {
            input[n].type = INPUT_KEYBOARD;
            input[n].ki.wVk = key;
            input[n].ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
            input[n].ki.dwExtraInfo = kOurs;
            n++;
        }
        return SendInput(n, input, sizeof(INPUT)) == n;
    }

    static bool OnDesktop() {
        const HWND window = GetForegroundWindow();
        WCHAR name[32] = L"";
        GetClassNameW(window, name, ARRAYSIZE(name));
        if (wcscmp(name, L"Progman") != 0 && wcscmp(name, L"WorkerW") != 0) {
            return false;
        }
        GUITHREADINFO info{};
        info.cbSize = sizeof(info);
        name[0] = 0;
        return GetGUIThreadInfo(GetWindowThreadProcessId(window, nullptr), &info) && info.hwndFocus && GetClassNameW(info.hwndFocus, name, ARRAYSIZE(name)) && wcscmp(name, L"SysListView32") == 0;
    }

    // Which of the screenshots a key is for, with what's held right now: 0 the bar, 1 a
    // recording, 2 all of the screen, 3 a part. The numbers are those of a Mac.
    static int ShotOf(DWORD key) {
        auto down = [](int k) { return GetAsyncKeyState(k) < 0; };
        const bool windows = down(VK_LWIN) || down(VK_RWIN), shift = down(VK_SHIFT);
        if (down(VK_CONTROL) || down(VK_MENU)) {
            return -1;
        }
        if (key == VK_SNAPSHOT) {
            return shift ? -1 : windows ? 2 : 0;
        }
        if (!windows || !shift) {
            return -1;
        }
        return key == 'S' || key == '4' ? 3 : key == 'R' ? 1 : key == '3' ? 2 : key == '5' ? 0 : -1;
    }

    static LRESULT CALLBACK Hook(int code, WPARAM wParam, LPARAM lParam) {
        const auto* key = (const KBDLLHOOKSTRUCT*)lParam;
        if (code != HC_ACTION || key->dwExtraInfo == kOurs) {
            return CallNextHookEx(nullptr, code, wParam, lParam);
        }
        const bool pressed = wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN, windows = key->vkCode == VK_LWIN || key->vkCode == VK_RWIN;
        auto down = [](int k) { return GetAsyncKeyState(k) < 0; };
        static DWORD taken = 0, alone = 0;
        if (windows) {
            if (pressed) {
                // Still alone when it's repeated, but not with others already held.
                if (!alone) {
                    alone = down(VK_CONTROL) || down(VK_SHIFT) || down(VK_MENU) ? 0 : key->vkCode;
                }
            } else {
                const bool was = alone == key->vkCode && !down(VK_LBUTTON) && !down(VK_RBUTTON) && !down(VK_MBUTTON);
                alone = 0;
                // Windows gets the key too, after something that keeps Start closed.
                if (was && s_start && Send({{kStart, false}, {kStart, true}, {(WORD)key->vkCode, true}})) {
                    return 1;
                }
            }
            return CallNextHookEx(nullptr, code, wParam, lParam);
        }
        // Alt+Tab, for as long as Alt is held.
        static bool tabbing = false;
        static DWORD swallowed = 0;
        const bool alt = key->vkCode == VK_LMENU || key->vkCode == VK_RMENU || key->vkCode == VK_MENU;
        if (alt && !pressed && tabbing) {
            tabbing = false;
            if (Send({{kChosen, false}, {kChosen, true}, {(WORD)key->vkCode, true}})) {
                return 1;
            }
        }
        if (!pressed && swallowed && key->vkCode == swallowed) {
            swallowed = 0;
            return 1;
        }
        if (pressed && (tabbing || (key->vkCode == VK_TAB && s_tabs && (key->flags & LLKHF_ALTDOWN) && !down(VK_CONTROL) && !down(VK_LWIN) && !down(VK_RWIN)))) {
            const DWORD k = key->vkCode;
            const int step = k == VK_TAB ? (down(VK_SHIFT) ? -1 : 1) : k == VK_RIGHT || k == VK_DOWN ? 1 : k == VK_LEFT || k == VK_UP ? -1 : 0;
            if (step || k == VK_ESCAPE) {
                if (!tabbing) {
                    Send({{0xE8, false}, {0xE8, true}});  // Or letting go of Alt opens a menu.
                }
                tabbing = k != VK_ESCAPE;
                swallowed = k;
                PostMessageW(s_shell, kTab, (WPARAM)step, 0);
                return 1;
            }
        }
        // Space on a file of the desktop, but not while its name is typed.
        if (pressed && key->vkCode == VK_SPACE && s_look && !down(VK_CONTROL) && !down(VK_SHIFT) && !down(VK_MENU) && !down(VK_LWIN) && !down(VK_RWIN) && OnDesktop()) {
            swallowed = VK_SPACE;
            Send({{kLook, false}, {kLook, true}});
            return 1;
        }
        if (const int shot = s_shots ? ShotOf(key->vkCode) : -1; shot >= 0 && pressed) {
            alone = 0;
            if (swallowed != key->vkCode) {
                swallowed = key->vkCode;
                PostThreadMessageW(GetCurrentThreadId(), WM_APP + 1, shot, 0);
                Send({{0xE8, false}, {0xE8, true}});  // Or letting go of the Windows key opens Start.
            }
            return 1;
        }
        if (pressed) {
            alone = 0;
            const bool cut = (key->vkCode == 'S' || key->vkCode == 'R') && down(VK_SHIFT) && (down(VK_LWIN) || down(VK_RWIN));
            static ULONGLONG posed = 0;
            if (const HWND pose = s_pose; pose && (cut || key->vkCode == VK_SNAPSHOT) && GetTickCount64() - posed > 700) {
                // The key only goes on when our windows can be seen, but never waits long.
                posed = GetTickCount64();
                DWORD_PTR done;
                SendMessageTimeoutW(pose, kPose, 0, 0, SMTO_ABORTIFHUNG, 120, &done);
            }
        }
        const WORD shortcut = key->vkCode == 'N' && s_notes ? kNotes : key->vkCode == 'V' && s_clips ? kClips : key->vkCode == VK_TAB && s_windows ? kWindows : key->vkCode == 'W' && s_widgets ? kWidgets : 0;
        const bool wanted = (key->vkCode == 'E' && s_files) || (key->vkCode == 'I' && s_system) || shortcut;
        if (wanted || key->vkCode == taken) {
            if (wanted && wParam == WM_KEYDOWN && (down(VK_LWIN) || down(VK_RWIN)) && !down(VK_CONTROL) && !down(VK_SHIFT) && !down(VK_MENU)) {
                if (taken != key->vkCode) {
                    taken = key->vkCode;
                    if (shortcut) {
                        Send({{shortcut, false}, {shortcut, true}});
                    } else {
                        PostThreadMessageW(GetCurrentThreadId(), WM_APP, key->vkCode, 0);
                        // Otherwise letting go of the Windows key opens Start.
                        Send({{0xE8, false}, {0xE8, true}});  // Not a key.
                    }
                }
                return 1;
            }
            if (!pressed && taken == key->vkCode) {
                taken = 0;
                return 1;
            }
        }
        return CallNextHookEx(nullptr, code, wParam, lParam);
    }

    static inline std::atomic<bool> s_files = false, s_system = false, s_shots = false;
    std::thread m_thread;
    std::atomic<DWORD> m_id = 0;
};
