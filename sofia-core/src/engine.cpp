#include "sofia/engine.hpp"

#include <iomanip>
#include <sstream>

namespace sofia {

std::string firewall_mode_to_string(PrivacyFirewallMode mode) {
    switch (mode) {
        case PrivacyFirewallMode::Confirm: return "CONFIRM";
        case PrivacyFirewallMode::AutoSandboxed: return "AUTO_SANDBOXED";
        case PrivacyFirewallMode::Airgap: return "AIRGAP";
    }
    return "CONFIRM";
}

PrivacyFirewallMode firewall_mode_from_int(int value) {
    switch (value) {
        case 1: return PrivacyFirewallMode::AutoSandboxed;
        case 2: return PrivacyFirewallMode::Airgap;
        default: return PrivacyFirewallMode::Confirm;
    }
}

SofiaEngine::~SofiaEngine() noexcept {
    lock_vault();
}

bool SofiaEngine::unlock_vault(
    const std::string& vault_path,
    std::span<const uint8_t> master_dek) noexcept {
    std::lock_guard<std::mutex> lock(mu_);
    return vault_.unlock(vault_path, master_dek);
}

void SofiaEngine::lock_vault() noexcept {
    std::lock_guard<std::mutex> lock(mu_);
    vault_.lock();
}

bool SofiaEngine::is_unlocked() const noexcept {
    std::lock_guard<std::mutex> lock(mu_);
    return vault_.is_unlocked();
}

void SofiaEngine::update_device_state(const DeviceState& state) {
    std::lock_guard<std::mutex> lock(mu_);
    PrivacyFirewallMode current_fw = state_.firewall_mode;
    state_ = state;
    state_.firewall_mode = current_fw;
}

DeviceState SofiaEngine::device_state() const {
    std::lock_guard<std::mutex> lock(mu_);
    return state_;
}

void SofiaEngine::set_firewall_mode(PrivacyFirewallMode mode) {
    std::lock_guard<std::mutex> lock(mu_);
    state_.firewall_mode = mode;
}

PrivacyFirewallMode SofiaEngine::firewall_mode() const {
    std::lock_guard<std::mutex> lock(mu_);
    return state_.firewall_mode;
}

RouterResponse SofiaEngine::process_input(const std::string& input, uint64_t now_epoch_ms) {
    std::lock_guard<std::mutex> lock(mu_);
    return Tier0Router::handle(input, vault_, state_, now_epoch_ms);
}

uint64_t SofiaEngine::add_vault_entry(
    VaultCategory category,
    const std::string& title,
    const std::string& content,
    uint64_t now_epoch_ms) {
    std::lock_guard<std::mutex> lock(mu_);
    return vault_.add_entry(category, title, content, now_epoch_ms);
}

bool SofiaEngine::delete_vault_entry(uint64_t id) {
    std::lock_guard<std::mutex> lock(mu_);
    return vault_.delete_entry(id);
}

std::vector<VaultEntry> SofiaEngine::list_vault_entries() const {
    std::lock_guard<std::mutex> lock(mu_);
    return vault_.list_entries();
}

std::vector<VaultEntry> SofiaEngine::search_vault(const std::string& query) const {
    std::lock_guard<std::mutex> lock(mu_);
    return vault_.search(query);
}

std::string SofiaEngine::telemetry_summary() const {
    std::lock_guard<std::mutex> lock(mu_);
    std::ostringstream oss;
    oss << state_.device_model
        << " | " << state_.fold_posture
        << " | Batt " << state_.battery_pct << "%"
        << " | IMU " << std::fixed << std::setprecision(2) << state_.imu_vibration_rms
        << " | " << state_.motion_context;
    return oss.str();
}

}  // namespace sofia

