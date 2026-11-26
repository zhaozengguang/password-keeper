#ifndef PK_CONFIG_H
#define PK_CONFIG_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* ------------------------------------------------------------------------- */
/* Product / protocol constants                                              */
/* ------------------------------------------------------------------------- */
#define PK_PROTOCOL_VERSION       1u
#define PK_FIRMWARE_VERSION_STR  "1.0.0"

/* pid.codes test VID; "KP" PID. Replace with your own VID/PID before shipping */
#define PK_USB_VID                0x1209u
#define PK_USB_PID                0x4B50u
#define PK_HID_REPORT_SIZE        8u   /* boot keyboard: mods, resv, 6 usages */

#define PK_FRAME_MAGIC0           0x50u  /* 'P' */
#define PK_FRAME_MAGIC1           0x4Bu  /* 'K' */
#define PK_FRAME_HEADER_SIZE      10u
#define PK_FRAME_CRC_SIZE         2u
#define PK_FRAME_MAX_PAYLOAD      512u
#define PK_FRAME_MAX_SIZE         (PK_FRAME_HEADER_SIZE + PK_FRAME_MAX_PAYLOAD + PK_FRAME_CRC_SIZE)
#define PK_FRAME_MAX_PLAIN_PAYLOAD (PK_FRAME_MAX_PAYLOAD - 16u) /* GCM tag */
#define PK_SEQ_INITIAL            1u
#define PK_TERM_LIST_MAX          4u
#define PK_ACCOUNT_LIST_MAX       3u
#define PK_LIST_MAX               PK_TERM_LIST_MAX

#define PK_GCM_IV_SIZE            12u
#define PK_GCM_TAG_SIZE           16u
#define PK_DIGEST_SIZE            32u
#define PK_SIG_SIZE               64u
#define PK_PUBKEY_SIZE            64u
#define PK_NONCE_SIZE             32u
#define PK_SALT_SIZE              16u
#define PK_DOMAIN_MAX             64u
#define PK_TAG_MAX                24u
#define PK_ACCOUNT_NAME_MAX       56u
#define PK_PASSWORD_MAX           64u
#define PK_GEN_DEFAULT_LEN        20u
#define PK_PIN_MAX                12u
#define PK_PIN_MIN                4u

/* W25Q32JV: 4 MiB SPI NOR. The encrypted DB uses its first 64 KiB. */
#define PK_W25Q32_CAPACITY        0x00400000u
#define PK_IMPORT_RAM_SIZE        256u
#define PK_IMPORT_MAGIC           0x4D49u /* little-endian 'I' 'M' */
#define PK_SERIAL_BAUD            115200u

/* Core clock: overridden per board by CMake (F407=168 MHz, F411=96 MHz). */
#ifndef PK_SYSCLK_HZ
#define PK_SYSCLK_HZ              168000000u
#endif

/* Card power/boot sequencing (req. 6/7: card is powered only by the master). */
#define PK_CARD_POWER_OFF_MS      10u
#define PK_CARD_POWER_STABLE_MS   25u
#define PK_CARD_BOOT_TIMEOUT_MS   2000u
#define PK_CARD_BOOT_POLL_MS      25u

/* PIN / brute-force policy (req. 8) */
#define PK_PIN_MAX_FAILS          10u
#define PK_PIN_BASE_DELAY_MS      500u
#define PK_PIN_MAX_DELAY_MS       60000u

/* KDF context strings (domain separation) */
#define PK_SESSION_INFO           "PK-SESSION-v1"
#define PK_KDF_INFO_PW            "pk/pw/v1"
#define PK_KDF_INFO_VAULT         "pk/vault/v1"

/* Card vault: encrypted database stored on the external W25Q32 SPI NOR. */
#define PK_VAULT_MAX_RECORDS      128u
#define PK_VAULT_FLASH_BASE       0x00000000u
#define PK_VAULT_FLASH_SIZE       0x00010000u

/* Keyboard layout is selected by two onboard GPIOs (PC5/PC6), never by USB. */

/* Display selection: 1 = SSD1306 SPI OLED (organic LED), 0 = MAX7219 LED matrix */
#ifndef PK_DISPLAY_SSD1306
#define PK_DISPLAY_SSD1306        1
#endif

#endif /* PK_CONFIG_H */
