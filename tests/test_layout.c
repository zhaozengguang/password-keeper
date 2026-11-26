#include "test.h"
#include "pk/pk_layouts.h"
#include "pk/pk_config.h"

int main(void)
{
    pk_key_t k;
    uint8_t reports[32u * PK_HID_REPORT_SIZE];
    size_t n = 0, bad = 0;

    /* US: '@' is Shift+2 */
    CHECK(pk_layout_map(PK_LAYOUT_US, '@', false, &k) == PK_OK);
    CHECK_EQ(k.mods, PK_MOD_LSHIFT);
    CHECK_EQ(k.usage, 0x1Fu);

    /* UK: '@' is Shift+apostrophe */
    CHECK(pk_layout_map(PK_LAYOUT_UK, '@', false, &k) == PK_OK);
    CHECK_EQ(k.mods, PK_MOD_LSHIFT);
    CHECK_EQ(k.usage, 0x34u);

    /* DE QWERTZ: 'z' is on the US 'y' position and vice versa */
    CHECK(pk_layout_map(PK_LAYOUT_DE, 'z', false, &k) == PK_OK);
    CHECK_EQ(k.usage, 0x1Cu);
    CHECK(pk_layout_map(PK_LAYOUT_DE, 'y', false, &k) == PK_OK);
    CHECK_EQ(k.usage, 0x1Du);

    /* FR AZERTY: a/q and z/w are swapped; digits need Shift */
    CHECK(pk_layout_map(PK_LAYOUT_FR, 'a', false, &k) == PK_OK);
    CHECK_EQ(k.usage, 0x14u);
    CHECK(pk_layout_map(PK_LAYOUT_FR, 'q', false, &k) == PK_OK);
    CHECK_EQ(k.usage, 0x04u);
    CHECK(pk_layout_map(PK_LAYOUT_FR, 'z', false, &k) == PK_OK);
    CHECK_EQ(k.usage, 0x1Au);
    CHECK(pk_layout_map(PK_LAYOUT_FR, '1', false, &k) == PK_OK);
    CHECK_EQ(k.mods, PK_MOD_LSHIFT);
    CHECK_EQ(k.usage, 0x1Eu);

    /* CapsLock inverts the letter shift */
    CHECK(pk_layout_map(PK_LAYOUT_US, 'a', true, &k) == PK_OK);
    CHECK_EQ(k.mods, PK_MOD_LSHIFT);
    CHECK(pk_layout_map(PK_LAYOUT_US, 'A', true, &k) == PK_OK);
    CHECK_EQ(k.mods, 0u);

    /* Render "Ab": down/up pairs, correct usages */
    CHECK(pk_layout_render(PK_LAYOUT_US, false, "Ab", reports, 32u, &n, &bad) == PK_OK);
    CHECK_EQ(n, 4u);
    CHECK_EQ(bad, 0u);
    CHECK_EQ(reports[0u * PK_HID_REPORT_SIZE], PK_MOD_LSHIFT);
    CHECK_EQ(reports[0u * PK_HID_REPORT_SIZE + 2u], 0x04u);
    CHECK_EQ(reports[1u * PK_HID_REPORT_SIZE + 2u], 0u);
    CHECK_EQ(reports[2u * PK_HID_REPORT_SIZE + 2u], 0x05u);

    /* Non-ASCII is rejected rather than silently mistyped */
    CHECK(pk_layout_map(PK_LAYOUT_US, (char)0x80, false, &k) == PK_ERR_UNMAPPED_CHAR);

    CHECK(pk_layout_from_string("de-DE") == PK_LAYOUT_DE);
    CHECK(pk_layout_from_string("azerty") == PK_LAYOUT_FR);
    CHECK(pk_layout_from_string("zz") == PK_LAYOUT_COUNT);
    CHECK_EQ((int)PK_LAYOUT_COUNT, 4);

    TEST_DONE();
}
