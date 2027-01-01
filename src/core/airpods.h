// What AirPods and Beats tell about themselves without being connected: which ones
// they are, how full their batteries are, and whether the case is open. They say it
// a few times a second, to everyone nearby. Only reads bytes, knows nothing of Windows.
#pragma once
#include <algorithm>
#include <cstdint>
#include <set>
#include <string>

namespace airpods {

inline constexpr uint16_t kApple = 0x004C;

enum class Shape { kPro, kStem, kLong, kMax, kOther };  // With tips, without, the first two with long stems, over the ears, Beats.
enum class Wake { kButton, kTap, kEither, kNoise };     // How it's told to be found by a new computer.

struct Model {
    uint16_t id;
    const wchar_t* name;
    Shape shape;
    Wake wake;
};
inline constexpr Model kModels[] = {
    {0x2002, L"AirPods", Shape::kLong, Wake::kButton},
    {0x200F, L"AirPods", Shape::kLong, Wake::kButton},
    {0x2013, L"AirPods", Shape::kStem, Wake::kButton},
    {0x2019, L"AirPods 4", Shape::kStem, Wake::kTap},
    {0x201B, L"AirPods 4", Shape::kStem, Wake::kTap},
    {0x200E, L"AirPods Pro", Shape::kPro, Wake::kButton},
    {0x2014, L"AirPods Pro", Shape::kPro, Wake::kButton},
    {0x2024, L"AirPods Pro", Shape::kPro, Wake::kButton},
    {0x2027, L"AirPods Pro", Shape::kPro, Wake::kTap},
    {0x200A, L"AirPods Max", Shape::kMax, Wake::kNoise},
    {0x201F, L"AirPods Max", Shape::kMax, Wake::kNoise},
    {0x202D, L"AirPods Max", Shape::kMax, Wake::kNoise},
    {0x2003, L"Powerbeats3", Shape::kOther, Wake::kEither},
    {0x2005, L"BeatsX", Shape::kOther, Wake::kEither},
    {0x2006, L"Beats Solo3", Shape::kOther, Wake::kEither},
    {0x2009, L"Beats Studio3", Shape::kOther, Wake::kEither},
    {0x200B, L"Powerbeats Pro", Shape::kOther, Wake::kEither},
    {0x200C, L"Beats Solo Pro", Shape::kOther, Wake::kEither},
    {0x200D, L"Powerbeats", Shape::kOther, Wake::kEither},
    {0x2010, L"Beats Flex", Shape::kOther, Wake::kEither},
    {0x2011, L"Beats Studio Buds", Shape::kOther, Wake::kEither},
    {0x2012, L"Beats Fit Pro", Shape::kOther, Wake::kEither},
    {0x2016, L"Beats Studio Buds +", Shape::kOther, Wake::kEither},
    {0x2017, L"Beats Studio Pro", Shape::kOther, Wake::kEither},
    {0x2025, L"Beats Solo 4", Shape::kOther, Wake::kEither},
    {0x2026, L"Beats Solo Buds", Shape::kOther, Wake::kEither},
};
inline const Model* Known(uint16_t id) {
    for (auto& model : kModels) {
        if (model.id == id) {
            return &model;
        }
    }
    return nullptr;
}
// Newer ones than this list are most likely AirPods too.
inline Model Of(uint16_t id) {
    const Model* known = Known(id);
    return known ? *known : Model{id, L"AirPods", Shape::kStem, Wake::kEither};
}
// "Janusz's AirPods Pro" in the name that Windows has for it, when it can't be told by number.
inline Shape ShapeOf(uint16_t id, const std::wstring& name) {
    if (const Model* known = Known(id)) {
        return known->shape;
    }
    auto has = [&](const wchar_t* part) { return name.find(part) != std::wstring::npos; };
    return !has(L"AirPods") ? Shape::kOther : has(L"Pro") ? Shape::kPro : has(L"Max") ? Shape::kMax : Shape::kStem;
}

struct Battery {
    int percent = -1;  // Told in steps of ten. -1 = not said.
    bool charging = false;
    bool operator==(const Battery&) const = default;
};

struct Packet {
    uint16_t model = 0;
    bool fromLeft = false;  // Which one of the two said it.
    Battery left, right, box;
    bool leftInEar = false, rightInEar = false;
    bool inCase = false;    // The one that said it. Only then it knows about the lid.
    bool open = false;
    int count = 0;          // Goes on every time the lid is opened.
};

// `data` is what comes after the number of the maker.
inline bool Read(const uint8_t* data, size_t size, Packet& out) {
    // Without the 1 at 2, it's a case that looks for its first computer, and is told in another way.
    if (size < 11 || data[0] != 0x07 || data[1] != 0x19 || data[2] != 0x01) {
        return false;
    }
    out = {};
    out.model = (uint16_t)(data[3] | data[4] << 8);
    if (out.model >> 8 != 0x20) {
        return false;
    }
    const uint8_t status = data[5], pods = data[6], more = data[7], lid = data[8];
    auto level = [](int tenths, bool charging) { return Battery{tenths <= 10 ? tenths * 10 : -1, tenths <= 10 && charging}; };
    out.fromLeft = status & 0x20;
    const Battery own = level(pods & 15, more & 0x10), other = level(pods >> 4, more & 0x20);
    out.left = out.fromLeft ? own : other, out.right = out.fromLeft ? other : own;
    out.box = level(more & 15, more & 0x40);
    if (Of(out.model).shape == Shape::kMax) {
        out.left = out.right = own, out.box = {};  // They have one battery, and say 0 for the rest.
    }
    const bool ownEar = status & 0x02, otherEar = status & 0x08;
    out.leftInEar = out.fromLeft ? ownEar : otherEar, out.rightInEar = out.fromLeft ? otherEar : ownEar;
    out.inCase = status & 0x44;
    out.open = out.inCase && !(lid & 0x08);
    out.count = lid & 7;
    return true;
}

// What's known about the ones nearby, put together from what both of them say.
struct Seen {
    uint16_t model = 0;  // 0 = there are none.
    Battery left, right, box;
    bool leftInEar = false, rightInEar = false;
    bool open = false;   // The case.
    bool mine = false;   // Of a kind that this computer is paired with.
    bool operator==(const Seen&) const = default;
    bool OneBattery() const { return Of(model).shape == Shape::kMax || (Of(model).shape == Shape::kOther && box.percent < 0 && (left.percent < 0 || right.percent < 0)); }
    // The number for the ring on the island: of the emptier one.
    int Lowest() const { return left.percent < 0 ? right.percent : right.percent < 0 ? left.percent : std::min(left.percent, right.percent); }
};

// Others have such ones too, on the train or behind the wall. Their addresses change
// all the time, so only the kind and the strength of the signal tell them apart.
class Tracker {
   public:
    static constexpr double kGone = 8, kForgotten = 30;
    static constexpr int kMineFrom = -78, kOthersFrom = -68;  // Someone else's have to be close.

    std::set<uint16_t> paired;

    const Seen& Now() const { return m_seen; }
    // True once after the lid was opened.
    bool TakeOpened() {
        const bool was = m_opened;
        m_opened = false;
        return was;
    }

    enum Verdict { kUsed, kFar, kNotNow };
    Verdict Take(const Packet& p, int strength, double now) {
        const bool mine = paired.count(p.model) > 0;
        if (strength < (mine ? kMineFrom : kOthersFrom) || strength > 20) {
            return kFar;
        }
        const bool same = m_seen.model == p.model;
        if (m_seen.model && !same) {
            // Mine come before others. Otherwise the ones that were there first stay, unless
            // a case is opened: headphones that someone wears are heard all the time.
            const bool opened = p.open && !m_seen.open;
            if (!(mine && !m_seen.mine) && !opened && !(now - m_at > kGone && mine == m_seen.mine)) {
                return kNotNow;
            }
        }
        // Two of a kind: the far ones don't mix into it.
        if (same && now - m_at < kGone && strength < m_strength - 22) {
            return kFar;
        }
        if (!same) {
            m_seen = {};
            m_counts[0] = m_counts[1] = -1;
            m_openAt = -1e9;
        }
        m_strength = same ? m_strength * 0.8f + strength * 0.2f : (float)strength;
        m_at = now;
        m_seen.model = p.model, m_seen.mine = mine;
        auto keep = [](Battery& to, const Battery& from) {
            if (from.percent >= 0) {
                to = from;
            } else {
                to.charging = false;  // How full it was is still the best guess.
            }
        };
        keep(m_seen.left, p.left), keep(m_seen.right, p.right), keep(m_seen.box, p.box);
        m_seen.leftInEar = p.leftInEar, m_seen.rightInEar = p.rightInEar;
        if (!p.inCase) {
            return kUsed;
        }
        int& count = m_counts[p.fromLeft];
        const bool again = count >= 0 && count != p.count;
        count = p.count;
        if (p.open) {
            if (!m_seen.open || (again && now - m_openedAt > 1.5)) {
                m_opened = true;
                m_openedAt = now;
            }
            m_openAt = now;
        }
        m_seen.open = p.open;
        return kUsed;
    }

    // For when nothing is heard any more.
    void Look(double now) {
        if (m_seen.open && now - m_openAt > kGone) {
            m_seen.open = false;
        }
        if (m_seen.model && now - m_at > kForgotten) {
            m_seen = {};
            m_opened = false;
            m_counts[0] = m_counts[1] = -1;
        }
    }

   private:
    Seen m_seen;
    float m_strength = 0;
    double m_at = -1e9, m_openAt = -1e9, m_openedAt = -1e9;
    int m_counts[2] = {-1, -1};
    bool m_opened = false;
};

}  // namespace airpods
