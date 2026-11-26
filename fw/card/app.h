#ifndef FW_CARD_APP_H
#define FW_CARD_APP_H
#include <stdint.h>
#include <stdbool.h>
#include "pk/pk_status.h"

void        pk_app_card_init(void);
void        pk_link_slave_reset(void);
pk_status_t pk_app_card_handle_frame(const uint8_t *req, uint16_t req_len,
                                     uint8_t *rsp, uint16_t rsp_cap,
                                     uint16_t *rsp_len);
bool        pk_app_card_is_unlocked(void);

#endif
