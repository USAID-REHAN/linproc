/* Writes a fake /proc tree from fixed values using the real formatters.
 * Usage: gen_tree <dir>. Used by the host conformance tests. */
#include "../../src/lp_format.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void save(const char *dir, const char *name, const char *data, size_t len)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fwrite(data, 1, len, f);
    fclose(f);
}

int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "usage: gen_tree <dir>\n"); return 2; }
    const char *d = argv[1];
    char b[16384], sub[512];
    mkdir(d, 0755);

    lp_mem_t m = { .total_kb = 2097152, .free_kb = 1500000, .avail_kb = 1600000,
                   .buffers_kb = 0, .cached_kb = 120000, .shmem_kb = 4096 };
    save(d, "meminfo", b, lp_fmt_meminfo(b, sizeof b, &m));

    lp_cpu_t c = { .ncpu = 3, .vendor = "GenuineIntel", .model_name = "QEMU Virtual CPU version 2.5+",
                   .family = 6, .model = 6, .stepping = 3, .mhz = 2300.0, .flags = "fpu tsc msr pae cx8 sse sse2" };
    save(d, "cpuinfo", b, lp_fmt_cpuinfo(b, sizeof b, &c));

    /* 3 CPUs on purpose: the test hosts have 2, so a parser that silently falls
     * back to the host's own CPU count cannot pass by accident. */
    lp_stat_t s = { .ncpu = 3, .total = { 300, 0, 100, 9600, 0, 0, 0, 0 },
                    .cpu = { { 200, 0, 50, 3150, 0, 0, 0, 0 }, { 60, 0, 30, 3210, 0, 0, 0, 0 },
                             { 40, 0, 20, 3240, 0, 0, 0, 0 } },
                    .ctxt = 12345, .btime = 1765700000, .processes = 40, .procs_running = 1 };
    save(d, "stat", b, lp_fmt_stat(b, sizeof b, &s));

    lp_uptime_t u = { 50.00, 96.00 };
    save(d, "uptime", b, lp_fmt_uptime(b, sizeof b, &u));
    lp_load_t l = { 0.10, 0.05, 0.01, 1, 40, 4242 };
    save(d, "loadavg", b, lp_fmt_loadavg(b, sizeof b, &l));
    lp_version_t v = { "5.15.0-linproc", "QNX 8.0.0 x86pc", "qcc 12.2.0", "Mon Dec 14 2026" };
    save(d, "version", b, lp_fmt_version(b, sizeof b, &v));

    lp_proc_t p = { .pid = 4242, .ppid = 1, .pgrp = 4242, .sid = 4242, .comm = "io-sock", .state = 'S',
                    .utime = 150, .stime = 50, .priority = 10, .nice = 0, .num_threads = 5,
                    .starttime = 1000, .vsize_bytes = 64ull << 20, .rss_pages = 2048,
                    .uid = 0, .euid = 0, .gid = 0, .egid = 0, .umask = 022 };
    snprintf(sub, sizeof sub, "%s/4242", d);
    mkdir(sub, 0755);
    save(sub, "stat", b, lp_fmt_pid_stat(b, sizeof b, &p));
    save(sub, "status", b, lp_fmt_pid_status(b, sizeof b, &p));
    save(sub, "cmdline", "io-sock\0-m\0phy\0", 15);
    return 0;
}
