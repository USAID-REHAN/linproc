/* lp_collect_qnx.c - QNX 8.0 data sources for LinProc.
 * QNX sources used:
 *   memory      /proc/vm/stats (page_count, pages_free, vmem_avail), with a
 *               fallback to the asinfo "ram" entries and stat("/proc")
 *   cpu         system page (num_cpu, cpuinfo speed) and the CPUID instruction
 *   idle time   CPU-time clock of procnto's idle threads: ClockId(1, cpu + 1)
 *   processes   devctl DCMD_PROC_INFO / DCMD_PROC_TIDSTATUS on /proc/<pid>/ctl   */
#include "lp_collect.h"
#include "../lp_cpuid.h"
#include <devctl.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/neutrino.h>
#include <sys/procfs.h>
#include <sys/stat.h>
#include <sys/states.h>
#include <sys/syspage.h>
#include <sys/utsname.h>

#define NS_PER_TICK (1000000000ull / LP_USER_HZ)

/* ---- memory ---------------------------------------------------------------- */

/* /proc/vm/stats holds "name=value" lines; values may be decimal or 0x hex.
 * The file must be read in ONE read(): it does not support repeated reads. */
static int vm_stat(const char *text, const char *key, uint64_t *out)
{
    size_t k = strlen(key);
    for (const char *p = text; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
        if (strncmp(p, key, k) == 0 && p[k] == '=') {
            *out = strtoull(p + k + 1, NULL, 0);
            return 0;
        }
    }
    return -1;
}

static uint64_t total_ram_from_syspage(void)
{
    const char *strings = SYSPAGE_ENTRY(strings)->data;
    struct asinfo_entry *as = SYSPAGE_ENTRY(asinfo);
    unsigned count = SYSPAGE_ENTRY_SIZE(asinfo) / SYSPAGE_ELEMENT_SIZE(asinfo);
    uint64_t total = 0;
    for (unsigned i = 0; i < count; i++) {
        struct asinfo_entry *e = (struct asinfo_entry *)((char *)as + i * SYSPAGE_ELEMENT_SIZE(asinfo));
        if (strcmp(strings + e->name, "ram") == 0) total += e->end - e->start + 1;
    }
    return total;
}

int lp_collect_mem(lp_mem_t *m)
{
    static char text[16384];
    memset(m, 0, sizeof *m);
    uint64_t pages = 0, pfree = 0, avail = 0;
    /* LINPROC_NO_VMSTATS=1 forces the fallback path so that it can be tested. */
    int fd = getenv("LINPROC_NO_VMSTATS") ? -1 : open("/proc/vm/stats", O_RDONLY);
    ssize_t n = fd >= 0 ? read(fd, text, sizeof text - 1) : -1;
    if (fd >= 0) close(fd);
    if (n > 0) {
        text[n] = '\0';
        if (vm_stat(text, "page_count", &pages) == 0 && vm_stat(text, "pages_free", &pfree) == 0) {
            if (vm_stat(text, "vmem_avail", &avail) != 0) avail = pfree;
            m->total_kb = pages * LP_PAGE_KB;
            m->free_kb = pfree * LP_PAGE_KB;
            m->avail_kb = (avail < pages ? avail : pages) * LP_PAGE_KB;
            return 0;
        }
    }
    /* Fallback used on images without /proc/vm/stats or when it is not readable. */
    struct stat st;
    m->total_kb = total_ram_from_syspage() / 1024;
    if (stat("/proc", &st) == 0) m->free_kb = (uint64_t)st.st_size / 1024;
    if (m->free_kb > m->total_kb) m->free_kb = m->total_kb;
    m->avail_kb = m->free_kb;
    return m->total_kb ? 0 : ENOTSUP;
}

/* ---- cpu and time ---------------------------------------------------------- */

int lp_collect_cpu(lp_cpu_t *c)
{
    memset(c, 0, sizeof *c);
    lp_cpu_from_cpuid(c);
    c->ncpu = _syspage_ptr->num_cpu;
    c->mhz = (double)SYSPAGE_ENTRY(cpuinfo)->speed;
    return 0;
}

static double monotonic_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);       /* starts at boot on QNX */
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

/* procnto (pid 1) owns one idle thread per CPU: thread ids 1..num_cpu. */
static uint64_t idle_ns(int cpu)
{
    uint64_t ns = 0;
    int id = ClockId(1, cpu + 1);
    if (id == -1 || ClockTime(id, NULL, &ns) == -1) return 0;
    return ns;
}

int lp_collect_uptime(lp_uptime_t *u)
{
    uint64_t idle = 0;
    for (int i = 0; i < _syspage_ptr->num_cpu; i++) idle += idle_ns(i);
    u->uptime_s = monotonic_s();
    u->idle_s = (double)idle / 1e9;
    return 0;
}

int lp_collect_stat(lp_stat_t *s)
{
    memset(s, 0, sizeof *s);
    double up = monotonic_s();
    uint64_t up_ticks = (uint64_t)(up * LP_USER_HZ);
    s->ncpu = _syspage_ptr->num_cpu > LP_MAX_CPU ? LP_MAX_CPU : _syspage_ptr->num_cpu;
    for (int i = 0; i < s->ncpu; i++) {
        uint64_t idle = idle_ns(i) / NS_PER_TICK;
        if (idle > up_ticks) idle = up_ticks;
        s->cpu[i].idle = idle;
        s->cpu[i].user = up_ticks - idle;      /* QNX does not split user and kernel time here */
        s->total.idle += s->cpu[i].idle;
        s->total.user += s->cpu[i].user;
    }
    s->btime = (uint64_t)time(NULL) - (uint64_t)up;
    unsigned runnable = 0, threads = 0, procs = 0;
    int last = 0;
    lp_collect_census(&runnable, &threads, &procs, &last);
    s->processes = procs;
    s->procs_running = runnable ? runnable : 1;
    return 0;
}

int lp_collect_version(lp_version_t *v, const char *release)
{
    struct utsname un;
    memset(v, 0, sizeof *v);
    snprintf(v->release, sizeof v->release, "%s", release);
    if (uname(&un) == 0) snprintf(v->host_os, sizeof v->host_os, "%s %s %s", un.sysname, un.release, un.machine);
    else snprintf(v->host_os, sizeof v->host_os, "QNX");
    snprintf(v->compiler, sizeof v->compiler, "qcc %s", __VERSION__);
    snprintf(v->build_date, sizeof v->build_date, "%s", __DATE__);
    return 0;
}

/* ---- processes ------------------------------------------------------------- */

static int open_ctl(int pid)
{
    char path[64];
    snprintf(path, sizeof path, "/proc/%d/ctl", pid);
    return open(path, O_RDONLY);
}

/* Walks the threads of one process. DCMD_PROC_TIDSTATUS returns the thread with
 * the requested id or the next higher one, and fails when there are no more. */
static void scan_threads(int fd, int pid, unsigned *runnable, unsigned *threads)
{
    procfs_status st;
    int self_pid = getpid(), self_tid = (int)pthread_self();
    for (int tid = 1;; tid = st.tid + 1) {
        memset(&st, 0, sizeof st);
        st.tid = tid;
        if (devctl(fd, DCMD_PROC_TIDSTATUS, &st, sizeof st, NULL) != EOK) break;
        (*threads)++;
        int idle = (pid == 1 && st.tid <= _syspage_ptr->num_cpu);
        int me = (pid == self_pid && st.tid == self_tid);
        if (!idle && !me && (st.state == STATE_RUNNING || st.state == STATE_READY)) (*runnable)++;
    }
}

int lp_collect_census(unsigned *runnable, unsigned *total_threads, unsigned *processes, int *last_pid)
{
    *runnable = *total_threads = *processes = 0;
    *last_pid = 0;
    DIR *d = opendir("/proc");
    if (!d) return errno;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        char *end;
        long pid = strtol(de->d_name, &end, 10);
        if (*end != '\0' || pid <= 0) continue;
        int fd = open_ctl((int)pid);
        if (fd < 0) continue;
        (*processes)++;
        if (pid > *last_pid) *last_pid = (int)pid;
        scan_threads(fd, (int)pid, runnable, total_threads);
        close(fd);
    }
    closedir(d);
    return 0;
}

int lp_collect_proc(int pid, lp_proc_t *p)
{
    memset(p, 0, sizeof *p);
    int fd = open_ctl(pid);
    if (fd < 0) return errno ? errno : ENOENT;

    procfs_info info;
    int rc = devctl(fd, DCMD_PROC_INFO, &info, sizeof info, NULL);
    if (rc != EOK) { close(fd); return rc; }

    p->pid = info.pid;
    p->ppid = info.parent;
    p->pgrp = info.pgrp;
    p->sid = info.sid;
    p->uid = info.uid;   p->euid = info.euid;
    p->gid = info.gid;   p->egid = info.egid;
    p->umask = info.umask;
    p->num_threads = (int)info.num_threads;
    p->utime = info.utime / NS_PER_TICK;
    p->stime = info.stime / NS_PER_TICK;
    p->priority = info.priority;

    /* start_time is nanoseconds since the epoch; Linux wants ticks after boot. */
    double boot = (double)time(NULL) - monotonic_s();
    double started = (double)info.start_time / 1e9 - boot;
    p->starttime = started > 0 ? (uint64_t)(started * LP_USER_HZ) : 0;

    /* Process name: the executable's base name, cut to 15 characters like Linux. */
    struct { procfs_debuginfo info; char buf[512]; } name;
    memset(&name, 0, sizeof name);
    if (devctl(fd, DCMD_PROC_MAPDEBUG_BASE, &name, sizeof name, NULL) == EOK && name.info.path[0])
        snprintf(p->comm, sizeof p->comm, "%s", basename(name.info.path));
    else
        snprintf(p->comm, sizeof p->comm, "pid%d", pid);

    unsigned runnable = 0, threads = 0;
    scan_threads(fd, pid, &runnable, &threads);
    close(fd);
    if (info.flags & _NTO_PF_ZOMBIE) p->state = 'Z';
    else if (info.flags & _NTO_PF_STOPPED) p->state = 'T';
    else p->state = runnable ? 'R' : 'S';

    /* Memory comes from /proc/<pid>/vmstat. It is unreadable for other users'
     * processes unless LinProc runs as root, in which case the fields stay 0. */
    char path[64], text[4096];
    snprintf(path, sizeof path, "/proc/%d/vmstat", pid);
    int vfd = open(path, O_RDONLY);
    if (vfd >= 0) {
        ssize_t n = read(vfd, text, sizeof text - 1);
        close(vfd);
        if (n > 0) {
            uint64_t v;
            text[n] = '\0';
            if (vm_stat(text, "as_stats.rss", &v) == 0) p->rss_pages = v;
            if (vm_stat(text, "as_stats.map_size", &v) == 0) p->vsize_bytes = v * 4096ull;
        }
    }
    return 0;
}
