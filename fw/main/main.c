#include "fw/main/app.h"
#include "pk/pk_hw.h"

#ifndef PK_HOST_SIM
int main(void)
{
    pk_app_main_init();
    for (;;) {
        (void)pk_app_main_tick();
        pk_hw_delay_ms(1u);
    }
}
#endif
