#include "pk/pk_protocol.h"
#include <string.h>

/* CRC-16/CCITT-FALSE, poly 0x1021, init 0xFFFF (computed over hdr+payload) */
uint16_t pk_crc16(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xFFFFu;
    size_t i;
    for (i = 0; i < len; ++i) {
        crc ^= (uint16_t)data[i] << 8;
        uint8_t bit;
        for (bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u)
                                  : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static void hdr_to_bytes(const pk_hdr_t *h, uint8_t *b)
{
    b[0] = PK_FRAME_MAGIC0;
    b[1] = PK_FRAME_MAGIC1;
    b[2] = PK_PROTOCOL_VERSION;
    b[3] = h->cmd;
    b[4] = (uint8_t)(h->seq & 0xFFu);
    b[5] = (uint8_t)(h->seq >> 8);
    b[6] = (uint8_t)(h->len & 0xFFu);
    b[7] = (uint8_t)(h->len >> 8);
    b[8] = h->flags;
    b[9] = h->status;
}

static void bytes_to_hdr(const uint8_t *b, pk_hdr_t *h)
{
    h->magic[0] = b[0];
    h->magic[1] = b[1];
    h->ver   = b[2];
    h->cmd   = b[3];
    h->seq   = (uint16_t)(b[4] | ((uint16_t)b[5] << 8));
    h->len   = (uint16_t)(b[6] | ((uint16_t)b[7] << 8));
    h->flags = b[8];
    h->status = b[9];
}

void pk_hdr_init(pk_hdr_t *h, uint8_t cmd, uint16_t seq,
                 uint8_t flags, uint8_t status, uint16_t len)
{
    memset(h, 0, sizeof(*h));
    h->magic[0] = PK_FRAME_MAGIC0;
    h->magic[1] = PK_FRAME_MAGIC1;
    h->ver   = PK_PROTOCOL_VERSION;
    h->cmd   = cmd;
    h->seq   = seq;
    h->len   = len;
    h->flags = flags;
    h->status = status;
}

pk_status_t pk_frame_encode(uint8_t cmd, uint16_t seq, uint8_t flags,
                            uint8_t status, const uint8_t *payload,
                            uint16_t len, uint8_t *out, uint16_t cap,
                            uint16_t *out_len)
{
    pk_hdr_t h;
    uint16_t crc;
    uint32_t need;

    if (out == NULL || out_len == NULL) return PK_ERR_BAD_PARAM;
    if (len > PK_FRAME_MAX_PAYLOAD) return PK_ERR_SHORT;
    if (len > 0 && payload == NULL) return PK_ERR_BAD_PARAM;

    need = (uint32_t)PK_FRAME_HEADER_SIZE + len + PK_FRAME_CRC_SIZE;
    if (need > cap) return PK_ERR_SHORT;

    pk_hdr_init(&h, cmd, seq, flags, status, len);
    hdr_to_bytes(&h, out);
    if (len) memcpy(out + PK_FRAME_HEADER_SIZE, payload, len);

    crc = pk_crc16(out, (size_t)(PK_FRAME_HEADER_SIZE + len));
    out[PK_FRAME_HEADER_SIZE + len]     = (uint8_t)(crc & 0xFFu);
    out[PK_FRAME_HEADER_SIZE + len + 1] = (uint8_t)(crc >> 8);
    *out_len = (uint16_t)need;
    return PK_OK;
}

pk_status_t pk_frame_decode(const uint8_t *buf, uint16_t len, pk_hdr_t *hdr,
                            const uint8_t **payload, uint16_t *payload_len)
{
    uint16_t crc_got, crc_calc;
    uint32_t need;

    if (buf == NULL || hdr == NULL || payload == NULL || payload_len == NULL)
        return PK_ERR_BAD_PARAM;
    if (len < PK_FRAME_HEADER_SIZE + PK_FRAME_CRC_SIZE) return PK_ERR_SHORT;
    if (buf[0] != PK_FRAME_MAGIC0 || buf[1] != PK_FRAME_MAGIC1)
        return PK_ERR_MAGIC;
    if (buf[2] != PK_PROTOCOL_VERSION) return PK_ERR_VERSION;

    bytes_to_hdr(buf, hdr);
    if (hdr->len > PK_FRAME_MAX_PAYLOAD) return PK_ERR_SHORT;

    need = (uint32_t)PK_FRAME_HEADER_SIZE + hdr->len + PK_FRAME_CRC_SIZE;
    if (need > len) return PK_ERR_SHORT;

    crc_got  = (uint16_t)(buf[PK_FRAME_HEADER_SIZE + hdr->len] |
                          ((uint16_t)buf[PK_FRAME_HEADER_SIZE + hdr->len + 1] << 8));
    crc_calc = pk_crc16(buf, (size_t)(PK_FRAME_HEADER_SIZE + hdr->len));
    if (crc_got != crc_calc) return PK_ERR_CRC;

    *payload = buf + PK_FRAME_HEADER_SIZE;
    *payload_len = hdr->len;
    return PK_OK;
}

/*
 * Normalise a host-supplied domain to its registrable-looking hostname:
 *   - strips scheme, userinfo, port, path/query/fragment
 *   - lowercases ASCII
 *   - strips a trailing dot
 * NOTE: no IDNA/punycode conversion (documented limitation); non-ASCII is
 * rejected so we never silently mis-hash a domain.
 */
pk_status_t pk_domain_normalize(const char *in, char *out, size_t cap)
{
    const char *p, *start, *end;
    size_t n = 0;

    if (in == NULL || out == NULL || cap == 0) return PK_ERR_BAD_PARAM;
    p = in;
    while (*p == ' ' || *p == '\t') ++p;

    if (strncmp(p, "http://", 7) == 0)       p += 7;
    else if (strncmp(p, "https://", 8) == 0) p += 8;

    /* userinfo */
    {
        const char *slash = strchr(p, '/');
        const char *at = strchr(p, '@');
        if (at && (!slash || at < slash)) p = at + 1;
    }
    start = p;
    end = p;
    while (*end && *end != '/' && *end != '?' && *end != '#' && *end != ':') ++end;

    if (end == start) return PK_ERR_BAD_PARAM;
    for (p = start; p < end; ++p) {
        unsigned char c = (unsigned char)*p;
        if (c >= 0x80u) return PK_ERR_BAD_PARAM;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        if (n + 1 >= cap) return PK_ERR_BAD_PARAM;
        out[n++] = (char)c;
    }
    if (n > 1 && out[n - 1] == '.') --n;
    out[n] = '\0';
    return n ? PK_OK : PK_ERR_BAD_PARAM;
}

void pk_hdr_to_bytes(const pk_hdr_t *h, uint8_t out[PK_FRAME_HEADER_SIZE])
{
    hdr_to_bytes(h, out);
}

void pk_bytes_to_hdr(const uint8_t in[PK_FRAME_HEADER_SIZE], pk_hdr_t *h)
{
    bytes_to_hdr(in, h);
}

void pk_link_iv(const uint8_t base_iv[PK_GCM_IV_SIZE], uint16_t seq,
                uint8_t out[PK_GCM_IV_SIZE])
{
    uint8_t i;
    for (i = 0; i < PK_GCM_IV_SIZE; ++i) out[i] = base_iv[i];
    /* Fold the sequence number into the last 4 bytes (big-endian XOR). */
    out[8]  ^= (uint8_t)(seq >> 8);
    out[9]  ^= (uint8_t)(seq & 0xFFu);
    out[10] ^= (uint8_t)(seq >> 8);
    out[11] ^= (uint8_t)(seq & 0xFFu);
}
