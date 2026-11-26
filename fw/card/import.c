#include "fw/card/import.h"
#include "fw/card/vault.h"
#include "pk/pk_hw.h"
#include <string.h>

static pk_import_pkt_t s_pending;
static bool s_pending_valid;

static size_t bounded_strlen(const char *s, size_t max)
{
    size_t n = 0;
    while (n < max && s[n]) ++n;
    return n;
}

static bool validate(pk_import_pkt_t *p, size_t len)
{
    uint16_t crc;
    size_t body;

    if (len != sizeof(*p)) return false;
    if (p->magic != PK_IMPORT_MAGIC || p->size != sizeof(*p)) return false;

    body = (size_t)((uint8_t *)&p->crc - (uint8_t *)p);
    crc = pk_crc16((const uint8_t *)p, body);
    if (crc != p->crc) return false;

    p->domain[bounded_strlen(p->domain, PK_DOMAIN_MAX - 1u)] = '\0';
    p->tag[bounded_strlen(p->tag, PK_TAG_MAX - 1u)] = '\0';
    p->account[bounded_strlen(p->account, PK_ACCOUNT_NAME_MAX - 1u)] = '\0';
    p->password[bounded_strlen(p->password, PK_PASSWORD_MAX - 1u)] = '\0';

    return p->domain[0] && p->tag[0] && p->account[0] && p->password[0];
}

pk_status_t pk_import_take_pending(void)
{
    uint8_t raw[PK_IMPORT_RAM_SIZE];
    size_t len = 0;
    pk_status_t st;
    pk_import_pkt_t packet;

    if (s_pending_valid) return PK_OK;
    if (pk_hw_serial_pending() < sizeof(packet)) return PK_ERR_SHORT;

    st = pk_hw_serial_take(raw, sizeof(raw), &len);
    if (st != PK_OK) return st;

    memset(&packet, 0, sizeof(packet));
    memcpy(&packet, raw, len < sizeof(packet) ? len : sizeof(packet));
    pk_hw_zero(raw, sizeof(raw));

    if (!validate(&packet, len)) {
        pk_hw_zero(&packet, sizeof(packet));
        return PK_ERR_CRC;
    }

    s_pending = packet;
    s_pending_valid = true;
    pk_hw_zero(&packet, sizeof(packet));
    return PK_OK;
}

pk_status_t pk_import_info(pk_import_info_t *out)
{
    (void)pk_import_take_pending();
    if (!out) return PK_ERR_BAD_PARAM;
    memset(out, 0, sizeof(*out));
    out->present = s_pending_valid ? 1u : 0u;
    out->valid = s_pending_valid ? 1u : 0u;
    if (!s_pending_valid) return PK_ERR_NOT_FOUND;

    strncpy(out->domain, s_pending.domain, PK_DOMAIN_MAX - 1u);
    strncpy(out->tag, s_pending.tag, PK_TAG_MAX - 1u);
    strncpy(out->account, s_pending.account, PK_ACCOUNT_NAME_MAX - 1u);
    return PK_OK;
}

pk_status_t pk_import_commit(void)
{
    pk_put_req_t req;
    size_t pwlen;
    pk_status_t st;

    if (!s_pending_valid) return PK_ERR_NOT_FOUND;
    memset(&req, 0, sizeof(req));
    pwlen = strlen(s_pending.password);
    if (pwlen == 0u || pwlen > PK_PASSWORD_MAX) {
        pk_import_drop();
        return PK_ERR_BAD_PARAM;
    }

    strncpy(req.domain, s_pending.domain, PK_DOMAIN_MAX - 1u);
    strncpy(req.tag, s_pending.tag, PK_TAG_MAX - 1u);
    strncpy(req.account, s_pending.account, PK_ACCOUNT_NAME_MAX - 1u);
    req.length = (uint8_t)(pwlen < PK_GEN_DEFAULT_LEN ? PK_GEN_DEFAULT_LEN : pwlen);
    if (req.length > PK_PASSWORD_MAX) req.length = PK_PASSWORD_MAX;
    req.charset = PK_CHARSET_ALNUM | PK_CHARSET_SYMBOL;
    req.secret_len = (uint8_t)pwlen;
    memcpy(req.secret, s_pending.password, pwlen);

    st = pk_vault_put(&req);
    pk_import_drop();
    return st;
}

pk_status_t pk_import_drop(void)
{
    pk_hw_zero(&s_pending, sizeof(s_pending));
    s_pending_valid = false;
    return PK_OK;
}
