// ChaCha20-Poly1305 (RFC 8439). The phone's browser has no encryption of its own on a
// page that isn't HTTPS, so the page brings the same few lines (see page.html).
#pragma once
#include <cstdint>
#include <cstring>
#include <string>

namespace airdrop {

namespace cipher {

inline uint32_t Read(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
inline void Write(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24); }

inline void Block(const uint32_t state[16], uint8_t out[64]) {
    uint32_t x[16];
    memcpy(x, state, 64);
    auto turn = [](uint32_t v, int n) { return v << n | v >> (32 - n); };
    auto quarter = [&](int a, int b, int c, int d) {
        x[a] += x[b], x[d] = turn(x[d] ^ x[a], 16);
        x[c] += x[d], x[b] = turn(x[b] ^ x[c], 12);
        x[a] += x[b], x[d] = turn(x[d] ^ x[a], 8);
        x[c] += x[d], x[b] = turn(x[b] ^ x[c], 7);
    };
    for (int i = 0; i < 10; i++) {
        quarter(0, 4, 8, 12), quarter(1, 5, 9, 13), quarter(2, 6, 10, 14), quarter(3, 7, 11, 15);
        quarter(0, 5, 10, 15), quarter(1, 6, 11, 12), quarter(2, 7, 8, 13), quarter(3, 4, 9, 14);
    }
    for (int i = 0; i < 16; i++) {
        Write(out + 4 * i, x[i] + state[i]);
    }
}

// Changes `data` in place, both ways.
inline void Stream(const uint8_t key[32], const uint8_t nonce[12], uint32_t counter, uint8_t* data, size_t size) {
    uint32_t state[16] = {0x61707865, 0x3320646e, 0x79622d32, 0x6b206574};
    for (int i = 0; i < 8; i++) state[4 + i] = Read(key + 4 * i);
    state[12] = counter;
    for (int i = 0; i < 3; i++) state[13 + i] = Read(nonce + 4 * i);
    uint8_t block[64];
    for (size_t at = 0; at < size; at += 64, state[12]++) {
        Block(state, block);
        const size_t n = size - at < 64 ? size - at : 64;
        for (size_t i = 0; i < n; i++) data[at + i] ^= block[i];
    }
}

class Poly1305 {
   public:
    explicit Poly1305(const uint8_t key[32]) {
        const uint32_t t[4] = {Read(key), Read(key + 4), Read(key + 8), Read(key + 12)};
        r[0] = t[0] & 0x3ffffff, r[1] = (t[0] >> 26 | t[1] << 6) & 0x3ffff03, r[2] = (t[1] >> 20 | t[2] << 12) & 0x3ffc0ff;
        r[3] = (t[2] >> 14 | t[3] << 18) & 0x3f03fff, r[4] = t[3] >> 8 & 0x00fffff;
        for (int i = 0; i < 4; i++) pad[i] = Read(key + 16 + 4 * i);
    }
    // All but the last one have to be a multiple of 16. The last one is filled up with zeros.
    void Add(const uint8_t* data, size_t size) {
        for (; size >= 16; data += 16, size -= 16) One(data);
        if (size) {
            uint8_t last[16] = {};
            memcpy(last, data, size);
            One(last);
        }
    }
    void Finish(uint8_t tag[16]) {
        for (int turn = 0; turn < 2; turn++) {
            uint32_t c = 0;
            for (int i = 0; i < 5; i++) h[i] += c, c = h[i] >> 26, h[i] &= 0x3ffffff;
            h[0] += c * 5;
        }
        uint32_t c = h[0] >> 26;
        h[0] &= 0x3ffffff, h[1] += c;
        // Less 2^130 - 5, if it isn't smaller than that.
        uint32_t g[5];
        c = 5;
        for (int i = 0; i < 5; i++) g[i] = h[i] + c, c = g[i] >> 26, g[i] &= 0x3ffffff;
        const uint32_t take = 0u - c;
        for (int i = 0; i < 5; i++) h[i] = (h[i] & ~take) | (g[i] & take);
        const uint32_t w[4] = {h[0] | h[1] << 26, h[1] >> 6 | h[2] << 20, h[2] >> 12 | h[3] << 14, h[3] >> 18 | h[4] << 8};
        uint64_t sum = 0;
        for (int i = 0; i < 4; i++) sum = (uint64_t)w[i] + pad[i] + (sum >> 32), Write(tag + 4 * i, (uint32_t)sum);
    }

   private:
    void One(const uint8_t* p) {
        const uint32_t t[4] = {Read(p), Read(p + 4), Read(p + 8), Read(p + 12)};
        h[0] += t[0] & 0x3ffffff, h[1] += (t[0] >> 26 | t[1] << 6) & 0x3ffffff, h[2] += (t[1] >> 20 | t[2] << 12) & 0x3ffffff;
        h[3] += (t[2] >> 14 | t[3] << 18) & 0x3ffffff, h[4] += t[3] >> 8 | 1 << 24;
        uint64_t d[5];
        for (int k = 0; k < 5; k++) {
            d[k] = 0;
            for (int i = 0; i < 5; i++) d[k] += (uint64_t)h[i] * (i <= k ? r[k - i] : r[k + 5 - i] * 5);
        }
        uint64_t c = 0;
        for (int i = 0; i < 5; i++) d[i] += c, c = d[i] >> 26, h[i] = (uint32_t)d[i] & 0x3ffffff;
        c = h[0] + c * 5;
        h[0] = (uint32_t)c & 0x3ffffff, h[1] += (uint32_t)(c >> 26);
    }
    uint32_t r[5], h[5] = {}, pad[4];
};

inline void Tag(const uint8_t key[32], const uint8_t nonce[12], const uint8_t* data, size_t size, uint8_t tag[16]) {
    uint8_t own[32] = {}, sizes[16] = {};
    Stream(key, nonce, 0, own, 32);
    Poly1305 sum(own);
    sum.Add(data, size);
    for (int i = 0; i < 8; i++) sizes[8 + i] = (uint8_t)((uint64_t)size >> 8 * i);
    sum.Add(sizes, 16);
    sum.Finish(tag);
}

}  // namespace cipher

using Key = std::string;  // 32 bytes.

// The nonce, what was `plain`, and the tag.
inline std::string Seal(const Key& key, const std::string& nonce, const std::string& plain) {
    std::string out;
    out.reserve(12 + plain.size() + 16);
    out += nonce;
    out += plain;
    out.resize(12 + plain.size() + 16);
    auto* p = (uint8_t*)out.data();
    cipher::Stream((const uint8_t*)key.data(), p, 1, p + 12, plain.size());
    cipher::Tag((const uint8_t*)key.data(), p, p + 12, plain.size(), p + 12 + plain.size());
    return out;
}
// False if it's from someone without the key, or was changed on the way.
inline bool Open(const Key& key, const std::string& sealed, std::string& plain) {
    if (key.size() != 32 || sealed.size() < 28) {
        return false;
    }
    const auto* p = (const uint8_t*)sealed.data();
    const size_t size = sealed.size() - 28;
    uint8_t tag[16], other = 0;
    cipher::Tag((const uint8_t*)key.data(), p, p + 12, size, tag);
    for (int i = 0; i < 16; i++) other |= tag[i] ^ p[12 + size + i];
    if (other) {
        return false;
    }
    plain.assign(sealed, 12, size);
    cipher::Stream((const uint8_t*)key.data(), p, 1, (uint8_t*)plain.data(), size);
    return true;
}

}  // namespace airdrop
