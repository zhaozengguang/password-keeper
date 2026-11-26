#include "pk/pk_layouts.h"
#include "pk/pk_config.h"
#include <string.h>

/* HID Keyboard/Keypad Page (0x07) usage IDs.
 * This is the *only* keyboard "intelligence" on the MCU: a small table from
 * ASCII -> {modifier, usage}.  The host OS applies its own layout to usage IDs. */
static pk_key_t K(uint8_t mods, uint8_t usage)
{
    pk_key_t k;
    k.mods = mods;
    k.usage = usage;
    return k;
}

static pk_key_t us_punct(char c)
{
    switch (c) {
    case ' ': return K(0, 0x2Cu);
    case '-': return K(0, 0x2Du);
    case '=': return K(0, 0x2Eu);
    case '[': return K(0, 0x2Fu);
    case ']': return K(0, 0x30u);
    case '\\':return K(0, 0x31u);
    case '#': return K(0, 0x32u);
    case ';': return K(0, 0x33u);
    case '\'':return K(0, 0x34u);
    case '`': return K(0, 0x35u);
    case ',': return K(0, 0x36u);
    case '.': return K(0, 0x37u);
    case '/': return K(0, 0x38u);

    case '!': return K(PK_MOD_LSHIFT, 0x1Eu);
    case '@': return K(PK_MOD_LSHIFT, 0x1Fu);
    case '$': return K(PK_MOD_LSHIFT, 0x21u);
    case '%': return K(PK_MOD_LSHIFT, 0x22u);
    case '^': return K(PK_MOD_LSHIFT, 0x23u);
    case '&': return K(PK_MOD_LSHIFT, 0x24u);
    case '*': return K(PK_MOD_LSHIFT, 0x25u);
    case '(': return K(PK_MOD_LSHIFT, 0x26u);
    case ')': return K(PK_MOD_LSHIFT, 0x27u);
    case '_': return K(PK_MOD_LSHIFT, 0x2Du);
    case '+': return K(PK_MOD_LSHIFT, 0x2Eu);
    case '{': return K(PK_MOD_LSHIFT, 0x2Fu);
    case '}': return K(PK_MOD_LSHIFT, 0x30u);
    case '|': return K(PK_MOD_LSHIFT, 0x31u);
    case ':': return K(PK_MOD_LSHIFT, 0x33u);
    case '"': return K(PK_MOD_LSHIFT, 0x34u);
    case '~': return K(PK_MOD_LSHIFT, 0x35u);
    case '<': return K(PK_MOD_LSHIFT, 0x36u);
    case '>': return K(PK_MOD_LSHIFT, 0x37u);
    case '?': return K(PK_MOD_LSHIFT, 0x38u);

    case '\n':return K(0, 0x28u);   /* Enter  */
    case '\r':return K(0, 0x28u);
    case '\t':return K(0, 0x2Bu);   /* Tab    */
    case '\b':return K(0, 0x2Au);   /* Backspace */
    default:  return K(0, 0u);
    }
}

/* Which US physical letter position produces character c on this host layout? */
static char letter_remap(pk_layout_t l, char c)
{
    if (l == PK_LAYOUT_DE) {
        if (c == 'z') return 'y';   /* QWERTZ: 'z' is on US 'y' position */
        if (c == 'y') return 'z';
    } else if (l == PK_LAYOUT_FR) {
        if (c == 'a') return 'q';   /* AZERTY */
        if (c == 'q') return 'a';
        if (c == 'z') return 'w';
        if (c == 'w') return 'z';
    }
    return c;
}

static pk_key_t punct_for_layout(pk_layout_t l, char c)
{
    pk_key_t k = us_punct(c);

    switch (l) {
    case PK_LAYOUT_UK:
        if (c == '@')       k = K(PK_MOD_LSHIFT, 0x34u); /* Shift + ' */
        else if (c == '"')  k = K(PK_MOD_LSHIFT, 0x1Fu); /* Shift + 2 */
        else if (c == '#')  k = K(0, 0x32u);             /* dedicated key */
        else if (c == '~')  k = K(PK_MOD_LSHIFT, 0x32u);
        else if (c == '|')  k = K(PK_MOD_LSHIFT, 0x31u);
        break;
    case PK_LAYOUT_DE:
        if (c == '@')       k = K(PK_MOD_RALT, 0x14u);   /* AltGr + q */
        else if (c == '"')  k = K(PK_MOD_LSHIFT, 0x1Fu);
        else if (c == '\'') k = K(PK_MOD_LSHIFT, 0x2Du);  /* acute via dead key approximation */
        else if (c == '[')  k = K(PK_MOD_RALT, 0x2Du);
        else if (c == ']')  k = K(PK_MOD_RALT, 0x30u);
        else if (c == '{')  k = K(PK_MOD_RALT, 0x32u);
        else if (c == '}')  k = K(PK_MOD_RALT, 0x33u);
        else if (c == '\\') k = K(PK_MOD_RALT, 0x2Du);
        else if (c == '~')  k = K(PK_MOD_RALT, 0x35u);
        break;
    case PK_LAYOUT_FR:
        if (c == '@')       k = K(PK_MOD_RALT, 0x27u);   /* AltGr + 0 */
        else if (c == '#')  k = K(PK_MOD_RALT, 0x20u);   /* AltGr + 3 */
        else if (c == '~')  k = K(PK_MOD_RALT, 0x23u);   /* AltGr + 6 */
        else if (c == '{')  k = K(PK_MOD_RALT, 0x22u);   /* AltGr + 5 */
        else if (c == '}')  k = K(PK_MOD_RALT, 0x21u);   /* AltGr + 4 */
        else if (c == '[')  k = K(PK_MOD_RALT, 0x2Fu);
        else if (c == ']')  k = K(PK_MOD_RALT, 0x30u);
        break;
    default:
        break;
    }
    return k;
}

pk_status_t pk_layout_map(pk_layout_t l, char c, bool caps_on, pk_key_t *out)
{
    bool upper, shift;
    char lc, u;
    unsigned char uc;

    if (out == NULL || l >= PK_LAYOUT_COUNT) return PK_ERR_BAD_PARAM;
    out->mods = 0;
    out->usage = 0;

    uc = (unsigned char)c;
    if (uc >= 0x80u) return PK_ERR_UNMAPPED_CHAR;

    upper = (c >= 'A' && c <= 'Z');
    lc = upper ? (char)(c - 'A' + 'a') : c;
    shift = (bool)(upper ^ caps_on);   /* CapsLock inverts letter shift */

    if (lc >= 'a' && lc <= 'z') {
        if (l == PK_LAYOUT_FR && lc == 'm') {
            *out = K((uint8_t)(shift ? PK_MOD_LSHIFT : 0), 0x33u); /* ';' position */
            return PK_OK;
        }
        u = letter_remap(l, lc);
        if (u < 'a' || u > 'z') return PK_ERR_UNMAPPED_CHAR;
        out->usage = (uint8_t)(0x04u + (uint8_t)(u - 'a'));
        out->mods  = (uint8_t)(shift ? PK_MOD_LSHIFT : 0);
        return PK_OK;
    }

    if (c >= '0' && c <= '9') {
        out->usage = (c == '0') ? 0x27u : (uint8_t)(0x1Eu + (uint8_t)(c - '1'));
        if (l == PK_LAYOUT_FR) out->mods |= PK_MOD_LSHIFT; /* AZERTY digits need Shift */
        return PK_OK;
    }

    *out = punct_for_layout(l, c);
    if (out->usage == 0u) return PK_ERR_UNMAPPED_CHAR;
    return PK_OK;
}

static char lower_ascii(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static bool ieq(const char *a, const char *b)
{
    while (*a && *b) {
        if (lower_ascii(*a) != lower_ascii(*b)) return false;
        ++a; ++b;
    }
    return *a == '\0' && *b == '\0';
}

pk_status_t pk_layout_render(pk_layout_t l, bool caps_on, const char *text,
                             uint8_t *reports, size_t report_cap,
                             size_t *report_count, size_t *unmapped)
{
    const char *p;
    size_t n = 0, bad = 0;

    if (text == NULL || reports == NULL || report_count == NULL ||
        unmapped == NULL || l >= PK_LAYOUT_COUNT)
        return PK_ERR_BAD_PARAM;

    for (p = text; *p != '\0'; ++p) {
        pk_key_t k;
        uint8_t *down, *up;

        if (pk_layout_map(l, *p, caps_on, &k) != PK_OK || k.usage == 0u) {
            ++bad;
            continue;
        }
        if (n + 2u > report_cap) return PK_ERR_SHORT;

        down = &reports[n * PK_HID_REPORT_SIZE];
        memset(down, 0, PK_HID_REPORT_SIZE);
        down[0] = k.mods;
        down[2] = k.usage;
        ++n;

        up = &reports[n * PK_HID_REPORT_SIZE];
        memset(up, 0, PK_HID_REPORT_SIZE);
        ++n;
    }

    *report_count = n;
    *unmapped = bad;
    return bad ? PK_ERR_UNMAPPED_CHAR : PK_OK;
}

pk_layout_t pk_layout_from_string(const char *s)
{
    if (s == NULL) return PK_LAYOUT_COUNT;
    if (ieq(s, "0") || ieq(s, "us") || ieq(s, "en") || ieq(s, "en-us") ||
        ieq(s, "en-usa")) return PK_LAYOUT_US;
    if (ieq(s, "1") || ieq(s, "uk") || ieq(s, "gb") || ieq(s, "en-gb")) return PK_LAYOUT_UK;
    if (ieq(s, "2") || ieq(s, "de") || ieq(s, "de-de") || ieq(s, "qwertz")) return PK_LAYOUT_DE;
    if (ieq(s, "3") || ieq(s, "fr") || ieq(s, "fr-fr") || ieq(s, "azerty")) return PK_LAYOUT_FR;
    return PK_LAYOUT_COUNT;
}

const char *pk_layout_to_string(pk_layout_t l)
{
    switch (l) {
    case PK_LAYOUT_US: return "us";
    case PK_LAYOUT_UK: return "uk";
    case PK_LAYOUT_DE: return "de";
    case PK_LAYOUT_FR: return "fr";
    default:           return "?";
    }
}

