#include "lp_load.h"
#include <math.h>

static double fold(double avg, double window_s, unsigned n)
{
    double decay = exp(-(double)LP_LOAD_PERIOD_S / window_s);
    return avg * decay + (double)n * (1.0 - decay);
}

void lp_load_update(lp_load_t *l, unsigned runnable)
{
    l->l1 = fold(l->l1, 60.0, runnable);
    l->l5 = fold(l->l5, 300.0, runnable);
    l->l15 = fold(l->l15, 900.0, runnable);
    l->running = runnable;
}

#define NS_PER_TICK 10000000ull      /* Linux reports 100 ticks per second */

void lp_cpu_split(lp_cpu_split_t *last, uint64_t up_ns, uint64_t idle_ns)
{
    uint64_t idle = idle_ns / NS_PER_TICK;
    if (idle < last->idle) return;
    uint64_t busy = up_ns > idle_ns ? (up_ns - idle_ns) / NS_PER_TICK : 0;
    last->idle = idle;
    if (busy > last->busy) last->busy = busy;
}
