#ifndef FW_MAIN_APP_H
#define FW_MAIN_APP_H
#include "pk/pk_status.h"
#include "pk/pk_protocol.h"
#include "pk/pk_layouts.h"

void         pk_app_main_init(void);
pk_status_t  pk_app_main_tick(void);
pk_layout_t  pk_app_main_layout(void);

#endif
