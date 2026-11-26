#ifndef PK_SE_H
#define PK_SE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "pk_status.h"
#include "pk_config.h"
#include "pk_slots.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Thin secure-element API.  On target, fw/shared/pk_se_atca.c implements every
 * function as a 1:1 wrapper over CryptoAuthLib atcab_*() calls.  On host,
 * src/sim/pk_se_sim.c is a deterministic test double.  Firmware logic NEVER
 * implements crypto itself -> requirement 9.
 */
pk_status_t pk_se_init(bool main_board);
pk_status_t pk_se_info(uint8_t rev[4], bool *cfg_locked, bool *data_locked);
pk_status_t pk_se_selftest(void);
pk_status_t pk_se_secureboot(const uint8_t digest[PK_DIGEST_SIZE],
                             const uint8_t sig[PK_SIG_SIZE], bool *ok);
pk_status_t pk_se_random(uint8_t out[PK_NONCE_SIZE]);
pk_status_t pk_se_sha256(const uint8_t *msg, size_t len,
                         uint8_t out[PK_DIGEST_SIZE]);
pk_status_t pk_se_hmac(uint16_t slot, const uint8_t *msg, size_t len,
                       uint8_t out[PK_DIGEST_SIZE]);
pk_status_t pk_se_mac(uint16_t slot, const uint8_t challenge[PK_NONCE_SIZE],
                      uint8_t out[PK_DIGEST_SIZE]);
pk_status_t pk_se_checkmac(uint16_t key_slot,
                           const uint8_t challenge[PK_NONCE_SIZE],
                           const uint8_t response[PK_DIGEST_SIZE],
                           const uint8_t other[PK_DIGEST_SIZE], bool *ok);
pk_status_t pk_se_nonce_passthrough(const uint8_t in[PK_NONCE_SIZE]);
pk_status_t pk_se_gendig(uint16_t slot, const uint8_t *other, size_t len);
pk_status_t pk_se_genkey(uint16_t slot, uint8_t pub[PK_PUBKEY_SIZE]);
pk_status_t pk_se_sign(uint16_t slot, const uint8_t digest[PK_DIGEST_SIZE],
                       uint8_t sig[PK_SIG_SIZE]);
pk_status_t pk_se_verify_stored(uint16_t pub_slot,
                                const uint8_t digest[PK_DIGEST_SIZE],
                                const uint8_t sig[PK_SIG_SIZE], bool *ok);
pk_status_t pk_se_ecdh(uint16_t slot, const uint8_t peer_pub[PK_PUBKEY_SIZE],
                       uint8_t pms[PK_DIGEST_SIZE]);
pk_status_t pk_se_kdf_hkdf(uint16_t src_slot, uint16_t tgt_slot,
                           const uint8_t *info, size_t info_len,
                           uint8_t out[PK_DIGEST_SIZE],
                           uint8_t nonce[PK_NONCE_SIZE]);
pk_status_t pk_se_derivekey(uint16_t parent_slot, uint16_t target_slot,
                            const uint8_t mac[PK_DIGEST_SIZE]);
pk_status_t pk_se_gcm_encrypt(uint16_t key_slot,
                              const uint8_t *aad, size_t aad_len,
                              const uint8_t iv[PK_GCM_IV_SIZE],
                              const uint8_t *in, size_t len,
                              uint8_t *out, uint8_t tag[PK_GCM_TAG_SIZE]);
pk_status_t pk_se_gcm_decrypt(uint16_t key_slot,
                              const uint8_t *aad, size_t aad_len,
                              const uint8_t iv[PK_GCM_IV_SIZE],
                              const uint8_t *in, size_t len,
                              const uint8_t tag[PK_GCM_TAG_SIZE],
                              uint8_t *out, bool *ok);
pk_status_t pk_se_counter_read(uint8_t id, uint32_t *v);
pk_status_t pk_se_counter_increment(uint8_t id, uint32_t *v);
pk_status_t pk_se_updateextra(uint16_t value);
pk_status_t pk_se_read_encrypted(uint16_t slot, uint8_t *out, size_t len);
pk_status_t pk_se_write_encrypted(uint16_t slot, const uint8_t *in, size_t len);
pk_status_t pk_se_privwrite(uint16_t slot, const uint8_t key[PK_DIGEST_SIZE],
                            const uint8_t pub[PK_PUBKEY_SIZE]);
pk_status_t pk_se_lock_config(void);
pk_status_t pk_se_lock_data(void);
pk_status_t pk_se_tamper_wipe(void);
bool        pk_se_is_wiped(void);

#ifdef __cplusplus
}
#endif
#endif /* PK_SE_H */
