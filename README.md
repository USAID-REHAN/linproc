# LinProc

**Linux style `/proc` files for QNX 8.0, so Linux programs that read them run unchanged.**

[![host tests](https://github.com/USAID-REHAN/linproc/actions/workflows/host-tests.yml/badge.svg)](https://github.com/USAID-REHAN/linproc/actions/workflows/host-tests.yml)

[Build and run](#build-and-run) | [How it works](#how-it-works) | [Proof](#proof) | [Limits](#limits) |
[Tutorial: put your own file inside `/proc`](codelab/overlay-a-path-on-qnx/overlay-a-path-on-qnx.md)

**Status:** built with `qcc` and running on QNX 8.0 (x86_64). All 45 acceptance tests pass on the
target, and the recorded outputs are in [evidence/](evidence/).

Linux programs learn about the system by reading files: `/proc/meminfo` for memory, `/proc/stat`
for CPU load. QNX has no such files, so this code breaks when it is moved to QNX. LinProc is one
small QNX process that adds the files, in the exact Linux format, filled with live QNX data.
The programs do not change.

```
# ./memwatch
memwatch: cannot read /proc/meminfo
# ./linproc -p &
# ./memwatch
memory: 1023 MB total, 845 MB available, 17.4% used
```

## Who it is for

Teams that move a working Linux system to QNX, for a robot, a vehicle or a medical device. The control
code gets ported first. The small tools around it, such as a memory watcher, a load logger or a health
script, stop at the first `open("/proc/meminfo")`. Those are the tools a team needs while it is still
learning how its software behaves on QNX. LinProc gives them back on the first day.

## Facts

| | |
|---|---|
| QNX version | QNX SDP 8.0 (QNX Everywhere licence) |
| Target | x86_64 virtual machine built with `mkqnximage`. Tested in VMware Workstation 17 (2 CPUs) and in VirtualBox 7.2 (1 CPU) on Windows. The QEMU steps for Ubuntu follow the QNX documentation and have not been run |
| Toolchain | `qcc -Vgcc_ntox86_64` (gcc 12 backend) |
| Category | Developer Tooling & Host Tools |

## Build and run

### Windows, with VMware Workstation

Install QNX SDP 8.0 for Windows with QNX Software Center, and Git for Windows. Then:

```powershell
git clone https://github.com/USAID-REHAN/linproc
cd linproc
powershell -ExecutionPolicy Bypass -File scripts\qnx.ps1 all -Sdp D:\qnx800
```

`all` checks the tools, compiles, builds and boots a QNX image, runs the gate test and then the
acceptance tests, and records the outputs in `evidence/`. Each step also exists on its own:
`check`, `build`, `boot`, `gate`, `test`, `demo`, `shell`, `stop`.

### Ubuntu, with QEMU

```sh
source ~/qnx800/qnxsdp-env.sh
make qnx
mkdir -p ~/qnxvm && cd ~/qnxvm
mkqnximage --type=qemu --arch=x86_64 --hostname=linproc --ssh-ident=$HOME/.ssh/id_ed25519.pub --run=-h
until IP=$(mkqnximage --getip | grep -Eo '[0-9]+(\.[0-9]+){3}'); do sleep 3; done; cd -
tests/target/wait_and_record.sh $IP
tests/target/run_gate.sh $IP
tests/target/run_target_tests.sh $IP
tests/target/run_demo.sh $IP
```

### Troubleshooting

| What you see | Why, and what to do |
|---|---|
| Test A3 fails and the target stops answering | The virtual machine freezes when its CPUs are busy. LinProc is not running at that point. Seen in VirtualBox with 2 CPUs on Windows with Hyper-V active. Build the image with `--cpu=1`, or use VMware |
| `boot` waits for minutes | With Hyper-V active, VMware needs 5 to 8 minutes to load the image. `boot` waits up to 15 |
| `C:/Program: cannot execute` | Git Bash rewrote a path on the target for a Windows `ssh.exe`. The scripts switch that off. In your own commands, set `MSYS_NO_PATHCONV=1` |
| `Corrupted MAC on input` | The `ssh.exe` that comes with Windows does this with the QNX server. Use the one from Git for Windows, as the scripts do, or add `-o MACs=hmac-sha2-512` |

For VirtualBox, its host only network has no DHCP, so give the image an address:
`mkqnximage --type=vbox --arch=x86_64 --cpu=1 --ip=192.168.56.101 --sshd-pregen=no --ssh-ident=<your key>.pub --run=-h`
(in an empty folder).
Then run the scripts in `tests/target/` with that address, as for QEMU.

### By hand, on the target

Start one of these. Only one copy can serve `/proc`, and `slay -f linproc` stops it.

```sh
./linproc -v &            # the six system files
./linproc -v -p &         # the same, plus <pid>/stat and <pid>/status
./linproc -p -U 990:990 & # the same, and root is dropped once the names are attached
```

| Option | Meaning |
|---|---|
| `-m path` | Where the files appear. Default `/proc` |
| `-p` | Also serve `<pid>/stat` and `<pid>/status`. Off by default, see [Limits](#limits) |
| `-M mode` | Permissions of the `<pid>` files. Default `444`, as on Linux. Use `400` to keep processes hidden from other users |
| `-n` | No sampling between requests. `loadavg` then reports averages of 0 |
| `-U uid:gid` | Drop root after start |
| `-r release` | Linux release string in `version`. Default `5.15.0-linproc` |

### Linux tests only

No QNX needed. `make test-host` on Linux, or `make test-docker` anywhere with Docker.

## What it serves

| File | Filled from | Always 0 |
|---|---|---|
| `meminfo` | `/proc/vm/stats` | buffers, swap, slab |
| `cpuinfo` | system page, CPUID | |
| `stat` | CPU time clocks of the idle threads | system, iowait, irq, context switches |
| `uptime` | monotonic clock, idle threads | |
| `loadavg` | runnable threads, counted every 5 seconds | |
| `version` | `uname()` | |
| `<pid>/stat`, `<pid>/status` | `devctl()` on `/proc/<pid>/ctl`, `/proc/<pid>/vmstat` | page faults, signals, context switches |

`<pid>/cmdline` already exists on QNX in the Linux format. LinProc leaves it alone.

## How it works

```
  Linux program                      QNX path manager
  open("/proc/meminfo")  ------->    who owns this name?
                                       |              |
                          a Linux name |              | everything else
                                       v              v
                                    LinProc        QNX's own /proc
                                       |
                                       +--> live QNX data
```

Each system file is its own name in the QNX pathname space. The longest match wins, so
`/proc/meminfo` reaches LinProc and QNX keeps the rest. With `-p`, LinProc also sits in front of
`/proc` itself. It answers for `<pid>/stat` and `<pid>/status`, and says "not mine" (`ENOENT`) for
every other name, which sends the request on to QNX.

Every `open()` takes one snapshot. A program that reads one byte at a time still sees one
consistent file, as on Linux.

| QNX feature | Where | Test |
|---|---|---|
| Resource manager in user space | `src/qnx/lp_main.c`: `main`, `lp_read` | B1 to B3 |
| Pathname space, longest match | `resmgr_attach()` per file in `main` | B5 to B7 |
| Overlay: `_RESMGR_FLAG_DIR \| _RESMGR_FLAG_BEFORE`, `ENOENT` to pass on | `lp_dir_open` | C2 to C5, gates B and C |
| Extended OCB, one snapshot per open | `lp_ocb_calloc`, `lp_ocb_free` | C1 |
| Timer pulse in the dispatch loop | `lp_tick` | D6c, D6d, `evidence/04_loadavg.txt` |
| System page, CPU time clocks, idle threads | `lp_collect_cpu`, `find_idle_threads` | C6 |
| `devctl()` on `/proc/<pid>/ctl` | `lp_collect_proc`, `scan_threads` | C2, C9 |
| Abilities: drop root, keep only process queries | `drop_root` | D1 to D8 |
| Fault isolation, restart by SLM | `tests/target/linproc_slm.xml` | E1 to E5, F1, F2 |

## Proof

| What | Result | Output |
|---|---|---|
| `lp_check` on a real Linux kernel | 18 of 18 | [evidence/lp_check_linux.txt](evidence/lp_check_linux.txt) |
| `lp_check`, same source, on QNX with LinProc | 18 of 18 | [evidence/lp_check_qnx.txt](evidence/lp_check_qnx.txt) |
| Unmodified `psutil`, `free` and `uptime` read LinProc's text on Linux | pass | [evidence/02_host_tests.txt](evidence/02_host_tests.txt) |
| Gate: may a process add files inside `/proc`? | yes, all three gates pass | [evidence/01_gate.txt](evidence/01_gate.txt) |
| Acceptance tests on QNX | 45 passed, 0 failed | [evidence/target_tests.log](evidence/target_tests.log) |
| The same tests in VirtualBox with 1 CPU | 45 passed, 0 failed | [evidence/virtualbox_tests.log](evidence/virtualbox_tests.log) |
| 10 reads of `stat` with two busy loops per CPU | 2 to 3 s on 2 CPUs, 12 s before the fix. 8 s on 1 CPU | test C10 |
| Load average after 60 s of two busy loops | 1.40 (theory: 1.26), and 0.00 on an idle system | [evidence/04_loadavg.txt](evidence/04_loadavg.txt) |
| The numbers beside those of QNX's own tools | agree | [evidence/03_sanity.txt](evidence/03_sanity.txt) |

`lp_check` has no `#ifdef`: the program that approves the Linux kernel is the one that judges LinProc.

## Safety

- **Read only.** Every attempt to open for writing fails.
- **No root after start** with `-U`. One ability stays: `PROCMGR_AID_XPROCESS_QUERY`, which reads
  process information. It cannot change, stop or debug a process.
- **QNX does not depend on it.** If LinProc dies, its files disappear and QNX's own `/proc` goes on.

## Limits

Read [docs/limits.md](docs/limits.md) before you use this. The short version: eight files and not
all of Linux, some fields are 0, and it is meant for bringing up and diagnosing Linux code on QNX,
not for safety functions.

## Why QNX

A normal process may own a path on QNX, so this needs no kernel change. FreeBSD has had the same
idea since version 4 (`linprocfs`), but there it runs inside the kernel, where a fault is a kernel
fault. Here it is a process that can be killed and restarted while the machine keeps working.

## How this was built

Written for the QNX Global Hackathon 2026. AI coding assistants were used for code, tests and text.
[docs/qnx-fixes.md](docs/qnx-fixes.md) lists what the first version got wrong about QNX.

## Licence

[Apache 2.0](LICENSE)
