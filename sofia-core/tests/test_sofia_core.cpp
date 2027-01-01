#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <unistd.h>
#include <vector>

#include "sofia/crypto.hpp"
#include "sofia/engine.hpp"

namespace {

std::vector<uint8_t> from_hex(const std::string& hex) {
    std::vector<uint8_t> out;
    out.reserve(hex.size() / 2);
    auto nibble = [](char c) -> uint8_t {
        if (c >= '0' && c <= '9') return static_cast<uint8_t>(c - '0');
        if (c >= 'a' && c <= 'f') return static_cast<uint8_t>(c - 'a' + 10);
        if (c >= 'A' && c <= 'F') return static_cast<uint8_t>(c - 'A' + 10);
        return 0;
    };
    for (size_t i = 0; i + 1 < hex.size(); i += 2) {
        out.push_back(static_cast<uint8_t>((nibble(hex[i]) << 4) | nibble(hex[i + 1])));
    }
    return out;
}

void test_sha256_and_hkdf() {
    // NIST SHA-256("abc")
    const std::string abc = "abc";
    auto digest = sofia::crypto::sha256(
        std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(abc.data()), abc.size()));
    auto expected = from_hex("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    assert(std::memcmp(digest.data(), expected.data(), 32) == 0);

    // RFC 5869 HKDF-SHA256 Test Case 1
    auto ikm = from_hex("0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b");
    auto salt = from_hex("000102030405060708090a0b0c");
    auto info = from_hex("f0f1f2f3f4f5f6f7f8f9");
    std::vector<uint8_t> okm(42);
    assert(sofia::crypto::hkdf_sha256(salt, ikm, info, okm));
    auto expected_okm = from_hex(
        "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865");
    assert(okm == expected_okm);
    std::cout << "[PASS] SHA-256 (NIST) & HKDF-SHA256 (RFC 5869)\n";
}

void test_rfc8439_aead_vector() {
    // Official RFC 8439 Section 2.8.2 AEAD_CHACHA20_POLY1305 Test Vector
    auto key_vec = from_hex("808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f");
    auto nonce_vec = from_hex("070000004041424344454647");
    auto aad = from_hex("50515253c0c1c2c3c4c5c6c7");
    const std::string pt_str =
        "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.";
    std::vector<uint8_t> pt(pt_str.begin(), pt_str.end());

    std::array<uint8_t, 32> key{};
    std::array<uint8_t, 12> nonce{};
    std::memcpy(key.data(), key_vec.data(), 32);
    std::memcpy(nonce.data(), nonce_vec.data(), 12);

    std::vector<uint8_t> ct;
    std::array<uint8_t, 16> tag{};
    assert(sofia::crypto::aead_chacha20_poly1305_encrypt(key, nonce, aad, pt, ct, tag));

    auto expected_ct = from_hex(
        "d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d6"
        "3dbea45e8ca9671282fafb69da92728b1a71de0a9e060b2905d6a5b67ecd3b36"
        "92ddbd7f2d778b8c9803aee328091b58fab324e4fad675945585808b4831d7bc"
        "3ff4def08e4b7a9de576d26586cec64b6116");
    auto expected_tag = from_hex("1ae10b594f09e26a7e902ecbd0600691");

    assert(ct == expected_ct);
    assert(std::memcmp(tag.data(), expected_tag.data(), 16) == 0);

    // Decrypt succeeds
    std::vector<uint8_t> decrypted;
    assert(sofia::crypto::aead_chacha20_poly1305_decrypt(key, nonce, aad, ct, tag, decrypted));
    assert(decrypted == pt);

    // Flip 1 bit in ciphertext -> MUST fail authentication
    ct[10] ^= 0x01;
    assert(!sofia::crypto::aead_chacha20_poly1305_decrypt(key, nonce, aad, ct, tag, decrypted));
    assert(decrypted.empty());
    ct[10] ^= 0x01;

    // Flip 1 bit in AAD -> MUST fail authentication
    aad[0] ^= 0x80;
    assert(!sofia::crypto::aead_chacha20_poly1305_decrypt(key, nonce, aad, ct, tag, decrypted));
    std::cout << "[PASS] RFC 8439 ChaCha20-Poly1305 AEAD + tamper rejection\n";
}

void test_vault_and_engine() {
    const std::string vault_path = "/tmp/sofia_test_unit.vault";
    ::unlink(vault_path.c_str());

    std::array<uint8_t, 32> dek{};
    assert(sofia::crypto::random_bytes(dek.data(), dek.size()));

    sofia::SofiaEngine engine;
    assert(!engine.is_unlocked());
    assert(engine.unlock_vault(vault_path, dek));
    assert(engine.is_unlocked());

    sofia::DeviceState st;
    st.device_model = "Galaxy Z Flip 7";
    st.fold_posture = "FLEX_TABLETOP";
    st.battery_pct = 84;
    st.bt_headphones_connected = true;
    st.bt_device_name = "Buds";
    st.motion_context = "IN_TRANSIT";
    st.gps_speed_kmh = 112.5f;
    engine.update_device_state(st);

    // Tier-0 remember -> stored encrypted
    auto r1 = engine.process_input("remember Train locker code is 4482", 1000);
    assert(r1.source == sofia::ResponseSource::Vault);
    assert(r1.text.find("#1") != std::string::npos);

    auto r_vip = engine.process_input("vip Alex | TikTok DMs priority", 1001);
    assert(r_vip.source == sofia::ResponseSource::Vault);

    // Verify plaintext NEVER appears in raw vault file on disk
    {
        std::ifstream f(vault_path, std::ios::binary);
        std::string raw((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        assert(raw.find("4482") == std::string::npos);
        assert(raw.find("locker") == std::string::npos);
        assert(raw.find("Alex") == std::string::npos);
    }

    // Tier-0 find
    auto r2 = engine.process_input("find locker", 1002);
    assert(r2.text.find("4482") != std::string::npos);

    // Tier-0 electronics RC calc
    auto r_rc = engine.process_input("rc 10k 100n", 1003);
    assert(r_rc.text.find("159.15 Hz") != std::string::npos);

    // Tier-0 inline math with SI prefix
    auto r_math = engine.process_input("5 / 10k", 1004);
    assert(r_math.text == "0.0005");

    // Tier-0 status
    auto r_st = engine.process_input("status", 1005);
    assert(r_st.text.find("Galaxy Z Flip 7") != std::string::npos);
    assert(r_st.text.find("Buds") != std::string::npos);

    // Lock wipes state
    auto r_lock = engine.process_input("lock", 1006);
    assert(r_lock.should_lock_vault);
    assert(!engine.is_unlocked());
    assert(engine.list_vault_entries().empty());

    // Wrong key MUST fail unlock
    std::array<uint8_t, 32> wrong_dek = dek;
    wrong_dek[0] ^= 0xff;
    assert(!engine.unlock_vault(vault_path, wrong_dek));
    assert(!engine.is_unlocked());

    // Correct key re-opens and recovers persisted entries
    assert(engine.unlock_vault(vault_path, dek));
    assert(engine.list_vault_entries().size() == 2);
    assert(engine.delete_vault_entry(1));
    assert(engine.list_vault_entries().size() == 1);

    engine.lock_vault();
    ::unlink(vault_path.c_str());
    std::cout << "[PASS] Encrypted Vault persistence, zero-plaintext-on-disk, wrong-key rejection & Tier-0 Router\n";
}

}  // namespace

int main() {
    test_sha256_and_hkdf();
    test_rfc8439_aead_vector();
    test_vault_and_engine();
    std::cout << "ALL SOFIA-CORE TESTS PASSED.\n";
    return 0;
}

