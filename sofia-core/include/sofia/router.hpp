#pragma once

#include <cstdint>
#include <string>

#include "sofia/device_state.hpp"
#include "sofia/vault.hpp"

namespace sofia {

enum class ResponseSource : uint8_t {
    LocalTier0 = 0,
    Vault = 1,
    Telemetry = 2,
    System = 3,
};

struct RouterResponse {
    std::string text;
    ResponseSource source = ResponseSource::LocalTier0;
    bool should_lock_vault = false;
    int64_t latency_us = 0;
};

/// Tier-0 deterministic local command engine (<20ms target).
class Tier0Router {
public:
    static RouterResponse handle(
        const std::string& raw_input,
        Vault& vault,
        const DeviceState& state,
        uint64_t now_epoch_ms);
};

std::string response_source_to_string(ResponseSource src);

}  // namespace sofia

