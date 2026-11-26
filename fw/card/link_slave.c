#include "fw/card/app.h"
#include "fw/card/import.h"
#include "fw/card/pin.h"
#include "fw/card/vault.h"
#include "pk/pk_se.h"
#include "pk/pk_hw.h"
#include "pk/pk_slots.h"
#include <string.h>

static uint16_t s_seq = PK_SEQ_INITIAL;
static bool     s_enc;
static uint8_t  s_base_iv[PK_GCM_IV_SIZE];
static uint8_t  s_fw_digest[PK_DIGEST_SIZE];   /* provisioned at factory */
static uint8_t  s_serial[9] = { 0x50u, 0x4Bu, 0x43u, 0x41u, 0x52u,
                                0x44u, 0x00u, 0x01u, 0x00u };

void pk_link_slave_reset(void)
{
    s_seq = PK_SEQ_INITIAL;
    s_enc = false;
    pk_hw_zero(s_base_iv, sizeof(s_base_iv));
    pk_vault_generate_cancel();
}

static void attestation_digest(const uint8_t challenge[PK_NONCE_SIZE],
                               uint8_t out[PK_DIGEST_SIZE])
{
    uint8_t buf[PK_NONCE_SIZE + PK_DIGEST_SIZE + 9u];
    memcpy(buf, challenge, PK_NONCE_SIZE);
    memcpy(buf + PK_NONCE_SIZE, s_fw_digest, PK_DIGEST_SIZE);
    memcpy(buf + PK_NONCE_SIZE + PK_DIGEST_SIZE, s_serial, 9u);
    (void)pk_se_sha256(buf, sizeof(buf), out);
}

static pk_status_t reply(uint8_t cmd, uint16_t seq, uint8_t status,
                         const uint8_t *plain, uint16_t plen, bool enc,
                         uint8_t *out, uint16_t cap, uint16_t *olen)
{
    uint8_t ct[PK_FRAME_MAX_PAYLOAD];
    uint8_t tag[PK_GCM_TAG_SIZE];
    uint8_t iv[PK_GCM_IV_SIZE];
    uint8_t aad[PK_FRAME_HEADER_SIZE];
    pk_hdr_t h;
    uint16_t wire_len, flen, crc;
    pk_status_t st;

    if (!out || !olen) return PK_ERR_BAD_PARAM;
    if (plen > PK_FRAME_MAX_PAYLOAD) return PK_ERR_SHORT;

    wire_len = enc ? (uint16_t)(plen + PK_GCM_TAG_SIZE) : plen;
    pk_hdr_init(&h, cmd, seq,
                (uint8_t)((enc ? PK_FLAG_ENC : PK_FLAG_NONE) | PK_FLAG_RSP),
                status, wire_len);
    pk_hdr_to_bytes(&h, aad);
    flen = (uint16_t)(PK_FRAME_HEADER_SIZE + wire_len + PK_FRAME_CRC_SIZE);
    if (flen > cap) return PK_ERR_SHORT;
    memcpy(out, aad, PK_FRAME_HEADER_SIZE);

    if (enc) {
        pk_link_iv(s_base_iv, seq, iv);
        st = pk_se_gcm_encrypt(PK_SE_SESSION_SLOT(false), aad, sizeof(aad),
                               iv, plain, plen, ct, tag);
        if (st != PK_OK) return st;
        memcpy(out + PK_FRAME_HEADER_SIZE, ct, plen);
        memcpy(out + PK_FRAME_HEADER_SIZE + plen, tag, PK_GCM_TAG_SIZE);
    } else if (plen) {
        memcpy(out + PK_FRAME_HEADER_SIZE, plain, plen);
    }

    crc = pk_crc16(out, (size_t)(PK_FRAME_HEADER_SIZE + wire_len));
    out[PK_FRAME_HEADER_SIZE + wire_len]     = (uint8_t)(crc & 0xFFu);
    out[PK_FRAME_HEADER_SIZE + wire_len + 1] = (uint8_t)(crc >> 8);
    *olen = flen;
    return PK_OK;
}

typedef struct { uint32_t fails; uint8_t mac[PK_DIGEST_SIZE]; } status_rsp_t;

static pk_status_t dispatch(uint8_t cmd, const uint8_t *in, uint16_t ilen,
                            uint8_t *out, uint16_t *olen)
{
    *olen = 0;

    switch (cmd) {
    case PK_CMD_HELLO: {
        pk_hello_rsp_t r;
        uint8_t rev[4];
        bool cfg_locked = false;
        bool data_locked = false;
        uint32_t fails = 0;
        memset(&r, 0, sizeof(r));
        if (pk_se_genkey(SE_B_CARD_ID, r.pubkey) != PK_OK) return PK_ERR_SE;
        memcpy(r.serial, s_serial, 9u);
        memcpy(r.fw_digest, s_fw_digest, PK_DIGEST_SIZE);
        if (pk_se_info(rev, &cfg_locked, &data_locked) != PK_OK)
            return PK_ERR_SE;
        r.cfg_locked = cfg_locked ? 1u : 0u;
        r.data_locked = data_locked ? 1u : 0u;
        if (pk_se_counter_read(PK_COUNTER_PIN_FAIL, &fails) != PK_OK)
            return PK_ERR_SE;
        r.pin_fails = fails;
        memcpy(out, &r, sizeof(r));
        *olen = (uint16_t)sizeof(r);
        return PK_OK;
    }
    case PK_CMD_ATTEST: {
        pk_attest_req_t q;
        pk_attest_rsp_t r;
        uint8_t digest[PK_DIGEST_SIZE];
        uint32_t fails = 0;
        if (!in || ilen < sizeof(q)) return PK_ERR_SHORT;
        memcpy(&q, in, sizeof(q));
        memset(&r, 0, sizeof(r));
        attestation_digest(q.challenge, digest);
        (void)pk_se_sign(SE_B_CARD_ID, digest, r.sig);
        (void)pk_se_genkey(SE_B_CARD_ID, r.pubkey);
        memcpy(r.fw_digest, s_fw_digest, PK_DIGEST_SIZE);
        (void)pk_se_counter_read(PK_COUNTER_PIN_FAIL, &fails);
        r.pin_fails = fails;
        memcpy(out, &r, sizeof(r));
        *olen = (uint16_t)sizeof(r);
        return PK_OK;
    }
    case PK_CMD_ECDH: {
        pk_ecdh_req_t q;
        pk_ecdh_rsp_t r;
        uint8_t pms[PK_DIGEST_SIZE];
        uint8_t kdf_out[PK_DIGEST_SIZE];
        if (!in || ilen < sizeof(q)) return PK_ERR_SHORT;
        memcpy(&q, in, sizeof(q));
        memset(&r, 0, sizeof(r));
        memcpy(s_base_iv, q.iv, PK_GCM_IV_SIZE);
        (void)pk_se_genkey(SE_B_ECDH, r.pubkey);
        (void)pk_se_ecdh(SE_B_ECDH, q.pubkey, pms);
        (void)pk_se_kdf_hkdf(SE_B_ECDH, SE_B_SESSION,
                             (const uint8_t *)PK_SESSION_INFO,
                             strlen(PK_SESSION_INFO), kdf_out, r.kdf_nonce);
        pk_hw_zero(pms, sizeof(pms));
        pk_hw_zero(kdf_out, sizeof(kdf_out));
        s_enc = true;   /* next frame onwards is AES-GCM protected */
        memcpy(out, &r, sizeof(r));
        *olen = (uint16_t)sizeof(r);
        return PK_OK;
    }
    case PK_CMD_PIN_BEGIN: {
        pk_pin_begin_rsp_t r;
        pk_status_t st = pk_pin_begin(&r);
        memcpy(out, &r, sizeof(r));
        *olen = (uint16_t)sizeof(r);
        return st;
    }
    case PK_CMD_PIN_VERIFY: {
        pk_pin_verify_req_t q;
        pk_pin_verify_rsp_t r;
        pk_status_t st;
        if (!in || ilen < sizeof(q)) return PK_ERR_SHORT;
        memcpy(&q, in, sizeof(q));
        st = pk_pin_verify(&q, &r);
        memcpy(out, &r, sizeof(r));
        *olen = (uint16_t)sizeof(r);
        return st;
    }
    case PK_CMD_LIST: {
        pk_list_req_t q; pk_domain_list_rsp_t r; pk_status_t st;
        if (!pk_pin_is_unlocked()) return PK_ERR_NOT_UNLOCKED;
        if (!in || ilen < sizeof(q)) return PK_ERR_SHORT;
        memcpy(&q,in,sizeof(q)); st=pk_vault_domains(q.offset,q.count,&r);
        memcpy(out,&r,sizeof(r)); *olen=(uint16_t)sizeof(r); return st;
    }
    case PK_CMD_TAGS: {
        pk_list_req_t q; pk_tag_list_rsp_t r; pk_status_t st;
        if (!pk_pin_is_unlocked()) return PK_ERR_NOT_UNLOCKED;
        if (!in || ilen < sizeof(q)) return PK_ERR_SHORT;
        memcpy(&q,in,sizeof(q)); st=pk_vault_tags(q.offset,q.count,&r);
        memcpy(out,&r,sizeof(r)); *olen=(uint16_t)sizeof(r); return st;
    }
    case PK_CMD_ACCOUNTS: {
        pk_account_list_req_t q; pk_account_list_rsp_t r; pk_status_t st;
        if (!pk_pin_is_unlocked()) return PK_ERR_NOT_UNLOCKED;
        if (!in || ilen < sizeof(q)) return PK_ERR_SHORT;
        memcpy(&q,in,sizeof(q)); st=pk_vault_accounts(q.domain,q.offset,q.count,&r);
        memcpy(out,&r,sizeof(r)); *olen=(uint16_t)sizeof(r); return st;
    }
    case PK_CMD_SEARCH: {
        pk_search_req_t q; pk_account_list_rsp_t r; pk_status_t st;
        if (!pk_pin_is_unlocked()) return PK_ERR_NOT_UNLOCKED;
        if (!in || ilen < sizeof(q)) return PK_ERR_SHORT;
        memcpy(&q,in,sizeof(q)); st=pk_vault_search(q.query,q.offset,q.count,&r);
        memcpy(out,&r,sizeof(r)); *olen=(uint16_t)sizeof(r); return st;
    }
    case PK_CMD_LOOKUP: {
        pk_account_key_t q; pk_password_rsp_t r; pk_status_t st;
        if (!pk_pin_is_unlocked()) return PK_ERR_NOT_UNLOCKED;
        if (!in || ilen < sizeof(q)) return PK_ERR_SHORT;
        memcpy(&q,in,sizeof(q)); st=pk_vault_get(q.domain,q.tag,&r);
        memset(out,0,sizeof(r)); memcpy(out,&r,sizeof(r)); *olen=(uint16_t)sizeof(r); return st;
    }
    case PK_CMD_GEN_BEGIN: {
        pk_account_key_t q; pk_gen_rsp_t r; pk_status_t st;
        if (!pk_pin_is_unlocked()) return PK_ERR_NOT_UNLOCKED;
        if (!in || ilen < sizeof(q)) return PK_ERR_SHORT;
        memcpy(&q,in,sizeof(q)); st=pk_vault_generate_begin(q.domain,q.tag,&r);
        memcpy(out,&r,sizeof(r)); *olen=(uint16_t)sizeof(r); return st;
    }
    case PK_CMD_GEN_NEXT: {
        pk_gen_rsp_t r; pk_status_t st;
        if (!pk_pin_is_unlocked()) return PK_ERR_NOT_UNLOCKED;
        st=pk_vault_generate_next(&r);
        memcpy(out,&r,sizeof(r)); *olen=(uint16_t)sizeof(r); return st;
    }
    case PK_CMD_GEN_ACCEPT: {
        pk_account_key_t q; pk_gen_rsp_t r; pk_status_t st;
        if (!pk_pin_is_unlocked()) return PK_ERR_NOT_UNLOCKED;
        if (!in || ilen < sizeof(q)) return PK_ERR_SHORT;
        memcpy(&q,in,sizeof(q)); st=pk_vault_generate_accept(q.domain,q.tag,&r);
        memcpy(out,&r,sizeof(r)); *olen=(uint16_t)sizeof(r); return st;
    }
    case PK_CMD_GEN_CANCEL:
        if (!pk_pin_is_unlocked()) return PK_ERR_NOT_UNLOCKED;
        pk_vault_generate_cancel(); return PK_OK;
    case PK_CMD_IMPORT_INFO: {
        pk_import_info_t r;
        pk_status_t st;
        if (!pk_pin_is_unlocked()) return PK_ERR_NOT_UNLOCKED;
        st = pk_import_info(&r);
        memcpy(out, &r, sizeof(r));
        *olen = (uint16_t)sizeof(r);
        return (st == PK_ERR_NOT_FOUND) ? PK_OK : st;
    }
    case PK_CMD_IMPORT_COMMIT:
        if (!pk_pin_is_unlocked()) return PK_ERR_NOT_UNLOCKED;
        return pk_import_commit();
    case PK_CMD_IMPORT_DROP:
        if (!pk_pin_is_unlocked()) return PK_ERR_NOT_UNLOCKED;
        return pk_import_drop();
    case PK_CMD_PUT: {
        pk_put_req_t q;
        if (!pk_pin_is_unlocked()) return PK_ERR_NOT_UNLOCKED;
        if (!in || ilen < sizeof(q)) return PK_ERR_SHORT;
        memcpy(&q,in,sizeof(q)); return pk_vault_put(&q);
    }
    case PK_CMD_DEL: {
        pk_account_key_t q;
        if (!pk_pin_is_unlocked()) return PK_ERR_NOT_UNLOCKED;
        if (!in || ilen < sizeof(q)) return PK_ERR_SHORT;
        memcpy(&q,in,sizeof(q)); return pk_vault_del(&q);
    }
    case PK_CMD_STATUS: {
        status_rsp_t r;
        uint8_t ch[PK_NONCE_SIZE];
        memset(&r, 0, sizeof(r));
        (void)pk_se_counter_read(PK_COUNTER_PIN_FAIL, &r.fails);
        memset(ch, 0, sizeof(ch));
        memcpy(ch, &r.fails, sizeof(r.fails));
        (void)pk_se_mac(SE_B_IO_KEY, ch, r.mac);
        memcpy(out, &r, sizeof(r));
        *olen = (uint16_t)sizeof(r);
        return PK_OK;
    }
    case PK_CMD_WIPE: {
        pk_vault_generate_cancel();
        pk_import_drop();
        (void)pk_se_tamper_wipe();
        pk_pin_lock();
        s_enc = false;
        return PK_OK;
    }
    default:
        return PK_ERR_GENERIC;
    }
}

pk_status_t pk_app_card_handle_frame(const uint8_t *req, uint16_t req_len,
                                     uint8_t *rsp, uint16_t rsp_cap,
                                     uint16_t *rsp_len)
{
    pk_hdr_t h;
    const uint8_t *p;
    uint8_t dec[PK_FRAME_MAX_PAYLOAD];
    uint8_t resp[PK_FRAME_MAX_PAYLOAD];
    uint8_t aad[PK_FRAME_HEADER_SIZE];
    uint8_t iv[PK_GCM_IV_SIZE];
    uint16_t plen, clen, rlen = 0;
    const uint8_t *plain;
    uint16_t plain_len;
    bool enc_reply;
    pk_status_t st, ds;
    bool ok = false;

    st = pk_frame_decode(req, req_len, &h, &p, &plen);
    if (st != PK_OK) return st;

    /* HELLO is also the idempotent boot/reset request.  Receiving it clears any
     * stale pre-session sequence state left by an incomplete power-up. */
    if (h.cmd == PK_CMD_HELLO) {
        pk_link_slave_reset();
        if (h.seq != PK_SEQ_INITIAL) return PK_ERR_SEQ;
    } else if (h.seq != s_seq) {
        return PK_ERR_SEQ;
    }

    plain = p;
    plain_len = plen;
    if (h.flags & PK_FLAG_ENC) {
        if (!s_enc || plen < PK_GCM_TAG_SIZE) return PK_ERR_GCM_TAG;
        clen = (uint16_t)(plen - PK_GCM_TAG_SIZE);
        pk_hdr_to_bytes(&h, aad);
        pk_link_iv(s_base_iv, h.seq, iv);
        st = pk_se_gcm_decrypt(PK_SE_SESSION_SLOT(false), aad, sizeof(aad),
                               iv, p, clen, p + clen, dec, &ok);
        if (st != PK_OK) return st;
        if (!ok) return PK_ERR_GCM_TAG;
        plain = dec;
        plain_len = clen;
    }

    ds = dispatch(h.cmd, plain, plain_len, resp, &rlen);
    ++s_seq;
    enc_reply = (h.cmd == PK_CMD_ECDH) ? false : s_enc;
    return reply(h.cmd, h.seq, (uint8_t)ds, resp, rlen, enc_reply,
                 rsp, rsp_cap, rsp_len);
}

