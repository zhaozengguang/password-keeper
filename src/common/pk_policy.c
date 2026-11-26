#include "pk/pk_policy.h"
#include <string.h>

void pk_pin_policy_init(pk_pin_policy_t *p, uint8_t max_fails,
                        uint32_t base_ms, uint32_t max_ms)
{
    memset(p, 0, sizeof(*p));
    p->max_fails = max_fails ? max_fails : PK_PIN_MAX_FAILS;
    p->base_delay_ms = base_ms ? base_ms : PK_PIN_BASE_DELAY_MS;
    p->max_delay_ms  = max_ms  ? max_ms  : PK_PIN_MAX_DELAY_MS;
    p->remaining = p->max_fails;
    p->state = PK_POLICY_IDLE;
}

static pk_status_t desync(pk_pin_policy_t *p)
{
    p->wipe_required = true;
    p->state = PK_POLICY_LOCKED;
    p->remaining = 0;
    return PK_ERR_COUNTER_DESYNC;
}

/* hw_counter must equal the mirror, or be exactly one greater (this attempt) */
static bool counter_sane(const pk_pin_policy_t *p, uint32_t hw_counter)
{
    return hw_counter == p->fails || hw_counter == p->fails + 1u;
}

pk_status_t pk_pin_policy_begin(pk_pin_policy_t *p, uint32_t hw_counter,
                                uint32_t now_ms)
{
    uint32_t consecutive;

    if (p == NULL) return PK_ERR_BAD_PARAM;
    if (!counter_sane(p, hw_counter)) return desync(p);
    p->fails = hw_counter;

    if (p->wipe_required) { p->state = PK_POLICY_LOCKED; return PK_ERR_PIN_LOCKED; }

    consecutive = p->fails - p->fails_at_unlock;
    if (consecutive >= p->max_fails) {
        /* ATECC608 LimitedUse has already disabled SE_B_PIN_KEY. */
        p->wipe_required = true;
        p->state = PK_POLICY_LOCKED;
        p->remaining = 0;
        return PK_ERR_PIN_LOCKED;
    }
    p->remaining = p->max_fails - consecutive;

    if (now_ms < p->unlock_at_ms) {
        p->state = PK_POLICY_BACKOFF;
        return PK_ERR_BACKOFF;
    }
    p->state = PK_POLICY_CHALLENGE;
    return PK_OK;
}

pk_status_t pk_pin_policy_submit(pk_pin_policy_t *p, bool pin_ok,
                                 uint32_t hw_counter, uint32_t now_ms)
{
    uint32_t consecutive, shift;

    if (p == NULL) return PK_ERR_BAD_PARAM;
    if (!counter_sane(p, hw_counter)) return desync(p);
    p->fails = hw_counter;

    if (pin_ok) {
        /* Success: refresh the consecutive-failure baseline.  The lifetime
         * ATECC608 counter is intentionally NOT reset (forensics + monotonic).
         * On target the caller then calls pk_se_updateextra()/pk_se_derivekey()
         * to refresh the LimitedUse budget of SE_B_PIN_KEY. */
        p->fails_at_unlock = p->fails;
        p->state = PK_POLICY_UNLOCKED;
        p->remaining = p->max_fails;
        p->delay_ms = 0;
        p->unlock_at_ms = 0;
        return PK_OK;
    }

    /* Failure: SE_B already incremented Counter0. */
    if (p->fails <= p->fails_at_unlock) p->fails = p->fails_at_unlock + 1u;
    consecutive = p->fails - p->fails_at_unlock;

    shift = consecutive - 1u;
    if (shift > 16u) shift = 16u;
    p->delay_ms = p->base_delay_ms << shift;
    if (p->delay_ms > p->max_delay_ms) p->delay_ms = p->max_delay_ms;
    p->unlock_at_ms = now_ms + p->delay_ms;

    if (consecutive >= p->max_fails) {
        p->wipe_required = true;   /* pk_se_tamper_wipe() rolls SE_B_MASTER */
        p->state = PK_POLICY_LOCKED;
        p->remaining = 0;
        return PK_ERR_PIN_LOCKED;
    }
    p->remaining = p->max_fails - consecutive;
    p->state = PK_POLICY_BACKOFF;
    return PK_ERR_PIN_BAD;
}

pk_status_t pk_pin_policy_tick(pk_pin_policy_t *p, uint32_t now_ms)
{
    if (p == NULL) return PK_ERR_BAD_PARAM;
    if (p->state == PK_POLICY_BACKOFF && now_ms >= p->unlock_at_ms) {
        p->state = PK_POLICY_CHALLENGE;
        return PK_OK;
    }
    if (p->state == PK_POLICY_BACKOFF) return PK_ERR_BACKOFF;
    return PK_OK;
}

bool pk_pin_policy_is_unlocked(const pk_pin_policy_t *p)
{
    return p && p->state == PK_POLICY_UNLOCKED;
}
