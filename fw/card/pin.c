#include "fw/card/pin.h"
#include "pk/pk_se.h"
#include "pk/pk_hw.h"
#include "pk/pk_policy.h"
#include "pk/pk_slots.h"
#include <string.h>

static pk_pin_policy_t s_policy;

void pk_pin_init(void)
{
    pk_pin_policy_init(&s_policy, PK_PIN_MAX_FAILS,
                       PK_PIN_BASE_DELAY_MS, PK_PIN_MAX_DELAY_MS);
}

pk_status_t pk_pin_begin(pk_pin_begin_rsp_t *out)
{
    uint32_t hw = 0;
    pk_status_t st;

    if (!out) return PK_ERR_BAD_PARAM;
    memset(out, 0, sizeof(*out));
    if (pk_se_counter_read(PK_COUNTER_PIN_FAIL, &hw) != PK_OK) return PK_ERR_SE;

    st = pk_pin_policy_begin(&s_policy, hw, pk_hw_millis());
    if (s_policy.wipe_required) (void)pk_se_tamper_wipe();

    (void)pk_se_random(out->nonce);
    out->remaining = s_policy.remaining;
    return st;
}

pk_status_t pk_pin_verify(const pk_pin_verify_req_t *req, pk_pin_verify_rsp_t *out)
{
    uint8_t salt[PK_SALT_SIZE];
    uint8_t verifier[PK_DIGEST_SIZE];
    uint8_t zero[PK_DIGEST_SIZE];
    uint8_t pin_hash[PK_DIGEST_SIZE];
    uint8_t buf[PK_PIN_MAX + PK_SALT_SIZE];
    uint32_t hw = 0;
    size_t n = 0;
    bool ok = false;
    pk_status_t st;

    if (!req || !out) return PK_ERR_BAD_PARAM;
    memset(out, 0, sizeof(*out));
    memset(zero, 0, sizeof(zero));

    /* Enforce backoff / lockout even if a rogue main board skips PIN_BEGIN. */
    if (s_policy.state == PK_POLICY_LOCKED || s_policy.wipe_required) {
        out->status = (uint8_t)PK_ERR_PIN_LOCKED;
        return PK_ERR_PIN_LOCKED;
    }
    if (pk_pin_policy_tick(&s_policy, pk_hw_millis()) == PK_ERR_BACKOFF) {
        out->status = (uint8_t)PK_ERR_BACKOFF;
        out->delay_ms = s_policy.delay_ms;
        out->remaining = s_policy.remaining;
        return PK_ERR_BACKOFF;
    }
    while (n < PK_PIN_MAX && req->pin[n] != '\0') ++n;

    if (pk_se_read_encrypted(SE_B_SALT, salt, sizeof(salt)) != PK_OK) return PK_ERR_SE;
    memcpy(buf, req->pin, n);
    memcpy(buf + n, salt, sizeof(salt));
    /* SHA256 runs INSIDE SE_B; MCU never implements a hash. */
    if (pk_se_sha256(buf, n + sizeof(salt), pin_hash) != PK_OK) return PK_ERR_SE;
    if (pk_se_read_encrypted(SE_B_PIN_VERIFIER, verifier, sizeof(verifier)) != PK_OK)
        return PK_ERR_SE;

    /* CheckMac performs the comparison inside the secure element. */
    (void)pk_se_nonce_passthrough(zero);
    if (pk_se_checkmac(SE_B_PIN_KEY, zero, verifier, pin_hash, &ok) != PK_OK)
        return PK_ERR_SE;

    if (ok) {
        (void)pk_se_counter_read(PK_COUNTER_PIN_FAIL, &hw);
    } else {
        (void)pk_se_counter_increment(PK_COUNTER_PIN_FAIL, &hw);
    }

    st = pk_pin_policy_submit(&s_policy, ok, hw, pk_hw_millis());

    if (s_policy.wipe_required) {
        /* Brute-force / counter-desync: roll SE_B_MASTER with DeriveKey and
         * invalidate the vault.  No MCU-side "delete" is trusted. */
        (void)pk_se_tamper_wipe();
        pk_pin_lock();
    } else if (ok) {
        /* Refresh the ATECC608 LimitedUse budget for SE_B_PIN_KEY. */
        (void)pk_se_updateextra(0u);
    }

    out->ok = ok ? 1u : 0u;
    out->status = (uint8_t)st;
    out->remaining = s_policy.remaining;
    out->delay_ms = s_policy.delay_ms;

    pk_hw_zero(buf, sizeof(buf));
    pk_hw_zero(pin_hash, sizeof(pin_hash));
    pk_hw_zero(salt, sizeof(salt));
    return st;
}

bool pk_pin_is_unlocked(void) { return pk_pin_policy_is_unlocked(&s_policy); }

void pk_pin_lock(void)
{
    s_policy.state = PK_POLICY_LOCKED;
    s_policy.remaining = 0;
}
