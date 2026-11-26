#ifndef PK_SLOTS_H
#define PK_SLOTS_H

#include <stdint.h>

/*
 * ATECC608B data-slot map.  Both boards carry one ATECC608B (SE_A / SE_B).
 * Keeping a *second* secure element on the main board is what lets the main
 * MCU verify the storage card with atcab_verify_stored()/atcab_ecdh() instead
 * of running mbedTLS on the STM32F4 -> requirement 9 ("less custom code").
 *
 * KeyConfig bits described in docs/PROVISIONING.md are applied at factory
 * provisioning and then the config zone is locked with atcab_lock_config_zone().
 */

/* ---- SE_A : main board (verifier / host interface) ----------------------- */
typedef enum {
    SE_A_MAIN_ID       = 0,  /* P-256 private, device identity              */
    SE_A_CA_PUBKEY     = 1,  /* P-256 public, roots card certificates       */
    SE_A_ECDH          = 2,  /* P-256 private, static ECDH                  */
    SE_A_SESSION       = 3,  /* AES-128, derived per plug-in, never read    */
    SE_A_BOOT_DIGEST   = 4,  /* SHA-256 of main FW (secure boot Full_Dig)  */
    SE_A_UI_STATE      = 5,  /* layout id + prefs (encrypted write)         */
    SE_A_IO_KEY        = 6,  /* transport / secureboot MAC key              */
    SE_A_CARD_PUBKEY   = 7,  /* pinned genuine card public key              */
    SE_A_CARD_DIGEST   = 8,  /* pinned genuine card firmware digest         */
    SE_A_RESERVED_9    = 9,
    SE_A_RESERVED_10   = 10,
    SE_A_RESERVED_11   = 11,
    SE_A_RESERVED_12   = 12,
    SE_A_RESERVED_13   = 13,
    SE_A_RESERVED_14   = 14,
    SE_A_RESERVED_15   = 15
} se_a_slot_t;

/* ---- SE_B : active storage card (vault / PIN) ---------------------------- */
typedef enum {
    SE_B_CARD_ID       = 0,  /* P-256 private, attestation                  */
    SE_B_MASTER        = 1,  /* 32B master secret, NEVER leaves SE         */
    SE_B_PIN_KEY       = 2,  /* HMAC key, LimitedUse + Counter0 attached   */
    SE_B_PIN_VERIFIER  = 3,  /* expected CheckMac response (not secret)    */
    SE_B_VAULT_KEY     = 4,  /* AES-128 for stored-password blobs          */
    SE_B_ECDH          = 5,  /* P-256 private, static ECDH                 */
    SE_B_SESSION       = 6,  /* AES-128 session key, never read            */
    SE_B_SALT          = 7,  /* per-card unique salt from TRNG             */
    SE_B_BOOT_DIGEST   = 8,  /* SHA-256 of card FW (secure boot)           */
    SE_B_IO_KEY        = 9,  /* encrypted read/write transport key         */
    SE_B_ROLL_PARENT   = 10, /* parent for atcab_derivekey() key rolling    */
    SE_B_USER_EXTRA    = 11, /* selector mirror via atcab_updateextra()     */
    SE_B_RESERVED_12   = 12,
    SE_B_RESERVED_13   = 13,
    SE_B_RESERVED_14   = 14,
    SE_B_RESERVED_15   = 15
} se_b_slot_t;

/* Monotonic counters */
#define PK_COUNTER_PIN_FAIL   0u  /* SE_B: attached to SE_B_PIN_KEY (LimitedUse) */
#define PK_COUNTER_SESSION    0u  /* SE_A: plug-in / session flood control       */
#define PK_COUNTER_KEY_GEN    1u  /* both: generation counter for key rolling    */

#define PK_SE_SESSION_SLOT(is_main_board) \
    ((uint16_t)((is_main_board) ? SE_A_SESSION : SE_B_SESSION))

#define PK_SE_IO_KEY_SLOT(is_main_board) \
    ((uint16_t)((is_main_board) ? SE_A_IO_KEY : SE_B_IO_KEY))

#define PK_SE_ECDH_SLOT(is_main_board) \
    ((uint16_t)((is_main_board) ? SE_A_ECDH : SE_B_ECDH))

#endif /* PK_SLOTS_H */
