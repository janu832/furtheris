// The voice channel in Discord. Discord lets only a few apps that it has approved ask
// about it. So whether there's one is known from who listens to the microphone, and
// the rest from what Discord tells screen readers: its buttons, by their names.
// Nothing else in its window is kept or written down.
#pragma once
#include "../core/join.h"
#include "../core/lang.h"
#include "listeners.h"

#include <uiautomation.h>

#include <condition_variable>
#include <thread>

namespace calls {

struct Call {
    bool on = false;
    std::wstring path;     // Of Discord.
    HWND window = nullptr;
    double since = 0;      // As in Seconds().
    std::wstring channel, server;  // Empty if they aren't known.
    int muted = -1;        // 0 or 1, or -1 if it can't be changed.
    bool operator==(const Call&) const = default;
};

inline bool IsDiscord(const std::wstring& path) {
    const std::wstring name = path.substr(path.rfind(L'\\') + 1);
    for (PCWSTR one : {L"Discord.exe", L"DiscordPTB.exe", L"DiscordCanary.exe", L"Vesktop.exe"}) {
        if (_wcsicmp(name.c_str(), one) == 0) {
            return true;
        }
    }
    return false;
}

// ---- What the buttons are called, in English and in Polish ----

enum Button { kOther, kMute, kUnmute, kLeave };
inline Button Which(const std::wstring& name) {
    static const std::pair<PCWSTR, Button> names[] = {
        {L"Mute", kMute}, {L"Wycisz", kMute}, {L"Unmute", kUnmute}, {L"Wyłącz wyciszenie", kUnmute}, {L"Cofnij wyciszenie", kUnmute}, {L"Anuluj wyciszenie", kUnmute},
        {L"Disconnect", kLeave}, {L"Disconnect Quietly", kLeave}, {L"Rozłącz", kLeave}, {L"Rozłącz się", kLeave}, {L"Rozłącz po cichu", kLeave},
    };
    for (auto& [text, button] : names) {
        if (name == text) {
            return button;
        }
    }
    return kOther;
}
// "General / Our server" to both of them.
inline bool Split(const std::wstring& text, std::wstring& channel, std::wstring& server) {
    const size_t at = text.rfind(L" / ");
    if (at == std::wstring::npos || at == 0 || at + 3 >= text.size() || text.size() > 220) {
        return false;
    }
    channel = text.substr(0, at), server = text.substr(at + 3);
    return true;
}
// Whether that's the name of a voice channel in the list: "General (voice channel), 2 users".
inline bool IsChannel(const std::wstring& name, const std::wstring& channel) {
    if (channel.empty() || !name.starts_with(channel)) {
        return false;
    }
    const std::wstring rest = name.substr(channel.size());
    return rest.starts_with(L" (voice channel)") || rest.starts_with(L" (kanał głosowy)") || rest.starts_with(L" (stage channel)");
}

// Whether the microphone is off. While its window isn't seen, Discord doesn't draw, and goes
// on telling how it was before. So after a click of ours, what was wanted counts until
// Discord says the same.
class MuteGuess {
   public:
    void Forget() { m_wanted = -1; }
    void Pressed(int wanted) { m_wanted = wanted; }
    // `told` is what Discord says, and `seen` whether its window is the one in front.
    int Now(int told, bool seen, double now) {
        if (m_wanted < 0 || told == m_wanted) {
            m_wanted = -1;
            return told;
        }
        if (!seen || told < 0) {
            m_seenAt = now;
        } else if (now - m_seenAt > 3) {
            m_wanted = -1;  // It draws now, so the click did nothing.
            return told;
        }
        return m_wanted;
    }

   private:
    int m_wanted = -1;
    double m_seenAt = -1e9;
};

// ---- Its window, through what's made for screen readers ----

class Reader {
   public:
    // From a thread with COM that has no windows.
    bool Start() {
        // The newer one doesn't wait for long when Discord hangs.
        ComPtr<IUIAutomation2> newer;
        if (SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation8), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&newer)))) {
            newer->put_ConnectionTimeout(1000);
            newer->put_TransactionTimeout(4000);
            m_all = newer;
            return true;
        }
        return SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&m_all)));
    }
    void Forget() { m_mute = m_leave = nullptr; }
    bool Knows() const { return m_leave != nullptr; }

    // Finds the buttons. It takes a moment, as Discord only makes that list when someone asks.
    bool Find(HWND window, Call& call) {
        Forget();
        std::vector<std::pair<std::wstring, ComPtr<IUIAutomationElement>>> all;
        if (!Buttons(window, all)) {
            return false;
        }
        for (auto& [name, element] : all) {
            const Button is = Which(name);
            if (is == kLeave) {
                m_leave = element;
            } else if ((is == kMute || is == kUnmute) && !m_mute) {
                m_mute = element;
            }
        }
        if (m_leave) {
            Describe(call);  // "Voice Connected", "General / Our server"
        }
        call.muted = Muted();
        Log(Format(L"Discord: %d buttons and links, mute %d, leave %d, channel %d", (int)all.size(), m_mute != nullptr, m_leave != nullptr, !call.channel.empty()));
        return m_leave != nullptr;
    }
    // Whether the call is still there. False too when Discord has drawn it anew.
    bool IsThere() {
        CComText name;
        return m_leave && SUCCEEDED(m_leave->get_CurrentName(&name.text)) && Which(name.Get()) == kLeave;
    }
    int Muted() {
        CComText name;
        if (!m_mute || FAILED(m_mute->get_CurrentName(&name.text))) {
            m_mute = nullptr;
            return -1;
        }
        if (Which(name.Get()) == kUnmute) {
            return 1;
        }
        ComPtr<IUIAutomationTogglePattern> toggle;
        ToggleState state = ToggleState_Off;
        if (SUCCEEDED(m_mute->GetCurrentPatternAs(UIA_TogglePatternId, IID_PPV_ARGS(&toggle))) && toggle && SUCCEEDED(toggle->get_CurrentToggleState(&state))) {
            return state == ToggleState_On;
        }
        return Which(name.Get()) == kMute ? 0 : -1;
    }
    bool PressMute() { return m_mute && Press(m_mute.Get()); }

    // Enters the channel again: in the list of its server, which is opened first if it isn't.
    bool Join(HWND window, const std::wstring& channel, const std::wstring& server) {
        for (int round = 0; round < 6; round++) {
            std::vector<std::pair<std::wstring, ComPtr<IUIAutomationElement>>> all;
            if (Buttons(window, all)) {
                for (auto& [name, element] : all) {
                    if (IsChannel(name, channel)) {
                        return Press(element.Get());
                    }
                }
            }
            if (round == 0 && !server.empty()) {
                PressServer(window, server);
            }
            Sleep(400);
        }
        return false;
    }

   private:
    struct CComText {
        BSTR text = nullptr;
        ~CComText() { SysFreeString(text); }
        std::wstring Get() const { return text ? std::wstring(text, SysStringLen(text)) : std::wstring(); }
    };
    ComPtr<IUIAutomationCondition> Kinds(std::initializer_list<long> kinds) {
        ComPtr<IUIAutomationCondition> any;
        for (long kind : kinds) {
            VARIANT v{};
            v.vt = VT_I4, v.lVal = kind;
            ComPtr<IUIAutomationCondition> one, both;
            if (FAILED(m_all->CreatePropertyCondition(UIA_ControlTypePropertyId, v, &one))) {
                return nullptr;
            }
            if (!any) {
                any = one;
            } else if (SUCCEEDED(m_all->CreateOrCondition(any.Get(), one.Get(), &both))) {
                any = both;
            }
        }
        return any;
    }
    using Named = std::vector<std::pair<std::wstring, ComPtr<IUIAutomationElement>>>;
    bool Collect(IUIAutomationElement* from, std::initializer_list<long> kinds, Named& all) {
        const ComPtr<IUIAutomationCondition> which = Kinds(kinds);
        ComPtr<IUIAutomationCacheRequest> cache;
        ComPtr<IUIAutomationElementArray> found;
        int count = 0;
        if (!from || !which || FAILED(m_all->CreateCacheRequest(&cache)) || FAILED(cache->AddProperty(UIA_NamePropertyId)) ||
            FAILED(from->FindAllBuildCache(TreeScope_Descendants, which.Get(), cache.Get(), &found)) || !found || FAILED(found->get_Length(&count))) {
            return false;
        }
        for (int i = 0; i < count && i < 4000; i++) {
            ComPtr<IUIAutomationElement> one;
            CComText name;
            if (SUCCEEDED(found->GetElement(i, &one)) && SUCCEEDED(one->get_CachedName(&name.text)) && name.text) {
                all.push_back({name.Get(), one});
            }
        }
        return count > 0;
    }
    // Channels are links in there, and what can be switched is a button.
    bool Buttons(HWND window, Named& all) {
        ComPtr<IUIAutomationElement> root;
        return m_all && SUCCEEDED(m_all->ElementFromHandle(window, &root)) && Collect(root.Get(), {UIA_ButtonControlTypeId, UIA_HyperlinkControlTypeId}, all);
    }
    // The name of the channel is a few steps up from the button that leaves it.
    void Describe(Call& call) {
        ComPtr<IUIAutomationTreeWalker> walker;
        if (FAILED(m_all->get_ControlViewWalker(&walker))) {
            return;
        }
        ComPtr<IUIAutomationElement> at = m_leave;
        for (int up = 0; up < 4; up++) {
            ComPtr<IUIAutomationElement> above;
            if (FAILED(walker->GetParentElement(at.Get(), &above)) || !above) {
                return;
            }
            at = above;
            Named names;
            Collect(at.Get(), {UIA_HyperlinkControlTypeId, UIA_ButtonControlTypeId, UIA_TextControlTypeId}, names);
            if (names.size() > 60) {
                return;  // That's more than the panel, so it could be anything.
            }
            for (auto& [name, element] : names) {
                if (Split(name, call.channel, call.server)) {
                    return;
                }
            }
        }
    }
    void PressServer(HWND window, const std::wstring& server) {
        ComPtr<IUIAutomationElement> root;
        Named items;
        if (SUCCEEDED(m_all->ElementFromHandle(window, &root)) && Collect(root.Get(), {UIA_TreeItemControlTypeId}, items)) {
            for (auto& [name, element] : items) {
                // "3 mentions, Our server"
                if (name == server || name.ends_with(L", " + server)) {
                    Press(element.Get());
                    return;
                }
            }
        }
    }
    static bool Press(IUIAutomationElement* element) {
        ComPtr<IUIAutomationTogglePattern> toggle;
        if (SUCCEEDED(element->GetCurrentPatternAs(UIA_TogglePatternId, IID_PPV_ARGS(&toggle))) && toggle && SUCCEEDED(toggle->Toggle())) {
            return true;
        }
        ComPtr<IUIAutomationInvokePattern> invoke;
        return SUCCEEDED(element->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&invoke))) && invoke && SUCCEEDED(invoke->Invoke());
    }

    ComPtr<IUIAutomation> m_all;
    ComPtr<IUIAutomationElement> m_mute, m_leave;
};

// The main window: others of it are for its pictures, or only there for itself.
inline HWND WindowOf(const std::wstring& path) {
    HWND best = nullptr;
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"Chrome_WidgetWin_1", nullptr));) {
        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        if (GetWindow(w, GW_OWNER) || GetWindowTextLengthW(w) == 0 || _wcsicmp(listeners::PathOf(pid).c_str(), path.c_str()) != 0) {
            continue;
        }
        if (IsWindowVisible(w)) {
            return w;
        }
        best = best ? best : w;
    }
    return best;
}

class Watcher {
   public:
    ~Watcher() { Stop(); }
    void Start() {
        if (m_thread.joinable()) {
            return;
        }
        m_stop = false;
        m_thread = std::thread([this] { Run(); });
    }
    void Stop() {
        {
            std::lock_guard lock(m_mutex);
            m_stop = true;
        }
        m_wake.notify_all();
        JoinThread(m_thread);
        m_call = {};
    }
    Call Get() {
        std::lock_guard lock(m_mutex);
        return m_call;
    }
    void ToggleMute() {
        std::lock_guard lock(m_mutex);
        if (m_call.muted >= 0) {
            m_call.muted = !m_call.muted;  // Seen at once. A moment later it's read again.
            m_mute = !m_mute;              // Two fast clicks are none.
            m_wake.notify_all();
        }
    }
    void Join(const Call& call) {
        std::lock_guard lock(m_mutex);
        m_join = call;
        m_wake.notify_all();
    }
    void Pretend(const Call& call) {
        std::lock_guard lock(m_mutex);
        m_call = call;
    }

   private:
    void Run() {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        {
            ComPtr<IMMDeviceEnumerator> devices;
            CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices));
            Reader reader;
            const bool reads = reader.Start();
            double heardAt = -100, firstAt = 0, findAt = 0;
            int tries = 0;
            Call now;
            MuteGuess guess;
            int told = -1;
            std::unique_lock lock(m_mutex);
            while (!m_stop) {
                const bool mute = std::exchange(m_mute, false);
                const int wanted = m_call.muted;
                const Call join = std::exchange(m_join, {});
                lock.unlock();

                if (reads && mute) {
                    const int before = reader.Muted();
                    if (reader.PressMute()) {
                        guess.Pressed(wanted);
                        guess.Now(-1, false, Seconds());
                        Sleep(250);
                        Log(Format(L"Discord: microphone, wanted %d, told %d before and %d after, in front %d", wanted, before, reader.Muted(), GetForegroundWindow() == now.window));
                    } else {
                        Log(L"Discord: the microphone couldn't be switched");
                    }
                }
                if (reads && join.window) {
                    Log(Format(L"Discord: joins again, %d", reader.Join(join.window, join.channel, join.server)));
                }
                const double time = Seconds();
                for (auto& path : listeners::Hearing(devices.Get())) {
                    if (IsDiscord(path)) {
                        if (time - heardAt > kGone) {
                            firstAt = time;
                        }
                        heardAt = time;
                        now.path = path;
                        break;
                    }
                }
                // It may stop listening while it's muted, and its button to leave is still there.
                const bool there = now.on && reader.IsThere(), heard = time - heardAt < kGone;
                if (!now.on && heard && heardAt - firstAt >= 1.5) {  // Not for its sounds when it starts.
                    now.on = true, now.since = firstAt, now.channel.clear(), now.server.clear(), now.muted = -1;
                    findAt = 0, tries = 0;
                    reader.Forget();
                    guess.Forget();
                    told = -1;
                    Log(L"Discord: a call");
                } else if (now.on && !heard && !there) {
                    now.on = false;
                    reader.Forget();
                    Log(L"Discord: the call is over");
                }
                if (now.on) {
                    if (!now.window || !IsWindow(now.window)) {
                        now.window = WindowOf(now.path);
                    }
                    if (there) {
                        told = reader.Muted();
                    }
                    // Again when it has drawn its buttons anew, and less and less often without luck.
                    if (reads && now.window && (!there || told < 0) && time >= findAt) {
                        const bool found = reader.Find(now.window, now);
                        tries = found ? 0 : tries + 1;
                        findAt = Seconds() + (found ? 3 : tries < 5 ? 2 : 30);
                        told = now.muted;
                    }
                    now.muted = guess.Now(told, GetForegroundWindow() == now.window, Seconds());
                }

                lock.lock();
                if (!m_mute && !m_stop) {
                    m_call = now;
                    if (!m_join.window) {
                        m_wake.wait_for(lock, std::chrono::milliseconds(g_asleep ? 4000 : now.on || heard ? 1000 : 2000));
                    }
                }
            }
        }
        CoUninitialize();
    }
    static constexpr double kGone = 4;

    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_stop = false, m_mute = false;
    Call m_call, m_join;
};

}  // namespace calls
