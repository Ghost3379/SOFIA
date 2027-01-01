#include "sofia/vault.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace sofia {

namespace {

constexpr uint8_t kVaultHeader[12] = {
    'S', 'O', 'F', 'I', 'A', 'V', '0', '1',
    0x00, 0x00, 0x00, 0x00  // reserved flags
};
constexpr uint32_t kInnerMagic = 0x534F4631u;  // "SOF1"

void append_u32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xffu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xffu));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xffu));
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xffu));
}

void append_u64(std::vector<uint8_t>& out, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        out.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xffu));
    }
}

void append_string(std::vector<uint8_t>& out, const std::string& s) {
    append_u32(out, static_cast<uint32_t>(s.size()));
    out.insert(out.end(), s.begin(), s.end());
}

bool read_u32(const std::vector<uint8_t>& buf, size_t& pos, uint32_t& out) {
    if (pos + 4 > buf.size()) return false;
    out = static_cast<uint32_t>(buf[pos]) |
          (static_cast<uint32_t>(buf[pos + 1]) << 8) |
          (static_cast<uint32_t>(buf[pos + 2]) << 16) |
          (static_cast<uint32_t>(buf[pos + 3]) << 24);
    pos += 4;
    return true;
}

bool read_u64(const std::vector<uint8_t>& buf, size_t& pos, uint64_t& out) {
    if (pos + 8 > buf.size()) return false;
    out = 0;
    for (int i = 0; i < 8; ++i) {
        out |= static_cast<uint64_t>(buf[pos + i]) << (i * 8);
    }
    pos += 8;
    return true;
}

bool read_string(const std::vector<uint8_t>& buf, size_t& pos, std::string& out) {
    uint32_t len = 0;
    if (!read_u32(buf, pos, len)) return false;
    if (pos + len > buf.size()) return false;
    out.assign(reinterpret_cast<const char*>(buf.data() + pos), len);
    pos += len;
    return true;
}

std::string to_lower_copy(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

bool file_exists(const std::string& path) {
    struct stat st{};
    return ::stat(path.c_str(), &st) == 0;
}

bool write_file_atomic(const std::string& path, const uint8_t* data, size_t len) {
    const std::string tmp_path = path + ".tmp";
    int fd = ::open(tmp_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return false;

    size_t written = 0;
    while (written < len) {
        ssize_t n = ::write(fd, data + written, len - written);
        if (n <= 0) {
            ::close(fd);
            ::unlink(tmp_path.c_str());
            return false;
        }
        written += static_cast<size_t>(n);
    }

    if (::fsync(fd) != 0) {
        ::close(fd);
        ::unlink(tmp_path.c_str());
        return false;
    }
    ::close(fd);

    if (::rename(tmp_path.c_str(), path.c_str()) != 0) {
        ::unlink(tmp_path.c_str());
        return false;
    }
    return true;
}

bool read_file_all(const std::string& path, std::vector<uint8_t>& out) {
    int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) return false;
    struct stat st{};
    if (::fstat(fd, &st) != 0 || st.st_size < 0) {
        ::close(fd);
        return false;
    }
    out.resize(static_cast<size_t>(st.st_size));
    size_t offset = 0;
    while (offset < out.size()) {
        ssize_t n = ::read(fd, out.data() + offset, out.size() - offset);
        if (n <= 0) {
            ::close(fd);
            out.clear();
            return false;
        }
        offset += static_cast<size_t>(n);
    }
    ::close(fd);
    return true;
}

}  // namespace

Vault::~Vault() noexcept {
    lock();
}

void Vault::wipe_entries() noexcept {
    for (auto& e : entries_) {
        if (!e.title.empty()) {
            crypto::secure_zero(e.title.data(), e.title.size());
            e.title.clear();
        }
        if (!e.content.empty()) {
            crypto::secure_zero(e.content.data(), e.content.size());
            e.content.clear();
        }
    }
    entries_.clear();
}

void Vault::lock() noexcept {
    wipe_entries();
    vault_key_.wipe();
    next_id_ = 1;
    unlocked_ = false;
}

bool Vault::unlock(const std::string& file_path, std::span<const uint8_t> master_dek) noexcept {
    lock();
    if (file_path.empty() || master_dek.size() != crypto::kKeySize) {
        return false;
    }

    // Derive dedicated Vault AEAD subkey via HKDF-SHA256
    const uint8_t salt[] = "sofia-vault-v1";
    const uint8_t info[] = "sofia-vault-chacha20poly1305";
    std::array<uint8_t, crypto::kKeySize> derived{};
    if (!crypto::hkdf_sha256(
            std::span<const uint8_t>(salt, sizeof(salt) - 1),
            master_dek,
            std::span<const uint8_t>(info, sizeof(info) - 1),
            derived)) {
        return false;
    }

    vault_key_.assign(derived);
    crypto::secure_zero(derived.data(), derived.size());
    file_path_ = file_path;

    if (!file_exists(file_path_)) {
        unlocked_ = true;
        next_id_ = 1;
        if (!save()) {
            lock();
            return false;
        }
        return true;
    }

    if (!load_from_disk()) {
        lock();
        return false;
    }
    unlocked_ = true;
    return true;
}

bool Vault::load_from_disk() noexcept {
    std::vector<uint8_t> blob;
    if (!read_file_all(file_path_, blob)) return false;

    const size_t min_size = sizeof(kVaultHeader) + crypto::kNonceSize + crypto::kTagSize;
    if (blob.size() < min_size) return false;
    if (std::memcmp(blob.data(), kVaultHeader, sizeof(kVaultHeader)) != 0) return false;

    std::span<const uint8_t> aad(blob.data(), sizeof(kVaultHeader));
    std::span<const uint8_t, crypto::kNonceSize> nonce(
        blob.data() + sizeof(kVaultHeader), crypto::kNonceSize);
    std::span<const uint8_t, crypto::kTagSize> tag(
        blob.data() + sizeof(kVaultHeader) + crypto::kNonceSize, crypto::kTagSize);
    std::span<const uint8_t> ciphertext(
        blob.data() + min_size, blob.size() - min_size);

    std::vector<uint8_t> plaintext;
    std::span<const uint8_t, crypto::kKeySize> key(vault_key_.data(), crypto::kKeySize);
    if (!crypto::aead_chacha20_poly1305_decrypt(key, nonce, aad, ciphertext, tag, plaintext)) {
        return false;
    }

    size_t pos = 0;
    uint32_t magic = 0;
    uint64_t next_id = 1;
    uint32_t count = 0;
    bool ok = read_u32(plaintext, pos, magic) &&
              magic == kInnerMagic &&
              read_u64(plaintext, pos, next_id) &&
              read_u32(plaintext, pos, count);

    std::vector<VaultEntry> parsed;
    if (ok) {
        parsed.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            VaultEntry e;
            uint32_t cat_raw = 0;
            if (!read_u64(plaintext, pos, e.id) ||
                !read_u32(plaintext, pos, cat_raw) ||
                !read_u64(plaintext, pos, e.created_epoch_ms) ||
                !read_u64(plaintext, pos, e.updated_epoch_ms) ||
                !read_string(plaintext, pos, e.title) ||
                !read_string(plaintext, pos, e.content)) {
                ok = false;
                break;
            }
            e.category = static_cast<VaultCategory>(cat_raw <= 4 ? cat_raw : 0);
            parsed.push_back(std::move(e));
        }
    }

    if (!plaintext.empty()) {
        crypto::secure_zero(plaintext.data(), plaintext.size());
    }
    if (!ok) return false;

    next_id_ = next_id;
    entries_ = std::move(parsed);
    return true;
}

bool Vault::save() noexcept {
    if (!vault_key_.valid() || file_path_.empty()) return false;

    std::vector<uint8_t> plaintext;
    append_u32(plaintext, kInnerMagic);
    append_u64(plaintext, next_id_);
    append_u32(plaintext, static_cast<uint32_t>(entries_.size()));
    for (const auto& e : entries_) {
        append_u64(plaintext, e.id);
        append_u32(plaintext, static_cast<uint32_t>(e.category));
        append_u64(plaintext, e.created_epoch_ms);
        append_u64(plaintext, e.updated_epoch_ms);
        append_string(plaintext, e.title);
        append_string(plaintext, e.content);
    }

    std::array<uint8_t, crypto::kNonceSize> nonce{};
    if (!crypto::random_bytes(nonce.data(), nonce.size())) {
        if (!plaintext.empty()) crypto::secure_zero(plaintext.data(), plaintext.size());
        return false;
    }

    std::vector<uint8_t> ciphertext;
    std::array<uint8_t, crypto::kTagSize> tag{};
    std::span<const uint8_t, crypto::kKeySize> key(vault_key_.data(), crypto::kKeySize);
    bool enc_ok = crypto::aead_chacha20_poly1305_encrypt(
        key,
        nonce,
        std::span<const uint8_t>(kVaultHeader, sizeof(kVaultHeader)),
        plaintext,
        ciphertext,
        tag);

    if (!plaintext.empty()) {
        crypto::secure_zero(plaintext.data(), plaintext.size());
    }
    if (!enc_ok) return false;

    std::vector<uint8_t> out;
    out.reserve(sizeof(kVaultHeader) + nonce.size() + tag.size() + ciphertext.size());
    out.insert(out.end(), kVaultHeader, kVaultHeader + sizeof(kVaultHeader));
    out.insert(out.end(), nonce.begin(), nonce.end());
    out.insert(out.end(), tag.begin(), tag.end());
    out.insert(out.end(), ciphertext.begin(), ciphertext.end());

    return write_file_atomic(file_path_, out.data(), out.size());
}

uint64_t Vault::add_entry(
    VaultCategory category,
    const std::string& title,
    const std::string& content,
    uint64_t now_epoch_ms) noexcept {
    if (!unlocked_) return 0;
    VaultEntry entry;
    entry.id = next_id_++;
    entry.category = category;
    entry.created_epoch_ms = now_epoch_ms;
    entry.updated_epoch_ms = now_epoch_ms;
    entry.title = title;
    entry.content = content;
    entries_.push_back(entry);
    if (!save()) {
        entries_.pop_back();
        return 0;
    }
    return entry.id;
}

bool Vault::delete_entry(uint64_t id) noexcept {
    if (!unlocked_) return false;
    auto it = std::find_if(entries_.begin(), entries_.end(), [id](const VaultEntry& e) {
        return e.id == id;
    });
    if (it == entries_.end()) return false;
    if (!it->title.empty()) crypto::secure_zero(it->title.data(), it->title.size());
    if (!it->content.empty()) crypto::secure_zero(it->content.data(), it->content.size());
    entries_.erase(it);
    return save();
}

std::vector<VaultEntry> Vault::list_entries() const {
    if (!unlocked_) return {};
    return entries_;
}

std::vector<VaultEntry> Vault::search(const std::string& query) const {
    if (!unlocked_) return {};
    if (query.empty()) return entries_;
    std::string needle = to_lower_copy(query);
    std::vector<VaultEntry> matches;
    for (const auto& e : entries_) {
        if (to_lower_copy(e.title).find(needle) != std::string::npos ||
            to_lower_copy(e.content).find(needle) != std::string::npos) {
            matches.push_back(e);
        }
    }
    return matches;
}

std::string category_to_string(VaultCategory cat) {
    switch (cat) {
        case VaultCategory::Note: return "NOTE";
        case VaultCategory::Memory: return "MEMORY";
        case VaultCategory::VipContact: return "VIP";
        case VaultCategory::MissionLog: return "MISSION";
        case VaultCategory::Audit: return "AUDIT";
    }
    return "NOTE";
}

VaultCategory category_from_string(const std::string& name) {
    std::string lower = to_lower_copy(name);
    if (lower == "memory") return VaultCategory::Memory;
    if (lower == "vip" || lower == "vip_contact") return VaultCategory::VipContact;
    if (lower == "mission" || lower == "mission_log") return VaultCategory::MissionLog;
    if (lower == "audit") return VaultCategory::Audit;
    return VaultCategory::Note;
}

}  // namespace sofia

