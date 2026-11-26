#include "test.h"
#include "pk/pk_policy.h"

int main(void)
{
    pk_pin_policy_t p;

    /* Correct PIN unlocks and keeps the retry budget full */
    pk_pin_policy_init(&p, 3u, 100u, 1000u);
    CHECK(pk_pin_policy_begin(&p, 0u, 0u) == PK_OK);
    CHECK_EQ(p.remaining, 3u);
    CHECK(pk_pin_policy_submit(&p, true, 0u, 0u) == PK_OK);
    CHECK(pk_pin_policy_is_unlocked(&p));
    CHECK_EQ(p.remaining, 3u);

    /* Three wrong PINs with exponential backoff then lockout + wipe */
    pk_pin_policy_init(&p, 3u, 100u, 1000u);
    CHECK(pk_pin_policy_begin(&p, 0u, 0u) == PK_OK);
    CHECK(pk_pin_policy_submit(&p, false, 1u, 0u) == PK_ERR_PIN_BAD);
    CHECK_EQ(p.remaining, 2u);
    CHECK_EQ(p.delay_ms, 100u);
    CHECK(pk_pin_policy_tick(&p, 50u) == PK_ERR_BACKOFF);
    CHECK(pk_pin_policy_tick(&p, 100u) == PK_OK);

    CHECK(pk_pin_policy_begin(&p, 1u, 100u) == PK_OK);
    CHECK(pk_pin_policy_submit(&p, false, 2u, 100u) == PK_ERR_PIN_BAD);
    CHECK_EQ(p.remaining, 1u);
    CHECK_EQ(p.delay_ms, 200u);

    CHECK(pk_pin_policy_begin(&p, 2u, 400u) == PK_OK);
    CHECK(pk_pin_policy_submit(&p, false, 3u, 400u) == PK_ERR_PIN_LOCKED);
    CHECK(p.wipe_required == true);
    CHECK_EQ(p.remaining, 0u);

    /* Counter rollback / extra attempts -> tamper wipe */
    pk_pin_policy_init(&p, 3u, 100u, 1000u);
    CHECK(pk_pin_policy_begin(&p, 9u, 0u) == PK_ERR_COUNTER_DESYNC);
    CHECK(p.wipe_required == true);

    /* Success refreshes the consecutive-failure baseline */
    pk_pin_policy_init(&p, 3u, 100u, 1000u);
    CHECK(pk_pin_policy_begin(&p, 5u, 0u) == PK_ERR_COUNTER_DESYNC);
    pk_pin_policy_init(&p, 3u, 100u, 1000u);
    CHECK(pk_pin_policy_begin(&p, 0u, 0u) == PK_OK);
    CHECK(pk_pin_policy_submit(&p, true, 0u, 0u) == PK_OK);
    CHECK(pk_pin_policy_submit(&p, false, 1u, 0u) == PK_ERR_PIN_BAD);
    CHECK_EQ(p.remaining, 2u);

    TEST_DONE();
}
