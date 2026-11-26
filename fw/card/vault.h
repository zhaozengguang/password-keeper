#ifndef FW_CARD_VAULT_H
#define FW_CARD_VAULT_H
#include "pk/pk_status.h"
#include "pk/pk_protocol.h"

void        pk_vault_init(void);
pk_status_t pk_vault_domains(uint16_t offset, uint16_t count,
                             pk_domain_list_rsp_t *out);
pk_status_t pk_vault_tags(uint16_t offset, uint16_t count,
                          pk_tag_list_rsp_t *out);
pk_status_t pk_vault_accounts(const char *domain, uint16_t offset,
                              uint16_t count, pk_account_list_rsp_t *out);
pk_status_t pk_vault_search(const char *query, uint16_t offset,
                            uint16_t count, pk_account_list_rsp_t *out);
pk_status_t pk_vault_get(const char *domain, const char *tag,
                         pk_password_rsp_t *out);
pk_status_t pk_vault_generate_begin(const char *domain, const char *tag,
                                    pk_gen_rsp_t *out);
pk_status_t pk_vault_generate_next(pk_gen_rsp_t *out);
pk_status_t pk_vault_generate_accept(const char *domain, const char *tag,
                                     pk_gen_rsp_t *out);
void        pk_vault_generate_cancel(void);
pk_status_t pk_vault_put(const pk_put_req_t *req);
pk_status_t pk_vault_del(const pk_account_key_t *key);

#endif
