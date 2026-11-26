#ifndef PK_STATUS_H
#define PK_STATUS_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PK_OK = 0,
    PK_ERR_GENERIC,
    PK_ERR_BAD_PARAM,
    PK_ERR_SHORT,
    PK_ERR_MAGIC,
    PK_ERR_VERSION,
    PK_ERR_CRC,
    PK_ERR_SEQ,
    PK_ERR_NO_CARD,
    PK_ERR_AUTH,
    PK_ERR_NOT_PAIRED,
    PK_ERR_PIN_BAD,
    PK_ERR_PIN_LOCKED,
    PK_ERR_BACKOFF,
    PK_ERR_NOT_FOUND,
    PK_ERR_FULL,
    PK_ERR_SE,
    PK_ERR_TAMPER,
    PK_ERR_LAYOUT_UNKNOWN,
    PK_ERR_UNMAPPED_CHAR,
    PK_ERR_NOT_UNLOCKED,
    PK_ERR_SECUREBOOT,
    PK_ERR_COUNTER_DESYNC,
    PK_ERR_GCM_TAG
} pk_status_t;

const char *pk_status_str(pk_status_t s);

#ifdef __cplusplus
}
#endif
#endif /* PK_STATUS_H */
