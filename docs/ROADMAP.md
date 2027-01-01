# SOFIA Development Roadmap

SOFIA is built bottom-up like a real embedded system: **security and hardware telemetry first**, then **deterministic real-world missions**, then **on-device intelligence and iterative training**.

---

## Stage 0 — Concept & Specification (Current)
- [x] Define SOFIA vision, F.R.I.D.A.Y. contract, and embodied capability architecture.
- [x] Document Security & Threat Model (`docs/SECURITY.md`).
- [x] Document Mission Graph spec and HAL abstraction (`docs/ARCHITECTURE.md`).
- [x] Document iterative dataset, LoRA fine-tuning, and eval strategy (`docs/PERSONA_AND_TRAINING.md`).
- [x] Apply open-source license (**GNU GPLv3**, matching `NX-Uplink`).

---

## Stage 1 — Foundation: `sofia-core` + Vault + Minimal App Shell (v0.1 APK)
*Goal: Installable Z Flip 7 APK with real hardware-encrypted storage, clean 3-view UI, and live self-awareness telemetry.*
- [x] Scaffold CMake C++20 `sofia-core` + Android NDK JNI bridge + thin Kotlin/Compose shell.
- [x] Implement **StrongBox / Android Keystore + Biometric unlock** handing DEK into `sofia-core` (with RAM zeroing on lock + `FLAG_SECURE` + auto-lock timer).
- [x] Implement **Encrypted Vault** (RFC 8439 ChaCha20-Poly1305 + HKDF-SHA256 notes, memories, VIP rules, audit logs).
- [x] Build **Live `DeviceState` HAL** (Z Flip 7 hinge/fold posture, Bluetooth audio status, IMU vibration stream, GPS motion state, battery).
- [x] Build sleek, minimal OLED app shell with 3 focused views: **Chat** (clean conversation), **Vault** (inspect/manage encrypted DB), and **Settings** (security, firewall policy, live hardware telemetry) + Quick Settings tile / ambient entry point.
- [x] Implement **Tier-0 Instant Router** in C++ (<20ms local commands: vault notes, VIP rules, status, lock, engineering SI math & RC filter calc).

---

## Stage 2 — North Star Prototypes: Sentry & Proactive Focus Shield (v0.2 APK)
*Goal: Prove SOFIA's embodied and proactive philosophy end-to-end without cloud servers.*
- [ ] Implement **C++ Deterministic Mission Runtime** (`Trigger -> Guard -> Action` state machine) + **Proactive Observer Loop** with cooldowns.
- [ ] Implement **Local Vision Sentry** (CameraX -> native C++ foreground intrusion / change detector with train-vibration compensation).
- [ ] Implement **IMU Tamper Detector** (adaptive vibration baseline + pickup spike trigger).
- [ ] Implement **Bluetooth-Only Audio Alert Routing** (ping directly to headphones).
- [ ] Implement **Deterrent Display Mode** (full-screen / Z Flip 7 FlexWindow cover screen warning HUD).
- [ ] Implement **Encrypted Clip Capture** (chunked AES-256-GCM recording straight into Vault).
- [ ] Implement **Selective Focus Shield** (opt-in local `UsageStats` + zero-retention `NotificationListener` VIP filter + minimal app shield overlay).

---

## Stage 3 — On-Device Brain & Privacy Firewall (v0.3 APK)
*Goal: Natural, out-of-the-box mission planning + honest web verification.*
- [ ] Embed `llama.cpp` inside `sofia-core` (Vulkan/OpenCL/CPU ARM64 neon acceleration on Z Flip 7).
- [ ] Implement **GBNF / JSON Schema Constrained Planner** mapping natural input + live `DeviceState` to verified Mission Graphs.
- [ ] Implement **Privacy Firewall** (isolated web search module, query sanitizer, `CONFIRM` / `AUTO` / `AIRGAP` modes, source citations).
- [ ] Add encrypted local semantic retrieval over Vault notes/memory.

---

## Stage 4 — Offline Voice & Z Flip 7 Native UX (v0.4 APK)
*Goal: Interact however you want — voice, text, folded, or unfolded.*
- [ ] Integrate local offline STT (`whisper.cpp` or Sherpa-ONNX) and crisp local TTS.
- [ ] Optimize **FlexWindow (Cover Screen)** compact HUD & quick-arm gestures for Z Flip 7.
- [ ] Optional Android Assistant role & Quick Settings tile integration.

---

## Stage 5 — Training, Refining & Desktop Port (v1.0)
*Goal: Sharpen SOFIA's out-of-the-box reasoning and expand beyond the phone.*
- [ ] Build `eval/` benchmark suite (schema validity, hallucination rate, 0% PII leak, brevity, latency).
- [ ] Curate real-world Mission Compilation & Epistemic Honesty dataset (`training/`).
- [ ] Fine-tune & quantize a dedicated SOFIA LoRA adapter on an open 1.5B–4B model.
- [ ] Build thin **Linux / Windows Desktop shell** powered by the exact same `sofia-core` C++ library + optional end-to-end encrypted P2P sync with the phone.

