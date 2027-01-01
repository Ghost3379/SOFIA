# SOFIA Architecture

SOFIA separates **creative planning** from **deterministic execution**.
An on-device language model is great at interpreting messy human intent (*"keep an eye on my stuff on this train"*), but terrible at running real-time sensor loops reliably. Therefore:
- **Intelligence plans** a structured, verifiable **Mission Graph** using live hardware telemetry.
- **Native C++ (`sofia-core`) executes** that Mission Graph deterministically at native speed with zero LLM lag.

---

## System Layers

```mermaid
flowchart TD
    User["User (Text / Voice / Quick Trigger)"] --> Shell["Platform Shell (Android Kotlin/Compose | Desktop later)"]
    Shell -->|"Live DeviceState + Input"| Router["Tier-0 Instant Router (<20ms)"]
    Router -->|"Direct Command"| MissionRT["C++20 Mission Runtime"]
    Router -->|"Complex / Open-Ended"| Planner["Tier-1 On-Device SLM Planner (llama.cpp)"]
    Planner -->|"Needs External Facts"| Firewall["Privacy Firewall (Query Sanitizer + Web Lookup)"]
    Firewall -->|"Cited Summary"| Planner
    Planner -->|"Validated Mission Graph"| Guard["Policy & Permission Guard"]
    Guard --> MissionRT
    MissionRT <--> Vault["Encrypted Local Vault (AES-256-GCM / SQLCipher)"]
    MissionRT <--> Perception["Local Perception (Vision / Motion / IMU / Audio)"]
    MissionRT -->|"Actuator Commands"| HAL["Hardware Abstraction Layer (Displays / BT Audio / Camera / Intents)"]
```

---

## Layer 1: Body & Hardware Abstraction Layer (HAL)

SOFIA is **body-aware** and **ambient-first**.

### Interaction Surfaces (Zero UI Bloat)
AI is math — the interface stays sleek, simple, intuitive, dark/OLED-first with restrained accents, and completely free of gimmicky sci-fi clutter.
- **Ambient Layer (Primary Daily Use — Outside the App):**
  - Persistent foreground/background core service (low-power native loop).
  - Triggered anywhere via Android Assistant gesture, Quick Settings tile, Bluetooth audio/voice, Z Flip 7 FlexWindow quick overlay, or SOFIA's own proactive pings.
- **Companion App (3 Focused Views):**
  1. **Chat:** Clean, familiar conversation view for longer text sessions, showing subtle provenance tags (`LOCAL`, `WEB`, `MISSION`).
  2. **Vault (DB Explorer):** Transparent inspection, editing, and deletion of everything in SOFIA's encrypted database (personal memory, VIP contacts, active/past missions, encrypted media clips, web query audit log).
  3. **Settings & Diagnostics:** Vault lock/biometrics, Privacy Firewall mode, per-observer opt-ins, local model selector, and compact live `DeviceState` telemetry.

### Live `DeviceState` Snapshot
The platform shell continuously publishes a lightweight, local-only `DeviceState` struct into `sofia-core` so SOFIA always knows what sensors and actuators are available right now.

### `DeviceState` Snapshot (Conceptual Schema)
```json
{
  "device": {
    "model": "Galaxy Z Flip 7",
    "form_factor": "clamshell_foldable",
    "hinge_angle_deg": 95,
    "posture": "FLEX_TABLETOP",
    "displays": ["MAIN_OLED", "COVER_FLEXWINDOW"]
  },
  "audio": {
    "bt_connected": true,
    "bt_device_type": "HEADPHONES",
    "bt_device_name": "Earbuds",
    "ringer_mode": "SILENT"
  },
  "motion": {
    "gps_speed_kmh": 118.4,
    "inferred_context": "IN_TRANSIT",
    "imu_vibration_rms": 0.14,
    "device_stationary_relative": true
  },
  "power": {
    "battery_pct": 74,
    "charging": false
  },
  "vault": {
    "unlocked": true,
    "auto_lock_sec": 300
  }
}
```

### Atomic HAL Capabilities (Primitives)
Instead of hardcoding hundreds of rigid assistant features, the HAL exposes composable primitives:
- **Sensors / Inputs:** `camera.stream`, `imu.stream`, `gps.motion_state`, `audio.mic_stream`, `fold.posture`, `bt.devices`, `os.usage_stats`, `os.notification_stream`
- **Actuators / Outputs:** `audio.play_routed(BLUETOOTH_ONLY | SPEAKER)`, `display.render(MAIN | COVER, mode)`, `haptic.pulse`, `torch.set`, `os.launch_app`, `os.alarm_timer`, `os.app_shield_overlay`, `os.priority_ping`
- **Security:** `keystore.unlock_kek`, `biometric.prompt`, `screen.flag_secure`

---

## Layer 2: `sofia-core` (Portable C++20 Engine)

All core logic lives in a standalone CMake C++20 library with a narrow C/JNI boundary:

1. **Encrypted Vault (`vault/`)**
   - Stores notes, personal context, conversation history, mission audit logs, and captured sentry clips/frames.
   - All data encrypted at rest; keys reside only in locked native RAM while unlocked and are explicitly zeroed on lock or background timeout.
2. **Mission Engine (`mission/`)**
   - Executes directed **Trigger → Guard → Action** state machines.
   - Deterministic, low-power, inspectable, and interruptible (instant cancel/disarm).
   - Validates every Mission Graph against strict JSON/C++ schemas before arming — malformed plans from the SLM are rejected cleanly.
3. **Local Perception (`perception/`)**
   - **Scene Baseline & Delta:** Captures reference frame(s) and computes localized change/person/hand intrusion while compensating for background motion (e.g., train vibration or passing scenery outside windows).
   - **IMU Tamper Detector:** Learns baseline vibration RMS over 1–2 seconds and fires immediately on sudden acceleration/orientation shift (someone grabbing the phone).
4. **Tier-0 Instant Router (`router/`)**
   - Sub-20ms local parser for deterministic commands (vault note lookup, disarm/status, timers, quick engineering/unit math, system controls). Never invokes the SLM unnecessarily.
5. **Proactive Observer Loop (`observer/`)**
   - Lightweight, low-power background rule evaluator inside `sofia-core` that watches opt-in local signals (e.g., app usage spikes, bypassed self-imposed timers, battery/location anomalies) against your encrypted personal goals in the Vault.
   - Instead of nagging or acting behind your back, when a pattern triggers (respecting strict cooldowns), SOFIA initiates a single concise **Proactive Proposal** offering a tailored Mission Graph to solve the underlying friction.

---

## Layer 3: Intelligence & Mission Planner

When an input is natural, open-ended, or requires out-of-the-box composition:
1. `sofia-core` packages **only** the user request, the live `DeviceState`, and the list of available HAL primitives (never dumping unrelated private vault records unless explicitly needed locally).
2. The **On-Device SLM** (`llama.cpp`, 1.5B–4B quantized model) runs locally with **grammar-constrained output** (GBNF/JSON schema) to emit one of:
   - `DIRECT_REPLY` — Short F.R.I.D.A.Y.-style answer (only if confident).
   - `MISSION_PLAN` — A composable Mission Graph + 1-line confirmation summary.
   - `WEB_LOOKUP_REQUEST` — Explicit uncertainty signal with a sanitized search query.
   - `CLARIFY` — One sharp question if an essential parameter is missing.
3. **Epistemic Honesty Rule:** If the local model lacks reliable knowledge (current events, specs, facts outside certainty), it must emit `WEB_LOOKUP_REQUEST` or state uncertainty plainly instead of guessing.

---

## Layer 4: Privacy Firewall (Controlled Web Access)

SOFIA is not blind to the world, but **the Vault never touches the network**:
- Outbound web queries pass through a dedicated **Privacy Firewall** component in `sofia-core`.
- Strips personal identifiers, local vault entries, GPS coordinates, and device identity unless the user explicitly permits them.
- Supports configurable policies: `ASK_BEFORE_SEARCH`, `AUTO_ON_UNCERTAINTY`, or `STRICT_OFFLINE`.
- Routes through privacy-respecting search backends (e.g., user-hosted SearXNG or minimal search endpoints) and returns **cited, concise answers**.

---

## Example: Compiled Mission Graph (`Train Sentry`)

When the user says: *"I'm on the train, going to the toilet. Keep an eye on my stuff and ping me on my headphones if anything happens."*

SOFIA compiles and arms this deterministic mission:

```json
{
  "mission_id": "sentry_001",
  "intent_summary": "Monitor belongings during transit; alert via BT headphones; show deterrent display.",
  "calibration": {
    "imu_baseline_ms": 1500,
    "vision_baseline_frames": 5,
    "tracked_objects": ["backpack", "laptop", "bottle"]
  },
  "triggers": [
    {
      "id": "t_vision",
      "type": "vision.foreground_intrusion",
      "camera": "REAR_WIDE",
      "vibration_compensation": true,
      "debounce_ms": 400
    },
    {
      "id": "t_tamper",
      "type": "imu.displacement_spike",
      "threshold_sigma": 4.5
    }
  ],
  "actions_on_trigger": [
    {
      "type": "display.set_mode",
      "target": "COVER_AND_MAIN",
      "template": "DETERRENT_RECORDING",
      "text": "SECURITY MONITOR ACTIVE — RECORDING"
    },
    {
      "type": "vault.capture_encrypted_clip",
      "duration_sec": 15,
      "encrypt_immediately": true
    },
    {
      "type": "audio.alert",
      "route": "BLUETOOTH_ONLY",
      "tone": "TACTICAL_PING",
      "tts": "Movement detected near your gear."
    }
  ],
  "disarm_conditions": [
    "user.biometric_unlock",
    "user.command_disarm"
  ]
}
```

> **F.R.I.D.A.Y. Output:** *"Armed. Rear cam locked on your gear, alerts routed to your headphones, cover display set to deterrent mode."*

---

## Example 2: Proactive Mission (`Selective Focus Shield`)

When the Proactive Observer detects repeated doomscrolling + bypassed app timer on TikTok, and local encrypted Vault context notes a specific VIP contact the user doesn't want to miss:

> **SOFIA (Proactive Ping):** *"Boss, your doomscrolling started up again — you know it's not doing you any good. If you're checking for messages from [Name], I can watch TikTok notifications for her and lock the app for you. Want me to?"*

If the user approves, `sofia-core` arms:

```json
{
  "mission_id": "focus_shield_001",
  "intent_summary": "Block TikTok feed while forwarding messages from VIP contact.",
  "triggers": [
    {
      "id": "t_vip_dm",
      "type": "os.notification_match",
      "package": "com.zhiliaoapp.musically",
      "sender_vault_ref": "vip_contact_id_01",
      "keep_raw_payload": false
    },
    {
      "id": "t_app_open",
      "type": "os.foreground_app",
      "package": "com.zhiliaoapp.musically"
    }
  ],
  "actions": [
    {
      "on": "t_vip_dm",
      "type": "os.priority_ping",
      "message": "Message from [Name] on TikTok — temporary 2 min unlock?",
      "allow_temp_pass_sec": 120
    },
    {
      "on": "t_app_open",
      "type": "os.app_shield_overlay",
      "style": "MINIMAL_HUD",
      "message": "Shield active. Watching notifications for [Name]."
    }
  ],
  "disarm_conditions": [
    "user.explicit_disarm"
  ]
}
```

