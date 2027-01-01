# SOFIA

> **Safe Open-source Futuristic Intelligent Assistant**

SOFIA is a local-first, hardware-aware, encrypted personal assistant designed to feel like **F.R.I.D.A.Y.** — not another slow cloud chatbot wrapped in three prompts.

She is built around three non-negotiables:
1. **Embodied & Out-of-the-Box:** Moves beyond *"call my mom / what's the weather"*. SOFIA knows the physical hardware she runs on (cameras, displays, fold state, Bluetooth audio routes, IMU, GPS) and composes atomic local capabilities into live, real-world **Missions**.
2. **Zero-Trust Local Security:** All personal memory, notes, logs, and captured media live locally inside a hardware-backed encrypted vault. Even if your device is stolen or dumped, the data at rest is useless.
3. **Fast, Reliable, Zero Bloat:** Deterministic native C++ execution for speed and predictability, crisp F.R.I.D.A.Y.-style communication with zero monologues, and strict epistemic honesty — if she doesn't know something, she won't lie; she verifies through a privacy-firewalled web lookup.

---

## The Mindset: Why SOFIA Exists

Most modern "AI assistants" fail the same way:
- They ship every trivial interaction to a remote cloud server, taking seconds to respond and still misunderstanding context.
- They preach "local privacy" while dumping your entire life into plaintext SQLite/JSON files.
- They bury you in polite monologues instead of executing cleanly.
- They only know rigid, hardcoded skills (*"set timer"*, *"play music"*).

**SOFIA's North Star Scenarios:**

#### 1. Reactive Embodied Mission — *Train Sentry*
> *"Sofia, I'm on the train, need to go to the toilet. I'll leave you here — keep an eye on my stuff and ping me if anything happens. I have my headphones."*
>
> 1. **Body & Context Awareness:** Reads live local telemetry — GPS confirms transit movement, IMU measures baseline train vibration, Bluetooth confirms active headphones, and Device Profile identifies a **Galaxy Z Flip 7** (dual displays + Flex Mode hinge).
> 2. **Scene Baseline:** Uses the local camera to snapshot the monitored area (`backpack`, `laptop`, `water bottle`) — zero cloud video upload.
> 3. **Mission Compilation:** Composes a deterministic C++ watcher:
>    - Monitor camera feed for intrusion/displacement (vibration-compensated) + IMU for pickup tamper.
>    - Route alert chime/voice exclusively to **Bluetooth headphones**.
>    - Flip the **Cover / Main Display** to a clean deterrent HUD (`RECORDING ACTIVE — MOTION MONITORED`).
>    - Save encrypted event clips/snapshots directly to the local Vault.
> 4. **F.R.I.D.A.Y. Confirmation:** *"Armed. Watching your gear via rear cam, alerts routed to your headphones, deterrent screen ready."*

#### 2. Proactive Contextual Agency — *Selective Focus Shield*
SOFIA doesn't only wait to be spoken to — when you opt into local habit/context watchers, **she comes to you** with smart workarounds instead of nagging:
> You reinstalled TikTok and bypassed your own app timer again.
>
> **SOFIA:** *"Boss, your doomscrolling started up again — you know that's not doing you any good. If you're mainly keeping it open to catch messages from your date, I can watch the notifications for her and lock the app so you don't get sucked in. Want me to arm that?"*
>
> - Uses strictly local `UsageStats` + `NotificationListener` filtering + encrypted Vault context (zero cloud access to your messages or habits).
> - Replaces blunt "dumb timers" you always disable with a surgical, goal-aware mission: **block the feed, forward the one person who matters**.

---

## Architecture & UX at a Glance

**Ambient First, Clean App Second:**
AI is math, not sci-fi movie clutter. You shouldn't have to open an app just to use SOFIA — day-to-day interaction happens ambiently (voice/Bluetooth, Quick Tile, Assistant trigger, Z Flip 7 FlexWindow, or proactive pings). When you *do* open the app, it is sleek, minimal, and focused on just three things:
1. **Chat** — Clean, distraction-free conversation when you want a normal back-and-forth text session.
2. **Vault** — Direct inspection and control over SOFIA's encrypted local DB (memories, VIP rules, mission history, encrypted sentry clips, audit logs).
3. **Settings** — Security/auto-lock, Privacy Firewall policy, opt-in observers, model management, and live hardware status.

```text
+-------------------------------------------------------------------+
|  THIN PLATFORM SHELL                                              |
|  Android First (Kotlin + Jetpack Compose, Z Flip 7 optimized)     |
|  Desktop Later (Linux / Windows thin UI)                          |
|  - Ambient Layer (Background service, Assistant trigger, Overlay) |
|  - Minimal App UI (Chat / Vault DB / Settings — sleek, no bloat)  |
|  - Hardware Abstraction Layer (Body/Sensors/BT/Camera/Displays)   |
|  - Hardware Keystore / StrongBox + Biometric Unlock               |
+-------------------------------+-----------------------------------+
                                | JNI / C ABI
+-------------------------------v-----------------------------------+
|  SOFIA-CORE (Portable C++20 / CMake)                              |
|  - Encrypted Vault (AES-256-GCM / SQLCipher, RAM key zeroing)     |
|  - Deterministic Mission Engine (Event -> Guard -> Action)        |
|  - Local Perception (Motion/Object delta, IMU tamper, Audio)      |
|  - Tier-0 Instant Router (<20ms) + Tier-1 On-Device SLM (llama.cpp)|
|  - Privacy Firewall (Controlled Web Lookup, zero vault egress)    |
+-------------------------------------------------------------------+
```

**Why C++20 Core + Thin Android Shell?**
- All high-performance local AI, CV, and cryptography primitives (`llama.cpp`, `whisper.cpp`, `SQLCipher`, `libsodium`, ONNX/LiteRT) are native C/C++.
- The core brain and security boundary stay readable, auditable, fast, and portable to Desktop later without rewriting a single rule.

---

## Target Hardware (Primary)
- **Initial Reference Device:** Samsung Galaxy Z Flip 7 (Android, StrongBox/Knox hardware keystore, FlexWindow cover screen + fold posture sensors, high-RAM on-device SLM capability).
- **Future Targets:** General Android devices + Linux / Windows Desktop sharing `sofia-core`.

---

## Documentation
- [Architecture & Mission Engine](docs/ARCHITECTURE.md) — 4-layer design, Hardware Abstraction Layer, Mission Graph spec, and data flow.
- [Security & Threat Model](docs/SECURITY.md) — Hardware-backed key hierarchy, Vault encryption, Privacy Firewall, and actuator permissions.
- [Persona & Iterative Training](docs/PERSONA_AND_TRAINING.md) — F.R.I.D.A.Y. response contract, constrained decoding, mission dataset, and LoRA/eval pipeline.
- [Development Roadmap](docs/ROADMAP.md) — Staged milestones from concept to Z Flip 7 Sentry prototype, on-device SLM, voice, and Desktop port.

---

## Status
**Stage 1 Complete (`V0p1b1`)** — Portable C++20 `sofia-core` (RFC 8439 ChaCha20-Poly1305 encrypted Vault + Tier-0 router), JNI bridge, StrongBox/Keystore biometric unlock, live Body HAL, Quick Settings Tile, and sleek 3-view Android APK all compiling and tested.

### Build & Test
```bash
# Run C++20 sofia-core unit tests (NIST SHA-256, RFC 5869 HKDF, RFC 8439 AEAD, Vault & Router)
g++ -std=c++20 -Wall -Wextra -Wpedantic -Werror -O2 \
  -Isofia-core/include sofia-core/src/*.cpp sofia-core/tests/test_sofia_core.cpp \
  -o /tmp/test_sofia_core && /tmp/test_sofia_core

# Build Android Debug APK (ARM64 + x86_64)
cd android-app && ./gradlew assembleDebug

# Install to Galaxy Z Flip 7 over ADB
adb install -r app/build/outputs/apk/debug/app-debug.apk
```

---

## License
SOFIA is free and open-source software licensed under the **GNU General Public License v3.0 (GPLv3)**. See [LICENSE](LICENSE) for full details.

