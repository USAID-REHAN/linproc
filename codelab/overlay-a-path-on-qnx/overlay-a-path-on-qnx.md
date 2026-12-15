id: overlay-a-path-on-qnx
title: Put your own file inside /proc: path overlays on QNX 8.0
summary: Write a small resource manager that adds a file to a directory owned by another server, then overlay the whole directory and pass on the names you do not want.
categories: Getting Started
tags: intermediate
platforms: VMware
published: 2026-12-15
featured: false
status: published
authors: Muhammad Usaidullah Rehan
feedback_link: https://github.com/USAID-REHAN/linproc/issues

# Put your own file inside /proc: path overlays on QNX 8.0

## Introduction
Duration: 0:02:00

On QNX, a path such as `/dev/ser1` belongs to an ordinary process. This codelab shows what happens
when two processes want the same part of the tree. You will add a file to `/proc`, a directory that
belongs to the process manager, and then place a server in front of all of `/proc` without breaking it.

You will learn

- how QNX decides which process answers for a path
- how to attach a file below a directory that someone else owns
- how to overlay a directory and pass on the names you do not handle
- which mistake can block every program that uses the directory

You need to know C. It helps if you have seen a resource manager before.

## System set up
Duration: 0:05:00

- QNX SDP 8.0 with the environment loaded, so that `qcc` works
- a QNX 8.0 x86_64 target that you can reach with `ssh`, for example from `mkqnximage`
- root on the target, because adding a name needs the ability `PROCMGR_AID_PATHSPACE`

Get the code. It is one file, `src/qnx/gate_spike.c`.

```sh
git clone https://github.com/USAID-REHAN/linproc
cd linproc
```

## How QNX finds the server for a path
Duration: 0:04:00

`open("/proc/linproc_gate")` happens in two steps.

1. The C library asks the process manager which servers may own the path. The answer is a list. The
   longest matching name comes first.
2. The C library sends the open request to the first server. If that server answers `ENOENT` or
   `ENOSYS`, the library tries the next one. Any other answer is final.

So there are two ways to get in front of `/proc`.

| You attach | QNX calls you for | Everything else |
|---|---|---|
| the file `/proc/linproc_gate` | exactly that name | never reaches you |
| the directory `/proc`, placed before the existing one | every name below `/proc` | you must pass it on with `ENOENT` |

The first is safe and simple. The second is needed when you do not know the names in advance, such
as `/proc/<pid>/stat`.

## Attach a file
Duration: 0:05:00

With flags of `0` the name must match exactly.

```c
    if (resmgr_attach(dpp, &rattr, "/proc/linproc_gate", _FTYPE_ANY, 0,
                      &connect_funcs, &io_funcs, &file_attr) == -1) {
        fprintf(stderr, "GATE A FAILED: attach /proc/linproc_gate: %s\n", strerror(errno));
        return EXIT_FAILURE;
    }
```

`_FTYPE_ANY` means ordinary `open()` calls. `file_attr` describes the file: its type, its
permissions and its owner.

## Answer a read
Duration: 0:05:00

```c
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
```

Line by line:

- `iofunc_read_verify()` checks that the client opened the file for reading.
- `ocb` belongs to one `open()`. Its `offset` remembers how far this client has read.
- At the end of the text the reply has 0 bytes. This is how `cat` knows that it can stop.
- `SETIOV` points the kernel at the text, which it copies to the client.

Register the handler for `read` and for `read64`, as the sample in the QNX documentation does.

## Overlay the directory
Duration: 0:06:00

```c
        if (resmgr_attach(dpp, &rattr, "/proc", _FTYPE_ANY, _RESMGR_FLAG_DIR | _RESMGR_FLAG_BEFORE,
                          &dir_connect_funcs, &io_funcs, &dir_attr) == -1) {
            fprintf(stderr, "GATE B FAILED: overlay /proc: %s\n", strerror(errno));
            return EXIT_FAILURE;
        }
```

`_RESMGR_FLAG_DIR` accepts longer names. `_RESMGR_FLAG_BEFORE` places you in front of the server
that is already there. Now every open below `/proc` comes to this handler first:

```c
static int gate_dir_open(resmgr_context_t *ctp, io_open_t *msg, RESMGR_HANDLE_T *handle, void *extra)
{
    (void)handle;
    if (strcmp(msg->connect.path, "self/linproc_gate") != 0) return ENOENT;
    open_proc_from_inside();
    return iofunc_open_default(ctp, msg, &file_attr, extra);
}
```

`msg->connect.path` is the rest of the name, without `/proc/`. The line with `ENOENT` is the one that
matters. It says "not mine", and the client library moves on to QNX's own `/proc`.

## Open files from inside the overlay
Duration: 0:03:00

A server often has to read the directory that it covers. This process has one thread. If QNX sent
its own open request back to it, it would wait for itself forever.

The documentation of `resmgr_attach()` has a flag, `_RESMGR_FLAG_SELF`, that allows this and warns of
a deadlock. Without the flag it does not happen: gate C below passes on QNX 8.0. The example
tests it, with an alarm as a way out:

```c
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
```

## Try it
Duration: 0:05:00

```sh
sh scripts/build-qnx.sh
tests/target/run_gate.sh <target-ip>
```

```
target: QNX linproc 8.0.0 2026/10/30-09:10:05EDT x86pc x86_64
GATE A (a file inside /proc):                  PASS
GATE B (overlay on /proc with pass through):   PASS
GATE C (opens from inside the overlay server): PASS
```

## What can go wrong
Duration: 0:03:00

- **`resmgr_attach` fails with `EPERM`.** The process lacks `PROCMGR_AID_PATHSPACE`. Run it as root.
- **`resmgr_attach` fails with `EACCES`.** A security policy is active and has no rule for this path.
- **Other tools stop working.** You returned something other than `ENOENT` for a name that is not yours.
- **Everything below the directory hangs.** The overlay server is stopped or busy. Every open waits
  for it first. Keep the handlers short, and do not overlay a directory that a safety function needs.

## Where to go next
Duration: 0:02:00

You added a name to a directory that belongs to another server, and you covered the whole directory
without breaking it.

[LinProc](https://github.com/USAID-REHAN/linproc) uses both methods to give QNX the Linux files
`/proc/meminfo`, `/proc/stat` and others. Read `src/qnx/lp_main.c` to see

- one snapshot of the data per `open()`, with an extended OCB
- a timer that sends a pulse to the same loop
- giving up root after the names are attached
