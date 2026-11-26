#include "fw/main/link_master.h"
#include "pk/pk_se.h"
#include "pk/pk_hw.h"
#include "pk/pk_slots.h"
#include <string.h>

static uint16_t s_seq = PK_SEQ_INITIAL;
static bool     s_enc;
static bool     s_attached;
static uint8_t  s_base_iv[PK_GCM_IV_SIZE];
static uint8_t  s_pin_nonce[PK_NONCE_SIZE];

static void reset_link_state(void)
{
    s_seq = PK_SEQ_INITIAL;
    s_enc = false;
    s_attached = false;
    pk_hw_zero(s_base_iv, sizeof(s_base_iv));
    pk_hw_zero(s_pin_nonce, sizeof(s_pin_nonce));
}

/*
 * One request/response transaction.  All crypto is delegated to SE_A via
 * pk_se_*(); the MCU only assembles bytes and checks sequence numbers.
 */
static pk_status_t exchange(uint8_t cmd, const uint8_t *plain, uint16_t plen,
                            uint8_t *out, uint16_t cap, uint16_t *olen)
{
    uint8_t frame[PK_FRAME_MAX_SIZE];
    uint8_t rsp[PK_FRAME_MAX_SIZE];
    uint8_t ct[PK_FRAME_MAX_PAYLOAD];
    uint8_t tag[PK_GCM_TAG_SIZE];
    uint8_t dec[PK_FRAME_MAX_PAYLOAD];
    uint8_t iv[PK_GCM_IV_SIZE];
    uint8_t aad[PK_FRAME_HEADER_SIZE];
    pk_hdr_t h, rh;
    const uint8_t *rp;
    uint16_t seq, wire_len, flen, rlen = 0, rplen, clen, plain_len = 0;
    uint16_t crc;
    pk_status_t st;
    bool ok = false;

    if (!out || !olen) return PK_ERR_BAD_PARAM;
    if (plen > PK_FRAME_MAX_PAYLOAD) return PK_ERR_SHORT;
    if (plen && !plain) return PK_ERR_BAD_PARAM;

    seq = s_seq++;
    wire_len = s_enc ? (uint16_t)(plen + PK_GCM_TAG_SIZE) : plen;
    pk_hdr_init(&h, cmd, seq, s_enc ? PK_FLAG_ENC : PK_FLAG_NONE, PK_OK, wire_len);
    pk_hdr_to_bytes(&h, aad);
    memcpy(frame, aad, PK_FRAME_HEADER_SIZE);

    if (s_enc) {
        pk_link_iv(s_base_iv, seq, iv);
        st = pk_se_gcm_encrypt(PK_SE_SESSION_SLOT(true), aad, sizeof(aad),
                               iv, plain, plen, ct, tag);
        if (st != PK_OK) return st;
        memcpy(frame + PK_FRAME_HEADER_SIZE, ct, plen);
        memcpy(frame + PK_FRAME_HEADER_SIZE + plen, tag, PK_GCM_TAG_SIZE);
    } else if (plen) {
        memcpy(frame + PK_FRAME_HEADER_SIZE, plain, plen);
    }

    crc = pk_crc16(frame, (size_t)(PK_FRAME_HEADER_SIZE + wire_len));
    frame[PK_FRAME_HEADER_SIZE + wire_len]     = (uint8_t)(crc & 0xFFu);
    frame[PK_FRAME_HEADER_SIZE + wire_len + 1] = (uint8_t)(crc >> 8);
    flen = (uint16_t)(PK_FRAME_HEADER_SIZE + wire_len + PK_FRAME_CRC_SIZE);

    st = pk_hw_link_exchange(frame, flen, rsp, (uint16_t)sizeof(rsp), &rlen);
    if (st != PK_OK) return st;

    st = pk_frame_decode(rsp, rlen, &rh, &rp, &rplen);
    if (st != PK_OK) return st;
    if (rh.seq != seq) return PK_ERR_SEQ;
    if (!(rh.flags & PK_FLAG_RSP)) return PK_ERR_GENERIC;

    if (rh.flags & PK_FLAG_ENC) {
        if (!s_enc || rplen < PK_GCM_TAG_SIZE) return PK_ERR_GCM_TAG;
        clen = (uint16_t)(rplen - PK_GCM_TAG_SIZE);
        pk_hdr_to_bytes(&rh, aad);
        pk_link_iv(s_base_iv, rh.seq, iv);
        st = pk_se_gcm_decrypt(PK_SE_SESSION_SLOT(true), aad, sizeof(aad),
                               iv, rp, clen, rp + clen, dec, &ok);
        if (st != PK_OK) return st;
        if (!ok) return PK_ERR_GCM_TAG;
        plain_len = clen;
        if (plain_len > cap) return PK_ERR_SHORT;
        memcpy(out, dec, plain_len);
    } else {
        plain_len = rplen;
        if (plain_len > cap) return PK_ERR_SHORT;
        memcpy(out, rp, plain_len);
    }

    *olen = plain_len;
    return (pk_status_t)rh.status;
}

static void attestation_digest(const uint8_t challenge[PK_NONCE_SIZE],
                               const uint8_t fw_digest[PK_DIGEST_SIZE],
                               const uint8_t serial[9],
                               uint8_t out[PK_DIGEST_SIZE])
{
    uint8_t buf[PK_NONCE_SIZE + PK_DIGEST_SIZE + 9u];
    memcpy(buf, challenge, PK_NONCE_SIZE);
    memcpy(buf + PK_NONCE_SIZE, fw_digest, PK_DIGEST_SIZE);
    memcpy(buf + PK_NONCE_SIZE + PK_DIGEST_SIZE, serial, 9u);
    (void)pk_se_sha256(buf, sizeof(buf), out);
}

pk_status_t pk_link_attach(void)
{
    uint8_t plain[PK_FRAME_MAX_PAYLOAD];
    uint16_t plen = 0;
    pk_hello_rsp_t hello;
    pk_attest_req_t areq;
    pk_attest_rsp_t arsp;
    pk_ecdh_req_t ereq;
    pk_ecdh_rsp_t ersp;
    uint8_t challenge[PK_NONCE_SIZE];
    uint8_t digest[PK_DIGEST_SIZE];
    uint8_t pinned[PK_DIGEST_SIZE];
    uint8_t rnd[PK_NONCE_SIZE];
    uint8_t pms[PK_DIGEST_SIZE];
    uint8_t kdf_out[PK_DIGEST_SIZE];
    uint8_t kdf_nonce[PK_NONCE_SIZE];
    pk_status_t st = PK_ERR_NO_CARD;
    uint32_t started;
    bool ok = false;

    if (!pk_hw_card_detect()) return PK_ERR_NO_CARD;

    /* Cold-start the card from the master rail.  A known off interval is
     * required because the card has no independent supply regulator. */
    pk_hw_card_power(false);
    reset_link_state();
    pk_hw_delay_ms(PK_CARD_POWER_OFF_MS);

    pk_hw_card_power(true);
    pk_hw_delay_ms(PK_CARD_POWER_STABLE_MS);
    started = pk_hw_millis();

    /* Poll HELLO until the card firmware has completed its own initialization.
     * The card treats HELLO as an idempotent pre-session reset, so repeated
     * probes do not desynchronize either sequence counter. */
    for (;;) {
        if (pk_hw_tamper()) {
            pk_link_detach();
            return PK_ERR_TAMPER;
        }
        if (!pk_hw_card_detect()) {
            reset_link_state();
            return PK_ERR_NO_CARD;
        }

        reset_link_state();
        plen = 0;
        st = exchange(PK_CMD_HELLO, NULL, 0, plain, sizeof(plain), &plen);
        if (st == PK_OK) {
            if (plen < sizeof(hello)) st = PK_ERR_SHORT;
            else memcpy(&hello, plain, sizeof(hello));
            break;
        }

        if ((uint32_t)(pk_hw_millis() - started) >= PK_CARD_BOOT_TIMEOUT_MS)
            break;
        pk_hw_delay_ms(PK_CARD_BOOT_POLL_MS);
    }

    if (st != PK_OK) {
        pk_link_detach();
        return st;
    }

    /* A genuine card has both ATECC608 zones locked and has passed secure boot. */
    if (!hello.cfg_locked || !hello.data_locked) {
        pk_link_detach();
        return PK_ERR_AUTH;
    }

    if (pk_se_random(challenge) != PK_OK) return PK_ERR_SE;
    attestation_digest(challenge, hello.fw_digest, hello.serial, digest);
    memcpy(areq.challenge, challenge, PK_NONCE_SIZE);

    st = exchange(PK_CMD_ATTEST, (const uint8_t *)&areq, (uint16_t)sizeof(areq),
                  plain, sizeof(plain), &plen);
    if (st != PK_OK) return st;
    if (plen < sizeof(arsp)) return PK_ERR_SHORT;
    memcpy(&arsp, plain, sizeof(arsp));

    /* ECDSA verification happens INSIDE SE_A -> no crypto stack on the MCU. */
    st = pk_se_verify_stored(SE_A_CA_PUBKEY, digest, arsp.sig, &ok);
    if (st != PK_OK) return st;
    if (!ok) return PK_ERR_AUTH;

    /* Also pin the card firmware digest (anti-downgrade / anti-clone). */
    if (pk_se_read_encrypted(SE_A_CARD_DIGEST, pinned, sizeof(pinned)) != PK_OK)
        return PK_ERR_SE;
    if (memcmp(pinned, arsp.fw_digest, PK_DIGEST_SIZE) != 0) return PK_ERR_AUTH;

    /* ECDH + HKDF: session key is derived inside BOTH secure elements and
     * never appears on either MCU's RAM or on the SPI bus. */
    if (pk_se_genkey(SE_A_ECDH, ereq.pubkey) != PK_OK) return PK_ERR_SE;
    if (pk_se_random(rnd) != PK_OK) return PK_ERR_SE;
    memcpy(s_base_iv, rnd, PK_GCM_IV_SIZE);
    memcpy(ereq.iv, s_base_iv, PK_GCM_IV_SIZE);

    st = exchange(PK_CMD_ECDH, (const uint8_t *)&ereq, (uint16_t)sizeof(ereq),
                  plain, sizeof(plain), &plen);
    if (st != PK_OK) return st;
    if (plen < sizeof(ersp)) return PK_ERR_SHORT;
    memcpy(&ersp, plain, sizeof(ersp));

    if (pk_se_ecdh(SE_A_ECDH, ersp.pubkey, pms) != PK_OK) return PK_ERR_SE;
    if (pk_se_kdf_hkdf(SE_A_ECDH, SE_A_SESSION,
                       (const uint8_t *)PK_SESSION_INFO, strlen(PK_SESSION_INFO),
                       kdf_out, kdf_nonce) != PK_OK) return PK_ERR_SE;
    pk_hw_zero(pms, sizeof(pms));
    pk_hw_zero(kdf_out, sizeof(kdf_out));
    (void)ersp.kdf_nonce;

    {
        uint32_t session_count = 0;
        (void)pk_se_counter_increment(PK_COUNTER_SESSION, &session_count);
    }
    s_enc = true;
    s_attached = true;
    return PK_OK;
}

pk_status_t pk_link_pin_begin(uint32_t *remaining)
{
    uint8_t plain[PK_FRAME_MAX_PAYLOAD];
    uint16_t plen = 0;
    pk_pin_begin_rsp_t r;
    pk_status_t st = exchange(PK_CMD_PIN_BEGIN, NULL, 0, plain, sizeof(plain), &plen);

    if (plen >= sizeof(r)) {
        memcpy(&r, plain, sizeof(r));
        memcpy(s_pin_nonce, r.nonce, PK_NONCE_SIZE);
        if (remaining) *remaining = r.remaining;
    } else if (remaining) {
        *remaining = 0;
    }
    (void)s_pin_nonce;
    return st;
}

pk_status_t pk_link_pin_verify(const char *pin, pk_pin_verify_rsp_t *out)
{
    pk_pin_verify_req_t req;
    uint8_t plain[PK_FRAME_MAX_PAYLOAD];
    uint16_t plen = 0;
    pk_status_t st;

    memset(&req, 0, sizeof(req));
    if (pin) strncpy(req.pin, pin, PK_PIN_MAX);
    st = exchange(PK_CMD_PIN_VERIFY, (const uint8_t *)&req,
                  (uint16_t)sizeof(req), plain, sizeof(plain), &plen);
    if (out) {
        memset(out, 0, sizeof(*out));
        if (plen >= sizeof(*out)) memcpy(out, plain, sizeof(*out));
    }
    pk_hw_zero(&req, sizeof(req));
    return st;
}

static pk_status_t list_req(uint8_t cmd,uint16_t offset,uint16_t count,
                            void *out,size_t out_size)
{
    pk_list_req_t req; uint8_t plain[PK_FRAME_MAX_PAYLOAD]; uint16_t plen=0; pk_status_t st;
    memset(&req,0,sizeof(req)); req.offset=offset; req.count=count;
    st=exchange(cmd,(const uint8_t*)&req,(uint16_t)sizeof(req),plain,sizeof(plain),&plen);
    if(out){memset(out,0,out_size); if(plen==out_size)memcpy(out,plain,out_size);} return st;
}

pk_status_t pk_link_domains(uint16_t offset,uint16_t count,pk_domain_list_rsp_t *out)
{ return list_req(PK_CMD_LIST,offset,count,out,sizeof(*out)); }
pk_status_t pk_link_tags(uint16_t offset,uint16_t count,pk_tag_list_rsp_t *out)
{ return list_req(PK_CMD_TAGS,offset,count,out,sizeof(*out)); }

pk_status_t pk_link_accounts(const char *domain,uint16_t offset,uint16_t count,
                             pk_account_list_rsp_t *out)
{
    pk_account_list_req_t req; uint8_t plain[PK_FRAME_MAX_PAYLOAD]; uint16_t plen=0; pk_status_t st;
    memset(&req,0,sizeof(req)); if(domain)strncpy(req.domain,domain,PK_DOMAIN_MAX-1u);
    req.offset=offset; req.count=count;
    st=exchange(PK_CMD_ACCOUNTS,(const uint8_t*)&req,(uint16_t)sizeof(req),plain,sizeof(plain),&plen);
    if(out){memset(out,0,sizeof(*out)); if(plen==sizeof(*out))memcpy(out,plain,sizeof(*out));} return st;
}

pk_status_t pk_link_search(const char *query,uint16_t offset,uint16_t count,
                           pk_account_list_rsp_t *out)
{
    pk_search_req_t req; uint8_t plain[PK_FRAME_MAX_PAYLOAD]; uint16_t plen=0; pk_status_t st;
    memset(&req,0,sizeof(req)); if(query)strncpy(req.query,query,PK_DOMAIN_MAX-1u);
    req.offset=offset; req.count=count;
    st=exchange(PK_CMD_SEARCH,(const uint8_t*)&req,(uint16_t)sizeof(req),plain,sizeof(plain),&plen);
    if(out){memset(out,0,sizeof(*out)); if(plen==sizeof(*out))memcpy(out,plain,sizeof(*out));} return st;
}

pk_status_t pk_link_get_password(const char *domain,const char *tag,pk_password_rsp_t *out)
{
    pk_account_key_t req; uint8_t plain[PK_FRAME_MAX_PAYLOAD]; uint16_t plen=0; pk_status_t st;
    memset(&req,0,sizeof(req)); if(domain)strncpy(req.domain,domain,PK_DOMAIN_MAX-1u);
    if(tag)strncpy(req.tag,tag,PK_TAG_MAX-1u);
    st=exchange(PK_CMD_LOOKUP,(const uint8_t*)&req,(uint16_t)sizeof(req),plain,sizeof(plain),&plen);
    if(out){memset(out,0,sizeof(*out)); if(plen>=sizeof(*out))memcpy(out,plain,sizeof(*out));} return st;
}

pk_status_t pk_link_generate_begin(const char *domain,const char *tag,pk_gen_rsp_t *out)
{
    pk_account_key_t req; uint8_t plain[PK_FRAME_MAX_PAYLOAD]; uint16_t plen=0; pk_status_t st;
    memset(&req,0,sizeof(req)); if(domain)strncpy(req.domain,domain,PK_DOMAIN_MAX-1u);
    if(tag)strncpy(req.tag,tag,PK_TAG_MAX-1u);
    st=exchange(PK_CMD_GEN_BEGIN,(const uint8_t*)&req,(uint16_t)sizeof(req),plain,sizeof(plain),&plen);
    if(out){memset(out,0,sizeof(*out)); if(plen>=sizeof(*out))memcpy(out,plain,sizeof(*out));} return st;
}

pk_status_t pk_link_generate_next(pk_gen_rsp_t *out)
{
    uint8_t plain[PK_FRAME_MAX_PAYLOAD]; uint16_t plen=0; pk_status_t st;
    st=exchange(PK_CMD_GEN_NEXT,NULL,0,plain,sizeof(plain),&plen);
    if(out){memset(out,0,sizeof(*out)); if(plen>=sizeof(*out))memcpy(out,plain,sizeof(*out));} return st;
}

pk_status_t pk_link_generate_accept(const char *domain,const char *tag,pk_gen_rsp_t *out)
{
    pk_account_key_t req; uint8_t plain[PK_FRAME_MAX_PAYLOAD]; uint16_t plen=0; pk_status_t st;
    memset(&req,0,sizeof(req)); if(domain)strncpy(req.domain,domain,PK_DOMAIN_MAX-1u);
    if(tag)strncpy(req.tag,tag,PK_TAG_MAX-1u);
    st=exchange(PK_CMD_GEN_ACCEPT,(const uint8_t*)&req,(uint16_t)sizeof(req),plain,sizeof(plain),&plen);
    if(out){memset(out,0,sizeof(*out)); if(plen>=sizeof(*out))memcpy(out,plain,sizeof(*out));} return st;
}

pk_status_t pk_link_generate_cancel(void)
{
    uint8_t plain[PK_FRAME_MAX_PAYLOAD]; uint16_t plen=0;
    return exchange(PK_CMD_GEN_CANCEL,NULL,0,plain,sizeof(plain),&plen);
}

pk_status_t pk_link_import_info(pk_import_info_t *out)
{
    uint8_t plain[PK_FRAME_MAX_PAYLOAD]; uint16_t plen=0; pk_status_t st;
    st=exchange(PK_CMD_IMPORT_INFO,NULL,0,plain,sizeof(plain),&plen);
    if(out){memset(out,0,sizeof(*out)); if(plen>=sizeof(*out))memcpy(out,plain,sizeof(*out));}
    return st;
}

pk_status_t pk_link_import_commit(void)
{
    uint8_t plain[PK_FRAME_MAX_PAYLOAD]; uint16_t plen=0;
    return exchange(PK_CMD_IMPORT_COMMIT,NULL,0,plain,sizeof(plain),&plen);
}

pk_status_t pk_link_import_drop(void)
{
    uint8_t plain[PK_FRAME_MAX_PAYLOAD]; uint16_t plen=0;
    return exchange(PK_CMD_IMPORT_DROP,NULL,0,plain,sizeof(plain),&plen);
}

pk_status_t pk_link_put(const pk_put_req_t *req)
{
    uint8_t plain[PK_FRAME_MAX_PAYLOAD]; uint16_t plen=0;
    return exchange(PK_CMD_PUT,(const uint8_t*)req,(uint16_t)sizeof(*req),plain,sizeof(plain),&plen);
}

bool pk_link_is_attached(void) { return s_attached; }

void pk_link_detach(void)
{
    s_attached = false;
    s_enc = false;
    s_seq = PK_SEQ_INITIAL;
    pk_hw_zero(s_base_iv, sizeof(s_base_iv));
    pk_hw_zero(s_pin_nonce, sizeof(s_pin_nonce));
    pk_hw_card_power(false);
}

