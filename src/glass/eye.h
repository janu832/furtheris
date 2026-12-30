// Looks at the screen past some windows, while everyone else still sees them. The
// other way (WDA_EXCLUDEFROMCAPTURE) also hides them from recordings and streams.
// It's how the magnifier of Windows leaves itself out. A look takes until the next
// picture of the screen, so it's done by another thread. There's only one for the whole
// program, as Windows lets nobody but the first thread that asks use a magnifier.
#pragma once
#include <bit>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "../core/base.h"

class Eye {
   public:
    struct Seen {
        RECT at;
        std::vector<uint32_t> pixels;  // BGRA, without gaps.
        std::vector<RECT> same;        // Where it's as it was, of the places that are looked at.
    };
    static inline std::atomic<bool> s_gentle = false;  // Leave Windows more time than it takes. For a lot of glass.
    static inline std::atomic<bool> s_failed = false;  // For now. It's tried again.
    // In seconds. Our own windows also count as something new, so most looks find nothing.
    static constexpr double kEvery = 0.011, kQuiet = 0.05;
    static constexpr size_t kWhole = 63;  // The place that's for the whole screen.
    std::atomic<bool> calm = true;  // Nothing of ours moves right now.

    // For the log: how many looks there were, and how long they took.
    static std::wstring Told() {
        const int looks = s_looks.exchange(0), time = s_time.exchange(0), worst = s_worst.exchange(0);
        const int whole = s_whole.exchange(0);
        return looks ? Format(L"; %d looks, %d of them at everything, %.1f ms each, at most %.1f", looks, whole, time / 1000.0 / looks, worst / 1000.0) : L"";
    }

    Eye() {
        All& all = Everyone();
        std::lock_guard lock(all.mutex);
        all.eyes.push_back(this);
    }
    ~Eye() {
        All& all = Everyone();
        std::unique_lock lock(all.mutex);
        std::erase(all.eyes, this);
        all.idle.wait(lock, [&] { return all.busy != this; });
        SetEvent(all.wake);
    }
    Eye(const Eye&) = delete;
    Eye& operator=(const Eye&) = delete;

    // Starts the thread, and tells whether magnifiers work. To be called before
    // anything else uses them.
    static bool Ready() {
        All& all = Everyone();
        std::unique_lock lock(all.mutex);
        Start(all);
        all.idle.wait_for(lock, std::chrono::seconds(5), [&] { return all.state != 0; });
        return all.state > 0;
    }

    void Hide(std::vector<HWND> windows) {
        std::lock_guard lock(Everyone().mutex);
        if (windows != m_hidden || !m_list) {
            m_hidden = std::move(windows);
            m_list = ++Everyone().lists;
            // One of them may have been seen already.
            for (Place& p : m_places) {
                p.on = !IsRectEmpty(&p.r), p.last = {}, p.due = 0;
            }
            SetEvent(Everyone().wake);
        }
    }
    // Of each place, only the newest wish counts. `r` is inside of the screen.
    void Look(size_t place, const RECT& r, bool always = false) {
        All& all = Everyone();
        {
            std::lock_guard lock(all.mutex);
            Start(all);
            if (m_places.size() <= place) {
                m_places.resize(place + 1);
            }
            Place& p = m_places[place];
            if (!EqualRect(&p.r, &r)) {
                p.due = std::min(p.due, p.at + std::max(kEvery, s_gentle ? 2 * p.took : 0)), p.quiet = 0;
            }
            p.r = r, p.on = true, p.always |= always;
            m_rest = false;
        }
        SetEvent(all.wake);
    }
    // What's new since the last time.
    std::vector<Seen> Take() {
        std::lock_guard lock(Everyone().mutex);
        return std::exchange(m_seen, {});
    }
    // Nothing until the next look.
    void Rest() {
        {
            std::lock_guard lock(Everyone().mutex);
            m_places.clear();
            m_seen.clear();
            m_rest = true;
        }
        SetEvent(Everyone().wake);
    }

   private:
    struct Header {
        UINT width, height;
        GUID format;
        UINT stride, offset;
        SIZE_T size;
    };
    using Scaled = BOOL(CALLBACK*)(HWND, void*, Header, void*, Header, RECT, RECT, HRGN);
    struct Place {
        RECT r{}, last{};
        uint64_t sum = 0;  // Of what was there.
        bool on = false, always = false;
        double at = 0, took = 0;  // The last look, and how long one takes.
        double due = 0;  // Not before that: every look is work for Windows, that the whole screen waits for.
        int quiet = 0;   // How often in a row there was nothing new.
    };
    struct All {
        std::mutex mutex;
        std::condition_variable idle;
        HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        std::vector<Eye*> eyes;
        Eye* busy = nullptr;  // The one that's looked for.
        unsigned lists = 0;
        int state = 0;  // 1 if it works, -1 if it doesn't.
        bool started = false;
    };
    // Never gone, as the thread ends with the program.
    static All& Everyone() {
        static All& all = *new All;
        return all;
    }
    static void Start(All& all) {
        if (!std::exchange(all.started, true)) {
            std::thread([] { Lookout().Run(); }).detach();
        }
    }

    // Enough to notice a change. In four lanes, as it's for every picture.
    // Of `part` of `pixels`, which are what's in `all`.
    static uint64_t Sum(const std::vector<uint32_t>& pixels, const RECT& all, const RECT& part) {
        uint64_t lane[4] = {1, 2, 3, 4};
        const size_t wide = all.right - all.left, count = part.right - part.left;
        for (LONG y = part.top; y < part.bottom; y++) {
            const uint32_t* row = &pixels[(y - all.top) * wide + (part.left - all.left)];
            size_t i = 0;
            for (; i + 8 <= count; i += 8) {
                for (size_t k = 0; k < 4; k++) {
                    uint64_t two;
                    memcpy(&two, row + i + k * 2, 8);
                    lane[k] = (std::rotl(lane[k], 23) ^ two) * 0x9E3779B97F4A7C15ull;
                }
            }
            for (; i < count; i++) {
                lane[0] = (std::rotl(lane[0], 23) ^ row[i]) * 0x9E3779B97F4A7C15ull;
            }
        }
        return lane[0] ^ std::rotl(lane[1], 17) ^ std::rotl(lane[2], 31) ^ std::rotl(lane[3], 47);
    }

    // What the thread has.
    struct Lookout {
        // Changing the size of one makes Windows crash, so there's one for each size.
        // They stay, as Windows never frees their memory: ask for few sizes.
        struct Lens {
            HWND host = nullptr, glass = nullptr;
            LONG w = 0, h = 0;
        };
        std::vector<Lens> lenses;
        std::wstring why;
        BOOL(WINAPI* source)(HWND, RECT) = nullptr;
        BOOL(WINAPI* filter)(HWND, DWORD, int, HWND*) = nullptr;
        BOOL(WINAPI* callback)(HWND, Scaled) = nullptr;

        static inline std::vector<uint32_t>* s_out = nullptr;
        static inline SIZE s_size{};
        static BOOL CALLBACK Got(HWND, void* data, Header h, void*, Header, RECT, RECT, HRGN) {
            if (s_out && data && (LONG)h.width >= s_size.cx && (LONG)h.height >= s_size.cy && h.stride >= h.width * 4 && h.size >= (SIZE_T)h.stride * h.height) {
                s_out->resize((size_t)s_size.cx * s_size.cy);
                for (LONG y = 0; y < s_size.cy; y++) {
                    memcpy(&(*s_out)[(size_t)y * s_size.cx], (const BYTE*)data + h.offset + (size_t)y * h.stride, (size_t)s_size.cx * 4);
                }
            }
            return TRUE;
        }

        bool Load() {
            HMODULE lib = LoadLibraryExW(L"Magnification.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!lib) {
                return false;
            }
            const auto init = (BOOL(WINAPI*)())(void*)GetProcAddress(lib, "MagInitialize");
            source = (BOOL(WINAPI*)(HWND, RECT))(void*)GetProcAddress(lib, "MagSetWindowSource");
            filter = (BOOL(WINAPI*)(HWND, DWORD, int, HWND*))(void*)GetProcAddress(lib, "MagSetWindowFilterList");
            callback = (BOOL(WINAPI*)(HWND, Scaled))(void*)GetProcAddress(lib, "MagSetImageScalingCallback");
            return init && source && filter && callback && init();
        }
        Lens* LensOf(LONG w, LONG h) {
            for (Lens& l : lenses) {
                if (l.w == w && l.h == h) {
                    return &l;
                }
            }
            WNDCLASSW wc{};
            wc.lpfnWndProc = DefWindowProcW;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = L"FurtherisEye";
            RegisterClassW(&wc);
            Lens l;
            l.w = w, l.h = h;
            // Never shown.
            l.host = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"", WS_POPUP, 0, 0, w, h, nullptr, nullptr, wc.hInstance, nullptr);
            SetLayeredWindowAttributes(l.host, 0, 255, LWA_ALPHA);
            l.glass = CreateWindowW(L"Magnifier", L"", WS_CHILD | WS_VISIBLE, 0, 0, w, h, l.host, nullptr, wc.hInstance, nullptr);
            if (!l.glass || !callback(l.glass, Got)) {
                why = Format(L"window %d, %u", l.glass != nullptr, GetLastError());
                DestroyWindow(l.host);
                return nullptr;
            }
            lenses.push_back(l);
            return &lenses.back();
        }
        bool LookAt(const RECT& r, std::vector<HWND>& hidden, std::vector<uint32_t>& out) {
            const LONG w = r.right - r.left, h = r.bottom - r.top;
            Lens* l = LensOf(w, h);
            if (!l) {
                return false;
            }
            // Windows only leaves out what's on the screen when it gets the list, and not what
            // opens later. So it gets the list every time, which takes no time.
            std::erase_if(hidden, [](HWND window) { return !IsWindow(window); });
            std::vector<HWND> there;
            std::copy_if(hidden.begin(), hidden.end(), std::back_inserter(there), [](HWND window) { return IsWindowVisible(window); });
            if (!filter(l->glass, 0, (int)there.size(), there.data())) {
                why = Format(L"list of %u, %u", (UINT)there.size(), GetLastError());
                return false;  // We would look at ourselves.
            }
            out.clear();
            s_out = &out;
            s_size = {w, h};
            const bool ok = source(l->glass, r);
            s_out = nullptr;
            if (!ok || out.empty()) {
                why = Format(L"%d x %d, %d, %u", w, h, ok, GetLastError());
                return false;
            }
            return true;
        }

        void Run() {
            All& all = Everyone();
            const bool works = Load();
            {
                std::lock_guard lock(all.mutex);
                all.state = works ? 1 : -1;
                all.idle.notify_all();
            }
            if (!works) {
                Log(L"Windows doesn't let us look past our windows");
                s_failed = true;
                return;
            }
            std::vector<uint32_t> pixels;
            std::vector<HWND> hidden;
            int misses = 0;
            size_t nextEye = 0, nextPlace = 0;
            for (;;) {
                Eye* eye = nullptr;
                size_t place = 0;
                RECT r{};
                const double now = Seconds();
                double soon = 1e18;
                unsigned list = 0;
                {
                    std::lock_guard lock(all.mutex);
                    // One after the other, so that none has to wait forever.
                    auto find = [&] {
                        for (size_t e = 0; e <= all.eyes.size() && !all.eyes.empty(); e++) {
                            const size_t which = (nextEye + e) % all.eyes.size();
                            Eye* one = all.eyes[which];
                            for (size_t i = e ? 0 : nextPlace; i < one->m_places.size(); i++) {
                                if (!one->m_places[i].on) {
                                    continue;
                                }
                                soon = std::min(soon, one->m_places[i].due);
                                if (one->m_places[i].due <= now) {
                                    eye = one, place = i, nextEye = which, nextPlace = i + 1;
                                    return true;
                                }
                            }
                        }
                        return false;
                    };
                    if (find()) {
                        Place& p = eye->m_places[place];
                        p.on = false;
                        r = p.r, hidden = eye->m_hidden, list = eye->m_list;
                        all.busy = eye;
                    }
                }
                if (!eye) {
                    // Its windows get messages too.
                    MsgWaitForMultipleObjects(1, &all.wake, FALSE, soon > 1e17 ? INFINITE : (DWORD)std::clamp(std::ceil((soon - now) * 1000), 1.0, 1000.0), QS_ALLINPUT);
                }
                MSG msg;
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                    DispatchMessageW(&msg);
                }
                if (!eye) {
                    continue;
                }
                const bool ok = LookAt(r, hidden, pixels);
                const uint64_t sum = ok ? Sum(pixels, r, r) : 0;
                const double after = Seconds();
                const int took = (int)((after - now) * 1e6);
                s_looks++, s_time += took, s_whole += place == kWhole;
                if (took > s_worst) {
                    s_worst = took;
                }
                {
                    std::lock_guard lock(all.mutex);
                    all.busy = nullptr;
                    // Unless it doesn't want it anymore.
                    const bool wanted = ok && std::find(all.eyes.begin(), all.eyes.end(), eye) != all.eyes.end() && !eye->m_rest && place < eye->m_places.size();
                    if (wanted && eye->m_list != list) {
                        eye->m_places[place].on = true;  // Something else is to be left out now.
                    } else if (wanted) {
                        Place& p = eye->m_places[place];
                        p.quiet = p.sum == sum ? std::min(p.quiet + 1, 8) : 0;
                        // Windows does little else meanwhile, so for what's big most of the time is left to it.
                        p.at = s_gentle ? after : now, p.took = after - now;
                        p.due = p.at + std::max(p.quiet > 1 ? kQuiet : kEvery, s_gentle ? p.took * (eye->calm ? 1.5 : 4) : 0);
                        if (std::exchange(p.always, false) || !EqualRect(&p.last, &r) || p.sum != sum) {
                            // Of other places, it has now what this one has.
                            std::vector<RECT> same;
                            for (Place& other : eye->m_places) {
                                RECT both;
                                if (&other == &p || !IntersectRect(&both, &other.last, &r)) {
                                    continue;
                                }
                                if (!EqualRect(&both, &other.last)) {
                                    other.last = {};
                                } else if (const uint64_t now = Sum(pixels, r, both); now != other.sum) {
                                    other.sum = now;
                                } else {
                                    same.push_back(both);
                                }
                            }
                            p.last = r, p.sum = sum;
                            std::erase_if(eye->m_seen, [&](const Seen& s) { return EqualRect(&s.at, &r); });
                            eye->m_seen.push_back({r, std::exchange(pixels, {}), std::move(same)});
                        }
                    }
                }
                all.idle.notify_all();
                if (ok) {
                    misses = 0;
                    s_failed = false;
                } else {
                    // The secure desktop, for example.
                    if (++misses == 20) {
                        Log(L"Can't look past our windows: " + why);
                        s_failed = true;
                    }
                    Sleep(100);
                }
            }
        }
    };

    static inline std::atomic<int> s_looks = 0, s_time = 0, s_worst = 0, s_whole = 0;  // In us.
    std::vector<HWND> m_hidden;
    unsigned m_list = 0;
    std::vector<Place> m_places;
    std::vector<Seen> m_seen;
    bool m_rest = true;
};
