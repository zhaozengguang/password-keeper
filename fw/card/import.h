#ifndef FW_CARD_IMPORT_H
#define FW_CARD_IMPORT_H

#include "pk/pk_status.h"
#include "pk/pk_protocol.h"

/* Moves a complete raw tuple from the noinit serial RAM area to RAM staging. */
pk_status_t pk_import_take_pending(void);
pk_status_t pk_import_info(pk_import_info_t *out);
pk_status_t pk_import_commit(void);
pk_status_t pk_import_drop(void);

#endif
