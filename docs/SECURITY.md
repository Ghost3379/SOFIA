# SOFIA Security & Threat Model

> **Core Principle:** *"Local-only" without encryption is security theater.*
> If a phone is stolen, seized, backed up, or infected with an infostealer, plaintext local databases expose everything. SOFIA assumes storage and networks are hostile by default.

---

## 1. Threat Model

| Threat | What Could Happen | SOFIA Mitigation |
| :--- | :--- | :--- |
| **Stolen / Lost Device (Locked)** | Attacker extracts flash storage or ADB/backup images. | All Vault DBs, embeddings, logs, and sentry clips are encrypted at rest (AES-256-GCM / SQLCipher). Keys are hardware-bound (StrongBox/TEE) and require biometric/PIN authentication. |
| **Live Device Compromise / Shoulder Surfing** | Brief unauthorized access while unlocked, screenshots, or app-switcher previews. | `FLAG_SECURE` enabled globally; aggressive idle auto-lock; instant panic-lock gesture; sensitive vault scopes require fresh biometric confirmation; keys zeroed from RAM immediately on lock. |
| **Cloud / SaaS Data Breaches** | Third-party AI provider gets breached or logs prompts. | Zero cloud LLM inference. Zero cloud sync by default. Vault data never leaves the device. |
| **PII Leakage via Web Lookup** | Assistant accidentally includes personal notes or location in a web search query. | Hard architectural **Privacy Firewall**: web lookup module has zero read handle to the Vault. Only sanitized, minimal query strings cross the network boundary, logged transparently. |
| **Hallucinated / Unsafe Actions** | Local LLM tries to call a sensitive actuator unexpectedly (e.g., blasting speaker, turning on camera silently, sending network traffic). | **Policy & Permission Guard** in C++ validates every Mission Graph before execution. Sensitive actuators require explicit mission confirmation and show persistent visual status indicators. |

---

## 2. Cryptographic Key Hierarchy

```text
[ User Biometric / Strong PIN ]
              |
              v
[ Android Keystore (StrongBox / TEE) ]  <-- Non-exportable hardware KEK (Key Encryption Key)
              | unwraps on auth
              v
[ Master Vault DEK (256-bit) ]          <-- Exists ONLY in locked native C++ RAM while unlocked
              | HKDF-SHA256 subkeys
              +---> SQLCipher DB Key (notes, memory, chat, audit logs)
              +---> Media Stream Key (AES-256-GCM per-file nonce for encrypted sentry clips)
              +---> Vector Index Key (encrypted local semantic embeddings)
```

### Mandatory Memory & Storage Rules
1. **No Plaintext Temp Files:** Sentry video/snapshots encrypt on the fly (chunked AES-256-GCM) before hitting flash storage.
2. **Explicit RAM Zeroing:** On lock, timeout, or app termination, `sofia-core` wipes key material using `explicit_bzero` / `OPENSSL_cleanse` (never plain `memset`, which compilers optimize away).
3. **Zero Backup Leakage:** Android `android:allowBackup="false"` and `fullBackupContent` disabled so encrypted/runtime app state is never silently pushed to cloud backups.
4. **Optional Recovery Key:** User can export a high-entropy recovery passphrase (Argon2id-derived) for encrypted local backups or future Desktop pairing — strictly opt-in.

---

## 3. Privacy Firewall Rules (Web Lookup)

When SOFIA needs external information:
1. **Isolation:** The network client runs as an isolated module with **no access** to the Vault key or decrypted memory store.
2. **Query Sanitization:** Strips names, addresses, local file paths, and device IDs before dispatch.
3. **User Control Modes:**
   - `CONFIRM` (default initially): Shows the exact query string (*"Search web for: `STM32H7 maximum SPI clock`?"*) before sending.
   - `AUTO_SANDBOXED`: Automatically queries when confidence is low, always displaying a `WEB` badge + exact query + cited URLs.
   - `AIRGAP`: Disables outbound network requests entirely inside the app.
4. **Local Processing:** Fetched snippets are summarized locally by `sofia-core` / on-device SLM and discarded unless the user chooses to save them to the Vault.

---

## 4. Actuator Permission Tiers

Every HAL primitive belongs to a strict tier enforced by the C++ Policy Guard:

- **Tier A — Passive Local Read** (auto-allowed when active): Battery, fold posture, BT connection status, IMU vibration baseline.
- **Tier B — Active Sensing & Local Alert** (requires user-initiated mission + visible active indicator): Camera monitoring, microphone capture, encrypted clip recording, Bluetooth/display alerts.
- **Tier B+ — Sensitive OS Observers** (explicit per-capability opt-in in settings; 100% local RAM processing):
  - `UsageStatsManager` (detecting app sessions / doomscrolling patterns).
  - `NotificationListenerService` (selective VIP message forwarding while blocking distracting apps).
  - **Zero-Retention Filter Rule:** Unmatched notifications are discarded immediately in RAM and *never* written to disk, logs, or external requests. Only rule-matched metadata or user-approved Vault notes persist (encrypted).
- **Tier C — External / Irreversible** (always requires explicit confirmation): Web lookup (in `CONFIRM` mode), launching external messaging/calls, deleting vault data.

