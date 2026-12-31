// QR codes (ISO 18004) of bytes, up to version 10, with the middle amount of repair.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace airdrop {

struct Qr {
    int size = 0;  // 0 if it was too long.
    std::vector<uint8_t> dark;
    bool At(int x, int y) const { return dark[(size_t)y * size + x] != 0; }

    static Qr Of(const std::string& text) {
        // For M: how many bytes of repair in each block, and how many blocks.
        static constexpr int kRepair[] = {0, 10, 16, 26, 18, 24, 16, 18, 22, 22, 26}, kBlocks[] = {0, 1, 1, 1, 2, 2, 4, 4, 4, 5, 5};
        Qr qr;
        int version = 1, words = 0, data = 0;
        for (;; version++) {
            if (version > 10) {
                return {};
            }
            words = Bits(version) / 8, data = words - kRepair[version] * kBlocks[version];
            if ((int)text.size() * 8 + 4 + (version < 10 ? 8 : 16) <= data * 8) {
                break;
            }
        }
        // What's in it: the kind, how long, the bytes, and filling.
        std::vector<uint8_t> bits;
        auto put = [&](unsigned value, int count) {
            for (int i = count - 1; i >= 0; i--) bits.push_back(value >> i & 1);
        };
        put(4, 4), put((unsigned)text.size(), version < 10 ? 8 : 16);
        for (char c : text) put((uint8_t)c, 8);
        for (int i = 0; i < 4 && (int)bits.size() < data * 8; i++) bits.push_back(0);
        while (bits.size() % 8) bits.push_back(0);
        std::vector<uint8_t> bytes(bits.size() / 8);
        for (size_t i = 0; i < bits.size(); i++) bytes[i / 8] |= bits[i] << (7 - i % 8);
        for (uint8_t pad = 0xEC; (int)bytes.size() < data; pad ^= 0xEC ^ 0x11) bytes.push_back(pad);

        // Cut in blocks, each with its repair, and taken from all of them in turns.
        const int blocks = kBlocks[version], repair = kRepair[version], shorter = blocks - words % blocks, length = words / blocks - repair;
        std::vector<uint8_t> divisor((size_t)repair);
        divisor.back() = 1;
        for (uint8_t i = 0, root = 1; i < repair; i++, root = Times(root, 2)) {
            for (int j = 0; j < repair; j++) divisor[j] = Times(divisor[j], root) ^ (j + 1 < repair ? divisor[j + 1] : 0);
        }
        std::vector<std::vector<uint8_t>> parts, repairs;
        for (int b = 0, at = 0; b < blocks; b++) {
            const int n = length + (b >= shorter);
            parts.emplace_back(bytes.begin() + at, bytes.begin() + at + n);
            at += n;
            std::vector<uint8_t> rest((size_t)repair);
            for (uint8_t byte : parts.back()) {
                const uint8_t factor = byte ^ rest[0];
                rest.erase(rest.begin()), rest.push_back(0);
                for (int j = 0; j < repair; j++) rest[j] ^= Times(divisor[j], factor);
            }
            repairs.push_back(rest);
        }
        std::vector<uint8_t> all;
        for (int i = 0; i <= length; i++) {
            for (auto& part : parts) {
                if (i < (int)part.size()) all.push_back(part[i]);
            }
        }
        for (int i = 0; i < repair; i++) {
            for (auto& part : repairs) all.push_back(part[i]);
        }

        qr.size = 17 + 4 * version;
        qr.dark.assign((size_t)qr.size * qr.size, 0);
        qr.fixed = qr.dark;
        qr.Patterns(version);
        // From the lower right in columns of two, up and down.
        size_t bit = 0;
        for (int right = qr.size - 1; right > 0; right -= 2) {
            right -= right == 6;
            for (int step = 0; step < qr.size; step++) {
                for (int x = right; x > right - 2; x--) {
                    const int y = (right + 1 & 2) ? step : qr.size - 1 - step;
                    if (!qr.fixed[(size_t)y * qr.size + x] && bit < all.size() * 8) {
                        qr.dark[(size_t)y * qr.size + x] = all[bit / 8] >> (7 - bit % 8) & 1, bit++;
                    }
                }
            }
        }
        // The mask that's the easiest to read.
        int best = 0, least = 1 << 30;
        for (int mask = 0; mask < 8; mask++) {
            qr.Mask(mask), qr.Format(mask);
            const int bad = qr.Penalty();
            if (bad < least) least = bad, best = mask;
            qr.Mask(mask);
        }
        qr.Mask(best), qr.Format(best);
        qr.fixed.clear();
        return qr;
    }

   private:
    std::vector<uint8_t> fixed;

    static int Bits(int version) {
        int bits = (16 * version + 128) * version + 64;
        if (version >= 2) {
            const int align = version / 7 + 2;
            bits -= (25 * align - 10) * align - 55;
            if (version >= 7) bits -= 36;
        }
        return bits;
    }
    static uint8_t Times(uint8_t a, uint8_t b) {
        int z = 0;
        for (int i = 7; i >= 0; i--) z = z << 1 ^ (z >> 7) * 0x11D, z ^= (b >> i & 1) * a;
        return (uint8_t)z;
    }
    void Fix(int x, int y, bool on) {
        if (x >= 0 && y >= 0 && x < size && y < size) dark[(size_t)y * size + x] = on, fixed[(size_t)y * size + x] = 1;
    }
    void Patterns(int version) {
        for (int i = 0; i < size; i++) Fix(6, i, i % 2 == 0), Fix(i, 6, i % 2 == 0);
        for (auto [cx, cy] : {std::pair{3, 3}, {size - 4, 3}, {3, size - 4}}) {
            for (int dy = -4; dy <= 4; dy++) {
                for (int dx = -4; dx <= 4; dx++) {
                    const int away = std::max(std::abs(dx), std::abs(dy));
                    Fix(cx + dx, cy + dy, away != 2 && away != 4);
                }
            }
        }
        if (version >= 2) {
            const int count = version / 7 + 2, step = (version * 4 + count * 2 + 1) / (count * 2 - 2) * 2;
            std::vector<int> at{6};
            for (int i = count - 2; i >= 0; i--) at.push_back(size - 7 - i * step);
            for (int i = 0; i < count; i++) {
                for (int j = 0; j < count; j++) {
                    if ((i == 0 && j == 0) || (i == 0 && j == count - 1) || (i == count - 1 && j == 0)) continue;
                    for (int dy = -2; dy <= 2; dy++) {
                        for (int dx = -2; dx <= 2; dx++) Fix(at[i] + dx, at[j] + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
                    }
                }
            }
        }
        Format(0);
        if (version >= 7) {
            int rest = version;
            for (int i = 0; i < 12; i++) rest = rest << 1 ^ (rest >> 11) * 0x1F25;
            const int bits = version << 12 | rest;
            for (int i = 0; i < 18; i++) Fix(size - 11 + i % 3, i / 3, bits >> i & 1), Fix(i / 3, size - 11 + i % 3, bits >> i & 1);
        }
    }
    void Format(int mask) {
        int rest = mask;  // M is 0.
        for (int i = 0; i < 10; i++) rest = rest << 1 ^ (rest >> 9) * 0x537;
        const int bits = (mask << 10 | rest) ^ 0x5412;
        auto bit = [&](int i) { return (bits >> i & 1) != 0; };
        for (int i = 0; i < 6; i++) Fix(8, i, bit(i));
        Fix(8, 7, bit(6)), Fix(8, 8, bit(7)), Fix(7, 8, bit(8));
        for (int i = 9; i < 15; i++) Fix(14 - i, 8, bit(i));
        for (int i = 0; i < 8; i++) Fix(size - 1 - i, 8, bit(i));
        for (int i = 8; i < 15; i++) Fix(8, size - 15 + i, bit(i));
        Fix(8, size - 8, true);
    }
    void Mask(int mask) {
        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                bool flip = false;
                switch (mask) {
                    case 0: flip = (x + y) % 2 == 0; break;
                    case 1: flip = y % 2 == 0; break;
                    case 2: flip = x % 3 == 0; break;
                    case 3: flip = (x + y) % 3 == 0; break;
                    case 4: flip = (x / 3 + y / 2) % 2 == 0; break;
                    case 5: flip = x * y % 2 + x * y % 3 == 0; break;
                    case 6: flip = (x * y % 2 + x * y % 3) % 2 == 0; break;
                    case 7: flip = ((x + y) % 2 + x * y % 3) % 2 == 0; break;
                }
                dark[(size_t)y * size + x] ^= flip && !fixed[(size_t)y * size + x];
            }
        }
    }
    int Penalty() const {
        int bad = 0, count = 0;
        for (int turned = 0; turned < 2; turned++) {
            auto at = [&](int a, int b) { return turned ? At(a, b) : At(b, a); };
            for (int a = 0; a < size; a++) {
                int run = 0;
                unsigned last = 0;
                for (int b = 0; b < size; b++) {
                    run = b && at(a, b) == at(a, b - 1) ? run + 1 : 1;
                    bad += run == 5 ? 3 : run > 5 ? 1 : 0;
                    // Like the corners, which it could be taken for.
                    last = (last << 1 | at(a, b)) & 0x7FF;
                    bad += b >= 10 && (last == 0x5D0 || last == 0x05D) ? 40 : 0;
                }
            }
        }
        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                count += At(x, y);
                bad += x && y && At(x, y) == At(x - 1, y) && At(x, y) == At(x, y - 1) && At(x, y) == At(x - 1, y - 1) ? 3 : 0;
            }
        }
        return bad + std::abs(count * 20 - size * size * 10) / (size * size) * 10;
    }
};

}  // namespace airdrop
