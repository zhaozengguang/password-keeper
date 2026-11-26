#ifndef PK_SE_SIM_H
#define PK_SE_SIM_H

#include <stdbool.h>

/* The host simulation emulates TWO secure elements (SE_A on main, SE_B on the
 * card) in one process.  pk_hw_link_exchange() switches context around the
 * card call; firmware code never needs to know. */
void pk_se_sim_set_context(bool main_board);
bool pk_se_sim_context(void);

#endif /* PK_SE_SIM_H */
