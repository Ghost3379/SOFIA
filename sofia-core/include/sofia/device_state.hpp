#pragma once

#include <cstdint>
#include <string>

namespace sofia {

enum class PrivacyFirewallMode : uint8_t {
    Confirm = 0,        // Ask before any external web query
    AutoSandboxed = 1,  // Allow stripped web queries on low confidence
    Airgap = 2,         // Strictly offline; zero outbound queries
};

/// Live, local-only telemetry snapshot published by the platform HAL.
struct DeviceState {
    std::string device_model = "Unknown Device";
    std::string fold_posture = "FLAT";  // FLAT, FLEX_TABLETOP, FOLDED, DESKTOP
    float hinge_angle_deg = 180.0f;
    bool bt_headphones_connected = false;
    std::string bt_device_name;
    int battery_pct = -1;
    bool charging = false;
    float imu_vibration_rms = 0.0f;
    float gps_speed_kmh = -1.0f;  // < 0 means unavailable / permission not granted
    std::string motion_context = "STATIONARY";  // STATIONARY, WALKING, IN_TRANSIT
    PrivacyFirewallMode firewall_mode = PrivacyFirewallMode::Confirm;
};

std::string firewall_mode_to_string(PrivacyFirewallMode mode);
PrivacyFirewallMode firewall_mode_from_int(int value);

}  // namespace sofia

