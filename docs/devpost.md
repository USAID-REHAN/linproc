# Text for the Devpost form

Every number below comes from `evidence/` or from a test that prints it.

**Name:** LinProc

**Elevator pitch:** LinProc makes Linux /proc files appear on QNX 8.0, filled with live QNX data. Linux programs that read them run without changing a line of code.

**Category:** Developer Tooling & Host Tools

**Bonus awards:** Best Codelab / Tutorial, Best Use of QNX-specific Technologies

## Inspiration

Teams that move Linux software to QNX keep hitting the same wall. The code reads `/proc/meminfo` or `/proc/stat`, and QNX has no such files. A porting tool can find these places, but somebody still has to rewrite each one. We wanted the problem to go away instead.

## Who needs this, and why QNX

Think of a team with a robot or a car computer that works on Linux. For the product they move to QNX, where a driver or a service can fail without taking the system with it, and where urgent threads run first. They port the control code. Then the small tools around it stop at the first `open("/proc/meminfo")`: the memory watcher, the load logger, the health script. Those are the tools the team needs most in that first week, while it is still learning how its software behaves on the new system. LinProc gives them back on the first day.

QNX is also what makes this safe to try on a system that is already running. LinProc is an ordinary process. It is read only and it can give up root. It works at most one priority step above the program that asked, so more urgent threads still run first. If it is killed, its files disappear and QNX goes on.

## What it does

LinProc is one small QNX process. It makes eight Linux files appear: `meminfo`, `cpuinfo`, `stat`, `uptime`, `loadavg` and `version`, and on request `<pid>/stat` and `<pid>/status`. They have the Linux format and live QNX data. Linux programs that read them run with no source change.

Before: `memwatch: cannot read /proc/meminfo`

After: `memory: 1023 MB total, 846 MB available, 17.3% used`

## How we built it, and where QNX is in it

- **A resource manager inside another server's directory.** `src/qnx/lp_main.c` attaches each file below `/proc`, which belongs to the QNX process manager.
- **A path overlay.** `lp_dir_open()` sits in front of `/proc`, answers for two names per process, and returns `ENOENT` for the rest, so that QNX answers them itself.
- **One snapshot per open.** `lp_ocb_calloc()` keeps it in an extended OCB. A program that reads byte by byte still sees one consistent file.
- **Timer pulses.** `lp_tick()` counts the runnable threads every 5 seconds for the load average.
- **Native data.** `src/qnx/lp_collect_qnx.c` reads the system page, the CPU time clocks of the idle threads, `/proc/vm/stats`, and `devctl()` on `/proc/<pid>/ctl`.
- **Least privilege.** `drop_root()` gives up root and keeps a single ability.
- **Recovery.** `tests/target/linproc_slm.xml` lets SLM, QNX's own launcher, start it again after a crash.

The load average uses the Linux formula. With \\( n \\) runnable threads, counted every 5 seconds:

$$ L_{new} = L_{old} \cdot e^{-5/60} + n \cdot (1 - e^{-5/60}) $$

Two busy loops for one minute should give \\( 2(1 - e^{-1}) \approx 1.26 \\). We measured 1.40 on QNX.

On QNX all this is an ordinary process. It needs no kernel change, and when we kill it the rest of the system goes on. FreeBSD solved the same problem with code inside its kernel.

## Proof

- The same checker, from the same source, passes 18 of 18 checks on a real Linux kernel and 18 of 18 on QNX with LinProc.
- `psutil`, `free` and `uptime`, unmodified, read LinProc's text on Linux and report the right values.
- 45 of 45 acceptance tests pass on QNX 8.0, in VMware and again in VirtualBox.
- After a kill, SLM brings the files back in about half a second, test overhead included.

The recorded outputs are in the `evidence/` folder of the repository.

## Challenges we ran into

The first version was written from the documentation. Reading it again found wrong or untested assumptions before the code ran once. The worst: QNX images hide processes from users other than root by default, so LinProc would have gone blind the moment it gave up root.

Then the first run on QNX passed 38 of 40 tests, and the numbers still were not right. An idle system showed a load average that crept up to 1. LinProc was counting the kernel threads that were busy answering LinProc. No test had looked for that, so now one does.

A second tester ran it on another PC, and QNX froze under load. We found that the virtual machine was at fault: it froze without LinProc too. But their suspicion led to a real weakness. On an overloaded system, LinProc queued again for the CPU after every small question to the kernel, and 10 reads of `/proc/stat` took 12 seconds. Now it collects one priority step above the program that asked, and the same reads take 3 seconds.

The last review found the worst one. Two copies of LinProc, both covering `/proc`, read `/proc` through each other. Under load each waited for the other, and QNX stopped answering. Now a second copy refuses to start, and a test checks it.

## What we learned

- A path in QNX is an address for messages. Once we saw `/proc/meminfo` that way, "add a Linux file" became "run a process that answers".
- Priorities decide more than speed. One step of priority made reads four times faster on a busy system.
- Passing tests are not proof. We found two wrong numbers by putting LinProc's output beside QNX's own `pidin`.
- Test the machine before you blame the program. The suite now checks that the virtual machine survives a full load before LinProc starts.

## Limits

Eight files, not all of Linux. Some fields are 0. With the overlay on, a frozen LinProc blocks opens below `/proc`, so the overlay is off by default. It is meant for bringing up and diagnosing Linux code, not for safety functions. `docs/limits.md` has the full list.

## What's next for LinProc

`/proc/<pid>/statm` and `/proc/mounts`, the Arm layout of `cpuinfo`, and a QNX security policy.

## Build and run

```
QNX version: QNX SDP 8.0 (QNX Everywhere licence).
Target: x86_64 virtual machine made with mkqnximage. Tested in VMware Workstation 17 (2 CPUs) and VirtualBox 7.2 (1 CPU) on Windows 11. Steps for QEMU on Ubuntu are in the README but we have not run them.
Toolchain: qcc -Vgcc_ntox86_64 (gcc 12.2.0), from SDP 8.0.

On Windows, with SDP 8.0, VMware Workstation and Git for Windows installed:

git clone https://github.com/USAID-REHAN/linproc
cd linproc
powershell -ExecutionPolicy Bypass -File scripts\qnx.ps1 all -Sdp D:\qnx800

Change D:\qnx800 to your SDP folder. "all" compiles, builds and boots a QNX image, runs the 45 acceptance tests and records the outputs in evidence/. If Hyper-V is active, the first boot can take up to ten minutes.

By hand on a QNX target: copy build/qnx/linproc to it, run "./linproc -v -p &", then "cat /proc/meminfo".

Without QNX: "make test-docker" runs the Linux side tests.
```

## Where QNX 8.0 is used

LinProc runs on QNX 8.0. It is a native QNX process written in C.

- QNX SDP 8.0 (QNX Everywhere) and qcc: compile everything. See scripts/build-qnx.sh and evidence/00_build.txt.
- Resource manager framework and Neutrino message passing: every Linux file is a path served by LinProc. See main(), lp_read() and lp_ocb_calloc() in src/qnx/lp_main.c.
- Pathname space overlay: lp_dir_open() sits in front of QNX's own /proc, using _RESMGR_FLAG_DIR and _RESMGR_FLAG_BEFORE, and passes other names on with ENOENT. Video 0:51 and 1:10.
- Timer pulses: lp_tick() samples the load every 5 seconds. See evidence/04_loadavg.txt.
- System page, ClockTime() on the idle threads, devctl() on /proc/<pid>/ctl and /proc/vm/stats: the live data. See src/qnx/lp_collect_qnx.c.
- Thread priorities: collect_begin() in lp_main.c keeps reads fast on an overloaded system. Test C10.
- procmgr abilities: drop_root() gives up root and keeps only PROCMGR_AID_XPROCESS_QUERY. Video 1:33.
- SLM: restarts LinProc after a crash. See tests/target/linproc_slm.xml. Video 1:38.
- mkqnximage: builds the QNX 8.0 virtual machine that the tests run on. See scripts/qnx.ps1.

Proof on QNX 8.0: evidence/target_tests.log (45 passed, 0 failed, with the output of uname -a in its first line). The video shows a Linux program failing on QNX at 0:03 and the same program working at 0:42.

## AI tools

Claude Code, by Anthropic (Claude Opus 5.5). It was used for code, tests, debugging on the QNX target, documentation, the images, and the demo video. The QNX terminal scenes in the video are screen recordings of QNX 8.0, with scripted typing. Its voice is generated by Kokoro, an open AI speech model.
