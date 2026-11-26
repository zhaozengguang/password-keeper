#include "fw/card/app.h"
#include "fw/card/import.h"
#include "pk/pk_hw.h"
#include "pk/pk_se.h"

#ifndef PK_HOST_SIM
int main(void)
{
    pk_hw_board_init(false);
    pk_app_card_init();

    /* The UART ISR only appends bytes to noinit RAM. The main loop polls the
     * physical enable switch and moves a complete tuple into staging. */
    for (;;) {
        if (pk_hw_tamper()) (void)pk_se_tamper_wipe();
        pk_hw_link_slave_poll();
        pk_hw_serial_set_enabled(pk_hw_serial_switch_enabled());
        (void)pk_import_take_pending();
        pk_hw_delay_ms(1u);
    }
}
#endif
