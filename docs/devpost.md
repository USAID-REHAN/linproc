# Text for the Devpost form

Every number below comes from `evidence/`.

**Name:** LinProc
**Tagline:** Linux programs that read /proc run on QNX 8.0 without changing a line.
**Category:** Developer Tooling & Host Tools
**Bonus awards:** Best Codelab / Tutorial, Best Use of QNX-specific Technologies

## Inspiration

Teams that move Linux software to QNX keep hitting the same wall. The code reads `/proc/meminfo` or
`/proc/stat`, and QNX has no such files. A porting tool can find these places. Somebody still has to
rewrite each one. We wanted the problem to go away instead.

## What it does

LinProc is one small QNX process. It makes eight Linux files appear: `meminfo`, `cpuinfo`, `stat`,
`uptime`, `loadavg` and `version`, and on request `<pid>/stat` and `<pid>/status`. They have the
exact Linux format and live QNX data. Linux programs that read them run with no source change.

## How we built it, and where QNX is in it

- **A resource manager inside another server's directory.** `src/qnx/lp_main.c` attaches each file
  below `/proc`, which belongs to the process manager.
- **A path overlay.** `lp_dir_open()` sits in front of `/proc`, answers for two names per process,
  and returns `ENOENT` for the rest so that QNX answers them itself.
- **One snapshot per open.** `lp_ocb_calloc()` stores it in an extended OCB, so a program that reads
  byte by byte still sees one consistent file.
- **Timer pulses.** `lp_tick()` samples the runnable threads every 5 seconds for the load average.
- **Native data.** `src/qnx/lp_collect_qnx.c` reads the system page, the CPU time clocks of the idle
  threads, `/proc/vm/stats`, and `devctl()` on `/proc/<pid>/ctl`.
- **Least privilege.** `drop_root()` gives up root and keeps a single ability.
- **Recovery.** `tests/target/linproc_slm.xml` lets SLM restart it after a crash.

## Why QNX, and who needs it

Cars, robots and medical devices often run a Linux prototype first and QNX in the product. Their
monitoring and logging code was written against `/proc`. With LinProc that code runs on QNX on the
first day, so the team can port the parts that matter.

On QNX this is an ordinary process. It needs no kernel change, and when we kill it the rest of the
system goes on (tests E1 to E3). FreeBSD solved the same problem with code inside its kernel.

## Proof

- The same checker, from the same source, passes 18 of 18 checks on a real Linux kernel and
  18 of 18 on QNX with LinProc.
- `psutil`, `free` and `uptime` read LinProc's text on Linux, unmodified, and report the right values.
- Acceptance tests on QNX: 45 passed, 0 failed, in VMware and again in VirtualBox.
- After a kill, SLM brings the files back in about half a second, test overhead included.

## Challenges

The first version was written from the documentation. Reading it again found six wrong or untested
assumptions before the code ran once. The worst: QNX images hide processes from non root users by
default, so LinProc would have gone blind the moment it gave up root. The full list is in
`docs/qnx-fixes.md`.

Then the first run on QNX passed 38 of 40 tests, and the numbers still were not right. An idle system
showed a load average that crept up to 1. LinProc was counting the kernel threads that were busy
answering LinProc or the clock. No test had looked for that, so now one does.

A second tester then ran it on another PC, and QNX froze under load. We found that the virtual
machine was at fault: it froze without LinProc too. But their suspicion led to a real weakness. On an
overloaded system, LinProc queued again for the CPU after every small question to the kernel, and
10 reads of `/proc/stat` took 12 seconds. Now it collects one priority step above the program
that asked, and the same reads take 3 seconds, as long as a file of QNX itself.

## Limits

Eight files, not all of Linux. Some fields are 0. With the overlay on, a frozen LinProc blocks opens
below `/proc`, so the overlay is off by default. `docs/limits.md` has all of them.

## What is next

`/proc/<pid>/statm` and `/proc/mounts`, the Arm layout of `cpuinfo`, and a QNX security policy.

## Built with

C, qcc, QNX SDP 8.0, VMware, VirtualBox, bash, PowerShell, Python, Docker. AI coding
assistants were used.

# Before you press submit

- [ ] the repository address in the README and in the tutorial is the real one
- [ ] the repository is public and GitHub shows "Apache-2.0" in the About box
- [ ] every link in the README opens
- [ ] the video is public, under three minutes, and shows LinProc running on QNX
- [ ] no logo, trademark or music of anyone else is in the video
- [ ] the tutorial URL is in its own field
- [ ] submitted before **Tuesday 15 December, 2:00 pm Eastern, which is midnight in Pakistan**
