/* lp_main.c - LinProc: Linux style /proc files for QNX 8.0.
 *
 * A single threaded resource manager. System wide files are attached one by one
 * as plain files under the mount point (default /proc); the longest prefix wins,
 * so QNX's own /proc keeps everything else. With -p, LinProc also overlays the
 * mount point itself to add <pid>/stat and <pid>/status, and answers ENOENT for
 * every other name so the request falls through to procnto.
 *
 * Each open() takes one snapshot of the data. All read() calls on that file
 * descriptor see the same text, which is how Linux /proc files behave.        */
struct lp_node;
struct lp_ocb;
#define IOFUNC_ATTR_T struct lp_node
#define IOFUNC_OCB_T  struct lp_ocb
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/resmgr.h>
#include <sys/neutrino.h>
#include <sys/procmgr.h>
#include <secpol/ids.h>
#include "lp_collect.h"
#include "../lp_format.h"
#include "../lp_load.h"
#include "../lp_path.h"

typedef enum { K_MEMINFO, K_CPUINFO, K_STAT, K_UPTIME, K_LOADAVG, K_VERSION, K_PID_STAT, K_PID_STATUS, K_DIR } lp_kind_t;

typedef struct lp_node { iofunc_attr_t attr; lp_kind_t kind; const char *name; } lp_node_t;
typedef struct lp_ocb { iofunc_ocb_t hdr; char *data; size_t len; } lp_ocb_t;

static lp_node_t sys_nodes[] = {
    { .kind = K_MEMINFO, .name = "meminfo" }, { .kind = K_CPUINFO, .name = "cpuinfo" },
    { .kind = K_STAT, .name = "stat" },       { .kind = K_UPTIME, .name = "uptime" },
    { .kind = K_LOADAVG, .name = "loadavg" }, { .kind = K_VERSION, .name = "version" },
};
static lp_node_t pid_stat_node = { .kind = K_PID_STAT, .name = "<pid>/stat" };
static lp_node_t pid_status_node = { .kind = K_PID_STATUS, .name = "<pid>/status" };
static lp_node_t dir_node = { .kind = K_DIR, .name = "" };

static resmgr_connect_funcs_t file_connect, dir_connect;
static resmgr_io_funcs_t io_funcs;
static iofunc_mount_t mountpoint;
static lp_load_t load;                          /* updated every 5 s by a timer pulse */
static const char *release = "5.15.0-linproc";
static int verbose;

/* The dispatch loop is single threaded, so the process picked by the open
 * handler is still valid when the library calls lp_ocb_calloc() a moment later. */
static lp_proc_t pending_proc;

/* Collecting takes over a hundred short round trips to procnto. Each one puts the caller at the
 * back of the queue of its priority, so with busy programs at the same priority one open of
 * stat took more than a second. One step above the client, LinProc queues once. Anything
 * that runs at a higher priority than that is not disturbed. */
static int collect_begin(void)
{
    int policy;
    struct sched_param param;
    if (pthread_getschedparam(pthread_self(), &policy, &param) != EOK) return -1;
    int priority = param.sched_curpriority;
    return pthread_setschedprio(pthread_self(), priority + 1) == EOK ? priority : -1;
}

static void collect_end(int priority)
{
    if (priority > 0) pthread_setschedprio(pthread_self(), priority);
}

static size_t render(lp_kind_t kind, char *buf, size_t n)
{
    switch (kind) {
    case K_MEMINFO: { lp_mem_t m;     lp_collect_mem(&m);     return lp_fmt_meminfo(buf, n, &m); }
    case K_CPUINFO: { lp_cpu_t c;     lp_collect_cpu(&c);     return lp_fmt_cpuinfo(buf, n, &c); }
    case K_STAT:    { lp_stat_t s;    lp_collect_stat(&s);    return lp_fmt_stat(buf, n, &s); }
    case K_UPTIME:  { lp_uptime_t u;  lp_collect_uptime(&u);  return lp_fmt_uptime(buf, n, &u); }
    case K_VERSION: { lp_version_t v; lp_collect_version(&v, release); return lp_fmt_version(buf, n, &v); }
    case K_LOADAVG: {
        lp_load_t now = load;
        unsigned processes = 0;
        lp_collect_census(&now.running, &now.total, &processes, &now.last_pid);
        now.running += 1;                       /* Linux counts the reader itself */
        return lp_fmt_loadavg(buf, n, &now);
    }
    case K_PID_STAT:   return lp_fmt_pid_stat(buf, n, &pending_proc);
    case K_PID_STATUS: return lp_fmt_pid_status(buf, n, &pending_proc);
    default: return 0;
    }
}

static IOFUNC_OCB_T *lp_ocb_calloc(resmgr_context_t *ctp, IOFUNC_ATTR_T *node)
{
    (void)ctp;
    lp_ocb_t *ocb = calloc(1, sizeof *ocb);
    if (!ocb) return NULL;
    if (node->kind == K_DIR) return ocb;
    /* Format in one shared buffer and keep only what was written, so that a client
     * holding many files open costs a few kilobytes each and not the maximum. */
    static char text[LP_SNAPSHOT_MAX];
    int priority = collect_begin();
    ocb->len = render(node->kind, text, sizeof text);
    collect_end(priority);
    ocb->data = malloc(ocb->len + 1);
    if (!ocb->data) { free(ocb); return NULL; }
    memcpy(ocb->data, text, ocb->len + 1);
    return ocb;
}

static void lp_ocb_free(IOFUNC_OCB_T *ocb)
{
    free(ocb->data);
    free(ocb);
}

static iofunc_funcs_t ocb_funcs = { .nfuncs = _IOFUNC_NFUNCS, .ocb_calloc = lp_ocb_calloc, .ocb_free = lp_ocb_free };

static int lp_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    int status = iofunc_read_verify(ctp, msg, (void *)ocb, NULL);
    if (status != EOK) return status;

    uint64_t off;
    int positioned = 0;
    switch (msg->i.xtype & _IO_XTYPE_MASK) {
    case _IO_XTYPE_NONE:
        off = (uint64_t)ocb->hdr.offset;
        break;
    case _IO_XTYPE_OFFSET:                     /* pread(): offset travels with the message */
        off = (uint64_t)((struct _xtype_offset *)(&msg->i + 1))->offset;
        positioned = 1;
        break;
    default:
        return ENOSYS;
    }

    size_t want = _IO_READ_GET_NBYTES(msg);
    size_t left = off < ocb->len ? ocb->len - (size_t)off : 0;
    size_t n = want < left ? want : left;
    _IO_SET_READ_NBYTES(ctp, n);
    if (n == 0) return _RESMGR_NPARTS(0);
    SETIOV(ctp->iov, ocb->data + off, n);
    if (!positioned) ocb->hdr.offset += n;
    return _RESMGR_NPARTS(1);
}

/* LinProc is read only. The answer is EACCES, as for an ordinary Linux user, and not EROFS: the QNX
 * 7.1 documentation says that open() moves on to the next server after EROFS. A
 * shell redirection could then create the file in a filesystem further down. */
static int wants_write(const io_open_t *msg) { return (msg->connect.ioflag & _IO_FLAG_WR) != 0; }

static int lp_file_open(resmgr_context_t *ctp, io_open_t *msg, RESMGR_HANDLE_T *node, void *extra)
{
    if (wants_write(msg)) return EACCES;
    return iofunc_open_default(ctp, msg, (void *)node, extra);
}

static int lp_dir_open(resmgr_context_t *ctp, io_open_t *msg, RESMGR_HANDLE_T *node, void *extra)
{
    (void)node;
    int pid = 0;
    lp_path_kind_t kind = lp_parse_pid_path(msg->connect.path, ctp->info.pid, &pid);
    if (kind == LP_PATH_NONE) return ENOENT;                   /* not ours: procnto answers */
    if (wants_write(msg)) return EACCES;
    int priority = collect_begin();
    int rc = lp_collect_proc(pid, &pending_proc);
    collect_end(priority);
    if (rc != 0) return ENOENT;
    lp_node_t *target = kind == LP_PATH_PID_STAT ? &pid_stat_node : &pid_status_node;
    return iofunc_open_default(ctp, msg, (void *)target, extra);
}

static int lp_tick(message_context_t *ctp, int code, unsigned flags, void *handle)
{
    (void)ctp; (void)code; (void)flags; (void)handle;
    unsigned runnable = 0, threads = 0, processes = 0;
    int last = 0;
    int priority = collect_begin();
    lp_collect_census(&runnable, &threads, &processes, &last);
    collect_end(priority);
    lp_load_update(&load, runnable);
    return 0;
}

static void init_node(lp_node_t *node, mode_t mode)
{
    iofunc_attr_init(&node->attr, mode, NULL, NULL);
    node->attr.mount = &mountpoint;
}

/* Once root is gone, LinProc keeps one ability: reading the process information of
 * other users. Without it procnto hides every process on images built with
 * --secure-procfs, which is the mkqnximage default, and <pid> files and the load
 * average would be empty. It gives no right to change, stop or debug anything. */
static int drop_root(const char *ids)
{
    int rc = procmgr_ability(0, PROCMGR_ADN_NONROOT | PROCMGR_AOP_ALLOW | PROCMGR_AID_XPROCESS_QUERY, PROCMGR_AID_EOL);
    if (rc != EOK) {
        fprintf(stderr, "linproc: cannot keep the process query ability: %s\n", strerror(rc));
        return -1;
    }
    if (set_ids_from_arg(ids) != 0) {
        fprintf(stderr, "linproc: cannot switch to %s: %s\n", ids, strerror(errno));
        return -1;
    }
    return 0;
}

static void usage(void)
{
    fprintf(stderr, "usage: linproc [-m mountpoint] [-p] [-M mode] [-n] [-U uid:gid] [-r release] [-v]\n"
                    "  -m  where the files appear (default /proc)\n"
                    "  -p  also serve <pid>/stat and <pid>/status (overlays the mount point)\n"
                    "  -M  permissions of the <pid> files in octal (default 444, as on Linux).\n"
                    "      QNX images hide processes from other users by default; use 400 to keep that\n"
                    "  -n  no sampling between requests; loadavg then reports averages of 0\n"
                    "  -U  drop root after attaching, e.g. -U 990:990\n"
                    "  -r  Linux release string reported in version (default 5.15.0-linproc)\n"
                    "  -v  say what is served\n");
}

/* Two copies with -p would lock up /proc: each scans it through the overlay of the other, and each
 * has one thread, so both can wait for ever. A copy that was just stopped may need a moment to
 * disappear, so look for a second before giving up. */
static int already_served(const char *mount)
{
    char path[256];
    struct stat st;
    snprintf(path, sizeof path, "%s/%s", mount, sys_nodes[0].name);
    for (int i = 0; i < 20; i++) {
        if (stat(path, &st) == -1) return 0;
        usleep(50000);
    }
    return 1;
}

/* Two copies started in the same instant both pass the test above. Once the first name is
 * attached, ask the process manager who else serves it: /proc/mount/<path> lists one
 * "node,pid,channel,handle,type" for each server. Returns the pid of another one, or 0. */
static int other_server(const char *path)
{
    char list[300];
    snprintf(list, sizeof list, "/proc/mount%s", path);
    DIR *d = opendir(list);
    if (!d) return 0;
    int other = 0, pid;
    for (struct dirent *e; (e = readdir(d)); )
        if (sscanf(e->d_name, "%*u,%d,", &pid) == 1 && pid != getpid()) other = pid;
    closedir(d);
    return other;
}

/* The higher pid leaves at once. The lower one stays only if it is then alone. */
static int must_leave(const char *path)
{
    int other = other_server(path);
    if (other > getpid()) { usleep(300000); other = other_server(path); }
    return other != 0;
}

static int refuse(const char *mount)
{
    fprintf(stderr, "linproc: %s/%s already exists, so another copy is running. Stop it first: slay -f linproc\n", mount, sys_nodes[0].name);
    return EXIT_FAILURE;
}

int main(int argc, char **argv)
{
    const char *mount = "/proc", *ids = NULL;
    int per_process = 0, sampling = 1, opt;
    mode_t pid_mode = 0444;
    char *end;
    while ((opt = getopt(argc, argv, "m:pM:nU:r:v")) != -1) {
        switch (opt) {
        case 'm': mount = optarg; break;
        case 'p': per_process = 1; break;
        case 'M':
            pid_mode = (mode_t)strtoul(optarg, &end, 8);
            if (end == optarg || *end || (pid_mode & ~0444)) { fprintf(stderr, "linproc: -M takes read bits only, such as 444 or 400\n"); return EXIT_FAILURE; }
            break;
        case 'n': sampling = 0; break;
        case 'U': ids = optarg; break;
        case 'r': release = optarg; break;
        case 'v': verbose = 1; break;
        default: usage(); return EXIT_FAILURE;
        }
    }

    if (already_served(mount)) return refuse(mount);

    char note[512];
    lp_collect_init(note, sizeof note);
    if (verbose) printf("linproc: %s\n", note);

    dispatch_t *dpp = dispatch_create();
    if (!dpp) { perror("linproc: dispatch_create"); return EXIT_FAILURE; }

    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 1;
    rattr.msg_max_size = 2048;

    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &file_connect, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.read = lp_read;
    io_funcs.read64 = lp_read;                  /* the 8.0 sample handler sets both */
    dir_connect = file_connect;
    file_connect.open = lp_file_open;
    dir_connect.open = lp_dir_open;
    memset(&mountpoint, 0, sizeof mountpoint);
    mountpoint.funcs = &ocb_funcs;

    char path[256];
    for (size_t i = 0; i < sizeof sys_nodes / sizeof sys_nodes[0]; i++) {
        init_node(&sys_nodes[i], S_IFREG | 0444);
        snprintf(path, sizeof path, "%s/%s", mount, sys_nodes[i].name);
        if (resmgr_attach(dpp, &rattr, path, _FTYPE_ANY, 0, &file_connect, &io_funcs, &sys_nodes[i]) == -1) {
            fprintf(stderr, "linproc: cannot attach %s: %s\n", path, strerror(errno));
            return EXIT_FAILURE;
        }
        if (i == 0 && must_leave(path)) return refuse(mount);
        if (verbose) printf("linproc: serving %s\n", path);
    }
    if (per_process) {
        init_node(&pid_stat_node, S_IFREG | pid_mode);
        init_node(&pid_status_node, S_IFREG | pid_mode);
        init_node(&dir_node, S_IFDIR | 0555);
        if (resmgr_attach(dpp, &rattr, mount, _FTYPE_ANY, _RESMGR_FLAG_DIR | _RESMGR_FLAG_BEFORE,
                          &dir_connect, &io_funcs, &dir_node) == -1) {
            fprintf(stderr, "linproc: cannot overlay %s: %s\n", mount, strerror(errno));
            return EXIT_FAILURE;
        }
        if (verbose) printf("linproc: serving %s/<pid>/stat and status\n", mount);
    }

    /* Load average: a kernel timer sends this process a pulse every 5 seconds. */
    if (sampling) {
        int code = pulse_attach(dpp, MSG_FLAG_ALLOC_PULSE, 0, lp_tick, NULL);
        int coid = message_connect(dpp, MSG_FLAG_SIDE_CHANNEL);
        if (code == -1 || coid == -1) { perror("linproc: pulse setup"); return EXIT_FAILURE; }
        struct sigevent ev;
        SIGEV_PULSE_INIT(&ev, coid, SIGEV_PULSE_PRIO_INHERIT, code, 0);
        timer_t timer;
        struct itimerspec every = { .it_value = { LP_LOAD_PERIOD_S, 0 }, .it_interval = { LP_LOAD_PERIOD_S, 0 } };
        if (timer_create(CLOCK_MONOTONIC, &ev, &timer) == -1 || timer_settime(timer, 0, &every, NULL) == -1) {
            perror("linproc: timer");
            return EXIT_FAILURE;
        }
    }

    /* All names are attached, so root is no longer needed. */
    if (ids && drop_root(ids) != 0) return EXIT_FAILURE;
    if (verbose) {
        lp_mem_t mem;
        lp_collect_mem(&mem);
        printf("linproc: memory numbers come from %s\n", lp_collect_mem_source());
        printf("linproc: ready (uid %d)\n", (int)getuid());
        fflush(stdout);
    }

    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    if (!ctp) { perror("linproc: dispatch_context_alloc"); return EXIT_FAILURE; }
    for (;;) {
        dispatch_context_t *next = dispatch_block(ctp);
        if (next) dispatch_handler(ctp = next);
        else if (errno != EINTR) { perror("linproc: dispatch_block"); return EXIT_FAILURE; }
    }
}
