"""Third party conformance check: psutil, an unmodified Linux library that parses
/proc, must read LinProc's output and return exactly the values we put in."""
import subprocess, sys, tempfile, pathlib
import psutil

root = pathlib.Path(__file__).resolve().parents[2]
tree = tempfile.mkdtemp(prefix="linproc_tree_")
subprocess.run([str(root / "build/host/gen_tree"), tree], check=True)
psutil.PROCFS_PATH = tree

fails = []
def check(name, got, want):
    ok = abs(got - want) < 1e-6 if isinstance(want, float) else got == want
    print(("ok   " if ok else "FAIL ") + f"{name}: {got!r}" + ("" if ok else f" (want {want!r})"))
    if not ok:
        fails.append(name)

vm = psutil.virtual_memory()
check("meminfo total", vm.total, 2097152 * 1024)
check("meminfo free", vm.free, 1500000 * 1024)
check("meminfo available", vm.available, 1600000 * 1024)
check("meminfo cached", vm.cached, 120000 * 1024)

ct = psutil.cpu_times()
check("stat user", ct.user, 3.0)
check("stat system", ct.system, 1.0)
check("stat idle", ct.idle, 96.0)
check("stat per cpu count", len(psutil.cpu_times(percpu=True)), 3)
check("stat ctxt", psutil.cpu_stats().ctx_switches, 12345)
check("stat btime", psutil.boot_time(), 1765700000.0)
check("cpuinfo processors", sum(1 for l in open(tree + "/cpuinfo") if l.startswith("processor	: ")), 3)

from psutil import _pslinux
lp = _pslinux.Process(4242)
check("pid stat name", lp.name(), "io-sock")
check("pid stat ppid", lp.ppid(), 1)
check("pid stat status", lp.status(), "sleeping")
check("pid stat threads", lp.num_threads(), 5)
cpu = lp.cpu_times()
check("pid stat utime", cpu.user, 1.5)
check("pid stat stime", cpu.system, 0.5)
check("pid cmdline", lp.cmdline(), ["io-sock", "-m", "phy"])
check("pid status uids", tuple(lp.uids()), (0, 0, 0))
check("pid status ctx", lp.num_ctx_switches().voluntary, 0)

print("FAILED: " + ", ".join(fails) if fails else "psutil conformance passed")
sys.exit(1 if fails else 0)
