#ifndef PK_SERIAL_SIM_H
#define PK_SERIAL_SIM_H

#include <stdbool.h>
#include <stddef.h>

void   pk_hw_sim_set_serial_switch(bool enabled);
bool   pk_hw_sim_serial_feed(const uint8_t *data, size_t len);
void   pk_hw_sim_serial_reset(void);

#endif
