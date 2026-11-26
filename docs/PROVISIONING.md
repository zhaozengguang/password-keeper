# Factory provisioning (ATECC608B)

The firmware refuses an unprovisioned card: both config and data zones must be
locked, and the card firmware digest must match the value pinned in SE_A.
`include/pk/pk_slots.h` is the authoritative slot map.

> The steps below describe the intended flow. The shipped repository contains
> firmware-side wrappers (`fw/shared/pk_se_atca.c`), not a production provisioning
> application. Build that tool with CryptoAuthLib on a trusted PC/MCU and keep
> the CA private key offline.

## SE_A - main board

| Slot | Use | Suggested KeyConfig |
|---|---|---|
| 0 | Main identity private key | P256, sign/verify, external signatures |
| 1 | CA public key for card certs | P256 public, verify-only |
| 2 | Static ECDH private key | P256, ECDH-only |
| 3 | Session AES key | AES, write-only, no read |
| 4 | Boot digest | SHA digest, write-once |
| 5 | UI state (layout) | Data, encrypted read/write with IO_KEY |
| 6 | IO / secureboot MAC key | AES/HMAC, no read |
| 7 | Pinned card public key | P256 public, verify-only |
| 8 | Pinned card firmware digest | SHA digest, write-once |

Steps:

1. `atcab_info()` and `atcab_selftest()`; verify the part is an ATECC608B.
2. Write the CA public key to slot 1 and the genuine card public key to slot 7.
3. Write the SHA-256 of the approved card firmware image to slot 8.
4. Write the expected main firmware digest to slot 4 (or sign it into slot 0).
5. Set counters: `SE_A Counter0` for session flood control, `Counter1` for key rolling.
6. `atcab_lock_config_zone()` then `atcab_lock_data_zone()`.

## SE_B - active card

| Slot | Use | Notes |
|---|---|---|
| 0 | Card identity private key | signs attestation with `atcab_sign()` |
| 1 | Master secret | 32 B from `atcab_random()`, never readable |
| 2 | PIN HMAC key | LimitedUse=1, Counter0 attached |
| 3 | PIN verifier | CheckMac expected response, not secret |
| 4 | Vault AES key | used by `atcab_aes_gcm_*` |
| 5 | Static ECDH private key | P256, ECDH-only |
| 6 | Session AES key | written by KDF target, never read |
| 7 | Per-card salt | 16 B from TRNG |
| 8 | Card boot digest | secure-boot digest |
| 9 | IO key | encrypted read/write transport |
| 10 | Key-rolling parent | source for `atcab_derivekey()` |
| 11 | Extra/selector mirror | `atcab_updateextra()` |

Steps:

1. Generate slots 0 and 5 with `atcab_genkey()`; export public keys.
2. Have the offline CA sign the card public key; store the CA key in SE_A slot 1.
3. Generate `SE_B_MASTER` (slot 1), salt (slot 7), vault key (slot 4) and IO
   key (slot 9) with the ATECC TRNG. Write secret slots via `atcab_privwrite()`
   or encrypted writes; never expose them to the MCU in plaintext.
4. Compute the factory PIN verifier:
   `PIN_HASH = SHA256(PIN || SALT)` (SE_B SHA command), then
   `VERIFIER = CheckMac(SE_B_PIN_KEY, 0^32, PIN_HASH)`; write to slot 3.
5. Configure slot 2 with `LimitedUse = 1` and bind it to `Counter0`.
6. Configure `SE_B Counter1` for key rolling and set `UpdateExtra` to the
   initial LimitedUse budget (`PK_PIN_MAX_FAILS = 10`).
7. Write the card firmware digest to slot 8 and sign it with slot 0 so SE_A can
   verify it during `PK_CMD_ATTEST`.
8. Lock config, then lock data.

## After lock

* `atcab_is_locked(ATCA_ZONE_CONFIG)` and `ATCA_ZONE_DATA` must both return true.
* `pk_se_selftest()` must pass on both boards at every boot.
* The host software never stores the factory PIN; the user sets it on first use
  via a provisioning-only command (not exposed in the normal HID UI).

## Key rotation and wipe

`pk_se_tamper_wipe()` calls `atcab_derivekey(0, SE_B_MASTER, NULL)`. Because all
derived passwords and the vault AES key depend on `SE_B_MASTER`, this is an
instant cryptographic erase even if flash contents can later be read.
`atcab_lock_data_zone()` then prevents provisioning writes until the card is
returned to the factory.
