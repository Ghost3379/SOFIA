#include "sofia/crypto.hpp"

#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/random.h>
#endif

namespace sofia::crypto {

void secure_zero(void* ptr, size_t len) noexcept {
    if (!ptr || len == 0) return;
    volatile uint8_t* p = static_cast<volatile uint8_t*>(ptr);
    while (len--) {
        *p++ = 0;
    }
#if defined(__GNUC__) || defined(__clang__)
    asm volatile("" : : "r"(ptr) : "memory");
#endif
}

bool constant_time_equal(const uint8_t* a, const uint8_t* b, size_t len) noexcept {
    if (!a || !b) return false;
    uint8_t diff = 0;
    for (size_t i = 0; i < len; ++i) {
        diff |= static_cast<uint8_t>(a[i] ^ b[i]);
    }
    return diff == 0;
}

bool random_bytes(uint8_t* out, size_t len) noexcept {
    if (!out && len > 0) return false;
    size_t offset = 0;
#if defined(__linux__)
    while (offset < len) {
        ssize_t n = getrandom(out + offset, len - offset, 0);
        if (n > 0) {
            offset += static_cast<size_t>(n);
            continue;
        }
        break;
    }
    if (offset == len) return true;
#endif
    int fd = ::open("/dev/urandom", O_RDONLY);
    if (fd < 0) return false;
    while (offset < len) {
        ssize_t n = ::read(fd, out + offset, len - offset);
        if (n <= 0) {
            ::close(fd);
            return false;
        }
        offset += static_cast<size_t>(n);
    }
    ::close(fd);
    return true;
}

namespace {

inline uint32_t load32_le(const uint8_t* p) noexcept {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

inline void store32_le(uint8_t* p, uint32_t v) noexcept {
    p[0] = static_cast<uint8_t>(v & 0xffu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xffu);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xffu);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xffu);
}

inline void store64_le(uint8_t* p, uint64_t v) noexcept {
    for (int i = 0; i < 8; ++i) {
        p[i] = static_cast<uint8_t>((v >> (i * 8)) & 0xffu);
    }
}

inline uint32_t load32_be(const uint8_t* p) noexcept {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

inline void store32_be(uint8_t* p, uint32_t v) noexcept {
    p[0] = static_cast<uint8_t>((v >> 24) & 0xffu);
    p[1] = static_cast<uint8_t>((v >> 16) & 0xffu);
    p[2] = static_cast<uint8_t>((v >> 8) & 0xffu);
    p[3] = static_cast<uint8_t>(v & 0xffu);
}

inline uint32_t rotl32(uint32_t x, int n) noexcept {
    return (x << n) | (x >> (32 - n));
}

inline uint32_t rotr32(uint32_t x, int n) noexcept {
    return (x >> n) | (x << (32 - n));
}

// ============================================================================
// SHA-256 (FIPS 180-4)
// ============================================================================

constexpr uint32_t kSha256K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

struct Sha256Ctx {
    uint32_t state[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };
    uint8_t buf[64]{};
    size_t buf_len = 0;
    uint64_t total_bits = 0;

    void compress(const uint8_t block[64]) noexcept {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = load32_be(block + i * 4);
        }
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }

        uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        uint32_t e = state[4], f = state[5], g = state[6], h = state[7];

        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t temp1 = h + S1 + ch + kSha256K[i] + w[i];
            uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t temp2 = S0 + maj;

            h = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }

        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
        secure_zero(w, sizeof(w));
    }

    void update(const uint8_t* data, size_t len) noexcept {
        total_bits += static_cast<uint64_t>(len) * 8u;
        size_t i = 0;
        if (buf_len > 0) {
            while (buf_len < 64 && i < len) {
                buf[buf_len++] = data[i++];
            }
            if (buf_len == 64) {
                compress(buf);
                buf_len = 0;
            }
        }
        while (i + 64 <= len) {
            compress(data + i);
            i += 64;
        }
        while (i < len) {
            buf[buf_len++] = data[i++];
        }
    }

    std::array<uint8_t, kHashSize> finalize() noexcept {
        buf[buf_len++] = 0x80u;
        if (buf_len > 56) {
            while (buf_len < 64) buf[buf_len++] = 0;
            compress(buf);
            buf_len = 0;
        }
        while (buf_len < 56) buf[buf_len++] = 0;
        for (int i = 7; i >= 0; --i) {
            buf[buf_len++] = static_cast<uint8_t>((total_bits >> (i * 8)) & 0xffu);
        }
        compress(buf);

        std::array<uint8_t, kHashSize> out{};
        for (int i = 0; i < 8; ++i) {
            store32_be(out.data() + i * 4, state[i]);
        }
        secure_zero(state, sizeof(state));
        secure_zero(buf, sizeof(buf));
        return out;
    }
};

// ============================================================================
// ChaCha20 (RFC 8439)
// ============================================================================

inline void chacha_quarter_round(uint32_t& a, uint32_t& b, uint32_t& c, uint32_t& d) noexcept {
    a += b; d ^= a; d = rotl32(d, 16);
    c += d; b ^= c; b = rotl32(b, 12);
    a += b; d ^= a; d = rotl32(d, 8);
    c += d; b ^= c; b = rotl32(b, 7);
}

void chacha20_block(
    const uint8_t key[32],
    uint32_t counter,
    const uint8_t nonce[12],
    uint8_t out[64]) noexcept {
    uint32_t state[16];
    state[0] = 0x61707865u;
    state[1] = 0x3320646eu;
    state[2] = 0x79622d32u;
    state[3] = 0x6b206574u;
    for (int i = 0; i < 8; ++i) state[4 + i] = load32_le(key + i * 4);
    state[12] = counter;
    state[13] = load32_le(nonce + 0);
    state[14] = load32_le(nonce + 4);
    state[15] = load32_le(nonce + 8);

    uint32_t x[16];
    std::memcpy(x, state, sizeof(x));

    for (int i = 0; i < 10; ++i) {
        // Column rounds
        chacha_quarter_round(x[0], x[4], x[8], x[12]);
        chacha_quarter_round(x[1], x[5], x[9], x[13]);
        chacha_quarter_round(x[2], x[6], x[10], x[14]);
        chacha_quarter_round(x[3], x[7], x[11], x[15]);
        // Diagonal rounds
        chacha_quarter_round(x[0], x[5], x[10], x[15]);
        chacha_quarter_round(x[1], x[6], x[11], x[12]);
        chacha_quarter_round(x[2], x[7], x[8], x[13]);
        chacha_quarter_round(x[3], x[4], x[9], x[14]);
    }

    for (int i = 0; i < 16; ++i) {
        store32_le(out + i * 4, x[i] + state[i]);
    }
    secure_zero(state, sizeof(state));
    secure_zero(x, sizeof(x));
}

void chacha20_xor(
    const uint8_t key[32],
    uint32_t counter,
    const uint8_t nonce[12],
    const uint8_t* in,
    uint8_t* out,
    size_t len) noexcept {
    uint8_t keystream[64];
    size_t offset = 0;
    while (offset < len) {
        chacha20_block(key, counter++, nonce, keystream);
        size_t chunk = (len - offset < 64) ? (len - offset) : 64;
        for (size_t i = 0; i < chunk; ++i) {
            out[offset + i] = static_cast<uint8_t>(in[offset + i] ^ keystream[i]);
        }
        offset += chunk;
    }
    secure_zero(keystream, sizeof(keystream));
}

// ============================================================================
// Poly1305 (RFC 8439, Donna-style constant-time 26-bit limbs)
// ============================================================================

struct Poly1305Ctx {
    uint32_t r[5]{};
    uint32_t h[5]{};
    uint32_t pad[4]{};
    uint8_t buf[16]{};
    size_t leftover = 0;

    void init(const uint8_t key[32]) noexcept {
        // r &= 0x0ffffffc0ffffffc0ffffffc0fffffff
        uint32_t t0 = load32_le(key + 0);
        uint32_t t1 = load32_le(key + 4);
        uint32_t t2 = load32_le(key + 8);
        uint32_t t3 = load32_le(key + 12);

        r[0] = (t0) & 0x3ffffffu;
        r[1] = ((t0 >> 26) | (t1 << 6)) & 0x3ffff03u;
        r[2] = ((t1 >> 20) | (t2 << 12)) & 0x3ffc0ffu;
        r[3] = ((t2 >> 14) | (t3 << 18)) & 0x3f03fffu;
        r[4] = (t3 >> 8) & 0x00fffffu;

        h[0] = h[1] = h[2] = h[3] = h[4] = 0;
        pad[0] = load32_le(key + 16);
        pad[1] = load32_le(key + 20);
        pad[2] = load32_le(key + 24);
        pad[3] = load32_le(key + 28);
        leftover = 0;
    }

    void block(const uint8_t m[16], bool is_final_partial) noexcept {
        const uint32_t hibit = is_final_partial ? 0u : (1u << 24);

        uint32_t r0 = r[0], r1 = r[1], r2 = r[2], r3 = r[3], r4 = r[4];
        uint32_t s1 = r1 * 5u;
        uint32_t s2 = r2 * 5u;
        uint32_t s3 = r3 * 5u;
        uint32_t s4 = r4 * 5u;

        uint32_t h0 = h[0], h1 = h[1], h2 = h[2], h3 = h[3], h4 = h[4];

        uint32_t t0 = load32_le(m + 0);
        uint32_t t1 = load32_le(m + 4);
        uint32_t t2 = load32_le(m + 8);
        uint32_t t3 = load32_le(m + 12);

        h0 += t0 & 0x3ffffffu;
        h1 += ((t0 >> 26) | (t1 << 6)) & 0x3ffffffu;
        h2 += ((t1 >> 20) | (t2 << 12)) & 0x3ffffffu;
        h3 += ((t2 >> 14) | (t3 << 18)) & 0x3ffffffu;
        h4 += (t3 >> 8) | hibit;

        uint64_t d0 = static_cast<uint64_t>(h0) * r0 + static_cast<uint64_t>(h1) * s4 +
                      static_cast<uint64_t>(h2) * s3 + static_cast<uint64_t>(h3) * s2 +
                      static_cast<uint64_t>(h4) * s1;
        uint64_t d1 = static_cast<uint64_t>(h0) * r1 + static_cast<uint64_t>(h1) * r0 +
                      static_cast<uint64_t>(h2) * s4 + static_cast<uint64_t>(h3) * s3 +
                      static_cast<uint64_t>(h4) * s2;
        uint64_t d2 = static_cast<uint64_t>(h0) * r2 + static_cast<uint64_t>(h1) * r1 +
                      static_cast<uint64_t>(h2) * r0 + static_cast<uint64_t>(h3) * s4 +
                      static_cast<uint64_t>(h4) * s3;
        uint64_t d3 = static_cast<uint64_t>(h0) * r3 + static_cast<uint64_t>(h1) * r2 +
                      static_cast<uint64_t>(h2) * r1 + static_cast<uint64_t>(h3) * r0 +
                      static_cast<uint64_t>(h4) * s4;
        uint64_t d4 = static_cast<uint64_t>(h0) * r4 + static_cast<uint64_t>(h1) * r3 +
                      static_cast<uint64_t>(h2) * r2 + static_cast<uint64_t>(h3) * r1 +
                      static_cast<uint64_t>(h4) * r0;

        uint32_t c = static_cast<uint32_t>(d0 >> 26); h0 = static_cast<uint32_t>(d0) & 0x3ffffffu;
        d1 += c; c = static_cast<uint32_t>(d1 >> 26); h1 = static_cast<uint32_t>(d1) & 0x3ffffffu;
        d2 += c; c = static_cast<uint32_t>(d2 >> 26); h2 = static_cast<uint32_t>(d2) & 0x3ffffffu;
        d3 += c; c = static_cast<uint32_t>(d3 >> 26); h3 = static_cast<uint32_t>(d3) & 0x3ffffffu;
        d4 += c; c = static_cast<uint32_t>(d4 >> 26); h4 = static_cast<uint32_t>(d4) & 0x3ffffffu;
        h0 += c * 5u; c = (h0 >> 26); h0 &= 0x3ffffffu;
        h1 += c;

        h[0] = h0; h[1] = h1; h[2] = h2; h[3] = h3; h[4] = h4;
    }

    void update(const uint8_t* m, size_t bytes) noexcept {
        if (leftover > 0) {
            size_t want = 16 - leftover;
            if (want > bytes) want = bytes;
            std::memcpy(buf + leftover, m, want);
            bytes -= want;
            m += want;
            leftover += want;
            if (leftover < 16) return;
            block(buf, false);
            leftover = 0;
        }
        while (bytes >= 16) {
            block(m, false);
            m += 16;
            bytes -= 16;
        }
        if (bytes > 0) {
            std::memcpy(buf, m, bytes);
            leftover = bytes;
        }
    }

    void pad16(size_t data_len) noexcept {
        size_t rem = data_len % 16;
        if (rem != 0) {
            uint8_t zeros[16]{};
            update(zeros, 16 - rem);
        }
    }

    void finish(uint8_t mac[16]) noexcept {
        if (leftover > 0) {
            buf[leftover++] = 1;
            while (leftover < 16) buf[leftover++] = 0;
            block(buf, true);
            leftover = 0;
        }

        uint32_t h0 = h[0], h1 = h[1], h2 = h[2], h3 = h[3], h4 = h[4];
        uint32_t c;
        c = h1 >> 26; h1 &= 0x3ffffffu;
        h2 += c; c = h2 >> 26; h2 &= 0x3ffffffu;
        h3 += c; c = h3 >> 26; h3 &= 0x3ffffffu;
        h4 += c; c = h4 >> 26; h4 &= 0x3ffffffu;
        h0 += c * 5u; c = h0 >> 26; h0 &= 0x3ffffffu;
        h1 += c;

        // Compute h + -p
        uint32_t g0 = h0 + 5u; c = g0 >> 26; g0 &= 0x3ffffffu;
        uint32_t g1 = h1 + c;  c = g1 >> 26; g1 &= 0x3ffffffu;
        uint32_t g2 = h2 + c;  c = g2 >> 26; g2 &= 0x3ffffffu;
        uint32_t g3 = h3 + c;  c = g3 >> 26; g3 &= 0x3ffffffu;
        uint32_t g4 = h4 + c - (1u << 26);

        // Select h if h < p, or h + -p if h >= p
        uint32_t mask = (g4 >> 31) - 1u;
        g0 &= mask; g1 &= mask; g2 &= mask; g3 &= mask; g4 &= mask;
        mask = ~mask;
        h0 = (h0 & mask) | g0;
        h1 = (h1 & mask) | g1;
        h2 = (h2 & mask) | g2;
        h3 = (h3 & mask) | g3;
        h4 = (h4 & mask) | g4;

        // h = h % (2^128)
        h0 = (h0) | (h1 << 26);
        h1 = (h1 >> 6) | (h2 << 20);
        h2 = (h2 >> 12) | (h3 << 14);
        h3 = (h3 >> 18) | (h4 << 8);

        // mac = (h + pad) % (2^128)
        uint64_t f;
        f = static_cast<uint64_t>(h0) + pad[0]; h0 = static_cast<uint32_t>(f);
        f = static_cast<uint64_t>(h1) + pad[1] + (f >> 32); h1 = static_cast<uint32_t>(f);
        f = static_cast<uint64_t>(h2) + pad[2] + (f >> 32); h2 = static_cast<uint32_t>(f);
        f = static_cast<uint64_t>(h3) + pad[3] + (f >> 32); h3 = static_cast<uint32_t>(f);

        store32_le(mac + 0, h0);
        store32_le(mac + 4, h1);
        store32_le(mac + 8, h2);
        store32_le(mac + 12, h3);

        secure_zero(r, sizeof(r));
        secure_zero(h, sizeof(h));
        secure_zero(pad, sizeof(pad));
        secure_zero(buf, sizeof(buf));
    }
};

void compute_aead_tag(
    const uint8_t poly_key[32],
    std::span<const uint8_t> aad,
    std::span<const uint8_t> ciphertext,
    std::array<uint8_t, kTagSize>& tag_out) noexcept {
    Poly1305Ctx poly;
    poly.init(poly_key);
    if (!aad.empty()) {
        poly.update(aad.data(), aad.size());
        poly.pad16(aad.size());
    }
    if (!ciphertext.empty()) {
        poly.update(ciphertext.data(), ciphertext.size());
        poly.pad16(ciphertext.size());
    }
    uint8_t lens[16];
    store64_le(lens + 0, static_cast<uint64_t>(aad.size()));
    store64_le(lens + 8, static_cast<uint64_t>(ciphertext.size()));
    poly.update(lens, 16);
    poly.finish(tag_out.data());
}

}  // namespace

std::array<uint8_t, kHashSize> sha256(std::span<const uint8_t> data) noexcept {
    Sha256Ctx ctx;
    if (!data.empty()) {
        ctx.update(data.data(), data.size());
    }
    return ctx.finalize();
}

std::array<uint8_t, kHashSize> hmac_sha256(
    std::span<const uint8_t> key,
    std::span<const uint8_t> data) noexcept {
    uint8_t k_block[64]{};
    if (key.size() > 64) {
        auto hashed = sha256(key);
        std::memcpy(k_block, hashed.data(), hashed.size());
        secure_zero(hashed.data(), hashed.size());
    } else if (!key.empty()) {
        std::memcpy(k_block, key.data(), key.size());
    }

    uint8_t o_pad[64];
    uint8_t i_pad[64];
    for (int i = 0; i < 64; ++i) {
        o_pad[i] = static_cast<uint8_t>(k_block[i] ^ 0x5cu);
        i_pad[i] = static_cast<uint8_t>(k_block[i] ^ 0x36u);
    }

    Sha256Ctx inner;
    inner.update(i_pad, 64);
    if (!data.empty()) inner.update(data.data(), data.size());
    auto inner_digest = inner.finalize();

    Sha256Ctx outer;
    outer.update(o_pad, 64);
    outer.update(inner_digest.data(), inner_digest.size());
    auto result = outer.finalize();

    secure_zero(k_block, sizeof(k_block));
    secure_zero(o_pad, sizeof(o_pad));
    secure_zero(i_pad, sizeof(i_pad));
    secure_zero(inner_digest.data(), inner_digest.size());
    return result;
}

bool hkdf_sha256(
    std::span<const uint8_t> salt,
    std::span<const uint8_t> ikm,
    std::span<const uint8_t> info,
    std::span<uint8_t> okm) noexcept {
    if (okm.size() > 255u * kHashSize) return false;
    uint8_t zero_salt[kHashSize]{};
    std::span<const uint8_t> effective_salt = salt.empty()
        ? std::span<const uint8_t>(zero_salt, kHashSize)
        : salt;

    auto prk = hmac_sha256(effective_salt, ikm);
    std::array<uint8_t, kHashSize> t_prev{};
    size_t t_prev_len = 0;
    size_t offset = 0;
    uint8_t counter = 1;

    std::vector<uint8_t> expand_input;
    expand_input.reserve(kHashSize + info.size() + 1);

    while (offset < okm.size()) {
        expand_input.clear();
        if (t_prev_len > 0) {
            expand_input.insert(expand_input.end(), t_prev.begin(), t_prev.end());
        }
        expand_input.insert(expand_input.end(), info.begin(), info.end());
        expand_input.push_back(counter++);

        t_prev = hmac_sha256(prk, expand_input);
        t_prev_len = kHashSize;

        size_t take = (okm.size() - offset < kHashSize) ? (okm.size() - offset) : kHashSize;
        std::memcpy(okm.data() + offset, t_prev.data(), take);
        offset += take;
    }

    secure_zero(prk.data(), prk.size());
    secure_zero(t_prev.data(), t_prev.size());
    if (!expand_input.empty()) secure_zero(expand_input.data(), expand_input.size());
    return true;
}

bool aead_chacha20_poly1305_encrypt(
    std::span<const uint8_t, kKeySize> key,
    std::span<const uint8_t, kNonceSize> nonce,
    std::span<const uint8_t> aad,
    std::span<const uint8_t> plaintext,
    std::vector<uint8_t>& ciphertext_out,
    std::array<uint8_t, kTagSize>& tag_out) noexcept {
    uint8_t block0[64];
    chacha20_block(key.data(), 0, nonce.data(), block0);

    ciphertext_out.resize(plaintext.size());
    if (!plaintext.empty()) {
        chacha20_xor(key.data(), 1, nonce.data(), plaintext.data(), ciphertext_out.data(), plaintext.size());
    }

    compute_aead_tag(block0, aad, ciphertext_out, tag_out);
    secure_zero(block0, sizeof(block0));
    return true;
}

bool aead_chacha20_poly1305_decrypt(
    std::span<const uint8_t, kKeySize> key,
    std::span<const uint8_t, kNonceSize> nonce,
    std::span<const uint8_t> aad,
    std::span<const uint8_t> ciphertext,
    std::span<const uint8_t, kTagSize> tag,
    std::vector<uint8_t>& plaintext_out) noexcept {
    uint8_t block0[64];
    chacha20_block(key.data(), 0, nonce.data(), block0);

    std::array<uint8_t, kTagSize> expected_tag{};
    compute_aead_tag(block0, aad, ciphertext, expected_tag);
    secure_zero(block0, sizeof(block0));

    if (!constant_time_equal(expected_tag.data(), tag.data(), kTagSize)) {
        secure_zero(expected_tag.data(), expected_tag.size());
        plaintext_out.clear();
        return false;
    }
    secure_zero(expected_tag.data(), expected_tag.size());

    plaintext_out.resize(ciphertext.size());
    if (!ciphertext.empty()) {
        chacha20_xor(key.data(), 1, nonce.data(), ciphertext.data(), plaintext_out.data(), ciphertext.size());
    }
    return true;
}

}  // namespace sofia::crypto

