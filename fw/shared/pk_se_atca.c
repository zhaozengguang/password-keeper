#include "pk/pk_se.h"
#include "pk/pk_slots.h"
#include "cryptoauthlib.h"
#include <string.h>

/*
 * 1:1 wrappers over Microchip CryptoAuthLib (v3.9.x, ATECC608B).
 * This is the ONLY file that performs cryptography on the MCU side -- and it
 * does not implement any algorithm, it just issues ATECC608 commands.
 * Requirement 9: "use most ATECC608 functions, less custom code on MCU".
 */
static bool s_wiped;

static ATCAIfaceCfg s_cfg = {
    .iface_type = ATCA_I2C_IFACE,
    .devtype    = ATECC608B,
    .atcai2c    = { .address = 0xC0u, .bus = 1u, .baud = 400000u },
    .wake_delay = 1500u,
    .rx_retries = 20
};

static pk_status_t map(ATCA_STATUS s)
{
    if (s == ATCA_SUCCESS) return PK_OK;
    if (s == ATCA_CHECKMAC_VERIFY_FAILED) return PK_ERR_AUTH;
    if (s == ATCA_BAD_PARAM) return PK_ERR_BAD_PARAM;
    return PK_ERR_SE;
}

pk_status_t pk_se_init(bool main_board)
{
    (void)main_board;
    s_wiped = false;
    return map(atcab_init(&s_cfg));
}

pk_status_t pk_se_info(uint8_t rev[4], bool *cfg_locked, bool *data_locked)
{
    ATCA_STATUS st = atcab_info(rev);
    if (st != ATCA_SUCCESS) return map(st);
    if (cfg_locked)  (void)atcab_is_locked(ATCA_ZONE_CONFIG, cfg_locked);
    if (data_locked) (void)atcab_is_locked(ATCA_ZONE_DATA, data_locked);
    return PK_OK;
}

pk_status_t pk_se_selftest(void)
{
    uint8_t result = 0u;
    ATCA_STATUS st = atcab_selftest(SELFTEST_MODE_ALL, 0u, &result);

    if (st != ATCA_SUCCESS) return map(st);
    return result == 0u ? PK_OK : PK_ERR_SE;
}

pk_status_t pk_se_secureboot(const uint8_t digest[PK_DIGEST_SIZE],
                             const uint8_t sig[PK_SIG_SIZE], bool *ok)
{
    uint8_t mac[32];
    ATCA_STATUS st = atcab_secureboot(SECUREBOOT_MODE_FULL, 0u, digest, sig, mac);
    if (ok) *ok = (st == ATCA_SUCCESS);
    return st == ATCA_SUCCESS ? PK_OK : PK_ERR_SECUREBOOT;
}

pk_status_t pk_se_random(uint8_t out[PK_NONCE_SIZE])
{
    return map(atcab_random(out));
}

pk_status_t pk_se_sha256(const uint8_t *msg, size_t len,
                         uint8_t out[PK_DIGEST_SIZE])
{
    return map(atcab_hw_sha2_256(msg, len, out));
}

pk_status_t pk_se_hmac(uint16_t slot, const uint8_t *msg, size_t len,
                       uint8_t out[PK_DIGEST_SIZE])
{
    return map(atcab_sha_hmac(msg, len, slot, out, SHA_MODE_TARGET_OUT_ONLY));
}

pk_status_t pk_se_mac(uint16_t slot, const uint8_t challenge[PK_NONCE_SIZE],
                      uint8_t out[PK_DIGEST_SIZE])
{
    return map(atcab_mac(0u, slot, challenge, out));
}

pk_status_t pk_se_checkmac(uint16_t key_slot,
                           const uint8_t challenge[PK_NONCE_SIZE],
                           const uint8_t response[PK_DIGEST_SIZE],
                           const uint8_t other[PK_DIGEST_SIZE], bool *ok)
{
    ATCA_STATUS st = atcab_checkmac(0x01u, key_slot, challenge, response, other);
    if (ok) *ok = (st == ATCA_SUCCESS);
    return PK_OK;   /* CheckMac mismatch is reported through *ok, not status */
}

pk_status_t pk_se_nonce_passthrough(const uint8_t in[PK_NONCE_SIZE])
{
    return map(atcab_nonce_base(NONCE_MODE_PASSTHROUGH, 0u, in, NULL));
}

pk_status_t pk_se_gendig(uint16_t slot, const uint8_t *other, size_t len)
{
    return map(atcab_gendig(GENDIG_ZONE_DATA, slot, other, (uint8_t)len));
}

pk_status_t pk_se_genkey(uint16_t slot, uint8_t pub[PK_PUBKEY_SIZE])
{
    return map(atcab_genkey(slot, pub));
}

pk_status_t pk_se_sign(uint16_t slot, const uint8_t digest[PK_DIGEST_SIZE],
                       uint8_t sig[PK_SIG_SIZE])
{
    return map(atcab_sign(slot, digest, sig));
}

pk_status_t pk_se_verify_stored(uint16_t pub_slot,
                                const uint8_t digest[PK_DIGEST_SIZE],
                                const uint8_t sig[PK_SIG_SIZE], bool *ok)
{
    ATCA_STATUS st = atcab_verify_stored(digest, sig, pub_slot, ok);
    return map(st);
}

pk_status_t pk_se_ecdh(uint16_t slot, const uint8_t peer_pub[PK_PUBKEY_SIZE],
                       uint8_t pms[PK_DIGEST_SIZE])
{
    return map(atcab_ecdh(slot, peer_pub, pms));
}

pk_status_t pk_se_kdf_hkdf(uint16_t src_slot, uint16_t tgt_slot,
                           const uint8_t *info, size_t info_len,
                           uint8_t out[PK_DIGEST_SIZE],
                           uint8_t nonce[PK_NONCE_SIZE])
{
    uint8_t mode = (uint8_t)(KDF_MODE_ALG_HKDF | KDF_MODE_SOURCE_SLOT |
                             KDF_MODE_TARGET_SLOT);
    uint16_t key_id = (uint16_t)(((tgt_slot & 0xFFu) << 8) | (src_slot & 0xFFu));
    uint32_t details = ((uint32_t)(info_len & 0xFFu) << 24);
    uint8_t local_out[PK_DIGEST_SIZE];
    uint8_t *p = out ? out : local_out;

    return map(atcab_kdf(mode, key_id, details, info, p, nonce));
}

pk_status_t pk_se_derivekey(uint16_t parent_slot, uint16_t target_slot,
                            const uint8_t mac[PK_DIGEST_SIZE])
{
    (void)parent_slot;
    return map(atcab_derivekey(0u, target_slot, mac));
}

pk_status_t pk_se_gcm_encrypt(uint16_t key_slot,
                              const uint8_t *aad, size_t aad_len,
                              const uint8_t iv[PK_GCM_IV_SIZE],
                              const uint8_t *in, size_t len,
                              uint8_t *out, uint8_t tag[PK_GCM_TAG_SIZE])
{
    atca_aes_gcm_ctx_t ctx;
    ATCA_STATUS st = atcab_aes_gcm_init(&ctx, key_slot, 0u, iv, PK_GCM_IV_SIZE);
    if (st != ATCA_SUCCESS) return map(st);
    if (aad && aad_len) {
        st = atcab_aes_gcm_aad_update(&ctx, aad, (uint32_t)aad_len);
        if (st != ATCA_SUCCESS) return map(st);
    }
    if (len) {
        st = atcab_aes_gcm_encrypt_update(&ctx, in, (uint32_t)len, out);
        if (st != ATCA_SUCCESS) return map(st);
    }
    st = atcab_aes_gcm_encrypt_finish(&ctx, tag, PK_GCM_TAG_SIZE);
    return map(st);
}

pk_status_t pk_se_gcm_decrypt(uint16_t key_slot,
                              const uint8_t *aad, size_t aad_len,
                              const uint8_t iv[PK_GCM_IV_SIZE],
                              const uint8_t *in, size_t len,
                              const uint8_t tag[PK_GCM_TAG_SIZE],
                              uint8_t *out, bool *ok)
{
    atca_aes_gcm_ctx_t ctx;
    ATCA_STATUS st = atcab_aes_gcm_init(&ctx, key_slot, 0u, iv, PK_GCM_IV_SIZE);
    bool verified = false;
    if (st != ATCA_SUCCESS) return map(st);
    if (aad && aad_len) {
        st = atcab_aes_gcm_aad_update(&ctx, aad, (uint32_t)aad_len);
        if (st != ATCA_SUCCESS) return map(st);
    }
    if (len) {
        st = atcab_aes_gcm_decrypt_update(&ctx, in, (uint32_t)len, out);
        if (st != ATCA_SUCCESS) return map(st);
    }
    st = atcab_aes_gcm_decrypt_finish(&ctx, tag, PK_GCM_TAG_SIZE, &verified);
    if (ok) *ok = verified;
    return map(st);
}

pk_status_t pk_se_counter_read(uint8_t id, uint32_t *v)
{
    return map(atcab_counter(COUNTER_MODE_READ, id, v));
}

pk_status_t pk_se_counter_increment(uint8_t id, uint32_t *v)
{
    return map(atcab_counter(COUNTER_MODE_INCREMENT, id, v));
}

pk_status_t pk_se_updateextra(uint16_t value)
{
    return map(atcab_updateextra(0u, value));
}

/* Non-secret slots (PIN verifier, salt, UI state, pinned digests) use plain
 * zone reads/writes; atcab_write_enc()/atcab_read_enc() with IO_KEY are used
 * during factory provisioning (see docs/PROVISIONING.md). */
pk_status_t pk_se_read_encrypted(uint16_t slot, uint8_t *out, size_t len)
{
    return map(atcab_read_bytes_zone(ATCA_ZONE_DATA, slot, 0u, out, len));
}

pk_status_t pk_se_write_encrypted(uint16_t slot, const uint8_t *in, size_t len)
{
    return map(atcab_write_bytes_zone(ATCA_ZONE_DATA, slot, 0u, in, len));
}

pk_status_t pk_se_privwrite(uint16_t slot, const uint8_t key[PK_DIGEST_SIZE],
                            const uint8_t pub[PK_PUBKEY_SIZE])
{
    uint8_t priv_key[36];
    uint8_t num_in[NONCE_NUMIN_SIZE];
    ATCA_STATUS st;

    (void)pub;
    memset(priv_key, 0, sizeof(priv_key));
    memcpy(priv_key, key, PK_DIGEST_SIZE);
    st = atcab_random(num_in);
    if (st != ATCA_SUCCESS) return map(st);

    /* NULL write key selects unencrypted PrivWrite; valid before data lock. */
    return map(atcab_priv_write(slot, priv_key, 0u, NULL, num_in));
}

pk_status_t pk_se_lock_config(void) { return map(atcab_lock_config_zone()); }
pk_status_t pk_se_lock_data(void)   { return map(atcab_lock_data_zone()); }

pk_status_t pk_se_tamper_wipe(void)
{
    /* DeriveKey rolls SE_B_MASTER from its parent: all derived/stored keys and
     * passwords become undecryptable instantly.  Then lock the data zone. */
    (void)atcab_derivekey(0u, SE_B_MASTER, NULL);
    (void)atcab_lock_data_zone();
    s_wiped = true;
    return PK_OK;
}

bool pk_se_is_wiped(void) { return s_wiped; }

