#include "fw/card/app.h"
#include "fw/card/pin.h"
#include "fw/card/vault.h"
#include "pk/pk_se.h"
#include "pk/pk_hw.h"
#include "pk/pk_slots.h"
#include <string.h>

extern void pk_link_slave_reset(void);

void pk_app_card_init(void)
{
    static const char fw_id[] = "PK-CARD-FW-1.0.0";
    uint8_t digest[PK_DIGEST_SIZE];
    uint8_t sig[PK_SIG_SIZE];
    uint8_t rev[4];
    bool ok = false;
    bool cfg_locked = false;
    bool data_locked = false;
    bool se_ok;

    se_ok = (pk_hw_flash_init() == PK_OK);
    se_ok = se_ok && (pk_se_init(false) == PK_OK);
    se_ok = se_ok && (pk_se_selftest() == PK_OK);
    se_ok = se_ok &&
            (pk_se_sha256((const uint8_t *)fw_id, sizeof(fw_id) - 1u, digest) == PK_OK);
    se_ok = se_ok && (pk_se_sign(SE_B_CARD_ID, digest, sig) == PK_OK);
    se_ok = se_ok && (pk_se_secureboot(digest, sig, &ok) == PK_OK) && ok;

    pk_pin_init();
    pk_vault_init();
    pk_link_slave_reset();

    if (!se_ok) {
        (void)pk_se_tamper_wipe();
        return;
    }

    /* Refuse to expose the link to an unlocked/unprovisioned secure element. */
    if (pk_se_info(rev, &cfg_locked, &data_locked) != PK_OK ||
        !cfg_locked || !data_locked) {
        (void)pk_se_tamper_wipe();
        return;
    }

    /* Only expose the SPI link after W25Q32, SE, PIN state and vault are ready. */
    pk_hw_link_start();
    pk_hw_serial_set_enabled(pk_hw_serial_switch_enabled());
}

bool pk_app_card_is_unlocked(void) { return pk_pin_is_unlocked(); }
