#pragma once

#include <cstdint>
#include <mutex>
#include <span>
#include <string>
#include <vector>

#include "sofia/device_state.hpp"
#include "sofia/router.hpp"
#include "sofia/vault.hpp"

namespace sofia {

/// Thread-safe facade for sofia-core (consumed by Android JNI and future Desktop shells).
class SofiaEngine {
public:
    SofiaEngine() = default;
    ~SofiaEngine() noexcept;

    SofiaEngine(const SofiaEngine&) = delete;
    SofiaEngine& operator=(const SofiaEngine&) = delete;

    bool unlock_vault(const std::string& vault_path, std::span<const uint8_t> master_dek) noexcept;
    void lock_vault() noexcept;
    [[nodiscard]] bool is_unlocked() const noexcept;

    void update_device_state(const DeviceState& state);
    [[nodiscard]] DeviceState device_state() const;

    void set_firewall_mode(PrivacyFirewallMode mode);
    [[nodiscard]] PrivacyFirewallMode firewall_mode() const;

    RouterResponse process_input(const std::string& input, uint64_t now_epoch_ms);

    uint64_t add_vault_entry(
        VaultCategory category,
        const std::string& title,
        const std::string& content,
        uint64_t now_epoch_ms);
    bool delete_vault_entry(uint64_t id);
    [[nodiscard]] std::vector<VaultEntry> list_vault_entries() const;
    [[nodiscard]] std::vector<VaultEntry> search_vault(const std::string& query) const;

    /// Returns a compact JSON summary of current engine + DeviceState telemetry.
    [[nodiscard]] std::string telemetry_summary() const;

private:
    mutable std::mutex mu_;
    Vault vault_;
    DeviceState state_;
};

}  // namespace sofia

