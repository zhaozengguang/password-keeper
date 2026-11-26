# Architecture

## Two secure elements, two MCUs

```
USB host ──HID keyboard──> STM32F407 (main) ──I2C──> SE_A: ATECC608B
                                  │
                                  │ SPI2 (framed, GCM after ECDH)
                                  v
                           STM32F411 (card) ──I2C──> SE_B: ATECC608B
                                  │
                                  ├── SPI1 ──> W25Q32 4 MiB NOR (encrypted vault)
                                  │
                                  └── USART2 (PA2/PA3) ──> account-tuple ingress
                                        gated by physical switch on PA0
```

Keeping a secure element on the main board is what makes card verification cheap:
`atcab_verify_stored()` checks the card signature **inside SE_A**, and
`atcab_ecdh()` derives the link key **inside both SEs**. Neither STM32 runs
ECDSA/ECDH/HKDF/AES code; `fw/shared/pk_se_atca.c` only issues commands.

## Plug-in sequence (`fw/main/link_master.c`)

1. The master verifies a stable card-detect signal, then **cold-cycles the
   card rail** (`power off -> 10 ms -> power on -> 25 ms`). The card has no
   independent supply, so the master owns its reset/power sequence.
2. The card enables its SPI slave interface only after SE initialization,
   self-test, secure boot, PIN setup, vault load and lock-zone verification.
3. The master polls `PK_CMD_HELLO` every 25 ms for up to 2 s. A missing/invalid
   response resets the pre-session sequence state and retries. HELLO is
   idempotent: the card also resets its pre-session state on every HELLO, so
   stale boot-time requests cannot desynchronize the two sequence counters.
4. A successful HELLO returns actual card serial, firmware digest, real
   `atcab_is_locked()` results and PIN failures.
5. Main generates a 32-byte challenge with `atcab_random()` and sends `PK_CMD_ATTEST`.
6. Card signs SHA256(challenge || fw_digest || serial) with `SE_B_CARD_ID`.
7. SE_A verifies the signature with the factory-pinned CA public key
   (`SE_A_CA_PUBKEY`) using `atcab_verify_stored()`.
8. The card firmware digest is compared with the value pinned in
   `SE_A_CARD_DIGEST` (anti-downgrade / anti-clone).
9. Both sides generate fresh ECDH keys, exchange public keys, and call
   `atcab_ecdh()` + `atcab_kdf()` to install a session key in slot 3/6.
10. All later frames are AES-GCM encrypted with a per-sequence IV
    (`pk_link_iv()`), with the 10-byte frame header as AAD.
11. `SE_A Counter0` is incremented per session (plug-in flood control).

If boot polling times out, attestation fails, or tamper is asserted, the master
powers the card down, clears session state and shows `CARD FAIL`.

## PIN and brute-force protection

The authoritative failure counter is `SE_B Counter0`, attached to the LimitedUse
budget of `SE_B_PIN_KEY`. On every attempt:

* SE_B reads salt (slot 7), hashes `PIN || SALT` with `atcab_sha()` **inside
  the secure element**, then compares via `atcab_checkmac()` against slot 3.
* Success refreshes the LimitedUse budget with `atcab_updateextra()`.
* Failure increments the monotonic counter; the MCU mirror in
  `src/common/pk_policy.c` must match it. Any jump of more than one is treated
  as a glitch/rollback and triggers a wipe.
* Backoff is 500 ms, 1 s, 2 s ... capped at 60 s (`PK_PIN_MAX_FAILS = 10`).
* After the budget is exhausted, `pk_se_tamper_wipe()` calls `atcab_derivekey()`
  on `SE_B_MASTER`, instantly invalidating every derived key and stored password,
  then locks the data zone. No MCU-side "erase flag" is trusted.

The PIN is never sent in clear: it only travels after step 8 above, inside a
GCM-protected `PK_CMD_PIN_VERIFY` payload.

## Multi-account vault

`fw/card/vault.c` stores the encrypted record database on the **external
W25Q32 4 MiB SPI NOR** at `PK_VAULT_FLASH_BASE` (first 64 KiB, driven through
SPI1 with CS on PA4 by `fw/shared/pk_hw_stm32.c`). Every byte written through
`pk_hw_flash_write()` is already AES-GCM ciphertext produced inside SE_B.
Records are organized by domain, and one domain may contain several accounts.
Each record contains:

* normalized domain;
* short user-visible tag;
* account name;
* SHA-256(domain + '/' + tag) lookup hash;
* password policy: length, charset and version;
* derived/stored flag;
* per-record salt/IV, AES-GCM ciphertext and tag.

Search supports domain, tag and account-name queries. The UI exposes two
structured paths because there is no text keyboard and no host control:

- search by selected domain;
- search by selected tag.

`pk_vault_search()` matches case-insensitively across those fields. Domain
queries are normalized with `pk_domain_normalize()` first.

Accepted generated passwords are encrypted under `SE_B_VAULT_KEY` with
`atcab_aes_gcm_*`. Deterministic derived candidates use `atcab_kdf()`/HKDF from
`SE_B_MASTER`; the ATECC master key never leaves SE_B.

## Password generator flow

The generator is a three-step interaction:

```text
1. SELECT ACCOUNT
   domain/tag search -> account list -> OK

2. PASSWORD GEN
   TYPE -> PK_CMD_GEN_BEGIN -> OLED GEN 1

3. CONTINUE OR ACCEPT
   UP/DOWN -> PK_CMD_GEN_NEXT -> GEN 2, GEN 3 ...
   OK      -> PK_CMD_GEN_ACCEPT -> save + type HID password
   BACK    -> PK_CMD_GEN_CANCEL -> discard candidate
```

The card keeps the unaccepted draft only for the current authenticated SPI
session. HELLO, ECDH, wipe and card power-off reset cancel it. Only the accepted
candidate is committed to flash. The password is never displayed on the OLED;
only its candidate number and length/policy state are shown.

## UI and HID typing

Main-board states:

```text
NO_CARD -> PIN -> SEARCH_MODE -> DOMAINS/TAGS -> ACCOUNTS
        -> ACCOUNT_ACTION -> GENERATE -> LOCKED
```

* PIN mode: UP/DOWN select a digit, OK appends, BACK deletes, TYPE submits.
* Search mode: OK searches by domain, TYPE selects a tag search.
* Account mode: UP/DOWN select an account; OK uses the stored password, TYPE
  starts generation.
* Generate mode: UP/DOWN continues generating another candidate, OK accepts and
  types the currently selected candidate, BACK cancels.
* A physical DIP switch on PC5/PC6 selects `us`, `uk`, `de` or `fr` at boot. The
  value is read by `pk_hw_layout_select()` and persisted in `SE_A_UI_STATE`.
* Password text is rendered into boot-keyboard down/up reports using
  `src/common/pk_layouts.c`; the host OS applies its own layout. CapsLock is
  assumed off by design.

## External serial account import (req. 4.3)

Accounts can be pushed into the device from an external tool over the card's
USART2 (PA2=RX, PA3=TX, 115200 8N1). The path is deliberately dumb:

* A **physical switch on PA0** gates the receiver. `fw/card/main.c` polls it;
  while the switch is off the UART is disabled and bytes are dropped.
* The ISR (`fw/shared/pk_serial_stm32.c`) does **nothing** except appending
  received bytes to a fixed 256-byte `.import_ram` noinit section
  (outside `.bss`, so the startup code never touches it). No parsing, no state.
* One fixed-size tuple `(magic, size, domain, tag, account, password, crc16)`
  is sent at a time; there is no batching and no acknowledgement path.
* Application code (`fw/card/import.c`) validates magic/size/CRC and moves the
  tuple into a RAM staging buffer, then **zeroizes the noinit area**.
* The main board polls `PK_CMD_IMPORT_INFO` and shows `O=UPSET B=DROP`. On
  confirm it issues `PK_CMD_IMPORT_COMMIT`; the card encrypts the password
  with `SE_B_VAULT_KEY` and upserts the `(domain, tag)` record on the W25Q32.
  On reject (`PK_CMD_IMPORT_DROP`) or timeout the staged RAM is zeroized.
* The cleartext password therefore exists only in card SRAM between switch-on
  receipt and user confirmation; nothing unencrypted is ever written to any
  flash device (internal or external). Import requires an unlocked PIN state.

## Clock and startup

`fw/shared/system_stm32f4.c` configures 8 MHz HSE -> 168 MHz (F407) or
96 MHz (F411), with 48 MHz USB clock. `fw/shared/startup_stm32f4.S` provides
the vector table, FPU enable, `.data`/`.bss` setup and weak default handlers.
The vault lives entirely on the external W25Q32, so both linker scripts simply
reserve full internal flash for firmware; the card script additionally keeps a
NOLOAD `.import_ram` region that reset does not clear.
