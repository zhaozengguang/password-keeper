#ifndef FW_MAIN_LINK_MASTER_H
#define FW_MAIN_LINK_MASTER_H
#include <stdbool.h>
#include "pk/pk_status.h"
#include "pk/pk_protocol.h"

pk_status_t pk_link_attach(void);      /* detect + attest + ECDH + HKDF session */
pk_status_t pk_link_pin_begin(uint32_t *remaining);
pk_status_t pk_link_pin_verify(const char *pin, pk_pin_verify_rsp_t *out);
pk_status_t pk_link_domains(uint16_t offset, uint16_t count,
                            pk_domain_list_rsp_t *out);
pk_status_t pk_link_tags(uint16_t offset, uint16_t count,
                         pk_tag_list_rsp_t *out);
pk_status_t pk_link_accounts(const char *domain, uint16_t offset, uint16_t count,
                             pk_account_list_rsp_t *out);
pk_status_t pk_link_search(const char *query, uint16_t offset, uint16_t count,
                           pk_account_list_rsp_t *out);
pk_status_t pk_link_get_password(const char *domain, const char *tag,
                                 pk_password_rsp_t *out);
pk_status_t pk_link_generate_begin(const char *domain, const char *tag,
                                   pk_gen_rsp_t *out);
pk_status_t pk_link_generate_next(pk_gen_rsp_t *out);
pk_status_t pk_link_generate_accept(const char *domain, const char *tag,
                                    pk_gen_rsp_t *out);
pk_status_t pk_link_generate_cancel(void);
pk_status_t pk_link_import_info(pk_import_info_t *out);
pk_status_t pk_link_import_commit(void);
pk_status_t pk_link_import_drop(void);
pk_status_t pk_link_put(const pk_put_req_t *req);
bool        pk_link_is_attached(void);
void        pk_link_detach(void);

#endif
