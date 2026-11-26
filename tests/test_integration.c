#include "test.h"
#include "pk/pk_status.h"
#include "pk/pk_hw.h"
#include "pk/pk_se.h"
#include "fw/main/link_master.h"
#include "pk_hw_sim.h"
#include "pk_se_sim.h"
#include "pk_serial_sim.h"
#include "fw/main/app.h"
#include "fw/card/app.h"
#include "fw/card/import.h"
#include <string.h>

static void fill_import_packet(pk_import_pkt_t *p, const char *domain,
                               const char *tag, const char *account,
                               const char *password)
{
    size_t body;
    memset(p, 0, sizeof(*p));
    p->magic = PK_IMPORT_MAGIC;
    p->size = (uint16_t)sizeof(*p);
    strncpy(p->domain, domain, PK_DOMAIN_MAX - 1u);
    strncpy(p->tag, tag, PK_TAG_MAX - 1u);
    strncpy(p->account, account, PK_ACCOUNT_NAME_MAX - 1u);
    strncpy(p->password, password, PK_PASSWORD_MAX - 1u);
    body = (size_t)((uint8_t *)&p->crc - (uint8_t *)p);
    p->crc = pk_crc16((const uint8_t *)p, body);
}

static void push(pk_ui_ev_t ev, char ch)
{
    pk_ui_event_t e;
    e.ev = ev;
    e.ch = ch;
    pk_hw_sim_push_ui(e);
}

static void enter_pin(const char *pin)
{
    size_t i;
    for (i = 0; i < strlen(pin); ++i) push(PK_UI_DIGIT, pin[i]);
    push(PK_UI_OK, 0);
}

static void run_events(size_t n)
{
    size_t i;
    for (i = 0; i < n; ++i) (void)pk_app_main_tick();
}

int main(void)
{
    size_t n, i, j, en, eb;
    uint32_t boot_start;
    pk_import_pkt_t tuple;
    pk_import_info_t info;
    uint8_t expected[20u * PK_HID_REPORT_SIZE];

    /* ---- happy path: plugin -> wait ready -> attest -> ECDH -> PIN -> type -- */
    pk_hw_sim_reset();
    pk_hw_sim_set_layout(PK_LAYOUT_DE);   /* physical selector on PC5/PC6 */
    pk_hw_sim_set_boot_delay(300u);       /* card initializes after power */
    pk_app_card_init();      /* SE_B context */
    pk_app_main_init();      /* SE_A context */
    CHECK(pk_app_main_layout() == PK_LAYOUT_DE);

    boot_start = pk_hw_millis();
    CHECK(pk_app_main_tick() == PK_OK);          /* attach + PIN_BEGIN */
    CHECK(pk_link_is_attached());
    CHECK((uint32_t)(pk_hw_millis() - boot_start) >= 300u);

    enter_pin("1234");
    run_events(5u);
    CHECK(pk_app_card_is_unlocked());
    CHECK(strlen(pk_hw_sim_display_line1()) > 0u);

    /* Multi-account UI flow:
       search mode -> domain -> account -> action -> generate -> next -> accept. */
    push(PK_UI_OK, 0);       /* search by domain */
    push(PK_UI_OK, 0);       /* accounts for the first domain */
    push(PK_UI_OK, 0);       /* choose the first account */
    push(PK_UI_TYPE, 0);     /* start password generation */
    push(PK_UI_UP, 0);       /* continue generating another candidate */
    push(PK_UI_OK, 0);       /* accept and type it */
    run_events(6u);
    n = pk_hw_sim_hid_count();
    CHECK(n > 0u);
    CHECK_EQ((int)(n % 2u), 0);
    for (i = 0; i + 1u < n; i += 2u) {
        const uint8_t *down = pk_hw_sim_hid_report(i);
        const uint8_t *up   = pk_hw_sim_hid_report(i + 1u);
        CHECK(down != NULL && up != NULL);
        if (down) {
            CHECK(down[2] != 0u);
            CHECK(down[0] == 0u || down[0] == PK_MOD_LSHIFT ||
                  down[0] == PK_MOD_RALT);
        }
        if (up) for (j = 0; j < PK_HID_REPORT_SIZE; ++j) CHECK_EQ(up[j], 0u);
    }

    /* ---- tamper input immediately locks the main board ------------------- */
    pk_hw_sim_set_tamper(true);
    CHECK(pk_app_main_tick() == PK_ERR_TAMPER);

    /* ---- brute-force: 10 bad PINs roll SE_B_MASTER via DeriveKey --------- */
    pk_hw_sim_reset();
    pk_app_card_init();
    pk_app_main_init();
    CHECK(pk_app_main_tick() == PK_OK);
    for (i = 0; i < PK_PIN_MAX_FAILS; ++i) {
        pk_hw_sim_advance_ms(PK_PIN_MAX_DELAY_MS + 1u);
        enter_pin("0000");
        run_events(5u);
    }
    pk_se_sim_set_context(false);
    CHECK(pk_se_is_wiped());
    pk_se_sim_set_context(true);

    /* ---- target 5-button PIN path: UP selects digit, OK appends, TYPE sends - */
    pk_hw_sim_reset();
    pk_app_card_init();
    pk_app_main_init();
    CHECK(pk_app_main_tick() == PK_OK);          /* attach + PIN_BEGIN */

    for (i = 0u; i < 4u; ++i) {
        push(PK_UI_UP, 0);                       /* digit = 1,2,3,4 */
        push(PK_UI_OK, 0);                       /* append */
    }
    push(PK_UI_TYPE, 0);                         /* submit PIN */
    run_events(9u);
    CHECK(pk_app_card_is_unlocked());

    /* Tag search: search mode -> tags -> accounts -> account action -> generate. */
    push(PK_UI_TYPE, 0);   /* tags */
    push(PK_UI_OK, 0);     /* search accounts using the first tag */
    push(PK_UI_OK, 0);     /* choose the account */
    push(PK_UI_TYPE, 0);   /* generate a password */
    run_events(4u);
    CHECK(strcmp(pk_hw_sim_display_line2(), "UP=NEW OK=SAVE") == 0);

    /* ---- serial import confirmation, encrypted storage and retrieval -------- */
    fill_import_packet(&tuple, "example.com", "serial",
                       "imported-user", "test123");
    pk_hw_sim_reset();
    pk_hw_sim_set_layout(PK_LAYOUT_US);
    pk_hw_sim_set_serial_switch(true);
    CHECK(pk_hw_sim_serial_feed((const uint8_t *)&tuple, sizeof(tuple)));
    pk_hw_zero(&tuple, sizeof(tuple));
    pk_app_card_init();
    pk_app_main_init();
    CHECK(pk_app_main_tick() == PK_OK);
    enter_pin("1234");
    run_events(5u);
    CHECK(pk_app_main_tick() == PK_OK);
    CHECK(strcmp(pk_hw_sim_display_line1(), "serial") == 0);
    CHECK(strcmp(pk_hw_sim_display_line2(), "O=UPSET B=DROP") == 0);

    push(PK_UI_OK, 0);
    run_events(1u);
    CHECK(strcmp(pk_hw_sim_display_line1(), "SEARCH") == 0);
    CHECK_EQ(pk_hw_serial_pending(), 0);
    CHECK_EQ((int)pk_app_card_is_unlocked(), 1);

    push(PK_UI_OK, 0);   /* domains */
    push(PK_UI_OK, 0);   /* example.com accounts */
    push(PK_UI_DOWN, 0); /* admin */
    push(PK_UI_DOWN, 0); /* serial */
    push(PK_UI_OK, 0);   /* account action */
    push(PK_UI_OK, 0);   /* use imported password */
    run_events(6u);

    CHECK(pk_layout_render(PK_LAYOUT_US, false, "test123", expected,
                           sizeof(expected) / PK_HID_REPORT_SIZE,
                           &en, &eb) == PK_OK);
    CHECK_EQ(en, pk_hw_sim_hid_count());
    for (i = 0u; i < en; ++i)
        CHECK_EQ(memcmp(pk_hw_sim_hid_report(i),
                        expected + (i * PK_HID_REPORT_SIZE),
                        PK_HID_REPORT_SIZE), 0);

    /* ---- unaccepted serial tuple must be dropped and remain only in RAM ---- */
    fill_import_packet(&tuple, "test.example", "drop",
                       "temp-user", "not-persisted");
    pk_hw_sim_reset();
    pk_hw_sim_set_serial_switch(true);
    CHECK(pk_hw_sim_serial_feed((const uint8_t *)&tuple, sizeof(tuple)));
    pk_hw_zero(&tuple, sizeof(tuple));
    pk_app_card_init();
    pk_app_main_init();
    CHECK(pk_app_main_tick() == PK_OK);
    enter_pin("1234");
    run_events(5u);
    CHECK(pk_app_main_tick() == PK_OK);
    CHECK(strcmp(pk_hw_sim_display_line1(), "drop") == 0);

    push(PK_UI_BACK, 0);   /* drop staged tuple */
    run_events(1u);
    CHECK(strcmp(pk_hw_sim_display_line1(), "SEARCH") == 0);
    CHECK_EQ(pk_hw_serial_pending(), 0);
    pk_se_sim_set_context(false);
    memset(&info, 0, sizeof(info));
    CHECK_EQ((int)pk_import_info(&info), (int)PK_ERR_NOT_FOUND);
    CHECK_EQ((int)info.present, 0);
    pk_se_sim_set_context(true);

    /* ---- physical serial switch off: ingress must reject bytes -------------- */
    fill_import_packet(&tuple, "evil.example", "sneak", "unauth", "nope1234");
    pk_hw_sim_reset();
    pk_hw_sim_set_serial_switch(false);
    CHECK(!pk_hw_sim_serial_feed((const uint8_t *)&tuple, sizeof(tuple)));
    CHECK_EQ(pk_hw_serial_pending(), 0);
    pk_hw_zero(&tuple, sizeof(tuple));

    /* ---- card that never becomes ready must time out and stay detached ------ */
    pk_hw_sim_reset();
    pk_hw_sim_set_boot_delay(PK_CARD_BOOT_TIMEOUT_MS + 1000u);
    pk_app_card_init();
    pk_app_main_init();
    CHECK(pk_app_main_tick() == PK_ERR_NO_CARD);
    CHECK(!pk_link_is_attached());
    CHECK(strcmp(pk_hw_sim_display_line1(), "CARD FAIL") == 0);

    TEST_DONE();
}
