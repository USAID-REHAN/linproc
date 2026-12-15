# What the first version got wrong about QNX

The QNX side was written from the documentation before it ever ran. This is the list of wrong
assumptions, in the order they were found.

## Found by reading the QNX 8.0 documentation again

Changed in the code before the first run. The last column names the test that confirmed it on QNX 8.0.

| # | The first version assumed | The documentation says | Changed | Confirmed by |
|---|---|---|---|---|
| 1 | After dropping root, LinProc can still look at other processes | `mkqnximage` builds images with `--secure-procfs`, which hides every `/proc/<pid>` from non root users, even the process's own. The ability `PROCMGR_AID_XPROCESS_QUERY` gives read access back | `drop_root()` keeps that one ability | D4 to D6: pass |
| 2 | Setting `io_funcs.read` is enough | The 8.0 sample read handler sets `read` and `read64` | Both are set | B1: pass |
| 3 | The idle threads are threads 1 to N of process 1 | Only a forum post from 2011 says so. The documentation says that idle threads run at priority 0 | `find_idle_threads()` looks for priority 0 and uses the old rule only if that fails. `-v` prints which one was used | `linproc -v`: found at priority 0, threads 1 and 2. C6 and D6d pass |
| 4 | `EROFS` is the right answer to an open for writing | The 7.1 guide says that `open()` tries the next server after `EROFS`. The 8.0 guide no longer lists `EROFS` there | `EACCES`, which is final in both and is what Linux tells an ordinary user | B8: pass |
| 5 | A server that overlays `/proc` may open files under `/proc` itself | `_RESMGR_FLAG_SELF` exists to allow that a request comes back to the same server, so without it it should not | Nothing. The gate test now checks it, because LinProc would hang if it were wrong | Gate C: pass |
| 6 | File cache and shared memory have no QNX source | `/proc/vm/stats` has `cache_object` and `cache_shmem` | `Cached` and `Shmem` are filled | `evidence/03_sanity.txt`: both agree with `/proc/vm/stats` |

## Found by new host tests

These do not depend on QNX and are covered by `make test-host`.

| # | Problem | Test |
|---|---|---|
| 7 | Process names were cut to 16 characters. Linux shows 15. `procnto-smp-instr` is long enough to show it | `test_format` |
| 8 | `cpuinfo` was cut off when many CPUs have long flag lists | `test_format` |
| 9 | A line break in a process name could forge extra lines in `status` | `test_format` |
| 10 | The CPU counters in `stat` could go down by one tick on an idle system. A program that subtracts two readings then shows an absurd load | `test_load` |
| 11 | `btime` could change by one second between reads, because whole seconds were subtracted | none: the code is in the QNX layer |
| 12 | Each open file reserved 32 kB, however short its text | none: the code is in the QNX layer |

## Found on the target

The code compiled with `qcc` at the first attempt, and the first run passed 38 of 40 tests. Two failed
because the image has no SLM. Comparing the numbers with `pidin` by eye then showed two real errors.

| # | The code assumed | QNX does | Changed | Test |
|---|---|---|---|---|
| 13 | Any running thread is load | While LinProc asks about process 1, a thread of process 1 is running to give the answer. An idle system showed a load of 0.39 after 30 seconds, on its way to 1.00. The clock interrupt threads of process 1 also wake up at the same moment as LinProc's timer | Threads of process 1 are not counted, as Linux does not count interrupts | D6d |
| 14 | The parent of process 1 is 0 | Process 1 is its own parent. A Linux program that walks up the tree could loop forever | Reported as 0, as on Linux | C2b |

And about the tools, on a Windows host:

| # | Problem | Answer, in `scripts/qnx.ps1` |
|---|---|---|
| 15 | `mkqnximage` stops at a hidden `ssh-keygen` prompt | `--sshd-pregen=no`: the target makes its own keys |
| 16 | VMware refuses to start the image when Hyper-V is on (Docker and WSL use it) | `vhv.enable = "FALSE"` in the `.vmx` file |
| 17 | The image gave up on its disk after 5 seconds, just before the disk appeared | A local snippet waits up to 90 seconds |
| 18 | `mkqnximage --getip` does not find the target | The address comes from VMware's DHCP leases |
| 19 | SLM is not in the image by default | The tests bring the one from the SDP |

## Found by a second tester, on another PC

They ran the tests in VirtualBox with 2 CPUs. Tests B9 and C1 failed, and C6 froze the target.

| # | What they saw | Cause | Changed |
|---|---|---|---|
| 20 | The target froze in C6, with both CPUs busy | Not LinProc: the same loops freeze QNX in VirtualBox with 2 CPUs when LinProc is not running. On Windows with Hyper-V active, 1 CPU works and so does VMware | Test A3 checks the machine before LinProc starts, stops and says so. No command in the tests can wait for ever |
| 21 | They suspected that looking at every thread is slow on a busy system | They were right, although it did not cause the freeze. After each of over a hundred round trips to the kernel LinProc went to the back of the queue. With four loops on two CPUs, 10 reads of `stat` took 12 seconds | LinProc collects one priority step above its client. The same reads now take 3 seconds. Test C10 |
| 22 | `C:/Program: cannot execute` in B9 and C1 | Git Bash rewrites `/data/...` when it starts a Windows `ssh.exe` | The scripts switch that off |
| 23 | Not from the tester: our tests on GitHub failed on AMD machines only | AMD pads the processor name with spaces on the right. Linux removes them, LinProc did not | `lp_cpu_brand()` trims both ends. `tests/host/test_cpuid.c` checks it with fixed names on any machine |
| 24 | Not from the tester: two copies with `-p` made QNX stop answering under load | Each copy scans `/proc` through the overlay of the other, and each has one thread. QNX passes over the overlay of the process that asks, but not that of another one | A second copy refuses to start. It looks for the files, and then asks `/proc/mount` who serves them. Test C7 |

Removing the thread count from `stat` was tried and dropped: `procs_running` would be wrong, and the
freeze stayed. While checking their report we also found that `qnx.ps1 boot` gave up after three
minutes, or tried the address of the day before. It now waits for up to 15 minutes.
