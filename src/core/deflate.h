// The way ZIP files are packed, both directions. Pure code, tested in
// tests/zip_test.cpp.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <vector>

namespace deflate {

using Sink = std::function<bool(const uint8_t*, size_t)>;  // Returns false to stop.

inline uint32_t Crc(uint32_t crc, const uint8_t* data, size_t size) {
    static const std::vector<uint32_t> table = [] {
        std::vector<uint32_t> t(256);
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) {
                c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            }
            t[i] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (size_t i = 0; i < size; i++) {
        crc = table[(crc ^ data[i]) & 255] ^ (crc >> 8);
    }
    return ~crc;
}

inline constexpr uint16_t kLengthBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
inline constexpr uint8_t kLengthBits[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
inline constexpr uint16_t kFarBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
inline constexpr uint8_t kFarBits[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
inline constexpr uint8_t kOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

// ---- Packing ----

class Packer {
   public:
    // All of `data`, which can be as big as it wants. False if `sink` has stopped.
    static bool Pack(const uint8_t* data, size_t size, const Sink& sink) {
        Packer p(sink);
        p.Run(data, size);
        return p.m_ok;
    }

   private:
    struct Token {
        uint16_t length, far_;  // Far 0: `length` is a byte.
    };
    explicit Packer(const Sink& sink) : m_sink(sink), m_head(1 << 15, -1), m_before(1 << 15, -1) {}

    void Run(const uint8_t* data, size_t size) {
        size_t at = 0, from = 0;
        auto hash = [&](size_t i) { return ((data[i] << 10) ^ (data[i + 1] << 5) ^ data[i + 2]) & 0x7FFF; };
        auto remember = [&](size_t i) {
            if (i + 2 < size) {
                const int h = hash(i);
                m_before[i & 0x7FFF] = m_head[h], m_head[h] = (int64_t)i;
            }
        };
        auto find = [&](size_t i, int& far_) {
            int best = 0;
            if (i + 3 > size) {
                return 0;
            }
            const int most = (int)std::min<size_t>(258, size - i);
            int64_t other = m_head[hash(i)];
            for (int tries = 0; other >= 0 && i - (size_t)other <= 32768 && tries < 64; tries++) {
                const uint8_t *a = data + i, *b = data + other;
                if (best == 0 || (best < most && a[best] == b[best])) {
                    int n = 0;
                    while (n < most && a[n] == b[n]) {
                        n++;
                    }
                    if (n > best && n >= 3) {
                        best = n, far_ = (int)(i - (size_t)other);
                        if (n == most) {
                            break;
                        }
                    }
                }
                const int64_t next = m_before[other & 0x7FFF];
                if (next >= other) {
                    break;
                }
                other = next;
            }
            return best;
        };
        while (at < size && m_ok) {
            int far_ = 0, length = find(at, far_);
            remember(at);
            if (length >= 3 && length < 32 && at + 1 < size) {
                int later = 0;
                if (find(at + 1, later) > length) {
                    length = 0;  // The next one is better.
                }
            }
            if (length >= 3) {
                m_tokens.push_back({(uint16_t)length, (uint16_t)(far_ - 1)});
                m_far.push_back(true);
                for (int i = 1; i < length; i++) {
                    remember(at + i);
                }
                at += length;
            } else {
                m_tokens.push_back({data[at], 0});
                m_far.push_back(false);
                at++;
            }
            if (m_tokens.size() >= 40000) {
                Block(data + from, at - from, false);
                from = at;
            }
        }
        Block(data + from, at - from, true);
        if (m_count) {
            m_out.push_back((uint8_t)m_bits);
        }
        Flush(true);
    }

    static int LengthCode(int length) { return (int)(std::upper_bound(kLengthBase, kLengthBase + 29, length) - kLengthBase) - 1; }
    static int FarCode(int far_) { return (int)(std::upper_bound(kFarBase, kFarBase + 30, far_) - kFarBase) - 1; }

    // How long each code is, none longer than `most`.
    static std::vector<uint8_t> Lengths(std::vector<uint32_t> counts, int most) {
        const int n = (int)counts.size();
        while (true) {
            struct Node {
                uint64_t count;
                int a, b;
            };
            std::vector<Node> nodes;
            std::vector<std::pair<uint64_t, int>> heap;
            std::vector<uint8_t> lengths(n);
            for (int i = 0; i < n; i++) {
                nodes.push_back({counts[i], -1, -1});
                if (counts[i]) {
                    heap.push_back({counts[i], i});
                }
            }
            if (heap.size() < 2) {
                for (auto& [count, i] : heap) {
                    lengths[i] = 1;
                }
                return lengths;
            }
            auto greater = [](auto& a, auto& b) { return a > b; };
            std::make_heap(heap.begin(), heap.end(), greater);
            auto take = [&] {
                std::pop_heap(heap.begin(), heap.end(), greater);
                const auto top = heap.back();
                heap.pop_back();
                return top;
            };
            while (heap.size() > 1) {
                const auto a = take(), b = take();
                nodes.push_back({a.first + b.first, a.second, b.second});
                heap.push_back({a.first + b.first, (int)nodes.size() - 1});
                std::push_heap(heap.begin(), heap.end(), greater);
            }
            std::vector<int> depth(nodes.size());
            int deepest = 0;
            for (int i = (int)nodes.size() - 1; i >= 0; i--) {
                if (nodes[i].a >= 0) {
                    depth[nodes[i].a] = depth[nodes[i].b] = depth[i] + 1;
                } else if (counts[i]) {
                    lengths[i] = (uint8_t)std::min(depth[i], 255);
                    deepest = std::max(deepest, depth[i]);
                }
            }
            if (deepest <= most) {
                return lengths;
            }
            for (uint32_t& count : counts) {
                count = count ? count / 2 + 1 : 0;  // Flatter, until it fits.
            }
        }
    }
    static std::vector<uint16_t> Codes(const std::vector<uint8_t>& lengths) {
        uint16_t next[17] = {}, count[17] = {};
        for (uint8_t l : lengths) {
            count[l]++;
        }
        count[0] = 0;
        for (int i = 1; i < 17; i++) {
            next[i] = (uint16_t)((next[i - 1] + count[i - 1]) << 1);
        }
        std::vector<uint16_t> codes(lengths.size());
        for (size_t i = 0; i < lengths.size(); i++) {
            if (const int l = lengths[i]) {
                uint16_t code = next[l]++, turned = 0;
                for (int k = 0; k < l; k++) {
                    turned = (uint16_t)(turned << 1 | (code >> k & 1));
                }
                codes[i] = turned;
            }
        }
        return codes;
    }

    void Block(const uint8_t* data, size_t size, bool last) {
        std::vector<uint32_t> counts(286), fars(30);
        for (size_t i = 0; i < m_tokens.size(); i++) {
            if (m_far[i]) {
                counts[257 + LengthCode(m_tokens[i].length)]++, fars[FarCode(m_tokens[i].far_ + 1)]++;
            } else {
                counts[m_tokens[i].length]++;
            }
        }
        counts[256] = 1;
        if (std::all_of(fars.begin(), fars.end(), [](uint32_t c) { return !c; })) {
            fars[0] = 1;
        }
        const auto lengths = Lengths(counts, 15), farLengths = Lengths(fars, 15);
        int n = 286, m = 30;
        while (n > 257 && !lengths[n - 1]) n--;
        while (m > 1 && !farLengths[m - 1]) m--;
        // The lengths themselves, with runs made short.
        std::vector<uint8_t> all(lengths.begin(), lengths.begin() + n);
        all.insert(all.end(), farLengths.begin(), farLengths.begin() + m);
        std::vector<std::pair<uint8_t, uint8_t>> runs;
        for (size_t i = 0; i < all.size();) {
            size_t k = i;
            while (k < all.size() && all[k] == all[i]) k++;
            size_t same = k - i;
            const uint8_t value = all[i];
            if (value) {
                runs.push_back({value, 0});
                same--;
            }
            while (same) {
                if (same < 3) {
                    runs.push_back({value, 0});
                    same--;
                } else if (value) {
                    const size_t take = std::min<size_t>(6, same);
                    runs.push_back({16, (uint8_t)(take - 3)}), same -= take;
                } else if (same < 11) {
                    runs.push_back({17, (uint8_t)(same - 3)}), same = 0;
                } else {
                    const size_t take = std::min<size_t>(138, same);
                    runs.push_back({18, (uint8_t)(take - 11)}), same -= take;
                }
            }
            i = k;
        }
        std::vector<uint32_t> runCounts(19);
        for (auto& run : runs) {
            runCounts[run.first]++;
        }
        const auto runLengths = Lengths(runCounts, 7);
        int r = 19;
        while (r > 4 && !runLengths[kOrder[r - 1]]) r--;

        // What it takes, against what it would take as it is.
        uint64_t bits = 17 + 3 * r;
        for (auto& run : runs) {
            bits += runLengths[run.first] + (run.first == 16 ? 2 : run.first == 17 ? 3 : run.first == 18 ? 7 : 0);
        }
        for (int i = 0; i < 286; i++) {
            bits += (uint64_t)counts[i] * (lengths[i] + (i > 256 ? kLengthBits[i - 257] : 0));
        }
        for (int i = 0; i < 30; i++) {
            bits += (uint64_t)fars[i] * (farLengths[i] + kFarBits[i]);
        }
        if (bits / 8 >= size + size / 65535 * 5 + 5) {
            do {
                const size_t part = std::min<size_t>(size, 65535);
                Put(last && part == size, 1), Put(0, 2);
                if (m_count) {
                    Put(0, 8 - m_count);
                }
                Put((uint32_t)part, 16), Put((uint32_t)part ^ 0xFFFF, 16);
                m_out.insert(m_out.end(), data, data + part);
                data += part, size -= part;
                Flush(false);
            } while (size);
        } else {
            const auto codes = Codes(lengths), farCodes = Codes(farLengths), runCodes = Codes(runLengths);
            Put(last, 1), Put(2, 2), Put(n - 257, 5), Put(m - 1, 5), Put(r - 4, 4);
            for (int i = 0; i < r; i++) {
                Put(runLengths[kOrder[i]], 3);
            }
            for (auto& [code, more] : runs) {
                Put(runCodes[code], runLengths[code]);
                if (code > 15) {
                    Put(more, code == 16 ? 2 : code == 17 ? 3 : 7);
                }
            }
            for (size_t i = 0; i < m_tokens.size(); i++) {
                const Token& t = m_tokens[i];
                if (m_far[i]) {
                    const int l = LengthCode(t.length), f = FarCode(t.far_ + 1);
                    Put(codes[257 + l], lengths[257 + l]), Put(t.length - kLengthBase[l], kLengthBits[l]);
                    Put(farCodes[f], farLengths[f]), Put(t.far_ + 1 - kFarBase[f], kFarBits[f]);
                } else {
                    Put(codes[t.length], lengths[t.length]);
                }
            }
            Put(codes[256], lengths[256]);
        }
        m_tokens.clear(), m_far.clear();
        Flush(false);
    }

    void Put(uint32_t value, int count) {
        m_bits |= (uint64_t)value << m_count;
        m_count += count;
        while (m_count >= 8) {
            m_out.push_back((uint8_t)m_bits);
            m_bits >>= 8, m_count -= 8;
        }
    }
    void Flush(bool all) {
        if (m_ok && (all || m_out.size() > 1 << 16) && !m_out.empty()) {
            m_ok = m_sink(m_out.data(), m_out.size());
            m_out.clear();
        }
    }

    const Sink& m_sink;
    std::vector<int64_t> m_head, m_before;
    std::vector<Token> m_tokens;
    std::vector<bool> m_far;
    std::vector<uint8_t> m_out;
    uint64_t m_bits = 0;
    int m_count = 0;
    bool m_ok = true;
};

// ---- Unpacking ----

class Unpacker {
   public:
    static bool Unpack(const uint8_t* data, size_t size, const Sink& sink) {
        Unpacker u(data, size, sink);
        return u.Run();
    }

   private:
    struct Table {
        uint16_t count[16] = {}, symbols[288] = {};
        void Make(const uint8_t* lengths, int n) {
            memset(count, 0, sizeof(count));
            for (int i = 0; i < n; i++) count[lengths[i]]++;
            count[0] = 0;
            uint16_t at[16] = {};
            for (int i = 1; i < 15; i++) at[i + 1] = (uint16_t)(at[i] + count[i]);
            for (int i = 0; i < n; i++) {
                if (lengths[i]) symbols[at[lengths[i]]++] = (uint16_t)i;
            }
        }
    };
    Unpacker(const uint8_t* data, size_t size, const Sink& sink) : m_data(data), m_size(size), m_sink(sink) { m_window.reserve(1 << 17); }

    int Bits(int count) {
        while (m_count < count) {
            if (m_at >= m_size) {
                m_ok = false;
                return 0;
            }
            m_bits |= (uint64_t)m_data[m_at++] << m_count;
            m_count += 8;
        }
        const int value = (int)(m_bits & ((1ull << count) - 1));
        m_bits >>= count, m_count -= count;
        return value;
    }
    int Symbol(const Table& t) {
        int code = 0, first = 0, index = 0;
        for (int l = 1; l < 16 && m_ok; l++) {
            code |= Bits(1);
            const int count = t.count[l];
            if (code - count < first) {
                return t.symbols[index + code - first];
            }
            index += count, first = (first + count) << 1, code <<= 1;
        }
        m_ok = false;
        return 0;
    }
    // What was given away stays for a while, as later parts point to it.
    void Give(bool all) {
        if (m_window.size() - m_given >= 1 << 16 || (all && m_window.size() > m_given)) {
            m_ok = m_ok && m_sink(m_window.data() + m_given, m_window.size() - m_given);
            m_given = m_window.size();
            if (m_given > 1 << 16) {
                m_window.erase(m_window.begin(), m_window.end() - 32768);
                m_given = m_window.size();
            }
        }
    }
    bool Run() {
        for (bool last = false; !last && m_ok;) {
            last = Bits(1);
            const int kind = Bits(2);
            if (kind == 0) {
                m_bits >>= m_count % 8, m_count -= m_count % 8;
                const int size = Bits(16), check = Bits(16);
                if ((size ^ check) != 0xFFFF) {
                    return false;
                }
                for (int i = 0; i < size && m_ok; i++) {
                    m_window.push_back((uint8_t)Bits(8));
                    Give(false);
                }
                continue;
            }
            if (kind == 3) {
                return false;
            }
            Table codes, fars;
            uint8_t lengths[320] = {};
            if (kind == 1) {
                for (int i = 0; i < 288; i++) lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
                codes.Make(lengths, 288);
                memset(lengths, 5, 30);
                fars.Make(lengths, 30);
            } else {
                const int n = Bits(5) + 257, m = Bits(5) + 1, r = Bits(4) + 4;
                uint8_t own[19] = {};
                for (int i = 0; i < r; i++) own[kOrder[i]] = (uint8_t)Bits(3);
                Table runs;
                runs.Make(own, 19);
                for (int i = 0; i < n + m && m_ok;) {
                    const int s = Symbol(runs);
                    if (s < 16) {
                        lengths[i++] = (uint8_t)s;
                        continue;
                    }
                    const uint8_t value = s == 16 && i ? lengths[i - 1] : 0;
                    int times = s == 16 ? 3 + Bits(2) : s == 17 ? 3 + Bits(3) : 11 + Bits(7);
                    if ((s == 16 && !i) || i + times > n + m) {
                        return false;
                    }
                    while (times--) lengths[i++] = value;
                }
                if (n > 286) {
                    return false;
                }
                codes.Make(lengths, n);
                fars.Make(lengths + n, m);
            }
            while (m_ok) {
                const int s = Symbol(codes);
                if (s < 256) {
                    m_window.push_back((uint8_t)s);
                } else if (s == 256) {
                    break;
                } else {
                    const int l = s - 257;
                    if (l >= 29) {
                        return false;
                    }
                    int length = kLengthBase[l] + Bits(kLengthBits[l]);
                    const int f = Symbol(fars);
                    if (f >= 30) {
                        return false;
                    }
                    const size_t far_ = kFarBase[f] + (size_t)Bits(kFarBits[f]);
                    if (far_ > m_window.size()) {
                        return false;
                    }
                    for (size_t from = m_window.size() - far_; length--; from++) {
                        m_window.push_back(m_window[from]);
                    }
                }
                Give(false);
            }
        }
        Give(true);
        return m_ok;
    }

    const uint8_t* m_data;
    size_t m_size, m_at = 0, m_given = 0;
    const Sink& m_sink;
    std::vector<uint8_t> m_window;
    uint64_t m_bits = 0;
    int m_count = 0;
    bool m_ok = true;
};

}  // namespace deflate
