# What LinProc does not do

**It covers eight files.** `meminfo`, `cpuinfo`, `stat`, `uptime`, `loadavg`, `version`, and with
`-p` also `<pid>/stat` and `<pid>/status`. Programs that need `/proc/<pid>/maps`, `/proc/mounts`,
`/proc/net` or anything in `/sys` still need porting.

**It is a tool for bring up and diagnosis.** The QNX Programmer's Guide says that `/proc` should not
be used to control or monitor processes in production systems, and that examining a process through
it can slow that process down. LinProc reads the same interface. Every 5 seconds, and for each read
of `stat` and `loadavg`, it looks at every thread in the system. `-n` turns the 5 second sampling off.
While it collects, it runs one priority step above the program that asked, so a thread of that same
priority can wait for it for a moment. Threads above that are not affected.

**With `-p`, a frozen LinProc blocks `/proc`.** QNX asks LinProc first for every name under `/proc`.
If LinProc is stopped in a debugger, tools such as `pidin` wait until it is resumed or killed. This
is why `-p` is off by default. Without `-p` only LinProc's own files wait (test F1).

**One copy at a time.** Two copies with `-p` on `/proc` would each read `/proc` through the other and
could wait for each other for ever, which stops everything that uses `/proc`. LinProc therefore
refuses to start when another copy already serves its files (test C7).

**Open a file again to get new values.** Each `open()` takes one snapshot. A program that keeps the
file open, goes back to the start and reads again gets the same text. Linux would give it new values.

**With `-p`, process information becomes visible.** `mkqnximage` hides `/proc/<pid>` from other
users by default (`--secure-procfs`). Linux shows it to everyone, and so does LinProc, because the
programs expect it. `-M 400` limits the two process files to root. Command lines are never served.

## Values that are 0 or approximate

| File | Field | Why |
|---|---|---|
| `meminfo` | `Buffers`, `SwapTotal`, `SwapFree`, `Active`, `Inactive`, `Dirty`, `Slab` | No QNX counterpart that LinProc reads |
| `stat` | `system`, `iowait`, `irq`, `softirq`, `steal` | All busy time is reported as `user` |
| `stat` | `ctxt`, `intr`, `procs_blocked` | Not collected |
| `stat` | `processes` | Processes that exist now. Linux counts every process since boot |
| `<pid>/stat` | page faults, signals, memory addresses, wait channel | Not collected |
| `<pid>/stat` | `priority`, `nice` | `priority` is the QNX priority, `nice` is always 0 |
| `<pid>/status` | `FDSize`, `Groups`, context switches | Not collected |
| `loadavg` | all three averages | Start from 0 when LinProc starts |

- `cpuinfo` has the x86_64 layout. Other processors report "unknown" names.
- `cpuinfo` `flags` holds the common features only. `lm`, `nx` and `avx2`, for example, are never
  listed, so a missing flag does not mean that the processor lacks the feature.
- `cpuinfo` shows all CPUs as cores of one package, and `bogomips` is twice the clock speed. Neither
  is measured.
- `cpuinfo` and `stat` describe at most 64 CPUs.
- `<pid>` directories do not list `stat` and `status`. They open by name, but `ls` does not show them.
- Process 1 always shows as sleeping, because its threads are not counted. It shows 12 kB of memory. That is what QNX reports for the process manager itself.
- `loadavg` counts threads. The threads of process 1, the QNX kernel's own, are left out.
- Tested on x86_64 only, in VMware and in VirtualBox. The Arm build and real boards have not been tried.
