#include "pk/pk_hw.h"
#include "pk/pk_config.h"
#include "pk_hw_sim.h"
#include "pk_se_sim.h"
#include "pk_serial_sim.h"
#include "fw/card/app.h"
#include <string.h>
#include <stdio.h>

#define SIM_FLASH_SIZE  PK_VAULT_FLASH_SIZE
#define SIM_UI_QUEUE    32u
#define SIM_HID_MAX     512u

static uint8_t  s_flash[SIM_FLASH_SIZE];
static uint32_t s_ms;
static bool     s_card_detect = true;
static bool     s_tamper;
static bool     s_led;
static char     s_line1[33];
static char     s_line2[33];
static uint8_t  s_hid[SIM_HID_MAX][PK_HID_REPORT_SIZE];
static size_t   s_hid_count;
static pk_ui_event_t s_ui[SIM_UI_QUEUE];
static size_t   s_ui_head, s_ui_tail, s_ui_count;
static pk_layout_t s_layout = PK_LAYOUT_US;   /* simulated DIP switch */
static uint32_t s_boot_delay = 300u;          /* simulated card SE/boot time */
static uint32_t s_card_ready_at = UINT32_MAX;

void pk_hw_sim_reset(void)
{
    memset(s_flash, 0, sizeof(s_flash));
    s_ms = 0;
    s_card_detect = true;
    s_tamper = false;
    s_led = false;
    memset(s_line1, 0, sizeof(s_line1));
    memset(s_line2, 0, sizeof(s_line2));
    memset(s_hid, 0, sizeof(s_hid));
    s_hid_count = 0;
    s_ui_head = s_ui_tail = s_ui_count = 0;
    s_layout = PK_LAYOUT_US;
    s_boot_delay = 300u;
    s_card_ready_at = UINT32_MAX;
    pk_hw_sim_serial_reset();
}

void pk_hw_sim_push_ui(pk_ui_event_t ev)
{
    if (s_ui_count >= SIM_UI_QUEUE) return;
    s_ui[s_ui_tail] = ev;
    s_ui_tail = (s_ui_tail + 1u) % SIM_UI_QUEUE;
    ++s_ui_count;
}

void pk_hw_sim_set_tamper(bool v) { s_tamper = v; }
void pk_hw_sim_set_card_detect(bool v) { s_card_detect = v; }
void pk_hw_sim_advance_ms(uint32_t ms) { s_ms += ms; }
void pk_hw_sim_set_layout(pk_layout_t layout)
{
    if (layout < PK_LAYOUT_COUNT) s_layout = layout;
}
pk_layout_t pk_hw_layout_select(void) { return s_layout; }

void pk_hw_sim_set_boot_delay(uint32_t ms) { s_boot_delay = ms; }
void pk_hw_sim_set_card_ready(bool ready)
{
    s_card_ready_at = ready ? s_ms : UINT32_MAX;
}

size_t pk_hw_sim_hid_count(void) { return s_hid_count; }
const uint8_t *pk_hw_sim_hid_report(size_t index)
{
    return index < s_hid_count ? s_hid[index] : NULL;
}
const char *pk_hw_sim_display_line1(void) { return s_line1; }
const char *pk_hw_sim_display_line2(void) { return s_line2; }

void pk_hw_board_init(bool main_board) { (void)main_board; }
uint32_t pk_hw_millis(void) { return s_ms; }
void pk_hw_delay_ms(uint32_t ms) { s_ms += ms; }
bool pk_hw_card_detect(void) { return s_card_detect; }
void pk_hw_card_power(bool on)
{
    if (on) s_card_ready_at = s_ms + s_boot_delay;
    else {
        pk_link_slave_reset();
        s_card_ready_at = UINT32_MAX;
    }
}
void pk_hw_link_start(void) { s_card_ready_at = s_ms; }
bool pk_hw_tamper(void) { return s_tamper; }
void pk_hw_led(bool on) { s_led = on; (void)s_led; }

void pk_hw_display_clear(void)
{
    memset(s_line1, 0, sizeof(s_line1));
    memset(s_line2, 0, sizeof(s_line2));
}

void pk_hw_display_text(const char *l1, const char *l2)
{
    if (l1) { strncpy(s_line1, l1, sizeof(s_line1) - 1u); s_line1[sizeof(s_line1)-1u] = '\0'; }
    if (l2) { strncpy(s_line2, l2, sizeof(s_line2) - 1u); s_line2[sizeof(s_line2)-1u] = '\0'; }
}

void pk_hw_hid_send(const uint8_t report[PK_HID_REPORT_SIZE])
{
    if (s_hid_count < SIM_HID_MAX) {
        memcpy(s_hid[s_hid_count], report, PK_HID_REPORT_SIZE);
        ++s_hid_count;
    }
}

pk_status_t pk_hw_flash_init(void) { return PK_OK; }

void pk_hw_flash_read(uint32_t off, void *buf, size_t len)
{
    if (!buf) return;
    if (off + len > sizeof(s_flash)) return;
    memcpy(buf, s_flash + off, len);
}

void pk_hw_flash_write(uint32_t off, const void *buf, size_t len)
{
    if (!buf) return;
    if (off + len > sizeof(s_flash)) return;
    memcpy(s_flash + off, buf, len);
}

void pk_hw_ui_poll(pk_ui_event_t *ev)
{
    if (ev == NULL) return;
    if (s_ui_count == 0u) { ev->ev = PK_UI_NONE; ev->ch = 0; return; }
    *ev = s_ui[s_ui_head];
    s_ui_head = (s_ui_head + 1u) % SIM_UI_QUEUE;
    --s_ui_count;
}

void *pk_hw_zero(void *p, size_t len)
{
    volatile uint8_t *v = (volatile uint8_t *)p;
    if (!v) return NULL;
    while (len--) *v++ = 0u;
    return p;
}

pk_status_t pk_hw_link_exchange(const uint8_t *req, uint16_t req_len,
                                uint8_t *rsp, uint16_t rsp_cap,
                                uint16_t *rsp_len)
{
    bool saved;
    pk_status_t st;
    uint8_t local[PK_FRAME_MAX_SIZE];
    uint16_t local_len = 0;

    if (!s_card_detect) return PK_ERR_NO_CARD;
    if (!req || !rsp || !rsp_len || rsp_cap > PK_FRAME_MAX_SIZE) return PK_ERR_BAD_PARAM;
    if (s_ms < s_card_ready_at) return PK_ERR_NO_CARD;

    saved = pk_se_sim_context();
    pk_se_sim_set_context(false);   /* card = SE_B */
    st = pk_app_card_handle_frame(req, req_len, local, (uint16_t)sizeof(local), &local_len);
    pk_se_sim_set_context(saved);   /* back to main = SE_A */

    if (st == PK_OK && local_len <= rsp_cap) {
        memcpy(rsp, local, local_len);
        *rsp_len = local_len;
        return PK_OK;
    }
    *rsp_len = 0;
    return (st == PK_OK) ? PK_ERR_SHORT : st;
}
