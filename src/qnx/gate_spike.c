/* gate_spike.c - the smallest possible LinProc. It answers three questions that
 * the QNX documentation leaves open, and it is the worked example of the tutorial:
 *   A  may an ordinary process place a file inside /proc?
 *   B  may it overlay /proc, so that unknown names still reach QNX's own /proc?
 *   C  with the overlay on, may the process itself open files under /proc from
 *      inside a handler, or does it end up waiting for itself?
 *   gate_spike            A: attaches the file /proc/linproc_gate
 *   gate_spike -d         B and C: also overlays /proc and answers /proc/self/linproc_gate
 * Build: qcc -Vgcc_ntox86_64 -Wall -o gate_spike gate_spike.c                  */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/resmgr.h>

static const char text[] = "LinProc gate OK\n";
static resmgr_connect_funcs_t connect_funcs, dir_connect_funcs;
static resmgr_io_funcs_t io_funcs;
static iofunc_attr_t file_attr, dir_attr;

static int gate_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    int status = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (status != EOK) return status;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    size_t len = sizeof text - 1;
    size_t left = (size_t)ocb->offset < len ? len - (size_t)ocb->offset : 0;
    size_t n = _IO_READ_GET_NBYTES(msg) < left ? _IO_READ_GET_NBYTES(msg) : left;
    _IO_SET_READ_NBYTES(ctp, n);
    if (n == 0) return _RESMGR_NPARTS(0);
    SETIOV(ctp->iov, (char *)text + ocb->offset, n);
    ocb->offset += n;
    return _RESMGR_NPARTS(1);
}

/* Question C. LinProc reads /proc/<pid>/ctl while it handles an open under /proc.
 * That is safe only if QNX never sends a server's own opens back to that server.
 * This process has one thread, so if the answer is no it hangs here, and alarm()
 * ends it with "Alarm clock" instead of leaving /proc blocked. */
static void open_proc_from_inside(void)
{
    alarm(5);
    int fd = open("/proc/1/ctl", O_RDONLY);
    int fd_errno = errno;
    DIR *d = opendir("/proc");
    alarm(0);
    if (fd >= 0 && d) printf("GATE C ok: opened /proc/1/ctl and /proc from inside a handler\n");
    else printf("GATE C FAILED: ctl: %s, opendir: %s\n", fd >= 0 ? "ok" : strerror(fd_errno), d ? "ok" : strerror(errno));
    fflush(stdout);
    if (fd >= 0) close(fd);
    if (d) closedir(d);
}

/* Overlay rule: claim exactly one name, say ENOENT for all others so the
 * client library moves on to the next server, which is procnto. */
static int gate_dir_open(resmgr_context_t *ctp, io_open_t *msg, RESMGR_HANDLE_T *handle, void *extra)
{
    (void)handle;
    if (strcmp(msg->connect.path, "self/linproc_gate") != 0) return ENOENT;
    open_proc_from_inside();
    return iofunc_open_default(ctp, msg, &file_attr, extra);
}

int main(int argc, char **argv)
{
    int overlay = argc > 1 && strcmp(argv[1], "-d") == 0;
    dispatch_t *dpp = dispatch_create();
    if (!dpp) { perror("dispatch_create"); return EXIT_FAILURE; }

    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 1;
    rattr.msg_max_size = 2048;

    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.read = gate_read;
    io_funcs.read64 = gate_read;
    dir_connect_funcs = connect_funcs;
    dir_connect_funcs.open = gate_dir_open;
    iofunc_attr_init(&file_attr, S_IFREG | 0444, NULL, NULL);
    iofunc_attr_init(&dir_attr, S_IFDIR | 0555, NULL, NULL);

    if (resmgr_attach(dpp, &rattr, "/proc/linproc_gate", _FTYPE_ANY, 0,
                      &connect_funcs, &io_funcs, &file_attr) == -1) {
        fprintf(stderr, "GATE A FAILED: attach /proc/linproc_gate: %s\n", strerror(errno));
        return EXIT_FAILURE;
    }
    printf("GATE A attach ok: /proc/linproc_gate\n");

    if (overlay) {
        if (resmgr_attach(dpp, &rattr, "/proc", _FTYPE_ANY, _RESMGR_FLAG_DIR | _RESMGR_FLAG_BEFORE,
                          &dir_connect_funcs, &io_funcs, &dir_attr) == -1) {
            fprintf(stderr, "GATE B FAILED: overlay /proc: %s\n", strerror(errno));
            return EXIT_FAILURE;
        }
        printf("GATE B attach ok: overlay on /proc\n");
    }
    fflush(stdout);

    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    for (;;) {
        ctp = dispatch_block(ctp);
        if (!ctp) { perror("dispatch_block"); return EXIT_FAILURE; }
        dispatch_handler(ctp);
    }
}
