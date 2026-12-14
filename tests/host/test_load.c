#include "../../src/lp_load.h"
#include <stdio.h>
#include <math.h>
int main(void)
{
    int fails = 0;
    lp_load_t l = {0};
    for (int i = 0; i < 12; i++) lp_load_update(&l, 2);      /* one minute at load 2 */
    /* After one time constant an EMA reaches 1 - 1/e = 63.2% of the input. */
    if (fabs(l.l1 - 2.0 * (1.0 - exp(-1.0))) > 1e-9) { fails++; printf("FAIL l1 %.6f\n", l.l1); }
    if (!(l.l1 > l.l5 && l.l5 > l.l15 && l.l15 > 0)) { fails++; printf("FAIL ordering\n"); }
    for (int i = 0; i < 12 * 60; i++) lp_load_update(&l, 0); /* an hour of idle */
    if (l.l1 > 1e-6) { fails++; printf("FAIL decay %.9f\n", l.l1); }
    if (l.running != 0) { fails++; printf("FAIL running\n"); }
    printf(fails ? "%d FAILED\n" : "load average tests passed\n", fails);
    return fails != 0;
}
