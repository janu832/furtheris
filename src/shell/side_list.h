// Which windows are used now and which wait on the side. Those of one app stay together,
// and others can be put with them. Only decides, tested in tests/side_test.cpp.
#pragma once
#include <windows.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

class SideList {
   public:
    // A window that's there, from the top one down.
    struct Seen {
        HWND window;
        std::wstring app;
        bool iconic;
        bool fills = false;  // The whole screen, like a game. It isn't sent away then.
    };
    struct Group {
        unsigned id;
        std::vector<HWND> windows;  // From the top one down.
    };
    // What's to be done with windows of others.
    struct Todo {
        std::vector<HWND> send;   // To the side.
        std::vector<HWND> bring;  // Back, the last one to the front...
        HWND front = nullptr;     // ...or all behind this one, which already is.
    };

    // Called a few times per second, with the window that has the keyboard.
    Todo Look(const std::vector<Seen>& all, HWND front) {
        Todo todo;
        m_looks++;
        std::erase_if(m_known, [&](auto& one) { return std::none_of(all.begin(), all.end(), [&](const Seen& s) { return s.window == one.first; }); });
        for (const Seen& s : all) {
            const bool added = !m_known.contains(s.window);
            Known& k = m_known[s.window];
            k.app = s.app, k.iconic = s.iconic, k.fills = s.fills;
            if (added) {
                k.since = m_looks;
            }
            if (k.sent) {
                k.went |= s.iconic;
                if (k.went && !s.iconic) {
                    k.sent = false;  // Someone else has brought it back.
                    k.since = m_looks;
                } else if (!k.went && m_looks - k.sentAt > 12) {
                    k.sent = false, k.stays = true;  // It can't be sent away.
                }
            }
        }
        for (Group& g : m_groups) {
            std::erase_if(g.windows, [&](HWND w) { return !m_known.contains(w); });
        }
        for (const Seen& s : all) {
            if (Of(s.window)) {
                continue;
            }
            Group* with = nullptr;
            for (Group& g : m_groups) {
                if (!s.app.empty() && std::any_of(g.windows.begin(), g.windows.end(), [&](HWND w) { return m_known[w].app == s.app; })) {
                    with = &g;
                    break;
                }
            }
            if (!with) {
                m_groups.push_back({++m_last, {}});
                with = &m_groups.back();
            }
            with->windows.push_back(s.window);
        }
        std::erase_if(m_groups, [](const Group& g) { return g.windows.empty(); });
        // The order they're in on the screen.
        for (Group& g : m_groups) {
            std::stable_sort(g.windows.begin(), g.windows.end(), [&](HWND a, HWND b) { return Rank(all, a) < Rank(all, b); });
        }
        if (m_center && (!Find(m_center) || (m_looks - m_chosenAt > 12 && !IsShown(*Find(m_center))))) {
            m_center = 0;
        }

        const Group* used = Of(front);
        if (used && !m_known[front].iconic && !m_known[front].sent && used->id != m_center) {
            const bool ours = std::any_of(used->windows.begin(), used->windows.end(), [&](HWND w) { return m_known[w].sent; });
            todo = Choose(used->id);
            std::erase(todo.bring, front);
            if (!ours) {
                todo.bring.clear();  // Those that were minimized by hand stay where they are.
            }
            todo.front = front;
        } else if (!m_center) {
            // At the start, the top one.
            for (const Seen& s : all) {
                if (!s.iconic && !m_known[s.window].Stays() && !m_started) {
                    m_started = true;
                    m_center = Of(s.window)->id, m_chosenAt = m_looks;
                    break;
                }
            }
        }
        m_started |= m_center != 0;
        if (m_center) {
            for (const Group& g : m_groups) {
                for (HWND w : g.windows) {
                    const Known& k = m_known[w];
                    // What has just opened may still get the keyboard.
                    if (g.id != m_center && !k.iconic && !k.sent && !k.Stays() && (m_looks - k.since > 4 || m_looks <= 1)) {
                        Send(w, todo);
                    }
                }
            }
        }
        Order();
        return todo;
    }

    // A group from the side takes the place of what's used, which goes to where it was.
    Todo Choose(unsigned id) {
        Todo todo;
        const Group* chosen = Find(id);
        if (!chosen || id == m_center) {
            return todo;
        }
        const Group* old = Find(m_center);
        if (old) {
            for (HWND w : old->windows) {
                if (!m_known[w].iconic && !m_known[w].sent && !m_known[w].Stays()) {
                    Send(w, todo);
                }
            }
        }
        const auto at = std::find(m_side.begin(), m_side.end(), id);
        if (old && !todo.send.empty()) {
            at != m_side.end() ? (void)(*at = old->id) : (void)m_side.insert(m_side.begin(), old->id);
        } else if (at != m_side.end()) {
            m_side.erase(at);
        }
        m_center = id, m_chosenAt = m_looks;
        Bring(*chosen, todo);
        Order();
        return todo;
    }

    // A group from the side comes to what's used, and stays with it.
    Todo Join(unsigned id) {
        Group *with = Find(m_center), *one = Find(id);
        if (!one || !with || one == with) {
            return Choose(id);
        }
        Todo todo;
        Bring(*one, todo);
        with->windows.insert(with->windows.begin(), one->windows.begin(), one->windows.end());
        m_chosenAt = m_looks;
        std::erase_if(m_groups, [&](const Group& g) { return g.id == id; });
        Order();
        return todo;
    }
    // Takes one that was put together apart again: every app for itself.
    Todo Split(unsigned id) {
        Todo todo;
        Group* g = Find(id);
        if (!g) {
            return todo;
        }
        std::vector<HWND> windows = std::move(g->windows);
        const std::wstring first = m_known[windows.front()].app;
        g->windows.clear();
        std::map<std::wstring, unsigned> made{{first, id}};
        for (HWND w : windows) {
            const std::wstring& app = m_known[w].app;
            if (!made.contains(app)) {
                m_groups.push_back({++m_last, {}});
                made[app] = m_last;
                const auto at = std::find(m_side.begin(), m_side.end(), id);
                m_side.insert(at == m_side.end() ? m_side.begin() : at + 1, m_last);
            }
            Find(made[app])->windows.push_back(w);
        }
        Order();
        return todo;
    }

    // What we've sent comes back, for when it's turned off.
    std::vector<HWND> Clear() {
        std::vector<HWND> all;
        for (auto& [window, k] : m_known) {
            if (k.sent) {
                all.push_back(window);
            }
        }
        *this = SideList();
        return all;
    }

    // Of the side, from the top down.
    const std::vector<unsigned>& Side() const { return m_side; }
    unsigned Center() const { return m_center; }
    const Group* Get(unsigned id) const { return const_cast<SideList*>(this)->Find(id); }
    // What we've sent. Without any, those that were minimized before, by whoever.
    std::vector<HWND> Waiting(unsigned id) const {
        std::vector<HWND> sent, all;
        if (const Group* g = Get(id)) {
            for (HWND w : g->windows) {
                const Known& k = m_known.at(w);
                if (k.sent) {
                    sent.push_back(w);
                } else if (k.iconic) {
                    all.push_back(w);
                }
            }
        }
        return sent.empty() ? all : sent;
    }
    bool IsSent(HWND window) const {
        const auto at = m_known.find(window);
        return at != m_known.end() && at->second.sent;
    }
    bool IsMixed(unsigned id) const {
        const Group* g = Get(id);
        return g && std::any_of(g->windows.begin(), g->windows.end(), [&](HWND w) { return m_known.at(w).app != m_known.at(g->windows.front()).app; });
    }

   private:
    struct Known {
        std::wstring app;
        bool iconic = false;
        bool sent = false, went = false;  // By us, and it has arrived.
        bool stays = false, fills = false;  // It can't be sent, or not for now.
        bool Stays() const { return stays || fills; }
        int since = 0, sentAt = 0;
    };

    Group* Find(unsigned id) {
        const auto at = std::find_if(m_groups.begin(), m_groups.end(), [&](const Group& g) { return g.id == id; });
        return id && at != m_groups.end() ? &*at : nullptr;
    }
    Group* Of(HWND window) {
        for (Group& g : m_groups) {
            if (window && std::find(g.windows.begin(), g.windows.end(), window) != g.windows.end()) {
                return &g;
            }
        }
        return nullptr;
    }
    static size_t Rank(const std::vector<Seen>& all, HWND window) {
        return std::find_if(all.begin(), all.end(), [&](const Seen& s) { return s.window == window; }) - all.begin();
    }
    bool IsShown(const Group& g) {
        return std::any_of(g.windows.begin(), g.windows.end(), [&](HWND w) { return !m_known[w].iconic; });
    }
    void Send(HWND w, Todo& todo) {
        Known& k = m_known[w];
        k.sent = true, k.went = false, k.sentAt = m_looks;
        todo.send.push_back(w);
    }
    void Bring(const Group& g, Todo& todo) {
        const std::vector<HWND> all = Waiting(g.id);
        for (auto w = all.rbegin(); w != all.rend(); ++w) {
            Known& k = m_known[*w];
            // It takes a moment until it's seen to be there.
            k.sent = k.went = k.iconic = false, k.since = m_looks;
            todo.bring.push_back(*w);
        }
    }
    void Order() {
        std::erase_if(m_side, [&](unsigned id) { return id == m_center || Waiting(id).empty(); });
        for (const Group& g : m_groups) {
            if (g.id != m_center && !Waiting(g.id).empty() && std::find(m_side.begin(), m_side.end(), g.id) == m_side.end()) {
                (m_started && m_looks > 1 ? m_side.insert(m_side.begin(), g.id) : m_side.insert(m_side.end(), g.id));
            }
        }
    }

    std::map<HWND, Known> m_known;
    std::vector<Group> m_groups;
    std::vector<unsigned> m_side;
    unsigned m_center = 0, m_last = 0;
    int m_looks = 0, m_chosenAt = 0;
    bool m_started = false;
};
