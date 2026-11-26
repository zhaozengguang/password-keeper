#ifndef PK_HW_H
#define PK_HW_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "pk_status.h"
#include "pk_config.h"
#include "pk_protocol.h"
#include "pk_layouts.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Everything below is a thin board shim.  Target: fw/shared/pk_hw_stm32.c.
 * Host tests: src/sim/pk_hw_sim.c.  No firmware logic touches registers. */

typedef enum {
    PK_UI_NONE = 0,
    PK_UI_UP,
    PK_UI_DOWN,
    PK_UI_OK,
    PK_UI_BACK,
    PK_UI_DIGIT,   /* ch = '0'..'9' */
    PK_UI_TYPE,    /* user pressed "type password" */
    PK_UI_TAMPER
} pk_ui_ev_t;

typedef struct { pk_ui_ev_t ev; char ch; } pk_ui_event_t;

void        pk_hw_board_init(bool main_board);
uint32_t    pk_hw_millis(void);
void        pk_hw_delay_ms(uint32_t ms);

bool        pk_hw_card_detect(void);
void        pk_hw_card_power(bool on);
bool        pk_hw_tamper(void);
void        pk_hw_led(bool on);

/* SPI link: main sends one encoded frame, card replies with one frame. */
pk_status_t pk_hw_link_exchange(const uint8_t *req, uint16_t req_len,
                                uint8_t *rsp, uint16_t rsp_cap,
                                uint16_t *rsp_len);
void        pk_hw_link_slave_poll(void);  /* card-side SPI slave service */

/* Activate the card-side link after boot/SE/vault initialization succeeds.
 * The main board's master interface is configured by pk_hw_board_init(). */
void        pk_hw_link_start(void);

/* SPI LED/OLED display + low-level SPI shims used by the target drivers */
void        pk_hw_display_clear(void);
void        pk_hw_display_text(const char *line1, const char *line2);
void        pk_hw_spi_display_write(const uint8_t *data, size_t len, bool is_data);
pk_status_t pk_hw_spi_link_transfer(const uint8_t *tx, uint16_t tx_len,
                                    uint8_t *rx, uint16_t *rx_len);

/* USB HID keyboard (output-only; no host-to-device control reports) */
void        pk_hw_hid_send(const uint8_t report[PK_HID_REPORT_SIZE]);

/* Physical layout selector: two onboard GPIOs, 00=us 01=uk 10=de 11=fr */
pk_layout_t pk_hw_layout_select(void);

/* Card non-volatile storage (external W25Q32 encrypted DB) */
pk_status_t pk_hw_flash_init(void);
void        pk_hw_flash_read(uint32_t off, void *buf, size_t len);
void        pk_hw_flash_write(uint32_t off, const void *buf, size_t len);

/* Serial account-tuple ingress. The switch gates receive operation. */
bool        pk_hw_serial_switch_enabled(void);
void        pk_hw_serial_set_enabled(bool enabled);
size_t      pk_hw_serial_pending(void);
pk_status_t pk_hw_serial_take(void *out, size_t cap, size_t *len);

void        pk_hw_ui_poll(pk_ui_event_t *ev);
void       *pk_hw_zero(void *p, size_t len);

#ifdef __cplusplus
}
#endif
#endif /* PK_HW_H */
