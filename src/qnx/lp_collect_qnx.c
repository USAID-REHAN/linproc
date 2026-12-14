/* lp_collect_qnx.c - QNX 8.0 data sources for LinProc.
 * QNX sources used:
 *   memory      /proc/vm/stats (page_count, pages_free, vmem_avail), with a
 *               fallback to the asinfo "ram" entries and stat("/proc")
 *   cpu         system page (num_cpu, cpuinfo speed) and the CPUID instruction
 *   idle time   CPU-time clocks of procnto's idle threads, which are the threads
 *               of process 1 that run at priority 0, one per CPU
 *   processes   devctl DCMD_PROC_INFO / DCMD_PROC_TIDSTATUS on /proc/<pid>/ctl   */
#include "lp_collect.h"
#include "../lp_load.h"
#include "../lp_cpuid.h"
#include "../lp_vmstat.h"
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

/* Reads a vmstat file with ONE read(). These files are snapshots that do not
 * support repeated reads; what does not fit in the buffer is cut off. */
static int read_vmstat(const char *path, char *text, size_t size)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    ssize_t n = read(fd, text, size - 1);
    close(fd);
    if (n <= 0) return -1;
    text[n] = '\0';
    return 0;
}

static const char *mem_source = "nothing";
const char *lp_collect_mem_source(void) { return mem_source; }

int lp_collect_mem(lp_mem_t *m)
{
    static char text[16384];
    /* LINPROC_NO_VMSTATS=1 forces the fallback path so that it can be tested. */
    if (!getenv("LINPROC_NO_VMSTATS") && read_vmstat("/proc/vm/stats", text, sizeof text) == 0 &&
        lp_mem_from_vmstats(text, m) == 0) {
        mem_source = "/proc/vm/stats";
        return 0;
    }
    mem_source = "the system page";
    memset(m, 0, sizeof *m);
    /* Fallback used on images without /proc/vm/stats or when it is not readable. */
    struct stat st;
    m->total_kb = total_ram_from_syspage() / 1024;
    if (stat("/proc", &st) == 0) m->free_kb = (uint64_t)st.st_size / 1024;
    if (m->free_kb > m->total_kb) m->free_kb = m->total_kb;
    m->avail_kb = m->free_kb;
    return m->total_kb ? 0 : ENOTSUP;
}

/* ---- cpu and time ---------------------------------------------------------- */

static int cpu_count(void)
{
    return _syspage_ptr->num_cpu > LP_MAX_CPU ? LP_MAX_CPU : _syspage_ptr->num_cpu;
}

int lp_collect_cpu(lp_cpu_t *c)
{
    memset(c, 0, sizeof *c);
    lp_cpu_from_cpuid(c);
    c->ncpu = cpu_count();
    c->mhz = (double)SYSPAGE_ENTRY(cpuinfo)->speed;
    return 0;
}

static uint64_t clock_ns(clockid_t id)
{
    struct timespec ts;
    if (clock_gettime(id, &ts) == -1) return 0;
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static uint64_t uptime_ns(void) { return clock_ns(CLOCK_MONOTONIC); }       /* starts at boot on QNX */

/* Subtracting whole seconds would make the boot time jump by one from read to read. */
static uint64_t boot_ns(void)
{
    uint64_t now = clock_ns(CLOCK_REALTIME), up = uptime_ns();
    return now > up ? now - up : 0;
}

static int open_ctl(int pid)
{
    char path[64];
    snprintf(path, sizeof path, "/proc/%d/ctl", pid);
    return open(path, O_RDONLY);
}

/* Thread ids of procnto's idle threads, by CPU. */
static int idle_tid[LP_MAX_CPU];
static int idle_count;

static int is_idle_thread(int pid, int tid)
{
    if (pid != 1) return 0;
    for (int i = 0; i < idle_count; i++) if (idle_tid[i] == tid) return 1;
    return 0;
}

/* procnto runs one idle thread per CPU, at priority 0, which no other thread may
 * use. If the scan does not find exactly one per CPU, fall back to the older rule
 * that they are threads 1..num_cpu. Returns 1 when the scan worked. */
static int find_idle_threads(void)
{
    int ncpu = cpu_count(), found = 0;
    int fd = open_ctl(1);
    if (fd >= 0) {
        procfs_status st;
        for (int tid = 1;; tid = st.tid + 1) {
            memset(&st, 0, sizeof st);
            st.tid = tid;
            if (devctl(fd, DCMD_PROC_TIDSTATUS, &st, sizeof st, NULL) != EOK || st.tid < tid) break;
            if (st.priority != 0) continue;
            if (found < ncpu) idle_tid[found] = st.tid;
            found++;
        }
        close(fd);
    }
    idle_count = ncpu;
    if (found == ncpu) return 1;
    for (int i = 0; i < ncpu; i++) idle_tid[i] = i + 1;
    return 0;
}

static uint64_t idle_ns(int cpu)
{
    uint64_t ns = 0;
    int id = ClockId(1, idle_tid[cpu]);
    if (id == -1 || ClockTime(id, NULL, &ns) == -1) return 0;
    return ns;
}

int lp_collect_init(char *note, size_t n)
{
    int scanned = find_idle_threads();
    int w = snprintf(note, n, "idle threads of process 1 (%s):", scanned ? "found at priority 0" : "assumed to be the first ones");
    for (int i = 0; i < idle_count && w > 0 && (size_t)w < n; i++) w += snprintf(note + w, n - (size_t)w, " %d", idle_tid[i]);
    return scanned ? 0 : ENOENT;
}

int lp_collect_uptime(lp_uptime_t *u)
{
    uint64_t idle = 0;
    for (int i = 0; i < cpu_count(); i++) idle += idle_ns(i);
    u->uptime_s = (double)uptime_ns() / 1e9;
    u->idle_s = (double)idle / 1e9;
    return 0;
}

int lp_collect_stat(lp_stat_t *s)
{
    memset(s, 0, sizeof *s);
    static lp_cpu_split_t split[LP_MAX_CPU];
    s->ncpu = cpu_count();
    for (int i = 0; i < s->ncpu; i++) {
        lp_cpu_split(&split[i], uptime_ns(), idle_ns(i));
        s->cpu[i].idle = split[i].idle;
        s->cpu[i].user = split[i].busy;         /* QNX does not split user and kernel time here */
        s->total.idle += s->cpu[i].idle;
        s->total.user += s->cpu[i].user;
    }
    s->btime = boot_ns() / 1000000000ull;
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
    if (uname(&un) == 0) snprintf(v->host_os, sizeof v->host_os, "%.30s %.30s %.30s", un.sysname, un.release, un.machine);
    else snprintf(v->host_os, sizeof v->host_os, "QNX");
    snprintf(v->compiler, sizeof v->compiler, "qcc %s", __VERSION__);
    snprintf(v->build_date, sizeof v->build_date, "%s", __DATE__);
    return 0;
}

/* ---- processes ------------------------------------------------------------- */

/* Walks the threads of one process. DCMD_PROC_TIDSTATUS returns the thread with
 * the requested id or the next higher one, and fails when there are no more. */
static void scan_threads(int fd, int pid, unsigned *runnable, unsigned *threads)
{
    procfs_status st;
    int self_pid = getpid(), self_tid = (int)pthread_self();
    for (int tid = 1;; tid = st.tid + 1) {
        memset(&st, 0, sizeof st);
        st.tid = tid;
        if (devctl(fd, DCMD_PROC_TIDSTATUS, &st, sizeof st, NULL) != EOK || st.tid < tid) break;
        (*threads)++;
        int idle = is_idle_thread(pid, st.tid);
        /* This thread waits for the answer, and the thread of process 1 that gives it is
         * RUNNING each time we look. Neither is load: both exist only because we ask. */
        int me = (pid == self_pid && st.tid == self_tid) || (pid == 1 && st.state == STATE_RUNNING);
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
    p->ppid = info.parent == info.pid ? 0 : info.parent;     /* process 1 is its own parent on QNX */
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
    uint64_t boot = boot_ns();
    p->starttime = info.start_time > boot ? (info.start_time - boot) / NS_PER_TICK : 0;

    /* Process name: the executable's base name. The formatters cut it like Linux. */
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

    /* Memory comes from /proc/<pid>/vmstat, in pages. Reading it for another user's
     * process takes PROCMGR_AID_XPROCESS_QUERY; without it the fields stay 0. */
    char path[64], text[4096];
    uint64_t v;
    snprintf(path, sizeof path, "/proc/%d/vmstat", pid);
    if (read_vmstat(path, text, sizeof text) == 0) {
        if (lp_vmstat_u64(text, "as_stats.rss", &v) == 0) p->rss_pages = v;
        if (lp_vmstat_u64(text, "as_stats.map_size", &v) == 0) p->vsize_bytes = v * LP_PAGE_KB * 1024ull;
    }
    return 0;
}
