#ifndef PK_POLICY_H
#define PK_POLICY_H

#include <stdint.h>
#include <stdbool.h>
#include "pk_status.h"
#include "pk_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * PIN retry / brute-force state machine (req. 8).
 *
 * The authoritative failure counter is the ATECC608B monotonic counter
 * (SE_B Counter0, attached to SE_B_PIN_KEY with LimitedUse=1).  The MCU keeps
 * a mirror; any hw_counter > mirror means someone tried to roll back / glitch
 * the counter -> immediate tamper wipe.  Backoff is exponential and capped.
 */
typedef enum {
    PK_POLICY_IDLE = 0,
    PK_POLICY_CHALLENGE,
    PK_POLICY_BACKOFF,
    PK_POLICY_UNLOCKED,
    PK_POLICY_LOCKED
} pk_policy_state_t;

typedef struct {
    pk_policy_state_t state;
    uint8_t  max_fails;
    uint32_t base_delay_ms;
    uint32_t max_delay_ms;
    uint32_t fails;         /* mirror of SE_B Counter0 (lifetime, monotonic) */
    uint32_t fails_at_unlock; /* baseline for consecutive-failure budget     */
    uint32_t remaining;
    uint32_t delay_ms;
    uint32_t unlock_at_ms;
    bool     wipe_required; /* caller must invoke pk_se_tamper_wipe() */
} pk_pin_policy_t;

void        pk_pin_policy_init(pk_pin_policy_t *p, uint8_t max_fails,
                               uint32_t base_ms, uint32_t max_ms);
pk_status_t pk_pin_policy_begin(pk_pin_policy_t *p, uint32_t hw_counter,
                                uint32_t now_ms);
pk_status_t pk_pin_policy_submit(pk_pin_policy_t *p, bool pin_ok,
                                 uint32_t hw_counter, uint32_t now_ms);
pk_status_t pk_pin_policy_tick(pk_pin_policy_t *p, uint32_t now_ms);
bool        pk_pin_policy_is_unlocked(const pk_pin_policy_t *p);

#ifdef __cplusplus
}
#endif
#endif /* PK_POLICY_H */
