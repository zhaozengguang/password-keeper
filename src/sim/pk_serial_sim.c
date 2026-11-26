#include "pk/pk_hw.h"
#include "pk/pk_config.h"
#include "pk_serial_sim.h"
#include <string.h>

static uint8_t s_import_ram[PK_IMPORT_RAM_SIZE];
static size_t  s_import_len;
static bool    s_switch_enabled;

void pk_hw_sim_set_serial_switch(bool enabled)
{
    s_switch_enabled = enabled;
}

bool pk_hw_sim_serial_feed(const uint8_t *data, size_t len)
{
    size_t i;

    if (!s_switch_enabled || !data) return false;
    for (i = 0; i < len && s_import_len < sizeof(s_import_ram); ++i)
        s_import_ram[s_import_len++] = data[i];
    return i == len;
}

void pk_hw_sim_serial_reset(void)
{
    memset(s_import_ram, 0, sizeof(s_import_ram));
    s_import_len = 0;
}

bool pk_hw_serial_switch_enabled(void) { return s_switch_enabled; }
void pk_hw_serial_set_enabled(bool enabled) { s_switch_enabled = enabled; }
size_t pk_hw_serial_pending(void) { return s_import_len; }

pk_status_t pk_hw_serial_take(void *out, size_t cap, size_t *len)
{
    size_t n;

    if (!out || !len) return PK_ERR_BAD_PARAM;
    n = s_import_len;
    if (n == 0u) { *len = 0u; return PK_ERR_NOT_FOUND; }
    if (n > cap) n = cap;
    memcpy(out, s_import_ram, n);
    memset(s_import_ram, 0, sizeof(s_import_ram));
    s_import_len = 0u;
    *len = n;
    return PK_OK;
}
