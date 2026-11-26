#ifndef FW_MAIN_HID_H
#define FW_MAIN_HID_H

#include <stdbool.h>
#include <stdint.h>
#include "pk/pk_protocol.h"

void pk_hid_init(void);
void pk_hid_send(const uint8_t report[PK_HID_REPORT_SIZE]);

#endif
