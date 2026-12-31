// What parts of Furtheris put on the island: a picture, two lines, buttons, how
// far something is. Anyone fills in an `IslandCard` and gives it to
// `Island::SetCard`; this has how it's laid out, and which one is seen first.
#pragma once
#include "glass_icons.h"
#include "glyphs.h"

struct IslandCard {
    // The ranks that are taken. The highest one is seen, and of the same ones the latest.
    enum Rank { kNote = 10, kDevice = 20, kCall = 30, kShot = 40, kTransfer = 50, kQuestion = 60 };
    enum Sign { kNoSign, kMicrophone, kMicrophoneOff, kCross, kStop, kCheck, kPause, kPlay };
    struct Button {
        std::wstring text;
        bool accent = false;
        Sign sign = kNoSign;  // Alone it makes a round button.
        bool red = false;
        bool operator==(const Button&) const = default;
    };

    std::wstring id;  // Another one with the same takes its place, without coming in again.
    std::wstring title, text;
    std::shared_ptr<IconImage> picture;
    float progress = -1;  // 0 to 1, or less than 0 for none.
    std::wstring note;    // Next to the progress: "46% · 5 s".
    std::vector<Button> buttons;
    double seconds = 0;   // Goes away after that long, not counting while the cursor is on it. 0 = stays until RemoveCard.
    int rank = 0;
    // All of these are called on the thread of the shell. The card stays until it's removed or replaced.
    std::function<void(int button)> onButton;
    std::function<void()> onClick;  // Next to the buttons.
    std::function<void()> onClose;  // There's a small cross while the cursor is on it. It goes away by itself.

    // After `seconds` it isn't gone, but as low as the menu bar, or a bubble next to the
    // song. It opens again under the cursor, or when it's set with other `seconds`.
    bool shrinks = false;
    std::wstring brief;  // What it says then. Without it, the title.
    double since = 0;    // When it began, as in Seconds(). Its time is shown after the text.
    int ring = -1;       // A green ring with that number, 0 to 100.
    int lines = 1;       // Of the text, at most. Two make it higher if they're needed.
    double noDevice = 0; // For that long nothing is said about other loudspeakers.
    bool below = false;  // Buttons in a row below. It's always so with progress or an accent.
    // Instead of `picture`, as wide as asked for.
    std::function<void(Pen&, const D2D_RECT_F&, float alpha)> art;
    float artWidth = 46;

    // Or all of it is drawn by who made it: x from the middle, y from the top, in the
    // units of a 100% screen. `hit` says which button is there, or -1, for `onButton`.
    float width = 388, height = 0;  // The height is counted, if it isn't said.
    std::function<void(Pen&, float w, float h, float alpha, double now)> paint;
    std::function<int(float x, float y)> hit;
    bool moves = false;  // It, or `art`, is drawn for every frame. Otherwise four times a second.
};

namespace island_cards {

inline constexpr float kPad = 15, kPicture = 46, kButton = 34, kGap = 8;

inline std::wstring Clock(double seconds) {
    const int s = std::max(0, (int)seconds);
    return s >= 3600 ? Format(L"%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60) : Format(L"%d:%02d", s / 60, s % 60);
}

inline float HeightOf(const std::wstring& text, float width, float size) {
    ComPtr<IDWriteTextLayout> layout;
    DWRITE_TEXT_METRICS metrics{};
    IDWriteTextFormat* font = Ui::Font(size, false, Ui::Left, true);
    if (!font || FAILED(Ui::DWrite()->CreateTextLayout(text.c_str(), (UINT32)text.size(), font, width, 10000, &layout)) || FAILED(layout->GetMetrics(&metrics))) {
        return size * 1.33f;
    }
    return metrics.height;
}

// Where everything is, from the middle at the top. Counted once for each card.
struct Layout {
    float w = 388, h = 76;
    D2D_RECT_F picture{}, title{}, text{}, bar{}, note{}, ring{};
    std::vector<D2D_RECT_F> buttons;
    std::wstring shown;  // The text, as much of it as there's room for.
    bool wraps = false;

    static Layout Of(const IslandCard& card) {
        Layout to;
        to.w = card.width;
        if (card.paint) {
            to.h = card.height > 0 ? card.height : 84;
            return to;
        }
        const float half = card.width / 2;
        const bool below = !card.buttons.empty() && (card.below || card.progress >= 0 || std::any_of(card.buttons.begin(), card.buttons.end(), [](auto& b) { return b.accent; }));
        const bool pictured = card.picture || card.art;
        const float wide = card.art ? card.artWidth : kPicture;
        float right = half - kPad;
        auto widthOf = [](const IslandCard::Button& b) { return b.text.empty() ? kButton : std::clamp(Ui::Width(b.text, 14, true) + 28 + (b.sign ? 18 : 0), 60.0f, 150.0f); };
        to.buttons.resize(card.buttons.size());
        if (!below) {
            for (size_t i = card.buttons.size(); i-- > 0;) {
                const float width = widthOf(card.buttons[i]);
                to.buttons[i] = {right - width, 0, right, kButton};
                right -= width + kGap;
            }
        }
        if (card.ring >= 0) {
            to.ring = {right - kButton, 0, right, kButton};
            right -= kButton + kGap;
        }
        const float left = -half + kPad + (pictured ? wide + 13 : 5);
        right -= card.buttons.empty() || below ? 6 : 4;
        float more = 0;
        to.shown = card.text;
        if (card.lines > 1 && !card.text.empty() && card.since == 0) {
            constexpr float kTwo = 13 * 1.33f * 2 + 2;
            if (card.text.find(L'\n') != std::wstring::npos || Ui::Width(card.text, 13) > right - left) {
                to.wraps = true;
                more = 15;
                if (HeightOf(card.text, right - left, 13) > kTwo) {
                    size_t fits = 0, over = card.text.size();
                    while (over - fits > 1) {
                        const size_t middle = (fits + over) / 2;
                        (HeightOf(card.text.substr(0, middle) + L"…", right - left, 13) > kTwo ? over : fits) = middle;
                    }
                    if (fits && card.text[fits - 1] >= 0xD800 && card.text[fits - 1] < 0xDC00) {
                        fits--;  // Not half of an emoji.
                    }
                    to.shown = card.text.substr(0, fits) + L"…";
                }
            }
        } else {
            std::replace(to.shown.begin(), to.shown.end(), L'\n', L' ');
        }
        const float top = 76 + more, middle = top / 2;
        to.h = top;
        const float high = std::min(wide, kPicture);
        if (pictured) {
            to.picture = {-half + kPad, middle - high / 2, -half + kPad + wide, middle + high / 2};
        }
        const bool alone = card.text.empty() && card.since == 0;
        to.title = {left, alone ? middle - 12 : 15.0f, right, alone ? middle + 11 : 37.0f};
        to.text = {left, to.wraps ? 38.0f : 37.0f, right, to.wraps ? 38 + 36.0f : 58.0f};
        for (D2D_RECT_F& r : to.buttons) {
            r.top = middle - kButton / 2, r.bottom = middle + kButton / 2;
        }
        to.ring.top = middle - kButton / 2, to.ring.bottom = middle + kButton / 2;
        if (card.progress >= 0) {
            float end = half - kPad;
            for (size_t i = card.buttons.size(); i-- > 0;) {
                const float width = widthOf(card.buttons[i]);
                to.buttons[i] = {end - width, top - 2, end, top - 2 + kButton};
                end -= width + kGap;
            }
            const float y = card.buttons.empty() ? top + 2 : top - 2 + kButton / 2;
            const float room = card.note.empty() ? 0 : std::max(66.0f, Ui::Width(card.note, 13) + 8);
            to.note = {end - room - (card.buttons.empty() ? 0 : 4), y - 10, end - (card.buttons.empty() ? 0 : 4), y + 10};
            to.bar = {-half + kPad + 3, y - 2.5f, to.note.left - 10, y + 2.5f};
            to.h = card.buttons.empty() ? top + 18 : top + kButton + 12;
        } else if (below) {
            const float width = (card.width - 2 * kPad - (card.buttons.size() - 1) * 10) / card.buttons.size();
            for (size_t i = 0; i < card.buttons.size(); i++) {
                const float x = -half + kPad + i * (width + 10);
                to.buttons[i] = {x, top - 4, x + width, top - 4 + kButton};
            }
            to.h = top + kButton + 10;
        }
        return to;
    }
    static bool In(const D2D_RECT_F& r, float x, float y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
    D2D_RECT_F Cross() const { return {w / 2 - 27, 5, w / 2 - 5, 27}; }
};

inline void PaintSign(Pen& pen, IslandCard::Sign sign, float x, float y, Color ink) {
    switch (sign) {
        case IslandCard::kMicrophone:
        case IslandCard::kMicrophoneOff:
            glyphs::Microphone(pen, x, y, 17, ink);
            if (sign == IslandCard::kMicrophoneOff) {
                pen.Line(x - 6.4f, y - 7, x + 6.4f, y + 7, ink, 1.7f);
            }
            break;
        case IslandCard::kCross:
            pen.Line(x - 4.6f, y - 4.6f, x + 4.6f, y + 4.6f, ink, 1.8f);
            pen.Line(x - 4.6f, y + 4.6f, x + 4.6f, y - 4.6f, ink, 1.8f);
            break;
        case IslandCard::kStop:
            pen.Fill({x - 5.5f, y - 5.5f, x + 5.5f, y + 5.5f}, 2, ink);
            break;
        case IslandCard::kCheck:
            glyphs::Check(pen, x, y, 17, ink);
            break;
        case IslandCard::kPause:
        case IslandCard::kPlay:
            glyphs::Media(pen, sign == IslandCard::kPause ? 2 : 0, x, y, 22, ink);
            break;
        default:
            break;
    }
}

// All cards that are there, and whose turn it is. Knows nothing of windows.
class Deck {
   public:
    struct Held {
        IslandCard card;
        double left = 0;      // Until it goes away or gets small, if it has `seconds`.
        bool small = false;
        unsigned order = 0, version = 0;
    };

    void Set(IslandCard card) {
        const auto at = Find(card.id);
        if (at == m_all.end()) {
            Held held;
            held.left = card.seconds, held.order = held.version = ++m_count;
            held.card = std::move(card);
            m_all.push_back(std::move(held));
            return;
        }
        const bool other = at->card.seconds != card.seconds;
        if (other || at->card.title != card.title || at->card.text != card.text) {
            at->left = card.seconds;
        }
        at->small &= !other;
        at->version = ++m_count;
        at->card = std::move(card);
    }
    bool Remove(const std::wstring& id) { return std::erase_if(m_all, [&](const Held& held) { return held.card.id == id; }) > 0; }
    bool Has(const std::wstring& id) const { return std::any_of(m_all.begin(), m_all.end(), [&](const Held& held) { return held.card.id == id; }); }
    const Held* Get(const std::wstring& id) const {
        for (auto& held : m_all) {
            if (held.card.id == id) return &held;
        }
        return nullptr;
    }
    const Held* Open() const { return Best(false); }
    const Held* Small() const { return Best(true); }
    bool IsEmpty() const { return m_all.empty(); }

    // `seen` is the one that's open now. Only its time goes by, and not under the cursor.
    void Pass(double dt, bool held) {
        const Held* open = Open();
        if (!open || held || open->card.seconds <= 0) {
            return;
        }
        const auto at = Find(open->card.id);
        at->left -= dt;
        if (at->left <= 0) {
            if (at->card.shrinks) {
                at->small = true;
            } else {
                m_all.erase(at);
            }
        }
    }

   private:
    std::vector<Held>::iterator Find(const std::wstring& id) {
        return std::find_if(m_all.begin(), m_all.end(), [&](const Held& held) { return held.card.id == id; });
    }
    const Held* Best(bool small) const {
        const Held* best = nullptr;
        for (auto& held : m_all) {
            if (held.small == small && (!best || std::pair(held.card.rank, held.order) > std::pair(best->card.rank, best->order))) {
                best = &held;
            }
        }
        return best;
    }
    std::vector<Held> m_all;
    unsigned m_count = 0;
};

}  // namespace island_cards
