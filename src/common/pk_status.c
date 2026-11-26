#include "pk/pk_status.h"
#include <stddef.h>

const char *pk_status_str(pk_status_t s)
{
    static const char *const names[] = {
        "OK", "GENERIC", "BAD_PARAM", "SHORT", "MAGIC", "VERSION",
        "CRC", "SEQ", "NO_CARD", "AUTH", "NOT_PAIRED", "PIN_BAD",
        "PIN_LOCKED", "BACKOFF", "NOT_FOUND", "FULL", "SE", "TAMPER",
        "LAYOUT_UNKNOWN", "UNMAPPED_CHAR", "NOT_UNLOCKED", "SECUREBOOT",
        "COUNTER_DESYNC", "GCM_TAG"
    };
    if ((size_t)s >= sizeof(names) / sizeof(names[0])) {
        return "UNKNOWN";
    }
    return names[(size_t)s];
}
