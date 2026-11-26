#ifndef PK_HW_SIM_H
#define PK_HW_SIM_H

#include "pk/pk_hw.h"
#include "pk/pk_protocol.h"

void        pk_hw_sim_reset(void);
void        pk_hw_sim_push_ui(pk_ui_event_t ev);
void        pk_hw_sim_set_tamper(bool v);
void        pk_hw_sim_set_card_detect(bool v);
void        pk_hw_sim_advance_ms(uint32_t ms);
void        pk_hw_sim_set_boot_delay(uint32_t ms);
void        pk_hw_sim_set_card_ready(bool ready);
void        pk_hw_sim_set_layout(pk_layout_t layout);   /* simulated DIP switch */
size_t      pk_hw_sim_hid_count(void);
const uint8_t *pk_hw_sim_hid_report(size_t index);
const char *pk_hw_sim_display_line1(void);
const char *pk_hw_sim_display_line2(void);

#endif /* PK_HW_SIM_H */
