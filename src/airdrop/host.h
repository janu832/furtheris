// Turns the server on and off, follows the network, and makes the address in the code.
// All of that on a thread of its own, as Windows can take its time with it.
#pragma once
#include <condition_variable>

#include "network.h"
#include "server.h"

namespace airdrop {

class Host {
   public:
    enum State { kOff, kStarting, kNoNetwork, kNotAllowed, kAsking, kOn, kFailed };
    Hub hub;

    ~Host() { Stop(); }

    // `icon` is a PNG. `any` is for tests: also without a network, on this computer only.
    void Start(std::wstring folder, std::string icon, bool any = false) {
        hub.folder = std::move(folder), hub.computer = ComputerName();
        m_server.icon = std::move(icon), m_any = any;
        m_thread = std::thread([this] {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            Work();
            if (SUCCEEDED(com)) CoUninitialize();
        });
    }
    void Stop() {
        {
            std::lock_guard lock(m_mutex);
            m_quit = true;
        }
        m_wake.notify_all();
        JoinThread(m_thread);
    }
    // `open`: the window is there. `always`: phones that have been here before may come any time.
    void Want(bool open, bool always) {
        if (m_open.exchange(open) != open || m_always.exchange(always) != always) Wake();
    }
    void Allow() { m_ask = true, Wake(); }       // The button in the window.
    void WithoutAsking() { m_skip = true, Wake(); }
    void Forget() { m_forget = true, Wake(); }   // All phones, and the code changes.

    State Now() const { return m_state; }
    // What the picture says. After the # it never leaves the phone.
    std::string Link() const {
        std::lock_guard lock(m_mutex);
        return m_link;
    }

   private:
    static std::wstring KeyFile() { return DataFolder() + L"\\airdrop.key"; }
    static std::string Letters(const Key& key) {
        static constexpr char kLetters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
        std::string out;
        for (size_t i = 0; i < key.size(); i += 3) {
            const unsigned v = (unsigned)(uint8_t)key[i] << 16 | (i + 1 < key.size() ? (unsigned)(uint8_t)key[i + 1] << 8 : 0) | (i + 2 < key.size() ? (uint8_t)key[i + 2] : 0);
            for (int k = 0; k < 4 && i + k <= key.size(); k++) out += kLetters[v >> (18 - 6 * k) & 63];
        }
        return out;
    }
    void Wake() {
        {
            std::lock_guard lock(m_mutex);
            m_woken = true;
        }
        m_wake.notify_all();
    }
    void Set(State state, std::string link = "") {
        std::lock_guard lock(m_mutex);
        m_state = state, m_link = std::move(link);
    }

    void Work() {
        Key key;
        Address at;
        double usedAt = 0, lookAt = 0;
        for (;;) {
            {
                std::unique_lock lock(m_mutex);
                m_wake.wait_for(lock, m_server.Runs() ? std::chrono::milliseconds(500) : m_open || m_always ? std::chrono::milliseconds(1500) : std::chrono::hours(1), [&] { return m_quit || m_woken; });
                m_woken = false;
                if (m_quit) break;
            }
            hub.Look();
            const double now = Seconds();
            if (m_forget.exchange(false)) {
                DeleteFileW(KeyFile().c_str());
                key.clear();
                m_server.Stop(), hub.Clear();
            }
            if (m_open || m_always || hub.Used()) usedAt = now;
            // A phone that's still there can go on for a while after the window was closed.
            if (!usedAt || now - usedAt > 120) {
                if (m_server.Runs()) {
                    m_server.Stop(), hub.Clear();
                    Log(L"AirDrop: off");
                }
                if (!m_always) key.clear();
                Set(kOff);
                continue;
            }
            if (m_server.Runs() && now < lookAt) continue;
            lookAt = now + 5;
            const Address here = m_any ? Address{{{{127, 0, 0, 1}}}, 8} : Here();
            if (m_server.Runs() && here == at) {
                if (m_always) Keep(key);
                continue;
            }
            m_server.Stop();
            if (!here) {
                Set(kNoNetwork);
                continue;
            }
            if (!m_any && !m_skip && !m_allowed) {
                if (m_state == kOff) Set(kStarting);
                if (m_ask.exchange(false)) {
                    Set(kAsking);
                    firewall::Ask();
                }
                if (!(m_allowed = firewall::LetsIn())) {
                    Set(kNotAllowed);
                    continue;
                }
            }
            if (key.empty()) {
                key = m_always ? FromHex(ReadFileText(KeyFile())) : "";
                if (key.size() != 32) key = Random(32);
            }
            if (m_always) Keep(key);
            hub.SetKey(key);
            at = here;
            if (m_server.Start(hub, here.ip, here.prefix, kFirstPort, kPorts)) {
                Set(kOn, "http://" + m_server.Host() + "/#" + Letters(key));
                Log(L"AirDrop: on, " + Wide(m_server.Host()));
            } else {
                Set(kFailed);
            }
        }
        m_server.Stop();
        hub.Clear();
    }
    void Keep(const Key& key) {
        if (key != m_kept) {
            WriteFileText(KeyFile(), Hex(key), false);
            m_kept = key;
        }
    }

    Server m_server;
    Key m_kept;
    std::thread m_thread;
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_quit = false, m_woken = false, m_any = false, m_allowed = false;
    std::atomic<bool> m_open = false, m_always = false, m_ask = false, m_skip = false, m_forget = false;
    std::atomic<State> m_state = kOff;
    std::string m_link;
};

}  // namespace airdrop
