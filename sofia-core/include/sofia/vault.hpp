#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "sofia/crypto.hpp"

namespace sofia {

enum class VaultCategory : uint8_t {
    Note = 0,
    Memory = 1,
    VipContact = 2,
    MissionLog = 3,
    Audit = 4,
};

struct VaultEntry {
    uint64_t id = 0;
    VaultCategory category = VaultCategory::Note;
    uint64_t created_epoch_ms = 0;
    uint64_t updated_epoch_ms = 0;
    std::string title;
    std::string content;
};

/// Encrypted local Vault backed by RFC 8439 ChaCha20-Poly1305 + HKDF-SHA256.
/// Plaintext entries exist only in RAM while unlocked and are wiped on lock().
class Vault {
public:
    Vault() = default;
    ~Vault() noexcept;

    Vault(const Vault&) = delete;
    Vault& operator=(const Vault&) = delete;

    /// Unlocks the vault at `file_path` using a 32-byte hardware-unwrapped master DEK.
    /// Creates a new encrypted vault file if one does not exist yet.
    bool unlock(const std::string& file_path, std::span<const uint8_t> master_dek) noexcept;

    /// Securely wipes keys and all decrypted entries from RAM.
    void lock() noexcept;

    [[nodiscard]] bool is_unlocked() const noexcept { return unlocked_; }
    [[nodiscard]] size_t entry_count() const noexcept { return entries_.size(); }

    /// Adds an entry and persists the encrypted vault atomically. Returns entry id (0 on error).
    uint64_t add_entry(
        VaultCategory category,
        const std::string& title,
        const std::string& content,
        uint64_t now_epoch_ms) noexcept;

    /// Deletes an entry by id and persists the encrypted vault atomically.
    bool delete_entry(uint64_t id) noexcept;

    /// Returns all entries (empty if locked).
    [[nodiscard]] std::vector<VaultEntry> list_entries() const;

    /// Case-insensitive substring search over title and content (empty if locked).
    [[nodiscard]] std::vector<VaultEntry> search(const std::string& query) const;

    /// Explicitly persists current state to encrypted file.
    bool save() noexcept;

private:
    bool load_from_disk() noexcept;
    void wipe_entries() noexcept;

    std::string file_path_;
    crypto::SecureBytes<crypto::kKeySize> vault_key_;
    bool unlocked_ = false;
    uint64_t next_id_ = 1;
    std::vector<VaultEntry> entries_;
};

std::string category_to_string(VaultCategory cat);
VaultCategory category_from_string(const std::string& name);

}  // namespace sofia

