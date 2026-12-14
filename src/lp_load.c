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
