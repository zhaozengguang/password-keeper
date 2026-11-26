#include "test.h"
#include "pk/pk_protocol.h"
#include <string.h>

int main(void)
{
    uint8_t buf[PK_FRAME_MAX_SIZE];
    uint8_t payload[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    uint16_t len = 0;
    pk_hdr_t h;
    const uint8_t *p = NULL;
    uint16_t plen = 0;
    char dom[64];
    uint8_t iv1[PK_GCM_IV_SIZE], iv2[PK_GCM_IV_SIZE], base[PK_GCM_IV_SIZE];

    CHECK(pk_frame_encode(PK_CMD_HELLO, 7u, PK_FLAG_NONE, PK_OK,
                          payload, sizeof(payload), buf, sizeof(buf), &len) == PK_OK);
    CHECK_EQ(len, PK_FRAME_HEADER_SIZE + 8u + PK_FRAME_CRC_SIZE);
    CHECK(pk_frame_decode(buf, len, &h, &p, &plen) == PK_OK);
    CHECK_EQ(h.cmd, PK_CMD_HELLO);
    CHECK_EQ(h.seq, 7u);
    CHECK_EQ(h.len, 8u);
    CHECK_EQ(plen, 8u);
    CHECK_EQ(memcmp(p, payload, 8u), 0);

    /* CRC corruption is detected */
    buf[PK_FRAME_HEADER_SIZE + 3u] ^= 0x40u;
    CHECK(pk_frame_decode(buf, len, &h, &p, &plen) == PK_ERR_CRC);
    buf[PK_FRAME_HEADER_SIZE + 3u] ^= 0x40u;

    buf[0] = 0x00u;
    CHECK(pk_frame_decode(buf, len, &h, &p, &plen) == PK_ERR_MAGIC);
    CHECK(pk_frame_decode(buf, 3u, &h, &p, &plen) == PK_ERR_SHORT);
    CHECK(pk_frame_encode(PK_CMD_HELLO, 1u, 0u, 0u, payload,
                          PK_FRAME_MAX_PAYLOAD + 1u, buf, sizeof(buf), &len) == PK_ERR_SHORT);

    /* Per-sequence IV is deterministic but never reused across seq */
    memset(base, 0xA5u, sizeof(base));
    pk_link_iv(base, 1u, iv1);
    pk_link_iv(base, 2u, iv2);
    CHECK(memcmp(iv1, iv2, sizeof(iv1)) != 0);

    CHECK(pk_domain_normalize("https://User@Example.COM:443/login?q=1",
                              dom, sizeof(dom)) == PK_OK);
    CHECK_EQ(strcmp(dom, "example.com"), 0);
    CHECK(pk_domain_normalize("GitHub.COM.", dom, sizeof(dom)) == PK_OK);
    CHECK_EQ(strcmp(dom, "github.com"), 0);
    CHECK(pk_domain_normalize("", dom, sizeof(dom)) == PK_ERR_BAD_PARAM);
    CHECK(pk_domain_normalize("h\xC3\xA4llo.de", dom, sizeof(dom)) == PK_ERR_BAD_PARAM);

    TEST_DONE();
}
