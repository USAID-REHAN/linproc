#ifndef LP_LOAD_H
#define LP_LOAD_H
#include "lp_model.h"
#define LP_LOAD_PERIOD_S 5        /* Linux samples the run queue every 5 seconds */
/* Folds one sample (number of runnable threads) into the 1, 5 and 15 minute
 * exponentially damped averages, the same way the Linux kernel does. */
void lp_load_update(lp_load_t *l, unsigned runnable);

/* Busy and idle time of one CPU in clock ticks, as last reported. Start from zero. */
typedef struct { uint64_t busy, idle; } lp_cpu_split_t;
/* Splits the uptime of a CPU into busy and idle ticks. Programs subtract two readings
 * of these counters, so neither may ever go down, although the two clocks are read at
 * slightly different moments. An idle time that went down means that it could not be
 * read: the last values are then kept. */
void lp_cpu_split(lp_cpu_split_t *last, uint64_t up_ns, uint64_t idle_ns);
#endif
