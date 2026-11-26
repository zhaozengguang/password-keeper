#include "fw/main/app.h"
#include "fw/main/link_master.h"
#include "pk/pk_se.h"
#include "pk/pk_hw.h"
#include "pk/pk_slots.h"
#include "pk/pk_layouts.h"
#include <string.h>
#include <stdio.h>

typedef enum {
    ST_NO_CARD = 0, ST_PIN, ST_SEARCH_MODE, ST_DOMAINS, ST_TAGS,
    ST_ACCOUNTS, ST_ACCOUNT_ACTION, ST_GENERATE, ST_IMPORT_CONFIRM, ST_LOCKED
} app_state_t;

static app_state_t   s_state;
static pk_layout_t   s_layout = PK_LAYOUT_US;
static char          s_pin[PK_PIN_MAX + 1u];
static uint8_t       s_pin_len;
static uint8_t       s_pin_digit = 0u;
static bool          s_digit_selected;
static pk_domain_list_rsp_t s_domains;
static pk_tag_list_rsp_t    s_tags;
static pk_account_list_rsp_t s_results;
static uint16_t      s_domain_sel, s_tag_sel, s_account_sel;
static char          s_query[PK_DOMAIN_MAX];
static char          s_query_title[PK_DOMAIN_MAX];
static pk_password_rsp_t s_pw;
static pk_gen_rsp_t      s_gen;
static pk_import_info_t  s_import;
static uint32_t          s_import_next_poll;

static void show_status(const char *l1, pk_status_t st)
{
    char b[32];
    snprintf(b, sizeof(b), "st=%s", pk_status_str(st));
    pk_hw_display_text(l1, b);
}

static bool nav_event(pk_ui_ev_t ev, uint16_t count, uint16_t *sel)
{
    if (count == 0u) return false;
    if (*sel >= count) *sel = 0u;
    if (ev == PK_UI_UP) { if (*sel) --*sel; return true; }
    if (ev == PK_UI_DOWN) { if ((uint16_t)(*sel + 1u) < count) ++*sel; return true; }
    return false;
}

static void show_search_mode(void)
{
    pk_hw_display_text("SEARCH", "OK=DOM T=TAG");
}

static pk_status_t enter_domains(void)
{
    pk_status_t st = pk_link_domains(0, PK_TERM_LIST_MAX, &s_domains);
    if (st != PK_OK || !s_domains.count) {
        show_status("DOMAINS", st);
        s_state = ST_PIN;   /* card remains unlocked; retry later with BACK? */
        return st == PK_OK ? PK_ERR_NOT_FOUND : st;
    }
    s_domain_sel = 0;
    s_state = ST_DOMAINS;
    pk_hw_display_text(s_domains.names[0], "OK=ACCOUNTS");
    return PK_OK;
}

static pk_status_t enter_tags(void)
{
    pk_status_t st = pk_link_tags(0, PK_TERM_LIST_MAX, &s_tags);
    if (st != PK_OK || !s_tags.count) {
        show_status("TAGS", st);
        s_state = ST_PIN;
        return st == PK_OK ? PK_ERR_NOT_FOUND : st;
    }
    s_tag_sel = 0;
    s_state = ST_TAGS;
    pk_hw_display_text(s_tags.names[0], "OK=SEARCH");
    return PK_OK;
}

static void show_account_results(const char *title, const char *filter)
{
    char line[32];
    if (!s_results.count) {
        snprintf(line, sizeof(line), "none=%s", filter ? filter : "");
        pk_hw_display_text(title, line);
        return;
    }
    snprintf(line, sizeof(line), "%.18s %.1u/%.2u",
             s_results.accounts[s_account_sel].tag,
             (unsigned)(s_account_sel + 1u),
             (unsigned)s_results.total);
    pk_hw_display_text(title, line);
}

static pk_status_t enter_accounts_search(const char *query, const char *title)
{
    pk_status_t st;
    memset(s_query, 0, sizeof(s_query));
    memset(s_query_title, 0, sizeof(s_query_title));
    if (query) strncpy(s_query, query, sizeof(s_query) - 1u);
    if (title) strncpy(s_query_title, title, sizeof(s_query_title) - 1u);

    st = pk_link_search(query ? query : "", 0, PK_ACCOUNT_LIST_MAX, &s_results);
    if (st != PK_OK) { show_status("SEARCH", st); return st; }
    s_account_sel = 0;
    s_state = ST_ACCOUNTS;
    show_account_results(s_query_title[0] ? s_query_title : "ACCOUNTS", s_query);
    return PK_OK;
}

static pk_status_t enter_accounts_domain(void)
{
    return enter_accounts_search(s_domains.names[s_domain_sel],
                                 s_domains.names[s_domain_sel]);
}

static pk_status_t enter_accounts_tag(void)
{
    return enter_accounts_search(s_tags.names[s_tag_sel],
                                 s_tags.names[s_tag_sel]);
}

static pk_status_t enter_accounts_all(void)
{
    return enter_accounts_search("", "ALL");
}

static void show_import_confirm(void)
{
    char l1[24], l2[24];
    if (s_import.valid)
        snprintf(l1, sizeof(l1), "%.21s", s_import.tag);
    else
        snprintf(l1, sizeof(l1), "IMPORT BAD");
    snprintf(l2, sizeof(l2), "O=UPSET B=DROP");
    pk_hw_display_text(l1, l2);
}

static bool poll_import_confirm(void)
{
    pk_import_info_t info;
    pk_status_t st;
    uint32_t now;

    if (!pk_link_is_attached()) return false;
    if (s_state < ST_SEARCH_MODE || s_state > ST_GENERATE) return false;

    now = pk_hw_millis();
    if ((uint32_t)(now - s_import_next_poll) < 200u) return false;
    s_import_next_poll = now;

    memset(&info, 0, sizeof(info));
    st = pk_link_import_info(&info);
    if (st != PK_OK || !info.present) return false;

    s_import = info;
    s_state = ST_IMPORT_CONFIRM;
    show_import_confirm();
    return true;
}

static pk_account_entry_t *selected_account(void)
{
    if (!s_results.count || s_account_sel >= s_results.count) return NULL;
    return &s_results.accounts[s_account_sel];
}

static void show_account_action(pk_account_entry_t *a)
{
    char l1[24], l2[24];
    snprintf(l1, sizeof(l1), "%.21s", a->account);
    snprintf(l2, sizeof(l2), "T=GEN O=USE");
    pk_hw_display_text(l1, l2);
}

/* Two PIN entry paths are supported:
 *  - host simulator / keypad firmware: PK_UI_DIGIT carries the character and
 *    PK_UI_OK submits;
 *  - the 5-button target: UP/DOWN select 0..9, OK appends the selected digit,
 *    TYPE submits, BACK deletes.  s_digit_selected disambiguates OK.
 */
static void pin_show(const char *hint)
{
    char b[32];
    snprintf(b, sizeof(b), "%s d=%u n=%u", hint ? hint : "",
             (unsigned)s_pin_digit, (unsigned)s_pin_len);
    pk_hw_display_text("ENTER PIN", b);
}

static void pin_append(char c)
{
    if (c < '0' || c > '9') return;
    if (s_pin_len < PK_PIN_MAX) {
        s_pin[s_pin_len++] = c;
        s_pin[s_pin_len] = '\0';
    }
    s_digit_selected = false;
    pk_hw_display_text("ENTER PIN", "****");
}

static void pin_submit(void)
{
    pk_pin_verify_rsp_t r;
    pk_status_t st;
    char line[32];

    if (s_pin_len < PK_PIN_MIN) {
        pk_hw_display_text("ENTER PIN", "MIN 4 DIGITS");
        return;
    }
    s_pin[s_pin_len] = '\0';
    memset(&r, 0, sizeof(r));
    st = pk_link_pin_verify(s_pin, &r);
    pk_hw_zero(s_pin, sizeof(s_pin));
    s_pin_len = 0;
    s_digit_selected = false;

    if (st == PK_OK) {
        s_state = ST_SEARCH_MODE;
        show_search_mode();
        return;
    }
    if (st == PK_ERR_PIN_LOCKED || st == PK_ERR_COUNTER_DESYNC) {
        s_state = ST_LOCKED;
        pk_hw_display_text("LOCKED", "WIPE");
        return;
    }
    snprintf(line, sizeof(line), "left=%lu", (unsigned long)r.remaining);
    pk_hw_display_text("BAD PIN", line);
}

static pk_status_t type_password(const uint8_t *pw, uint8_t len)
{
    uint8_t reports[PK_PASSWORD_MAX * 2u * PK_HID_REPORT_SIZE];
    char text[PK_PASSWORD_MAX + 1u];
    size_t n = 0, bad = 0, i;
    pk_status_t st;

    if (!pw || len == 0u || len > PK_PASSWORD_MAX) return PK_ERR_BAD_PARAM;
    memcpy(text, pw, len);
    text[len] = '\0';

    st = pk_layout_render(s_layout, false, text, reports,
                          PK_PASSWORD_MAX * 2u, &n, &bad);
    if (st == PK_OK) {
        for (i = 0; i < n; ++i) {
            pk_hw_hid_send(&reports[i * PK_HID_REPORT_SIZE]);
            pk_hw_delay_ms(2u);
        }
    } else {
        show_status("LAYOUT?", st);
    }
    pk_hw_zero(text, sizeof(text));
    pk_hw_zero(reports, sizeof(reports));
    (void)bad;
    return st;
}

static pk_status_t use_selected_account(void)
{
    pk_account_entry_t *a = selected_account();
    pk_status_t st;
    if (!a) return PK_ERR_NOT_FOUND;
    st = pk_link_get_password(a->domain, a->tag, &s_pw);
    if (st == PK_OK) st = type_password(s_pw.password, s_pw.pw_len);
    else show_status("GET PW", st);
    pk_hw_zero(&s_pw, sizeof(s_pw));
    if (st == PK_OK) {
        s_state = ST_ACCOUNTS;
        show_account_results(s_query_title, s_query);
    }
    return st;
}

static pk_status_t begin_generate(void)
{
    pk_account_entry_t *a = selected_account();
    pk_status_t st;
    char line[32];
    if (!a) return PK_ERR_NOT_FOUND;
    st = pk_link_generate_begin(a->domain, a->tag, &s_gen);
    if (st == PK_OK) {
        s_state = ST_GENERATE;
        snprintf(line, sizeof(line), "GEN %.1lu", (unsigned long)s_gen.generation);
        pk_hw_display_text(line, "UP=NEW OK=SAVE");
    } else {
        show_status("GEN?", st);
        s_state = ST_ACCOUNT_ACTION;
        show_account_action(a);
    }
    return st;
}

static pk_status_t next_generate(void)
{
    pk_account_entry_t *a = selected_account();
    pk_status_t st;
    char line[32];
    if (!a) return PK_ERR_NOT_FOUND;
    st = pk_link_generate_next(&s_gen);
    if (st == PK_OK) {
        snprintf(line, sizeof(line), "GEN %.1lu", (unsigned long)s_gen.generation);
        pk_hw_display_text(line, "UP=NEW OK=SAVE");
    } else {
        show_status("GEN?", st);
        s_state = ST_ACCOUNT_ACTION;
        show_account_action(a);
    }
    return st;
}

static pk_status_t accept_generated(void)
{
    pk_account_entry_t *a = selected_account();
    uint8_t candidate[PK_PASSWORD_MAX];
    uint8_t candidate_len;
    pk_status_t st;
    if (!a) return PK_ERR_NOT_FOUND;

    candidate_len = s_gen.pw_len;
    if (candidate_len == 0u || candidate_len > PK_PASSWORD_MAX)
        return PK_ERR_BAD_PARAM;
    memcpy(candidate, s_gen.password, candidate_len);

    st = pk_link_generate_accept(a->domain, a->tag, &s_gen);
    if (st == PK_OK) {
        a->flags = PK_REC_STORED;
        st = type_password(candidate, candidate_len);
    } else {
        show_status("SAVE?", st);
    }

    pk_hw_zero(candidate, sizeof(candidate));
    pk_hw_zero(&s_gen, sizeof(s_gen));
    if (st == PK_OK) {
        s_state = ST_ACCOUNTS;
        show_account_results(s_query_title, s_query);
    }
    return st;
}

void pk_app_main_init(void)
{
    static const char fw_id[] = "PK-MAIN-FW-1.0.0";
    uint8_t digest[PK_DIGEST_SIZE];
    uint8_t sig[PK_SIG_SIZE];
    uint8_t persist;
    pk_layout_t selected;
    char line[16];
    bool ok = false;
    bool se_ok;

    /* Clocks, SysTick and UI hardware must run before delays/crypto init. */
    pk_hw_board_init(true);
    pk_link_detach();          /* link statics must start clean on every boot */
    s_state = ST_NO_CARD;
    s_pin_len = 0;
    s_pin_digit = 0u;
    s_digit_selected = false;
    s_domain_sel = s_tag_sel = s_account_sel = 0;
    memset(s_query, 0, sizeof(s_query));
    memset(s_query_title, 0, sizeof(s_query_title));
    memset(&s_domains, 0, sizeof(s_domains));
    memset(&s_tags, 0, sizeof(s_tags));
    memset(&s_results, 0, sizeof(s_results));
    memset(&s_pw, 0, sizeof(s_pw));
    memset(&s_gen, 0, sizeof(s_gen));
    memset(&s_import, 0, sizeof(s_import));
    s_import_next_poll = 0u;

    se_ok = (pk_se_init(true) == PK_OK);
    se_ok = se_ok && (pk_se_selftest() == PK_OK);
    se_ok = se_ok &&
            (pk_se_sha256((const uint8_t *)fw_id, sizeof(fw_id) - 1u, digest) == PK_OK);
    se_ok = se_ok && (pk_se_sign(SE_A_MAIN_ID, digest, sig) == PK_OK);
    se_ok = se_ok && (pk_se_secureboot(digest, sig, &ok) == PK_OK) && ok;
    if (!se_ok) {
        (void)pk_se_tamper_wipe();
        pk_hw_display_text("SE_A FAIL", "WIPE");
        s_state = ST_LOCKED;
        return;
    }

    /* Layout comes only from the physical selector (PC5/PC6), never from USB. */
    selected = pk_hw_layout_select();
    if (selected < PK_LAYOUT_COUNT) s_layout = selected;
    persist = (uint8_t)s_layout;
    (void)pk_se_write_encrypted(SE_A_UI_STATE, &persist, 1u);
    snprintf(line, sizeof(line), "layout=%s", pk_layout_to_string(s_layout));
    pk_hw_display_text("INSERT CARD", line);
}

pk_layout_t pk_app_main_layout(void) { return s_layout; }

pk_status_t pk_app_main_tick(void)
{
    pk_ui_event_t ev;
    pk_hw_ui_poll(&ev);

    if (pk_hw_tamper() || ev.ev == PK_UI_TAMPER) {
        pk_link_detach();
        s_state = ST_LOCKED;
        pk_hw_display_text("TAMPER", "WIPED");
        return PK_ERR_TAMPER;
    }

    if (s_state != ST_IMPORT_CONFIRM && poll_import_confirm())
        return PK_OK;

    switch (s_state) {
    case ST_NO_CARD: {
        uint32_t remaining = 0;
        pk_status_t st;
        char line[32];

        if (!pk_link_is_attached()) {
            pk_hw_display_text("CARD BOOT", "WAIT READY");
            st = pk_link_attach();
            if (st != PK_OK) { show_status("CARD FAIL", st); return st; }
            st = pk_link_pin_begin(&remaining);
            snprintf(line, sizeof(line), "tries=%lu", (unsigned long)remaining);
            pk_hw_display_text("ENTER PIN", line);
            s_pin_len = 0;
            s_pin_digit = 0u;
            s_digit_selected = false;
            memset(s_pin, 0, sizeof(s_pin));
            if (st == PK_ERR_PIN_LOCKED || st == PK_ERR_COUNTER_DESYNC) {
                s_state = ST_LOCKED;
                pk_hw_display_text("LOCKED", "WIPE");
                return st;
            }
            s_state = ST_PIN;
            return PK_OK;   /* PK_ERR_BACKOFF is displayed, not fatal */
        }
        break;
    }
    case ST_PIN: {
        if (ev.ev == PK_UI_DIGIT) {
            pin_append(ev.ch);
        } else if (ev.ev == PK_UI_UP) {
            s_pin_digit = (uint8_t)((s_pin_digit + 1u) % 10u);
            s_digit_selected = true;
            pin_show("UP/DOWN");
        } else if (ev.ev == PK_UI_DOWN) {
            s_pin_digit = (uint8_t)((s_pin_digit + 9u) % 10u);
            s_digit_selected = true;
            pin_show("UP/DOWN");
        } else if (ev.ev == PK_UI_BACK) {
            if (s_pin_len) s_pin[--s_pin_len] = '\0';
            s_digit_selected = false;
            pin_show("BACK");
        } else if (ev.ev == PK_UI_OK) {
            if (s_digit_selected) pin_append((char)('0' + s_pin_digit));
            else pin_submit();
        } else if (ev.ev == PK_UI_TYPE) {
            pin_submit();   /* TYPE doubles as "submit PIN" on the 5-button UI */
        }
        break;
    }
    case ST_SEARCH_MODE:
        if (ev.ev == PK_UI_OK) return enter_domains();
        if (ev.ev == PK_UI_TYPE) return enter_tags();
        break;
    case ST_DOMAINS:
        if (nav_event(ev.ev, s_domains.count, &s_domain_sel)) {
            char l2[32];
            snprintf(l2, sizeof(l2), "%.18s %.1u/%.2u",
                     s_domains.names[s_domain_sel],
                     (unsigned)(s_domain_sel + 1u),
                     (unsigned)s_domains.total);
            pk_hw_display_text("DOMAIN", l2);
            break;
        }
        if (ev.ev == PK_UI_OK) return enter_accounts_domain();
        if (ev.ev == PK_UI_TYPE) return enter_accounts_all();
        if (ev.ev == PK_UI_BACK) { s_state = ST_SEARCH_MODE; show_search_mode(); }
        break;
    case ST_TAGS:
        if (nav_event(ev.ev, s_tags.count, &s_tag_sel)) {
            char l2[32];
            snprintf(l2, sizeof(l2), "%.18s %.1u/%.2u",
                     s_tags.names[s_tag_sel],
                     (unsigned)(s_tag_sel + 1u),
                     (unsigned)s_tags.total);
            pk_hw_display_text("TAG", l2);
            break;
        }
        if (ev.ev == PK_UI_OK || ev.ev == PK_UI_TYPE)
            return enter_accounts_tag();
        if (ev.ev == PK_UI_BACK) { s_state = ST_SEARCH_MODE; show_search_mode(); }
        break;
    case ST_ACCOUNTS:
        if (nav_event(ev.ev, s_results.count, &s_account_sel)) {
            show_account_results(s_query_title, s_query);
            break;
        }
        if ((ev.ev == PK_UI_OK || ev.ev == PK_UI_TYPE) && selected_account()) {
            s_state = ST_ACCOUNT_ACTION;
            show_account_action(selected_account());
            return PK_OK;
        }
        if (ev.ev == PK_UI_BACK) {
            pk_link_generate_cancel();
            if (s_query_title[0] == 'A' && s_query_title[1] == 'L' &&
                s_query_title[2] == 'L' && s_query_title[3] == '\0')
                s_state = ST_DOMAINS;
            else if (s_query_title[0])
                s_state = ST_SEARCH_MODE;
            else
                s_state = ST_SEARCH_MODE;
            show_search_mode();
        }
        break;
    case ST_ACCOUNT_ACTION: {
        pk_account_entry_t *a = selected_account();
        if (!a) { s_state = ST_ACCOUNTS; break; }
        if (ev.ev == PK_UI_OK) return use_selected_account();
        if (ev.ev == PK_UI_TYPE) return begin_generate();
        if (ev.ev == PK_UI_BACK) { s_state = ST_ACCOUNTS; show_account_results(s_query_title, s_query); }
        break;
    }
    case ST_GENERATE:
        if (ev.ev == PK_UI_UP || ev.ev == PK_UI_DOWN) return next_generate();
        if (ev.ev == PK_UI_OK || ev.ev == PK_UI_TYPE) return accept_generated();
        if (ev.ev == PK_UI_BACK) {
            pk_link_generate_cancel();
            pk_hw_zero(&s_gen, sizeof(s_gen));
            s_state = ST_ACCOUNT_ACTION;
            show_account_action(selected_account());
        }
        break;
    case ST_IMPORT_CONFIRM:
        if (ev.ev == PK_UI_OK) {
            pk_status_t st;
            if (!s_import.valid) {
                st = pk_link_import_drop();
                s_state = ST_SEARCH_MODE;
                show_search_mode();
                return st;
            }
            st = pk_link_import_commit();
            memset(&s_import, 0, sizeof(s_import));
            pk_hw_zero(&s_pw, sizeof(s_pw));
            if (st == PK_OK) {
                pk_hw_display_text("IMPORTED", "OK");
                s_state = ST_SEARCH_MODE;
                show_search_mode();
            } else {
                show_status("UPSET?", st);
                s_state = ST_SEARCH_MODE;
            }
            return st;
        }
        if (ev.ev == PK_UI_BACK || ev.ev == PK_UI_TYPE) {
            pk_status_t st = pk_link_import_drop();
            memset(&s_import, 0, sizeof(s_import));
            s_state = ST_SEARCH_MODE;
            show_search_mode();
            return st;
        }
        break;
    case ST_LOCKED:
    default:
        pk_hw_display_text("LOCKED", "WIPE");
        break;
    }
    return PK_OK;
}

