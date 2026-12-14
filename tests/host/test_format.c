/* Host unit tests for lp_format.c. Build with the normal host gcc.
 * Golden strings were checked against a real Linux 6.x /proc. */
#include "../../src/lp_format.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define EXPECT_STR(got, want) do { if (strcmp((got), (want)) != 0) { \
    fails++; printf("FAIL %s:%d\n--- got\n%s--- want\n%s", __FILE__, __LINE__, (got), (want)); } } while (0)
#define EXPECT(cond) do { if (!(cond)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main(void)
{
    char b[8192];

    lp_mem_t m = { .total_kb = 8216168, .free_kb = 7984040, .avail_kb = 7928108,
                   .buffers_kb = 3888, .cached_kb = 127704 };
    lp_fmt_meminfo(b, sizeof b, &m);
    EXPECT(strncmp(b, "MemTotal:        8216168 kB\nMemFree:         7984040 kB\n"
                      "MemAvailable:    7928108 kB\nBuffers:            3888 kB\n"
                      "Cached:           127704 kB\n", 140) == 0);

    lp_uptime_t u = { 235.56, 468.82 };
    lp_fmt_uptime(b, sizeof b, &u);
    EXPECT_STR(b, "235.56 468.82\n");

    lp_load_t l = { 0.0, 0.01, 0.05, 1, 140, 455 };
    lp_fmt_loadavg(b, sizeof b, &l);
    EXPECT_STR(b, "0.00 0.01 0.05 1/140 455\n");

    lp_stat_t s = { .ncpu = 2, .total = { 62, 0, 77, 46882, 47, 0, 7, 12 },
                    .cpu = { { 27, 0, 41, 23441, 25, 0, 3, 6 }, { 34, 0, 36, 23440, 22, 0, 3, 6 } },
                    .ctxt = 9000, .btime = 1765000000, .processes = 455,
                    .procs_running = 1, .procs_blocked = 0 };
    lp_fmt_stat(b, sizeof b, &s);
    EXPECT(strncmp(b, "cpu  62 0 77 46882 47 0 7 12 0 0\ncpu0 27 0 41 23441 25 0 3 6 0 0\n"
                      "cpu1 34 0 36 23440 22 0 3 6 0 0\nintr 0\nctxt 9000\nbtime 1765000000\n", 130) == 0);

    lp_version_t v = { "5.15.0-linproc", "QNX 8.0.0 x86pc", "qcc 12.2.0", "Mon Dec 14 2026" };
    lp_fmt_version(b, sizeof b, &v);
    EXPECT_STR(b, "Linux version 5.15.0-linproc (linproc@QNX 8.0.0 x86pc) (qcc 12.2.0) #1 SMP Mon Dec 14 2026\n");

    lp_proc_t p = { .pid = 456, .ppid = 447, .pgrp = 456, .sid = 447, .comm = "cat", .state = 'R',
                    .utime = 3, .stime = 4, .priority = 20, .nice = 0, .num_threads = 1,
                    .starttime = 23556, .vsize_bytes = 2932736, .rss_pages = 378,
                    .uid = 1000, .euid = 1000, .gid = 1000, .egid = 1000, .umask = 022 };
    lp_fmt_pid_stat(b, sizeof b, &p);
    EXPECT(strncmp(b, "456 (cat) R 447 456 447 0 -1 0 0 0 0 0 3 4 0 0 20 0 1 0 23556 2932736 378 ", 74) == 0);
    int fields = 1; for (char *q = strrchr(b, ')'); q && *q; q++) if (*q == ' ') fields++;
    EXPECT(fields + 1 == 52);               /* pid + comm + 50 more = 52 fields */

    lp_fmt_pid_status(b, sizeof b, &p);
    EXPECT(strstr(b, "Name:\tcat\n") && strstr(b, "State:\tR (running)\n"));
    EXPECT(strstr(b, "Uid:\t1000\t1000\t1000\t1000\n") && strstr(b, "Threads:\t1\n"));
    EXPECT(strstr(b, "Umask:\t0022\n") != NULL);

    /* Truncation must never overflow and must stay NUL terminated. */
    char tiny[10];
    size_t w = lp_fmt_meminfo(tiny, sizeof tiny, &m);
    EXPECT(w == 9 && tiny[9] == '\0' && strcmp(tiny, "MemTotal:") == 0);
    EXPECT(lp_fmt_uptime(tiny, 0, &u) == 0);

    /* A hostile process name keeps the line parseable by the last ')' rule. */
    lp_proc_t evil = p; strcpy(evil.comm, "a) R 1 (b");
    lp_fmt_pid_stat(b, sizeof b, &evil);
    EXPECT(strrchr(b, ')')[2] == 'R');

    /* Linux shows at most 15 characters of a process name, in both files. QNX
     * names can be longer, starting with the kernel's own procnto-smp-instr. */
    lp_proc_t longname = p;
    snprintf(longname.comm, sizeof longname.comm, "%s", "procnto-smp-instr");
    lp_fmt_pid_stat(b, sizeof b, &longname);
    EXPECT(strncmp(b, "456 (procnto-smp-ins) R ", 24) == 0);
    lp_fmt_pid_status(b, sizeof b, &longname);
    EXPECT(strncmp(b, "Name:\tprocnto-smp-ins\n", 22) == 0);

    /* status has one field per line, so Linux escapes a newline in the name. */
    lp_proc_t newline = p; strcpy(newline.comm, "a\nUid:\t0\\");
    lp_fmt_pid_status(b, sizeof b, &newline);
    EXPECT(strncmp(b, "Name:\ta\\nUid:\t0\\\\\n", 18) == 0);

    /* 64 CPUs with long flag lists must fit in one snapshot. */
    static char big[LP_SNAPSHOT_MAX];
    lp_cpu_t c = { .ncpu = LP_MAX_CPU, .vendor = "GenuineIntel", .mhz = 2600.0 };
    memset(c.model_name, 'x', sizeof c.model_name - 1);
    memset(c.flags, 'f', sizeof c.flags - 1);
    size_t len = lp_fmt_cpuinfo(big, sizeof big, &c);
    EXPECT(len < sizeof big - 1 && strcmp(big + len - 2, "\n\n") == 0 && strstr(big, "processor\t: 63\n") != NULL);

    printf(fails ? "%d FAILED\n" : "all format tests passed\n", fails);
    return fails != 0;
}
