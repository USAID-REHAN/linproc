/* cpuload - an ordinary Linux program. It knows nothing about QNX.
 * Samples /proc/stat twice and prints how busy each CPU was in between. */
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define MAX 64
typedef struct { unsigned long long busy, total; } sample_t;

static int snapshot(sample_t *s)
{
    char line[512];
    int n = 0;
    FILE *f = fopen("/proc/stat", "r");
    if (!f) return -1;
    while (fgets(line, sizeof line, f) && n < MAX) {
        unsigned long long u, ni, sy, id, io = 0, irq = 0, sirq = 0, st = 0;
        int cpu;
        if (strncmp(line, "cpu", 3) != 0 || !isdigit((unsigned char)line[3])) continue;   /* skip the total line */
        if (sscanf(line, "cpu%d %llu %llu %llu %llu %llu %llu %llu %llu", &cpu, &u, &ni, &sy, &id, &io, &irq, &sirq, &st) < 5) continue;
        s[n].busy = u + ni + sy + irq + sirq + st;
        s[n].total = s[n].busy + id + io;
        n++;
    }
    fclose(f);
    return n;
}

int main(void)
{
    sample_t a[MAX], b[MAX];
    int n = snapshot(a);
    if (n <= 0) { fprintf(stderr, "cpuload: cannot read /proc/stat\n"); return 1; }
    sleep(1);
    if (snapshot(b) != n) return 1;
    for (int i = 0; i < n; i++) {
        unsigned long long dt = b[i].total - a[i].total;
        printf("cpu%d %5.1f%% busy\n", i, dt ? 100.0 * (double)(b[i].busy - a[i].busy) / (double)dt : 0.0);
    }
    return 0;
}
