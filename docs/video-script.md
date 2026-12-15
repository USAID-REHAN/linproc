# Video script, under 2:50

The demo video follows this order. Its commands were typed by a script on a real QNX 8.0 target, and
its terminal shows what came back.

Record a real terminal on the real target, with a large font. No music and no logos.
Run `scripts\qnx.ps1 test` once, which copies everything to the target. Then start a root shell with
`scripts\qnx.ps1 shell` and type `cd /data/linproc`.

| Time | Type | Say |
|---|---|---|
| 0:00 | `uname -a`<br>`cat /proc/meminfo`<br>`./memwatch` | This is QNX 8.0. This small program was written for Linux. Here it fails, because QNX has no `/proc/meminfo`. |
| 0:20 | `./linproc -v -p &`<br>`./memwatch`<br>`./cpuload`<br>`sh sysinfo.sh` | LinProc is one small QNX process. The same programs, not changed, now work. |
| 0:45 | the diagram in the README, then `ls /proc`, `pidin info` | On QNX a normal process may own a path. LinProc answers for the Linux names. Everything else still goes to QNX's own `/proc`. |
| 1:10 | `./lp_check` beside `evidence/lp_check_linux.txt` | One checker, one source file. A real Linux kernel passes it, and so does QNX with LinProc. |
| 1:35 | `echo x > /proc/meminfo`<br>`slay linproc`<br>`./linproc -v -p -U 990:990 &`<br>`cat /proc/1/status` | It is read only. It gives up root after start and keeps one ability, so that it can still see processes. |
| 2:00 | `slay -f linproc`<br>`LD_LIBRARY_PATH=$LD_LIBRARY_PATH:slm ./slm_linproc linproc_slm.xml &`<br>`slay -f -9 linproc`<br>`pidin info`<br>`cat /proc/uptime`<br>`slay -f slm_linproc` (off camera, to finish) | Kill it, and QNX does not notice. QNX's own launcher brings it back. |
| 2:25 | `docs/limits.md` | It covers eight files, not all of Linux, and some fields are zero. The limits are written down. |
| 2:40 | the repository page | Code, tests, results and a tutorial are in the repository. |

Say only what is on the screen. If a step does not work on the day, cut it from the video and from
the Devpost text.
