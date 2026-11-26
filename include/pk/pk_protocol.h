#ifndef PK_PROTOCOL_H
#define PK_PROTOCOL_H

#include <stdint.h>
#include <stddef.h>
#include "pk_config.h"
#include "pk_status.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------- */
/* Wire frame (SPI, main = master, card = slave)                             */
/*   [ magic0 magic1 ver cmd seq_lo seq_hi len_lo len_hi flags status ]      */
/*   [ payload (len) ] [ crc16_le ]                                          */
/*   When flags & PK_FLAG_ENC: payload = GCM ciphertext || 16-byte tag,      */
/*   AAD = the 10-byte header (with seq as anti-replay).                     */
/* ------------------------------------------------------------------------- */
typedef struct {
    uint8_t  magic[2];
    uint8_t  ver;
    uint8_t  cmd;
    uint16_t seq;
    uint16_t len;
    uint8_t  flags;
    uint8_t  status;
} pk_hdr_t;

typedef enum {
    PK_FLAG_NONE  = 0x00u,
    PK_FLAG_ENC   = 0x01u,
    PK_FLAG_RSP   = 0x02u,
    PK_FLAG_ERROR = 0x04u
} pk_flag_t;

typedef enum {
    PK_CMD_HELLO       = 0x01u,
    PK_CMD_ATTEST      = 0x02u,
    PK_CMD_ECDH        = 0x03u,
    PK_CMD_PIN_BEGIN   = 0x10u,
    PK_CMD_PIN_VERIFY  = 0x11u,
    PK_CMD_PIN_CHANGE  = 0x12u,
    PK_CMD_LIST        = 0x20u,   /* unique domains                */
    PK_CMD_LOOKUP      = 0x21u,   /* exact domain+tag password     */
    PK_CMD_PUT         = 0x22u,
    PK_CMD_DEL         = 0x23u,
    PK_CMD_TAGS        = 0x24u,   /* unique tags                   */
    PK_CMD_ACCOUNTS    = 0x25u,   /* accounts within one domain    */
    PK_CMD_SEARCH      = 0x26u,   /* account search by domain/tag  */
    PK_CMD_GEN_BEGIN   = 0x30u,   /* generate first candidate      */
    PK_CMD_GEN_NEXT    = 0x31u,   /* continue generating           */
    PK_CMD_GEN_ACCEPT  = 0x32u,   /* save current candidate        */
    PK_CMD_GEN_CANCEL  = 0x33u,
    PK_CMD_IMPORT_INFO   = 0x40u,
    PK_CMD_IMPORT_COMMIT = 0x41u,
    PK_CMD_IMPORT_DROP   = 0x42u,
    PK_CMD_STATUS      = 0x2Eu,
    PK_CMD_WIPE        = 0x2Fu
} pk_cmd_t;

/* --- payloads ------------------------------------------------------------ */
typedef struct {
    uint8_t  fw_digest[PK_DIGEST_SIZE];
    uint8_t  serial[9];
    uint8_t  cfg_locked;
    uint8_t  data_locked;
    uint32_t pin_fails;
    uint8_t  pubkey[PK_PUBKEY_SIZE];
} pk_hello_rsp_t;

typedef struct { uint8_t challenge[PK_NONCE_SIZE]; } pk_attest_req_t;

typedef struct {
    uint8_t  sig[PK_SIG_SIZE];
    uint8_t  pubkey[PK_PUBKEY_SIZE];
    uint8_t  fw_digest[PK_DIGEST_SIZE];
    uint32_t pin_fails;
} pk_attest_rsp_t;

typedef struct {
    uint8_t  pubkey[PK_PUBKEY_SIZE];
    uint8_t  iv[PK_GCM_IV_SIZE];
} pk_ecdh_req_t;

typedef struct {
    uint8_t  pubkey[PK_PUBKEY_SIZE];
    uint8_t  kdf_nonce[PK_NONCE_SIZE];
} pk_ecdh_rsp_t;

typedef struct { uint8_t nonce[PK_NONCE_SIZE]; uint32_t remaining; } pk_pin_begin_rsp_t;

/* The PIN is sent only after PK_CMD_ECDH established an AES-GCM session, so it
 * is never on the wire in clear.  SE_B computes SHA256(PIN||SALT) and performs
 * the CheckMac comparison internally -- the MCU never sees the PIN verifier. */
typedef struct {
    char pin[PK_PIN_MAX + 1u];
} pk_pin_verify_req_t;

typedef struct {
    uint8_t  ok;
    uint8_t  status;
    uint32_t remaining;
    uint32_t delay_ms;
} pk_pin_verify_rsp_t;

typedef struct { uint16_t offset; uint16_t count; } pk_list_req_t;

typedef struct {
    uint16_t total;
    uint16_t count;
    char     names[PK_TERM_LIST_MAX][PK_DOMAIN_MAX];
} pk_domain_list_rsp_t;

typedef struct {
    uint16_t total;
    uint16_t count;
    char     names[PK_TERM_LIST_MAX][PK_TAG_MAX];
} pk_tag_list_rsp_t;

typedef struct {
    char     domain[PK_DOMAIN_MAX];
    uint16_t offset;
    uint16_t count;
} pk_account_list_req_t;

typedef struct {
    char     query[PK_DOMAIN_MAX];
    uint16_t offset;
    uint16_t count;
} pk_search_req_t;

typedef struct {
    char domain[PK_DOMAIN_MAX];
    char tag[PK_TAG_MAX];
} pk_account_key_t;

/* Password policy (plaintext metadata, not secret) */
#define PK_CHARSET_ALNUM   0x01u
#define PK_CHARSET_UPPER   0x02u
#define PK_CHARSET_LOWER   0x04u
#define PK_CHARSET_DIGIT   0x08u
#define PK_CHARSET_SYMBOL  0x10u
#define PK_REC_DERIVED     0x01u
#define PK_REC_STORED      0x02u

typedef struct {
    char     domain[PK_DOMAIN_MAX];
    char     tag[PK_TAG_MAX];
    char     account[PK_ACCOUNT_NAME_MAX];
    uint8_t  flags;
    uint8_t  length;
    uint8_t  charset;
    uint8_t  reserved;
    uint32_t version;
} pk_account_entry_t;

typedef struct {
    uint16_t total;
    uint16_t count;
    pk_account_entry_t accounts[PK_ACCOUNT_LIST_MAX];
} pk_account_list_rsp_t;

typedef struct {
    uint8_t  flags;
    uint8_t  length;
    uint8_t  charset;
    uint8_t  reserved;
    uint32_t version;
    uint8_t  pw_len;
    uint8_t  password[PK_PASSWORD_MAX];
} pk_password_rsp_t;

typedef struct {
    uint32_t generation;
    uint8_t  length;
    uint8_t  charset;
    uint8_t  pw_len;
    uint8_t  reserved;
    uint8_t  password[PK_PASSWORD_MAX];
} pk_gen_rsp_t;

/* Fixed-size tuple delivered over the switch-enabled serial port. */
typedef struct {
    uint16_t magic;
    uint16_t size;
    char     domain[PK_DOMAIN_MAX];
    char     tag[PK_TAG_MAX];
    char     account[PK_ACCOUNT_NAME_MAX];
    char     password[PK_PASSWORD_MAX];
    uint16_t crc;
} pk_import_pkt_t;

/* Metadata safe to reveal to the main board before confirmation. */
typedef struct {
    uint8_t present;
    uint8_t valid;
    char    domain[PK_DOMAIN_MAX];
    char    tag[PK_TAG_MAX];
    char    account[PK_ACCOUNT_NAME_MAX];
} pk_import_info_t;

typedef struct {
    char     domain[PK_DOMAIN_MAX];
    char     tag[PK_TAG_MAX];
    char     account[PK_ACCOUNT_NAME_MAX];
    uint8_t  length;
    uint8_t  charset;
    uint8_t  secret_len;
    uint8_t  reserved;
    uint8_t  secret[PK_PASSWORD_MAX];
} pk_put_req_t;

_Static_assert(sizeof(pk_domain_list_rsp_t) <= PK_FRAME_MAX_PLAIN_PAYLOAD, "domain list too large");
_Static_assert(sizeof(pk_tag_list_rsp_t) <= PK_FRAME_MAX_PLAIN_PAYLOAD, "tag list too large");
_Static_assert(sizeof(pk_account_list_rsp_t) <= PK_FRAME_MAX_PLAIN_PAYLOAD, "account list too large");
_Static_assert(sizeof(pk_password_rsp_t) <= PK_FRAME_MAX_PLAIN_PAYLOAD, "password response too large");
_Static_assert(sizeof(pk_gen_rsp_t) <= PK_FRAME_MAX_PLAIN_PAYLOAD, "generator response too large");
_Static_assert(sizeof(pk_put_req_t) <= PK_FRAME_MAX_PLAIN_PAYLOAD, "put request too large");
_Static_assert(sizeof(pk_import_pkt_t) <= PK_IMPORT_RAM_SIZE, "import packet exceeds RAM section");
_Static_assert(sizeof(pk_import_info_t) <= PK_FRAME_MAX_PLAIN_PAYLOAD, "import info too large");

/* --- API ----------------------------------------------------------------- */
uint16_t    pk_crc16(const uint8_t *data, size_t len);
void        pk_hdr_to_bytes(const pk_hdr_t *h, uint8_t out[PK_FRAME_HEADER_SIZE]);
void        pk_bytes_to_hdr(const uint8_t in[PK_FRAME_HEADER_SIZE], pk_hdr_t *h);
void        pk_hdr_init(pk_hdr_t *h, uint8_t cmd, uint16_t seq,
                        uint8_t flags, uint8_t status, uint16_t len);
/* Per-sequence GCM IV: never reuse (base_iv, seq) for a given session key. */
void        pk_link_iv(const uint8_t base_iv[PK_GCM_IV_SIZE], uint16_t seq,
                       uint8_t out[PK_GCM_IV_SIZE]);
pk_status_t pk_frame_encode(uint8_t cmd, uint16_t seq, uint8_t flags,
                            uint8_t status, const uint8_t *payload,
                            uint16_t len, uint8_t *out, uint16_t cap,
                            uint16_t *out_len);
pk_status_t pk_frame_decode(const uint8_t *buf, uint16_t len, pk_hdr_t *hdr,
                            const uint8_t **payload, uint16_t *payload_len);

/* Normalise "https://User@Example.COM:443/path" -> "example.com" */
pk_status_t pk_domain_normalize(const char *in, char *out, size_t cap);

#ifdef __cplusplus
}
#endif
#endif /* PK_PROTOCOL_H */
