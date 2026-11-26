#ifndef FW_CARD_PIN_H
#define FW_CARD_PIN_H
#include <stdbool.h>
#include "pk/pk_status.h"
#include "pk/pk_protocol.h"

void        pk_pin_init(void);
pk_status_t pk_pin_begin(pk_pin_begin_rsp_t *out);
pk_status_t pk_pin_verify(const pk_pin_verify_req_t *req, pk_pin_verify_rsp_t *out);
bool        pk_pin_is_unlocked(void);
void        pk_pin_lock(void);

#endif
