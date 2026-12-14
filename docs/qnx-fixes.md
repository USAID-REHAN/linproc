# What the first version got wrong about QNX

The QNX side was written from the documentation before it ever ran. This is the list of wrong
assumptions, in the order they were found.

## Found by reading the QNX 8.0 documentation again

Changed in the code. **Not yet confirmed on a target** unless the last column says so.

| # | The first version assumed | The documentation says | Changed | Confirmed by |
|---|---|---|---|---|
| 1 | After dropping root, LinProc can still look at other processes | `mkqnximage` builds images with `--secure-procfs`, which hides every `/proc/<pid>` from non root users, even the process's own. The ability `PROCMGR_AID_XPROCESS_QUERY` gives read access back | `drop_root()` keeps that one ability | D4 to D6: [[TARGET]] |
| 2 | Setting `io_funcs.read` is enough | The 8.0 sample read handler sets `read` and `read64` | Both are set | B1: [[TARGET]] |
| 3 | The idle threads are threads 1 to N of process 1 | Only a forum post from 2011 says so. The documentation says that idle threads run at priority 0 | `find_idle_threads()` looks for priority 0 and uses the old rule only if that fails. `-v` prints which one was used | `linproc -v`: [[TARGET]] |
| 4 | `EROFS` is the right answer to an open for writing | The 7.1 guide says that `open()` tries the next server after `EROFS`. The 8.0 guide no longer lists `EROFS` there | `EACCES`, which is final in both and is what Linux tells an ordinary user | B8: [[TARGET]] |
| 5 | A server that overlays `/proc` may open files under `/proc` itself | `_RESMGR_FLAG_SELF` exists to allow that a request comes back to the same server, so without it it should not | Nothing. The gate test now checks it, because LinProc would hang if it were wrong | Gate C: [[TARGET]] |
| 6 | File cache and shared memory have no QNX source | `/proc/vm/stats` has `cache_object` and `cache_shmem` | `Cached` and `Shmem` are filled | [[TARGET]] |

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

[[TARGET: one row per fix: what the code assumed, what the header or the target says, what changed]]
