#ifndef PK_LAYOUTS_H
#define PK_LAYOUTS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "pk_status.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * HID reports carry *usage IDs* (physical key positions), not characters.
 * The host OS maps usage -> character using its own layout.  Therefore the
 * device must translate the desired ASCII character into the usage that the
 * *host's* layout will turn into that character.  That is what this table does.
 * It is pure table lookup -- no crypto on the MCU (req. 3 + req. 9).
 */
typedef enum {
    PK_LAYOUT_US = 0,
    PK_LAYOUT_UK = 1,
    PK_LAYOUT_DE = 2,   /* QWERTZ */
    PK_LAYOUT_FR = 3,   /* AZERTY */
    PK_LAYOUT_COUNT
} pk_layout_t;

#define PK_MOD_LCTRL   0x01u
#define PK_MOD_LSHIFT  0x02u
#define PK_MOD_LALT    0x04u
#define PK_MOD_LGUI    0x08u
#define PK_MOD_RCTRL   0x10u
#define PK_MOD_RSHIFT  0x20u
#define PK_MOD_RALT    0x40u  /* AltGr */
#define PK_MOD_RGUI    0x80u

typedef struct { uint8_t mods; uint8_t usage; } pk_key_t;

pk_layout_t  pk_layout_from_string(const char *s);
const char  *pk_layout_to_string(pk_layout_t l);
pk_status_t  pk_layout_map(pk_layout_t l, char c, bool caps_on, pk_key_t *out);

/* Render text into a sequence of 8-byte boot-keyboard reports (down + up). */
pk_status_t  pk_layout_render(pk_layout_t l, bool caps_on, const char *text,
                              uint8_t *reports, size_t report_cap,
                              size_t *report_count, size_t *unmapped);

#ifdef __cplusplus
}
#endif
#endif /* PK_LAYOUTS_H */
