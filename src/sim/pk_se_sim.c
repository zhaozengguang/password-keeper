#include "pk/pk_se.h"
#include "pk_se_sim.h"
#include <string.h>

/* ======================================================================== *
 * TEST DOUBLE ONLY -- not cryptographic, never compiled into firmware.      *
 * Real firmware uses fw/shared/pk_se_atca.c -> CryptoAuthLib atcab_*().      *
 * ======================================================================== */

typedef struct {
    uint8_t  slot[16][PK_DIGEST_SIZE];
    uint32_t counter[2];
    bool     config_locked;
    bool     data_locked;
    bool     wiped;
} sim_ctx_t;

static sim_ctx_t g_ctx[2];
static bool      g_main = true;
static uint32_t  g_rng  = 0x13579BDFu;
static uint32_t  g_ecdh_seed = 0x5A17C0DEu;
static uint8_t   g_tempkey[PK_DIGEST_SIZE];

void  pk_se_sim_set_context(bool main_board) { g_main = main_board; }
bool  pk_se_sim_context(void) { return g_main; }

static sim_ctx_t *ctx(void) { return &g_ctx[g_main ? 1u : 0u]; }

static uint32_t rotl32(uint32_t v, unsigned n)
{
    return (v << n) | (v >> (32u - n));
}

/* Deterministic 32-byte mixing function (NOT a hash -- simulation only). */
static void mix32(uint32_t seed, const uint8_t *data, size_t len,
                  uint8_t out[PK_DIGEST_SIZE])
{
    uint32_t h[8];
    size_t i, j;
    unsigned r;

    for (i = 0; i < 8; ++i) h[i] = seed * 0x9E3779B9u + (uint32_t)i;
    for (j = 0; j < len; ++j) {
        i = j & 7u;
        h[i] ^= data[j];
        h[i] = rotl32(h[i], 5u) * 0x85EBCA6Bu;
    }
    for (r = 0; r < 12; ++r) {
        for (i = 0; i < 8; ++i) {
            h[i] ^= h[(i + 1u) & 7u] + r;
            h[i] = rotl32(h[i], 7u) ^ 0xC2B2AE35u;
        }
    }
    for (i = 0; i < 8; ++i) {
        out[i * 4u]      = (uint8_t)(h[i] & 0xFFu);
        out[i * 4u + 1u] = (uint8_t)(h[i] >> 8);
        out[i * 4u + 2u] = (uint8_t)(h[i] >> 16);
        out[i * 4u + 3u] = (uint8_t)(h[i] >> 24);
    }
}

static uint32_t next_rng(void)
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return g_rng;
}

static void slot_pub(uint8_t slot, uint8_t pub[PK_PUBKEY_SIZE])
{
    uint8_t seed[PK_DIGEST_SIZE];
    size_t i;
    memset(seed, (uint8_t)(slot + 1u), sizeof(seed));
    for (i = 0; i < PK_PUBKEY_SIZE; ++i) pub[i] = seed[i & 31u] ^ (uint8_t)(i * 7u);
}

pk_status_t pk_se_init(bool main_board)
{
    sim_ctx_t *c;
    uint8_t salt[PK_SALT_SIZE];
    uint8_t in[PK_PIN_MAX + PK_SALT_SIZE + 1u];
    uint8_t pin_hash[PK_DIGEST_SIZE];
    uint8_t cat[2u * PK_DIGEST_SIZE];
    size_t i;

    pk_se_sim_set_context(main_board);
    c = ctx();
    memset(c, 0, sizeof(*c));
    c->config_locked = true;
    c->data_locked = true;

    for (i = 0; i < PK_SALT_SIZE; ++i) salt[i] = (uint8_t)(0x10u + i);
    memcpy(c->slot[SE_B_SALT], salt, PK_SALT_SIZE);
    memcpy(in, "1234", 4u);
    memcpy(in + 4u, salt, PK_SALT_SIZE);
    /* PIN_HASH  = SE_B SHA256("1234" || SALT)              -> seed 0x12345678
     * VERIFIER  = SE_B CheckMac(SE_B_PIN_KEY, 0 || PIN_HASH) -> seed 0x5A5A5A5A
     * (SE_B_PIN_KEY slot is zero in the sim, so the derived seed is 0x5A5A5A5A) */
    mix32(0x12345678u, in, 4u + PK_SALT_SIZE, pin_hash);
    memset(cat, 0, PK_DIGEST_SIZE);
    memcpy(cat + PK_DIGEST_SIZE, pin_hash, PK_DIGEST_SIZE);
    mix32(0x5A5A5A5Au, cat, sizeof(cat), c->slot[SE_B_PIN_VERIFIER]);
    return PK_OK;
}

pk_status_t pk_se_random(uint8_t out[PK_NONCE_SIZE])
{
    size_t i;
    if (!out) return PK_ERR_BAD_PARAM;
    for (i = 0; i < PK_NONCE_SIZE; i += 4u) {
        uint32_t v = next_rng();
        out[i] = (uint8_t)v;
        out[i + 1u] = (uint8_t)(v >> 8);
        out[i + 2u] = (uint8_t)(v >> 16);
        out[i + 3u] = (uint8_t)(v >> 24);
    }
    return PK_OK;
}

pk_status_t pk_se_sha256(const uint8_t *msg, size_t len,
                         uint8_t out[PK_DIGEST_SIZE])
{
    if (!msg || !out) return PK_ERR_BAD_PARAM;
    mix32(0x12345678u, msg, len, out);
    return PK_OK;
}

pk_status_t pk_se_hmac(uint16_t slot, const uint8_t *msg, size_t len,
                       uint8_t out[PK_DIGEST_SIZE])
{
    if (!msg || !out) return PK_ERR_BAD_PARAM;
    mix32(0x77007700u ^ ((uint32_t)slot * 0x11111111u), msg, len, out);
    return PK_OK;
}

pk_status_t pk_se_mac(uint16_t slot, const uint8_t challenge[PK_NONCE_SIZE],
                      uint8_t out[PK_DIGEST_SIZE])
{
    return pk_se_hmac(slot, challenge, PK_NONCE_SIZE, out);
}

pk_status_t pk_se_checkmac(uint16_t key_slot,
                           const uint8_t challenge[PK_NONCE_SIZE],
                           const uint8_t response[PK_DIGEST_SIZE],
                           const uint8_t other[PK_DIGEST_SIZE], bool *ok)
{
    uint8_t cat[2u * PK_DIGEST_SIZE];
    uint8_t calc[PK_DIGEST_SIZE];
    const uint8_t *key = ctx()->slot[key_slot & 15u];
    uint32_t seed = 0x5A5A5A5Au ^ ((uint32_t)key[0] | ((uint32_t)key[1] << 8) |
                                  ((uint32_t)key[2] << 16) | ((uint32_t)key[3] << 24));
    size_t i;
    uint8_t diff = 0;

    if (!challenge || !response || !other || !ok) return PK_ERR_BAD_PARAM;
    memcpy(cat, challenge, PK_DIGEST_SIZE);
    memcpy(cat + PK_DIGEST_SIZE, other, PK_DIGEST_SIZE);
    mix32(seed, cat, sizeof(cat), calc);
    for (i = 0; i < PK_DIGEST_SIZE; ++i) diff |= (uint8_t)(calc[i] ^ response[i]);
    *ok = (diff == 0u);
    return PK_OK;
}

pk_status_t pk_se_nonce_passthrough(const uint8_t in[PK_NONCE_SIZE])
{
    if (!in) return PK_ERR_BAD_PARAM;
    memcpy(g_tempkey, in, PK_DIGEST_SIZE);
    return PK_OK;
}

pk_status_t pk_se_gendig(uint16_t slot, const uint8_t *other, size_t len)
{
    uint8_t buf[PK_DIGEST_SIZE + 16u];
    size_t n = 0;
    if (!other && len) return PK_ERR_BAD_PARAM;
    memcpy(buf, g_tempkey, PK_DIGEST_SIZE);
    n = PK_DIGEST_SIZE;
    if (len) {
        if (len > 16u) len = 16u;
        memcpy(buf + n, other, len);
        n += len;
    }
    (void)slot;
    mix32(0xD1600000u, buf, n, g_tempkey);
    return PK_OK;
}

pk_status_t pk_se_genkey(uint16_t slot, uint8_t pub[PK_PUBKEY_SIZE])
{
    if (!pub) return PK_ERR_BAD_PARAM;
    slot_pub((uint8_t)(slot & 15u), pub);
    return PK_OK;
}

static void sim_sign_digest(const uint8_t digest[PK_DIGEST_SIZE],
                            uint8_t sig[PK_SIG_SIZE])
{
    uint8_t a[PK_DIGEST_SIZE], b[PK_DIGEST_SIZE];
    size_t i;
    mix32(0xC0FFEEu, digest, PK_DIGEST_SIZE, a);
    mix32(0xC0FFEEu ^ 0x55u, digest, PK_DIGEST_SIZE, b);
    for (i = 0; i < PK_SIG_SIZE; ++i) sig[i] = (uint8_t)(a[i & 31u] ^ b[i & 31u]);
}

pk_status_t pk_se_sign(uint16_t slot, const uint8_t digest[PK_DIGEST_SIZE],
                       uint8_t sig[PK_SIG_SIZE])
{
    (void)slot;
    if (!digest || !sig) return PK_ERR_BAD_PARAM;
    sim_sign_digest(digest, sig);
    return PK_OK;
}

pk_status_t pk_se_verify_stored(uint16_t pub_slot,
                                const uint8_t digest[PK_DIGEST_SIZE],
                                const uint8_t sig[PK_SIG_SIZE], bool *ok)
{
    uint8_t expect[PK_SIG_SIZE];
    uint8_t diff = 0;
    size_t i;
    (void)pub_slot;
    if (!digest || !sig || !ok) return PK_ERR_BAD_PARAM;
    sim_sign_digest(digest, expect);
    for (i = 0; i < PK_SIG_SIZE; ++i) diff |= (uint8_t)(sig[i] ^ expect[i]);
    *ok = (diff == 0u);
    return PK_OK;
}

pk_status_t pk_se_ecdh(uint16_t slot, const uint8_t peer_pub[PK_PUBKEY_SIZE],
                       uint8_t pms[PK_DIGEST_SIZE])
{
    uint8_t own_pub[PK_PUBKEY_SIZE];
    uint8_t buf[2u * PK_PUBKEY_SIZE];
    const uint8_t *a, *b;

    if (!peer_pub || !pms) return PK_ERR_BAD_PARAM;
    /* Own public key is derived from the slot, exactly like pk_se_genkey().
     * main uses SE_A_ECDH(2), card uses SE_B_ECDH(5); sorting the pair makes
     * the ECDH result symmetric on both sides. */
    slot_pub((uint8_t)(slot & 15u), own_pub);
    if (memcmp(own_pub, peer_pub, PK_PUBKEY_SIZE) <= 0) { a = own_pub; b = peer_pub; }
    else { a = peer_pub; b = own_pub; }
    memcpy(buf, a, PK_PUBKEY_SIZE);
    memcpy(buf + PK_PUBKEY_SIZE, b, PK_PUBKEY_SIZE);
    mix32(0xECD00000u, buf, sizeof(buf), pms);
    g_ecdh_seed = (uint32_t)pms[0] | ((uint32_t)pms[1] << 8) |
                  ((uint32_t)pms[2] << 16) | ((uint32_t)pms[3] << 24);
    return PK_OK;
}

pk_status_t pk_se_kdf_hkdf(uint16_t src_slot, uint16_t tgt_slot,
                           const uint8_t *info, size_t info_len,
                           uint8_t out[PK_DIGEST_SIZE],
                           uint8_t nonce[PK_NONCE_SIZE])
{
    uint8_t buf[64u];
    size_t n = 0;
    (void)src_slot;

    if (!info || !out) return PK_ERR_BAD_PARAM;
    if (info_len > sizeof(buf) - 4u) info_len = sizeof(buf) - 4u;
    buf[0] = (uint8_t)g_ecdh_seed;
    buf[1] = (uint8_t)(g_ecdh_seed >> 8);
    buf[2] = (uint8_t)(g_ecdh_seed >> 16);
    buf[3] = (uint8_t)(g_ecdh_seed >> 24);
    memcpy(buf + 4u, info, info_len);
    n = 4u + info_len;

    mix32(g_ecdh_seed ^ 0x4B4B4B4Bu, buf, n, out);
    memcpy(ctx()->slot[tgt_slot & 15u], out, PK_DIGEST_SIZE);
    if (nonce) mix32(g_ecdh_seed ^ 0x11111111u, buf, n, nonce);
    return PK_OK;
}

pk_status_t pk_se_derivekey(uint16_t parent_slot, uint16_t target_slot,
                            const uint8_t mac[PK_DIGEST_SIZE])
{
    uint8_t seed[PK_DIGEST_SIZE];
    uint8_t out[PK_DIGEST_SIZE];
    (void)mac;
    memcpy(seed, ctx()->slot[parent_slot & 15u], PK_DIGEST_SIZE);
    mix32(0x0E710E00u, seed, PK_DIGEST_SIZE, out);
    memcpy(ctx()->slot[target_slot & 15u], out, PK_DIGEST_SIZE);
    return PK_OK;
}

static uint32_t key_seed(uint16_t key_slot)
{
    const uint8_t *k = ctx()->slot[key_slot & 15u];
    return (uint32_t)k[0] | ((uint32_t)k[1] << 8) |
           ((uint32_t)k[2] << 16) | ((uint32_t)k[3] << 24);
}

static void sim_gcm(uint16_t key_slot, const uint8_t *aad, size_t aad_len,
                    const uint8_t iv[PK_GCM_IV_SIZE], const uint8_t *in,
                    size_t len, uint8_t *out, uint8_t tag[PK_GCM_TAG_SIZE],
                    const uint8_t *expect_tag, bool decrypt, bool *ok)
{
    uint32_t seed = key_seed(key_slot) ^ 0x6C000000u;
    uint8_t  tagbuf[192u];
    uint8_t  tag32[PK_DIGEST_SIZE];
    uint8_t  stream[PK_DIGEST_SIZE];
    uint32_t counter = 0;
    size_t n = 0, off = 0;
    const uint8_t *key = ctx()->slot[key_slot & 15u];
    const uint8_t *ct;
    uint8_t diff = 0;
    size_t i;

    if (aad && aad_len) {
        if (aad_len > 64u) aad_len = 64u;
        memcpy(tagbuf + n, aad, aad_len);
        n += aad_len;
    }
    memcpy(tagbuf + n, iv, PK_GCM_IV_SIZE);
    n += PK_GCM_IV_SIZE;

    while (off < len) {
        size_t take = len - off;
        uint8_t blk[8u];
        size_t j;
        if (take > PK_DIGEST_SIZE) take = PK_DIGEST_SIZE;
        blk[0] = (uint8_t)counter;
        blk[1] = (uint8_t)(counter >> 8);
        blk[2] = (uint8_t)(counter >> 16);
        blk[3] = (uint8_t)(counter >> 24);
        blk[4] = (uint8_t)seed;
        blk[5] = (uint8_t)(seed >> 8);
        blk[6] = (uint8_t)(seed >> 16);
        blk[7] = (uint8_t)(seed >> 24);
        mix32(seed ^ 0x51EAu, blk, sizeof(blk), stream);
        for (j = 0; j < take; ++j) out[off + j] = in[off + j] ^ stream[j];
        off += take;
        ++counter;
    }

    /* Authentication tag is always computed over the CIPHERTEXT:
     * encrypt -> out, decrypt -> in. */
    ct = decrypt ? in : out;
    if (len) {
        if (len > 64u) len = 64u;
        memcpy(tagbuf + n, ct, len);
        n += len;
    }
    memcpy(tagbuf + n, key, PK_DIGEST_SIZE);
    n += PK_DIGEST_SIZE;
    mix32(seed ^ 0x7A7A7A7Au, tagbuf, n, tag32);
    if (tag) memcpy(tag, tag32, PK_GCM_TAG_SIZE);
    if (expect_tag && ok) {
        for (i = 0; i < PK_GCM_TAG_SIZE; ++i)
            diff |= (uint8_t)(tag32[i] ^ expect_tag[i]);
        *ok = (diff == 0u);
    } else if (ok) {
        *ok = true;
    }
}

pk_status_t pk_se_gcm_encrypt(uint16_t key_slot,
                              const uint8_t *aad, size_t aad_len,
                              const uint8_t iv[PK_GCM_IV_SIZE],
                              const uint8_t *in, size_t len,
                              uint8_t *out, uint8_t tag[PK_GCM_TAG_SIZE])
{
    if (!iv || (!in && len) || (!out && len) || !tag) return PK_ERR_BAD_PARAM;
    sim_gcm(key_slot, aad, aad_len, iv, in, len, out, tag, NULL, false, NULL);
    return PK_OK;
}

pk_status_t pk_se_gcm_decrypt(uint16_t key_slot,
                              const uint8_t *aad, size_t aad_len,
                              const uint8_t iv[PK_GCM_IV_SIZE],
                              const uint8_t *in, size_t len,
                              const uint8_t tag[PK_GCM_TAG_SIZE],
                              uint8_t *out, bool *ok)
{
    if (!iv || (!in && len) || (!out && len) || !tag || !ok) return PK_ERR_BAD_PARAM;
    sim_gcm(key_slot, aad, aad_len, iv, in, len, out, NULL, tag, true, ok);
    return PK_OK;
}

pk_status_t pk_se_counter_read(uint8_t id, uint32_t *v)
{
    if (!v || id > 1u) return PK_ERR_BAD_PARAM;
    *v = ctx()->counter[id];
    return PK_OK;
}

pk_status_t pk_se_counter_increment(uint8_t id, uint32_t *v)
{
    if (!v || id > 1u) return PK_ERR_BAD_PARAM;
    if (ctx()->counter[id] != 0xFFFFFFFFu) ctx()->counter[id]++;
    *v = ctx()->counter[id];
    return PK_OK;
}

pk_status_t pk_se_updateextra(uint16_t value)
{
    ctx()->counter[PK_COUNTER_KEY_GEN] = value;
    return PK_OK;
}

pk_status_t pk_se_read_encrypted(uint16_t slot, uint8_t *out, size_t len)
{
    if (!out || len == 0u || len > PK_DIGEST_SIZE) return PK_ERR_BAD_PARAM;
    memcpy(out, ctx()->slot[slot & 15u], len);
    return PK_OK;
}

pk_status_t pk_se_write_encrypted(uint16_t slot, const uint8_t *in, size_t len)
{
    if (!in || len == 0u || len > PK_DIGEST_SIZE) return PK_ERR_BAD_PARAM;
    memcpy(ctx()->slot[slot & 15u], in, len);
    return PK_OK;
}

pk_status_t pk_se_privwrite(uint16_t slot, const uint8_t key[PK_DIGEST_SIZE],
                            const uint8_t pub[PK_PUBKEY_SIZE])
{
    (void)pub;
    if (!key) return PK_ERR_BAD_PARAM;
    memcpy(ctx()->slot[slot & 15u], key, PK_DIGEST_SIZE);
    return PK_OK;
}

pk_status_t pk_se_lock_config(void)
{
    ctx()->config_locked = true;
    return PK_OK;
}

pk_status_t pk_se_lock_data(void)
{
    ctx()->data_locked = true;
    return PK_OK;
}

pk_status_t pk_se_selftest(void) { return PK_OK; }

pk_status_t pk_se_info(uint8_t rev[4], bool *cfg_locked, bool *data_locked)
{
    if (!rev || !cfg_locked || !data_locked) return PK_ERR_BAD_PARAM;
    rev[0] = 0x60u; rev[1] = 0x02u; rev[2] = 0x00u; rev[3] = 0x00u;
    *cfg_locked = ctx()->config_locked;
    *data_locked = ctx()->data_locked;
    return PK_OK;
}

pk_status_t pk_se_secureboot(const uint8_t digest[PK_DIGEST_SIZE],
                             const uint8_t sig[PK_SIG_SIZE], bool *ok)
{
    uint8_t expect[PK_SIG_SIZE];
    uint8_t diff = 0;
    size_t i;
    if (!digest || !sig || !ok) return PK_ERR_BAD_PARAM;
    /* In the sim the secure-boot "signature" is produced by pk_se_sign(), so
     * validate the first 32 bytes of that signature.  On target this maps to
     * atcab_secureboot() with a real ECDSA/MAC signature. */
    sim_sign_digest(digest, expect);
    for (i = 0; i < PK_DIGEST_SIZE; ++i) diff |= (uint8_t)(sig[i] ^ expect[i]);
    *ok = (diff == 0u);
    return PK_OK;
}

pk_status_t pk_se_tamper_wipe(void)
{
    sim_ctx_t *c = ctx();
    memset(c->slot, 0, sizeof(c->slot));
    c->counter[0] = 0xFFFFFFFFu;
    c->counter[1] = 0xFFFFFFFFu;
    c->wiped = true;
    return PK_OK;
}

bool pk_se_is_wiped(void) { return ctx()->wiped; }


