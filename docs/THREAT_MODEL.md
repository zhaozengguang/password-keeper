# Threat model and mitigations

## Assets

* **Passwords** (stored or derived) and the master secret in `SE_B` slot 1.
* **PIN verifier** and the LimitedUse PIN key in `SE_B`.
* **Session key** shared between `SE_A` and `SE_B` for one card insertion.
* **Firmware integrity** of both MCUs and the card public identity.

## Trust boundaries

| Boundary | Protection |
|---|---|
| USB host -> main | HID descriptor exposes keyboard IN reports only; no Output/Feature collection or host-side config path. |
| Main <-> card SPI | GCM after ECDH; header is AAD; sequence numbers prevent replay. |
| MCU -> SE (I2C) | Keys never leave the SE; commands only. Physical probing of I2C reveals ciphertext/PIN only after session setup, not the master key. |
| Card flash | Record ciphertext + tags; cryptographic erase rolls `SE_B_MASTER`. |
| Serial ingress (card USART2) | Enabled only by a physical PA0 switch; ISR writes nothing but the noinit RAM window; one CRC-checked tuple at a time; upsert requires an unlocked PIN and explicit user confirmation; staging is zeroized on drop, so cleartext never persists to flash. |
| Person with card | Must know PIN; counter is monotonic and inside the SE. |

## Attacks considered

* **Card cloning**: attestation signature is verified inside SE_A against a
  factory CA key; card firmware digest is pinned in SE_A slot 8.
* **Downgrade / old card firmware**: digest pinning rejects mismatched images.
* **Replay of SPI frames**: strict sequence matching plus GCM AAD over the header.
* **PIN brute force**: CheckMac inside SE_B, LimitedUse budget on slot 2,
  monotonic Counter0, exponential backoff, hard wipe at 10 failures.
* **Counter rollback/glitch**: MCU mirror must be equal or +1 to the SE counter;
  any other jump triggers `pk_se_tamper_wipe()`.
* **Physical tamper**: tamper GPIO on both boards plus SE event pins; main detaches
  the link and card rolls its master key.
* **Firmware modification**: secure boot digests for both MCUs are verified with
  `atcab_secureboot()` using signatures from the SEs.
* **Shoulder surfing / wrong layout**: layout is selected physically and can be
  verified on the OLED before typing; buttons never display entered PIN digits.

## Residual risks / limitations

* A malicious host can observe *when* a password is typed and can read the
  resulting HID keystrokes (that is the device's purpose). It cannot ask the
  card for the vault without the physical card and PIN.
* The SPI link is encrypted only after attestation; HELLO/ATTEST are public data.
* PIN entry on the five-button prototype is deliberately slow (UP/DOWN + OK per
  digit). A keypad variant can emit `PK_UI_DIGIT` directly with no app change.
* `atcab_aes_gcm_*` is CryptoAuthLib's AES-GCM implementation; the AES key is
  protected by the SE, but the GCM mode itself is executed in library code on
  the MCU. This is still "no custom crypto", but it is not an ATECC608 GCM
  command (the part has no native GCM instruction).
* Domain normalisation is ASCII-only; IDN/punycode would need a host-side
  converter. Non-ASCII domains are rejected to avoid typing the wrong string.
* The prototype uses pid.codes VID/PID; production requires a unique VID/PID and
  a real secure-boot signing/provisioning pipeline (see `PROVISIONING.md`).
* No side-channel or fault-injection certification is claimed for the STM32 MCUs;
  the design moves all secret operations into the ATECC608B.
