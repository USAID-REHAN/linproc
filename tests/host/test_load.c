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

    /* A CPU that is almost idle: the two clocks cross their tick boundaries at different
     * moments, which must never make a counter go down. */
    lp_cpu_split_t c = {0, 0}, before;
    uint64_t idle = 0;
    int down = 0;
    for (uint64_t up = 0; up < 60000000000ull; up += 3300000) {
        idle += 3299000;
        before = c;
        lp_cpu_split(&c, up, idle);
        if (c.busy < before.busy || c.idle < before.idle) down++;
    }
    if (down) { fails++; printf("FAIL cpu counters went down %d times\n", down); }
    if (c.idle < 5990 || c.busy > 4) { fails++; printf("FAIL idle cpu: busy %llu idle %llu\n", (unsigned long long)c.busy, (unsigned long long)c.idle); }
    lp_cpu_split_t half = {0, 0};
    lp_cpu_split(&half, 10000000000ull, 4000000000ull);
    if (half.busy != 600 || half.idle != 400) { fails++; printf("FAIL 60%% busy: %llu %llu\n", (unsigned long long)half.busy, (unsigned long long)half.idle); }
    lp_cpu_split(&half, 11000000000ull, 0);                  /* the idle clock could not be read */
    if (half.busy != 600 || half.idle != 400) { fails++; printf("FAIL unreadable idle clock: %llu %llu\n", (unsigned long long)half.busy, (unsigned long long)half.idle); }
    printf(fails ? "%d FAILED\n" : "load average tests passed\n", fails);
    return fails != 0;
}
