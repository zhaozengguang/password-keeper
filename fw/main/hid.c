#include "fw/main/hid.h"
#include "tusb.h"

/*
 * Output-only boot keyboard.  There is deliberately no vendor collection, no
 * Feature Report and no SET_REPORT callback: the host cannot send control data
 * to the device (requirement 10).
 */
static const uint8_t desc_hid_report[] = {
    0x05,0x01, 0x09,0x06, 0xA1,0x01,        /* Generic Desktop, Keyboard */
      0x85,0x01,                            /* Report ID 1 */
      0x05,0x07, 0x19,0xE0, 0x29,0xE7,      /* Keyboard modifiers */
      0x15,0x00, 0x25,0x01, 0x75,0x01, 0x95,0x08, 0x81,0x02,
      0x95,0x01, 0x75,0x08, 0x81,0x01,      /* reserved */
      0x95,0x06, 0x75,0x08, 0x15,0x00, 0x26,0xFF,0x00,
      0x05,0x07, 0x19,0x00, 0x2A,0xFF,0x00, 0x81,0x00,
    0xC0
};

void pk_hid_init(void)
{
    tud_init(0u);
}

void pk_hid_send(const uint8_t report[PK_HID_REPORT_SIZE])
{
    tud_hid_report(1u, report, PK_HID_REPORT_SIZE);
}

uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance)
{
    (void)instance;
    return desc_hid_report;
}

/* TinyUSB requires these callbacks.  The report descriptor intentionally does
 * not expose host-to-device reports, so any request is ignored. */
uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id,
                               hid_report_type_t report_type,
                               uint8_t *buffer, uint16_t reqlen)
{
    (void)instance; (void)report_id; (void)report_type;
    (void)buffer; (void)reqlen;
    return 0u;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id,
                           hid_report_type_t report_type,
                           uint8_t const *buffer, uint16_t bufsize)
{
    (void)instance; (void)report_id; (void)report_type;
    (void)buffer; (void)bufsize;
}
