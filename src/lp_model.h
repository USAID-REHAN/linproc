/* lp_model.h - plain data that describes a system, with no OS specific types.
 * QNX collectors fill these structs; lp_format.c turns them into Linux text. */
#ifndef LP_MODEL_H
#define LP_MODEL_H
#include <stdint.h>
#include <stddef.h>

#define LP_MAX_CPU   64
#define LP_USER_HZ   100          /* Linux reports CPU times in 1/100 s ticks */
#define LP_PAGE_KB   4            /* 4 KiB pages on x86_64 and aarch64 */
#define LP_COMM_MAX  15           /* Linux shows at most 15 characters of a process name */
#define LP_SNAPSHOT_MAX 65536     /* largest file LinProc serves: cpuinfo with LP_MAX_CPU entries */

typedef struct {
    uint64_t total_kb, free_kb, avail_kb;
    uint64_t buffers_kb, cached_kb, shmem_kb;
    uint64_t swap_total_kb, swap_free_kb;
} lp_mem_t;

typedef struct {
    int      ncpu;
    char     vendor[16];          /* "GenuineIntel" */
    char     model_name[64];      /* CPUID brand string */
    int      family, model, stepping;
    double   mhz;
    char     flags[256];          /* space separated, Linux names */
} lp_cpu_t;

typedef struct { uint64_t user, nice, system, idle, iowait, irq, softirq, steal; } lp_ticks_t;

typedef struct {
    int        ncpu;
    lp_ticks_t total;
    lp_ticks_t cpu[LP_MAX_CPU];
    uint64_t   ctxt, btime, processes;
    unsigned   procs_running, procs_blocked;
} lp_stat_t;

typedef struct { double uptime_s, idle_s; } lp_uptime_t;

typedef struct { double l1, l5, l15; unsigned running, total; int last_pid; } lp_load_t;

typedef struct {
    char release[48];             /* reported Linux release, e.g. "5.15.0-linproc" */
    char host_os[128];            /* real OS, e.g. "QNX 8.0.0 x86pc" */
    char compiler[32];            /* e.g. "qcc 12.2.0" */
    char build_date[40];
} lp_version_t;

typedef struct {
    int      pid, ppid, pgrp, sid;
    char     comm[64];            /* full name; the formatters cut it to LP_COMM_MAX */
    char     state;               /* R S T Z */
    uint64_t utime, stime;        /* ticks */
    long     priority, nice;
    int      num_threads;
    uint64_t starttime;           /* ticks after boot */
    uint64_t vsize_bytes;
    uint64_t rss_pages;
    unsigned uid, euid, gid, egid;
    unsigned umask;
} lp_proc_t;
#endif
