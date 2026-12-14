#ifndef LP_LOAD_H
#define LP_LOAD_H
#include "lp_model.h"
#define LP_LOAD_PERIOD_S 5        /* Linux samples the run queue every 5 seconds */
/* Folds one sample (number of runnable threads) into the 1, 5 and 15 minute
 * exponentially damped averages, the same way the Linux kernel does. */
void lp_load_update(lp_load_t *l, unsigned runnable);
#endif
