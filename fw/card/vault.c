#include "fw/card/vault.h"
#include "pk/pk_se.h"
#include "pk/pk_hw.h"
#include "pk/pk_slots.h"
#include <string.h>
#include <stdio.h>

#define VAULT_MAGIC   0x50564B32u

typedef struct {
    uint32_t magic;
    uint16_t count;
    uint16_t reserved;
    uint8_t  salt[PK_SALT_SIZE];
} vault_hdr_t;

typedef struct {
    uint8_t  hash[PK_DIGEST_SIZE];
    char     domain[PK_DOMAIN_MAX];
    char     tag_name[PK_TAG_MAX];
    char     account[PK_ACCOUNT_NAME_MAX];
    uint8_t  flags, length, charset, reserved;
    uint32_t version;
    uint8_t  salt[PK_SALT_SIZE], iv[PK_GCM_IV_SIZE], ct_len, pad[7];
    uint8_t  ciphertext[PK_PASSWORD_MAX], gcm_tag[PK_GCM_TAG_SIZE];
} vault_rec_t;

typedef struct {
    vault_hdr_t hdr;
    vault_rec_t recs[PK_VAULT_MAX_RECORDS];
} vault_db_t;

static vault_db_t s_db;
#define s_hdr s_db.hdr
#define s_rec s_db.recs

static struct {
    bool active;
    uint16_t idx;
    char domain[PK_DOMAIN_MAX], tag[PK_TAG_MAX], account[PK_ACCOUNT_NAME_MAX];
    uint8_t length, charset, pw_len;
    uint32_t generation;
    uint8_t password[PK_PASSWORD_MAX];
} s_draft;

static void vault_save(void)
{
    pk_hw_flash_write(PK_VAULT_FLASH_BASE, &s_db, sizeof(s_db));
}

static void vault_load(void)
{
    memset(&s_db, 0, sizeof(s_db));
    pk_hw_flash_read(PK_VAULT_FLASH_BASE, &s_db, sizeof(s_db));
}

static char lower_c(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static bool contains(const char *hay, const char *needle)
{
    size_t nlen, hlen, i;
    if (!needle || !*needle) return true;
    if (!hay) return false;
    nlen = strlen(needle); hlen = strlen(hay);
    if (nlen > hlen) return false;
    for (i = 0; i + nlen <= hlen; ++i) {
        size_t j; bool hit = true;
        for (j = 0; j < nlen; ++j)
            if (lower_c(hay[i+j]) != lower_c(needle[j])) { hit=false; break; }
        if (hit) return true;
    }
    return false;
}

static void account_hash(const char *domain, const char *tag, uint8_t out[PK_DIGEST_SIZE])
{
    char buf[PK_DOMAIN_MAX + PK_TAG_MAX + 2u];
    size_t n = strlen(domain);
    memcpy(buf, domain, n); buf[n++] = '/';
    strncpy(buf + n, tag, sizeof(buf) - n - 1u);
    (void)pk_se_sha256((const uint8_t *)buf, strlen(buf), out);
}

static int vault_find(const char *domain, const char *tag)
{
    char norm[PK_DOMAIN_MAX];
    uint8_t hash[PK_DIGEST_SIZE];
    uint16_t i;
    if (pk_domain_normalize(domain, norm, sizeof(norm)) != PK_OK) return -1;
    account_hash(norm, tag, hash);
    for (i = 0; i < s_hdr.count; ++i)
        if (memcmp(s_rec[i].hash, hash, PK_DIGEST_SIZE) == 0) return (int)i;
    return -1;
}

static void fill_entry(pk_account_entry_t *e, const vault_rec_t *r)
{
    memset(e, 0, sizeof(*e));
    strncpy(e->domain, r->domain, PK_DOMAIN_MAX - 1u);
    strncpy(e->tag, r->tag_name, PK_TAG_MAX - 1u);
    strncpy(e->account, r->account, PK_ACCOUNT_NAME_MAX - 1u);
    e->flags = r->flags; e->length = r->length; e->charset = r->charset;
    e->version = r->version;
}

static void make_password(const uint8_t seed[PK_DIGEST_SIZE], uint8_t charset,
                          uint8_t length, uint8_t *out)
{
    static const char lo[] = "abcdefghijklmnopqrstuvwxyz";
    static const char up[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    static const char di[] = "0123456789";
    static const char sy[] = "!@#$%^&*()-_=+";
    static const char an[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    char set[160];
    size_t n=0,i;
    uint8_t rnd[64], limit;

    #define APPEND(x) do { size_t l_=strlen(x); if (n+l_<sizeof(set)) { memcpy(set+n,x,l_); n+=l_; } } while (0)
    if (charset & PK_CHARSET_LOWER) APPEND(lo);
    if (charset & PK_CHARSET_UPPER) APPEND(up);
    if (charset & PK_CHARSET_DIGIT) APPEND(di);
    if (charset & PK_CHARSET_SYMBOL) APPEND(sy);
    if (charset & PK_CHARSET_ALNUM) APPEND(an);
    if (!n) APPEND(an);
    #undef APPEND

    (void)pk_se_random(rnd);
    (void)pk_se_random(rnd + 32u);
    limit = (uint8_t)(256u - (256u % n));
    for (i = 0; i < length && i < PK_PASSWORD_MAX; ++i) {
        uint8_t b = (i < 32u) ? seed[i] : rnd[i - 32u];
        if (b >= limit) b = (uint8_t)(b % n);
        out[i] = (uint8_t)set[b % n];
    }
}

static void seed_record(vault_rec_t *r, const char *domain, const char *tag,
                        const char *account)
{
    uint8_t rnd[PK_NONCE_SIZE];
    memset(r, 0, sizeof(*r));
    strncpy(r->domain, domain, PK_DOMAIN_MAX - 1u);
    strncpy(r->tag_name, tag, PK_TAG_MAX - 1u);
    strncpy(r->account, account, PK_ACCOUNT_NAME_MAX - 1u);
    account_hash(domain, tag, r->hash);
    r->flags = PK_REC_DERIVED;
    r->length = PK_GEN_DEFAULT_LEN;
    r->charset = PK_CHARSET_ALNUM | PK_CHARSET_SYMBOL;
    r->version = 1u;
    (void)pk_se_random(rnd);
    memcpy(r->salt, rnd, PK_SALT_SIZE);
    memcpy(r->iv, rnd + PK_SALT_SIZE, PK_GCM_IV_SIZE);
}

static bool term_seen(const char *terms, size_t term_size, uint16_t n, const char *name)
{
    uint16_t i;
    for (i = 0; i < n; ++i)
        if (strcmp(terms + (i * term_size), name) == 0) return true;
    return false;
}

void pk_vault_init(void)
{
    uint8_t rnd[PK_NONCE_SIZE];
    vault_load();
    if (s_hdr.magic != VAULT_MAGIC) {
        memset(&s_hdr, 0, sizeof(s_hdr)); memset(s_rec, 0, sizeof(s_rec));
        s_hdr.magic = VAULT_MAGIC; s_hdr.count = 6u;
        (void)pk_se_random(rnd); memcpy(s_hdr.salt, rnd, PK_SALT_SIZE);
        seed_record(&s_rec[0], "example.com", "web", "user@example.com");
        seed_record(&s_rec[1], "example.com", "admin", "root@example.com");
        seed_record(&s_rec[2], "github.com", "personal", "octocat");
        seed_record(&s_rec[3], "github.com", "work", "dev@company.com");
        seed_record(&s_rec[4], "mail.google.com", "primary", "me@gmail.com");
        seed_record(&s_rec[5], "mail.google.com", "work", "me@company.com");
        vault_save();
    }
    if (s_hdr.count > PK_VAULT_MAX_RECORDS) s_hdr.count = PK_VAULT_MAX_RECORDS;
    pk_vault_generate_cancel();
}

pk_status_t pk_vault_domains(uint16_t offset, uint16_t count, pk_domain_list_rsp_t *out)
{
    uint16_t total=0, shown=0,i;
    if (!out) return PK_ERR_BAD_PARAM;
    memset(out,0,sizeof(*out));
    if (count > PK_TERM_LIST_MAX) count = PK_TERM_LIST_MAX;
    for (i=0; i<s_hdr.count; ++i) {
        if (!term_seen((const char *)out->names, sizeof(out->names[0]), shown, s_rec[i].domain)) {
            if (total >= offset && shown < count) {
                strncpy(out->names[shown], s_rec[i].domain, PK_DOMAIN_MAX - 1u);
                ++shown;
            }
            ++total;
        }
    }
    out->total=total; out->count=shown; return PK_OK;
}

pk_status_t pk_vault_tags(uint16_t offset, uint16_t count, pk_tag_list_rsp_t *out)
{
    uint16_t total=0, shown=0,i;
    if (!out) return PK_ERR_BAD_PARAM;
    memset(out,0,sizeof(*out));
    if (count > PK_TERM_LIST_MAX) count = PK_TERM_LIST_MAX;
    for (i=0; i<s_hdr.count; ++i) {
        if (!term_seen((const char *)out->names, sizeof(out->names[0]), shown, s_rec[i].tag_name)) {
            if (total >= offset && shown < count) {
                strncpy(out->names[shown], s_rec[i].tag_name, PK_TAG_MAX - 1u);
                ++shown;
            }
            ++total;
        }
    }
    out->total=total; out->count=shown; return PK_OK;
}

pk_status_t pk_vault_accounts(const char *domain, uint16_t offset, uint16_t count,
                              pk_account_list_rsp_t *out)
{
    char norm[PK_DOMAIN_MAX]; uint16_t total=0, shown=0,i;
    if (!domain || !out) return PK_ERR_BAD_PARAM;
    memset(out,0,sizeof(*out));
    if (pk_domain_normalize(domain,norm,sizeof(norm))!=PK_OK) return PK_ERR_BAD_PARAM;
    if (count > PK_ACCOUNT_LIST_MAX) count = PK_ACCOUNT_LIST_MAX;
    for (i=0;i<s_hdr.count;++i) if (strcmp(s_rec[i].domain,norm)==0) {
        if (total >= offset && shown < count) { fill_entry(&out->accounts[shown], &s_rec[i]); ++shown; }
        ++total;
    }
    out->total=total; out->count=shown; return PK_OK;
}

pk_status_t pk_vault_search(const char *query, uint16_t offset, uint16_t count,
                            pk_account_list_rsp_t *out)
{
    char norm[PK_DOMAIN_MAX]; uint16_t total=0,shown=0,i;
    if (!query || !out) return PK_ERR_BAD_PARAM;
    memset(out,0,sizeof(*out));
    (void)pk_domain_normalize(query,norm,sizeof(norm));
    if (count > PK_ACCOUNT_LIST_MAX) count = PK_ACCOUNT_LIST_MAX;
    for (i=0;i<s_hdr.count;++i) {
        vault_rec_t *r=&s_rec[i];
        if (contains(r->domain,norm) || contains(r->tag_name,query) || contains(r->account,query)) {
            if (total >= offset && shown < count) { fill_entry(&out->accounts[shown], r); ++shown; }
            ++total;
        }
    }
    out->total=total; out->count=shown; return PK_OK;
}

static pk_status_t fill_password(pk_password_rsp_t *out, const vault_rec_t *r)
{
    memset(out,0,sizeof(*out)); out->flags=r->flags; out->length=r->length;
    out->charset=r->charset; out->version=r->version;
    if (r->flags & PK_REC_STORED) {
        uint8_t pt[PK_PASSWORD_MAX]; bool ok=false;
        if (r->ct_len > PK_PASSWORD_MAX) return PK_ERR_SE;
        if (pk_se_gcm_decrypt(SE_B_VAULT_KEY,r->hash,PK_DIGEST_SIZE,r->iv,r->ciphertext,
                              r->ct_len,r->gcm_tag,pt,&ok)!=PK_OK) return PK_ERR_SE;
        if (!ok) return PK_ERR_GCM_TAG;
        out->pw_len=r->ct_len; memcpy(out->password,pt,r->ct_len); pk_hw_zero(pt,sizeof(pt));
    } else {
        char info[220]; uint8_t kdf[PK_DIGEST_SIZE]; int n;
        n=snprintf(info,sizeof(info),"%s/%s/%s/%lu",PK_KDF_INFO_PW,r->domain,r->tag_name,(unsigned long)r->version);
        if (n<=0) return PK_ERR_SE;
        if (pk_se_kdf_hkdf(SE_B_MASTER,SE_B_RESERVED_12,(const uint8_t*)info,(size_t)n,kdf,NULL)!=PK_OK) return PK_ERR_SE;
        make_password(kdf,r->charset,r->length,out->password); out->pw_len=r->length; pk_hw_zero(kdf,sizeof(kdf));
    }
    return PK_OK;
}

pk_status_t pk_vault_get(const char *domain,const char *tag,pk_password_rsp_t *out)
{
    int idx;
    if (!domain||!tag||!out) return PK_ERR_BAD_PARAM;
    idx=vault_find(domain,tag); if (idx<0) return PK_ERR_NOT_FOUND;
    return fill_password(out,&s_rec[idx]);
}

pk_status_t pk_vault_generate_begin(const char *domain,const char *tag,pk_gen_rsp_t *out)
{
    int idx;
    if (!domain||!tag||!out) return PK_ERR_BAD_PARAM;
    idx=vault_find(domain,tag); if (idx<0) return PK_ERR_NOT_FOUND;
    pk_vault_generate_cancel(); s_draft.active=true; s_draft.idx=(uint16_t)idx;
    strncpy(s_draft.domain,s_rec[idx].domain,PK_DOMAIN_MAX-1u);
    strncpy(s_draft.tag,s_rec[idx].tag_name,PK_TAG_MAX-1u);
    strncpy(s_draft.account,s_rec[idx].account,PK_ACCOUNT_NAME_MAX-1u);
    s_draft.length=s_rec[idx].length?s_rec[idx].length:PK_GEN_DEFAULT_LEN;
    s_draft.charset=s_rec[idx].charset?s_rec[idx].charset:(PK_CHARSET_ALNUM|PK_CHARSET_SYMBOL);
    return pk_vault_generate_next(out);
}

pk_status_t pk_vault_generate_next(pk_gen_rsp_t *out)
{
    char info[220]; uint8_t kdf[PK_DIGEST_SIZE]; int n; vault_rec_t *r;
    if (!out||!s_draft.active) return PK_ERR_NOT_FOUND;
    r=&s_rec[s_draft.idx]; s_draft.generation++;
    n=snprintf(info,sizeof(info),"pk/gen/%s/%s/%s/%lu",r->domain,r->tag_name,r->account,(unsigned long)s_draft.generation);
    if (n<=0) return PK_ERR_SE;
    if (pk_se_kdf_hkdf(SE_B_MASTER,SE_B_RESERVED_12,(const uint8_t*)info,(size_t)n,kdf,NULL)!=PK_OK) return PK_ERR_SE;
    make_password(kdf,s_draft.charset,s_draft.length,s_draft.password);
    s_draft.pw_len=s_draft.length; pk_hw_zero(kdf,sizeof(kdf));
    memset(out,0,sizeof(*out)); out->generation=s_draft.generation; out->length=s_draft.length;
    out->charset=s_draft.charset; out->pw_len=s_draft.pw_len; memcpy(out->password,s_draft.password,s_draft.pw_len);
    return PK_OK;
}

pk_status_t pk_vault_generate_accept(const char *domain,const char *tag,pk_gen_rsp_t *out)
{
    vault_rec_t *r; uint8_t rnd[PK_NONCE_SIZE]; int idx;
    if (!domain||!tag||!out||!s_draft.active) return PK_ERR_NOT_FOUND;
    idx=vault_find(domain,tag); if (idx<0 || idx!=(int)s_draft.idx) return PK_ERR_NOT_FOUND;
    r=&s_rec[idx]; r->length=s_draft.length; r->charset=s_draft.charset;
    if (pk_se_random(rnd)!=PK_OK) return PK_ERR_SE;
    memcpy(r->iv,rnd,PK_GCM_IV_SIZE);
    if (pk_se_gcm_encrypt(SE_B_VAULT_KEY,r->hash,PK_DIGEST_SIZE,r->iv,s_draft.password,
                          s_draft.pw_len,r->ciphertext,r->gcm_tag)!=PK_OK) return PK_ERR_SE;
    r->ct_len=s_draft.pw_len; r->flags=PK_REC_STORED; r->version++;
    vault_save(); pk_vault_generate_cancel();
    memset(out,0,sizeof(*out)); out->length=r->length; out->charset=r->charset; out->pw_len=r->ct_len;
    return PK_OK;
}

void pk_vault_generate_cancel(void)
{
    pk_hw_zero(&s_draft,sizeof(s_draft)); s_draft.active=false;
}

pk_status_t pk_vault_put(const pk_put_req_t *req)
{
    char norm[PK_DOMAIN_MAX]; vault_rec_t *r; uint8_t rnd[PK_NONCE_SIZE]; int idx;
    if (!req) return PK_ERR_BAD_PARAM;
    if (pk_domain_normalize(req->domain,norm,sizeof(norm))!=PK_OK) return PK_ERR_BAD_PARAM;
    idx=vault_find(norm,req->tag);
    if (idx<0) {
        if (s_hdr.count>=PK_VAULT_MAX_RECORDS) return PK_ERR_FULL;
        idx=(int)s_hdr.count++; seed_record(&s_rec[idx],norm,req->tag,req->account);
    }
    r=&s_rec[idx]; strncpy(r->account,req->account,PK_ACCOUNT_NAME_MAX-1u);
    r->length=req->length?req->length:PK_GEN_DEFAULT_LEN;
    if (r->length>PK_PASSWORD_MAX) r->length=PK_PASSWORD_MAX;
    r->charset=req->charset?req->charset:(PK_CHARSET_ALNUM|PK_CHARSET_SYMBOL); r->version++;
    if (req->secret_len) {
        uint8_t len=req->secret_len; if (len>PK_PASSWORD_MAX) len=PK_PASSWORD_MAX;
        (void)pk_se_random(rnd); memcpy(r->iv,rnd,PK_GCM_IV_SIZE);
        if (pk_se_gcm_encrypt(SE_B_VAULT_KEY,r->hash,PK_DIGEST_SIZE,r->iv,req->secret,
                              len,r->ciphertext,r->gcm_tag)!=PK_OK) return PK_ERR_SE;
        r->ct_len=len; r->flags=PK_REC_STORED;
    } else {
        r->ct_len=0; r->flags=PK_REC_DERIVED; memset(r->ciphertext,0,sizeof(r->ciphertext)); memset(r->gcm_tag,0,sizeof(r->gcm_tag));
    }
    vault_save(); return PK_OK;
}

pk_status_t pk_vault_del(const pk_account_key_t *key)
{
    int idx;
    if (!key) return PK_ERR_BAD_PARAM;
    idx=vault_find(key->domain,key->tag); if (idx<0) return PK_ERR_NOT_FOUND;
    if ((uint16_t)idx+1u<s_hdr.count) memmove(&s_rec[idx],&s_rec[idx+1],
        (size_t)(s_hdr.count-(uint16_t)idx-1u)*sizeof(vault_rec_t));
    memset(&s_rec[s_hdr.count-1u],0,sizeof(vault_rec_t)); --s_hdr.count; vault_save(); return PK_OK;
}

