#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace sofia::crypto {

constexpr size_t kKeySize = 32;    // 256-bit key
constexpr size_t kNonceSize = 12;  // 96-bit IETF ChaCha20-Poly1305 nonce
constexpr size_t kTagSize = 16;    // 128-bit Poly1305 authentication tag
constexpr size_t kHashSize = 32;   // SHA-256 digest size

/// Wipes sensitive bytes from memory in a way compilers cannot optimize away.
void secure_zero(void* ptr, size_t len) noexcept;

/// Constant-time comparison of two equal-length byte ranges.
bool constant_time_equal(const uint8_t* a, const uint8_t* b, size_t len) noexcept;

/// RAII fixed-size secret buffer that securely wipes itself on destruction.
template <size_t N>
class SecureBytes {
public:
    SecureBytes() noexcept { data_.fill(0); }
    ~SecureBytes() noexcept { wipe(); }

    SecureBytes(const SecureBytes&) = delete;
    SecureBytes& operator=(const SecureBytes&) = delete;

    SecureBytes(SecureBytes&& other) noexcept : data_(other.data_), valid_(other.valid_) {
        other.wipe();
    }

    SecureBytes& operator=(SecureBytes&& other) noexcept {
        if (this != &other) {
            wipe();
            data_ = other.data_;
            valid_ = other.valid_;
            other.wipe();
        }
        return *this;
    }

    void assign(std::span<const uint8_t> src) noexcept {
        wipe();
        if (src.size() == N) {
            for (size_t i = 0; i < N; ++i) {
                data_[i] = src[i];
            }
            valid_ = true;
        }
    }

    void wipe() noexcept {
        secure_zero(data_.data(), data_.size());
        valid_ = false;
    }

    [[nodiscard]] bool valid() const noexcept { return valid_; }
    [[nodiscard]] const uint8_t* data() const noexcept { return data_.data(); }
    [[nodiscard]] uint8_t* data() noexcept { return data_.data(); }
    [[nodiscard]] constexpr size_t size() const noexcept { return N; }

private:
    std::array<uint8_t, N> data_{};
    bool valid_ = false;
};

/// Fills output buffer with cryptographically secure OS random bytes.
bool random_bytes(uint8_t* out, size_t len) noexcept;

/// FIPS 180-4 SHA-256.
std::array<uint8_t, kHashSize> sha256(std::span<const uint8_t> data) noexcept;

/// RFC 2104 HMAC-SHA256.
std::array<uint8_t, kHashSize> hmac_sha256(
    std::span<const uint8_t> key,
    std::span<const uint8_t> data) noexcept;

/// RFC 5869 HKDF-SHA256 (returns up to 255 * 32 bytes).
bool hkdf_sha256(
    std::span<const uint8_t> salt,
    std::span<const uint8_t> ikm,
    std::span<const uint8_t> info,
    std::span<uint8_t> okm) noexcept;

/// RFC 8439 AEAD_CHACHA20_POLY1305 encryption.
/// Produces ciphertext (same length as plaintext) and 16-byte auth tag.
bool aead_chacha20_poly1305_encrypt(
    std::span<const uint8_t, kKeySize> key,
    std::span<const uint8_t, kNonceSize> nonce,
    std::span<const uint8_t> aad,
    std::span<const uint8_t> plaintext,
    std::vector<uint8_t>& ciphertext_out,
    std::array<uint8_t, kTagSize>& tag_out) noexcept;

/// RFC 8439 AEAD_CHACHA20_POLY1305 authenticated decryption.
/// Verifies Poly1305 tag in constant time before writing plaintext_out.
bool aead_chacha20_poly1305_decrypt(
    std::span<const uint8_t, kKeySize> key,
    std::span<const uint8_t, kNonceSize> nonce,
    std::span<const uint8_t> aad,
    std::span<const uint8_t> ciphertext,
    std::span<const uint8_t, kTagSize> tag,
    std::vector<uint8_t>& plaintext_out) noexcept;

}  // namespace sofia::crypto

