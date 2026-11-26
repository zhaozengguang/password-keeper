# Password Keeper (dual STM32F4 + ATECC608B)

A two-board password keeper:

* **Main board** (STM32F407): USB HID keyboard, SPI OLED/LED display, UI buttons,
  tamper input, and **SE_A** (ATECC608B) for attestation verification, ECDH,
  AES-GCM session crypto and secure boot.
* **Active storage card** (STM32F411): removable SPI slave board with its own MCU,
  flash vault, PIN policy, and **SE_B** (ATECC608B) holding the master secret,
  PIN verifier, vault key and monotonic failure counter.

No password or derived master key ever appears in clear on either MCU or on the
SPI link. All algorithms are issued as ATECC608 commands through CryptoAuthLib;
the MCU code only handles framing, UI and policy state.

## Requirements coverage

| # | Requirement | Implementation |
|---|---|---|
| 1 | SPI LED display | `fw/main/display.c`: SSD1306 SPI OLED by default, MAX7219 LED matrix via `PK_DISPLAY_SSD1306=0` |
| 2 | Key generation | `pk_se_genkey()`, TRNG `pk_se_random()`, HKDF `pk_se_kdf_hkdf()` in `fw/shared/pk_se_atca.c`; derived passwords via SE_B slot 10 |
| 3 | HID keyboard + host layout | Output-only boot keyboard report ID 1; layout chosen by onboard DIP switch (PC5/PC6) and mapped in `src/common/pk_layouts.c` |
| 4 | Organise by domain | Each domain supports multiple `tag + account-name + password` records; search by domain/tag in `fw/card/vault.c` |
| 4.3 | Serial account import | Card USART2 (`fw/shared/pk_serial_stm32.c`) appends one fixed tuple into the noinit `.import_ram` RAM section only while the PA0 physical switch is on; `fw/card/import.c` validates, stages in RAM and zeroizes; main board asks `O=UPSET B=DROP` before the password is encrypted into the vault. Cleartext never touches flash |
| 5 | CMake + gcc | `CMakeLists.txt`, presets, `arm-none-eabi` toolchain file |
| 6 | Separate encrypted storage card + detection | Card detect/power GPIO, HELLO/ATTEST handshake, SE_A signature verification, pinned card digest |
| 7 | Active card with MCU | STM32F411 firmware in `fw/card/`; SPI slave command dispatcher |
| 8 | PIN, retries, tamper | SE_B CheckMac + monotonic Counter0, exponential backoff, LimitedUse, DeriveKey wipe (`fw/card/pin.c`, `src/common/pk_policy.c`) |
| 9 | Maximise ATECC608 use | `pk_se.h` exposes 25 `atcab_*` wrappers; no custom crypto in firmware logic |
| 10 | No host control code | No HID Feature Reports, no host agent/WebHID page, no vendored host tool; USB is output-only keyboard |
| 11 | Card has no independent power | Master cold-cycles the card rail and polls HELLO (25 ms step, 2 s timeout) until the card enables its SPI slave after full init (`pk_link_attach()`) |

## Quick start (host simulation)

The host build compiles the **real firmware logic** against two ATECC608 test
doubles and an in-process SPI link. No hardware needed.

```bash
cmake --preset host
cmake --build --preset host
ctest --preset host --output-on-failure
```

The integration test covers plug-in detection, boot-ready polling, attestation,
ECDH, PIN entry, domain/tag account search, generator preview/acceptance, HID
report rendering, tamper lock, brute-force wipe, serial-switch gating and the
five-button target PIN path.

## Cross firmware build

The project's `vendor/` tree contains official unmodified copies of:

- CryptoAuthLib (`vendor/cryptoauthlib`)
- TinyUSB (`vendor/tinyusb`)
- CMSIS Core/Device headers (`vendor/CMSIS_5`, `vendor/cmsis-device-f4`)

No prebuilt vendor archives or host-side control tool are required:

```bash
cmake --preset firmware
cmake --build --preset firmware
```

Outputs:

```text
build/fw/fw_main.elf / .hex / .bin
build/fw/fw_card.elf / .hex / .bin
```

This environment used the installed `arm-none-eabi-gcc 14.2.1`. An 8 MHz HSE
crystal is required by `fw/shared/system_stm32f4.c`.

If starting from an empty vendor tree, use `bash tools/vendor.sh vendor` to fetch
pinned official upstream sources; the firmware build itself uses the sources,
not hacked vendor-library patches.

## Host interface (attack surface)

The device exposes a keyboard report descriptor with IN reports only. There is
no vendor collection, Feature Report, Output Report or host-side executable/
WebHID page. The host OS cannot send configuration or LED reports to the device;
layout selection is physical only (PC5/PC6 DIP switch, read at boot and stored
in `SE_A_UI_STATE`).

## Layout

```
include/pk/     vendor-independent interfaces and constants
src/common/     protocol, layout tables, PIN policy, status strings
src/sim/        host-only SE + hardware doubles
fw/shared/      STM32 HAL shims, CryptoAuthLib wrappers, startup/clock
fw/main/        main-board app (USB HID, display, card link)
fw/card/        card app (PIN, vault, SPI slave)
tests/          host unit + integration tests
docs/           architecture, protocol, wiring, provisioning, threat model
```

## Known limitations

* HID usages are not characters: only `us`, `uk`, `de`, `fr` tables are included;
  unmappable characters are skipped and an error is shown.
* Layout selection is physical, so the user must match the DIP switch to the
  host OS. CapsLock is assumed off: there is intentionally no host status report.
* Domain normalisation is ASCII-only (no IDNA/punycode); non-ASCII domains are
  rejected rather than silently mis-keyed.
* The example provisioning flow assumes an 8 MHz HSE and a factory CA key held
  outside the device. Replace the pid.codes VID/PID before production.
