#!/bin/bash
# Runs the LinProc acceptance tests against a booted QNX 8.0 target over ssh.
# All text matching happens on the host, so the target only needs cat, ls, kill,
# sleep, slay, pidin, on and slm. Usage:
#   tests/target/run_target_tests.sh <target-ip>        (mkqnximage --getip prints it)
# Every result line is also appended to evidence/target_tests.log.
#   LP_SSH_KEY=<file>   private key for root on the target (scripts/qnx.ps1 sets it)
# Works from Linux and from Git Bash on Windows.
set -u
export MSYS_NO_PATHCONV=1    # or Git Bash turns /data/... into C:/Program Files/Git/data/... for a Windows ssh
IP=${1:?usage: run_target_tests.sh <target-ip>}
DIR=/data/linproc
KEY=${LP_SSH_KEY:+-i $LP_SSH_KEY -o IdentitiesOnly=yes}
SSH="timeout 120 ssh $KEY -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=5 -o BatchMode=yes root@$IP"
SCP="scp -q $KEY -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o BatchMode=yes"
mkdir -p evidence
LOG=evidence/target_tests.log
: > "$LOG"
pass=0; fail=0
ok()   { echo "PASS $*" | tee -a "$LOG"; pass=$((pass + 1)); }
bad()  { echo "FAIL $*" | tee -a "$LOG"; fail=$((fail + 1)); }
t()    { local name=$1; shift; if "$@" >/dev/null 2>&1; then ok "$name"; else bad "$name"; fi; }
r()    { $SSH "$@" 2>&1; }
ms()   { date +%s%3N; }
# A lost connection must never look like "the command failed on the target, as it should".
fails() { printf '%s\n' "$(r "$1 >/dev/null 2>&1; echo rc=\$?")" | grep -Eq '^rc=[1-9]'; }
shows() { printf '%s\n' "$1" | grep -Eq -- "$2"; }
# SLM comes from the SDP (see scripts/build-qnx.sh) and runs under a name of its own, because
# the image may have been started by another slm.
stop_all() { r "slay -f slm_linproc; slay -f linproc" >/dev/null; sleep 0.5; }
start()    { r "cd $DIR && (./linproc $* >linproc.out 2>&1 &) ; i=0; while [ ! -e /proc/meminfo ] && [ \$i -lt 50 ]; do sleep 0.1; i=\$((i+1)); done; cat linproc.out"; }

# Without gates B and C there is no overlay: skip what needs -p, test the six system files.
P=-p
if grep -Eq '^GATE [BC].*FAIL' evidence/01_gate.txt 2>/dev/null; then P=; fi
$SSH true || { echo "the target at $IP does not answer on ssh" | tee -a "$LOG"; exit 2; }
echo "== target: $(r uname -a)" | tee -a "$LOG"
[ -n "$P" ] || echo "== the overlay gate failed: testing without -p, process file tests are skipped" | tee -a "$LOG"
r "mkdir -p $DIR/slm" >/dev/null
$SCP build/qnx/linproc build/qnx/lp_check build/qnx/memwatch build/qnx/cpuload \
     linux-samples/sysinfo.sh tests/target/linproc_slm.xml "root@$IP:$DIR/" || { echo "cannot copy files to target"; exit 2; }
$SCP build/qnx/slm/* "root@$IP:$DIR/slm/" || echo "SLM could not be copied, E4 and E5 will fail"
r "cd $DIR && chmod 755 linproc lp_check memwatch cpuload sysinfo.sh" >/dev/null   # Windows does not keep the execute bit

# ---- A. baseline: QNX without LinProc -------------------------------------
stop_all
t "A1 without LinProc, /proc/meminfo does not exist" fails "cat /proc/meminfo"
t "A2 without LinProc, the Linux sample fails"        fails "$DIR/memwatch"

# Some virtual machines freeze when every CPU is busy, with or without LinProc: VirtualBox on a
# Windows host where Hyper-V is active does. Find out now, or the load tests would blame LinProc.
NCPU=$(r "pidin info" | grep -c '^Processor[0-9]')
OUT=$(timeout 40 $SSH "i=0; p=; while [ \$i -lt $NCPU ]; do (while :; do :; done) & p=\"\$p \$!\"; i=\$((i+1)); done; sleep 3; kill \$p; echo AWAKE" 2>&1)
if [ "$NCPU" -gt 0 ] && shows "$OUT" '^AWAKE'; then ok "A3 without LinProc, the target keeps running with a busy loop on each of its $NCPU CPUs"; else
    bad "A3 without LinProc, the target froze with a busy loop on each of its $NCPU CPUs"
    echo "== stopped: LinProc was not running, so this is the virtual machine. See Troubleshooting in README.md" | tee -a "$LOG"
    exit 3
fi

# ---- B. system files -------------------------------------------------------
start -v | tee -a "$LOG"
t "B1 meminfo starts with MemTotal"   bash -c "$SSH 'cat /proc/meminfo' | head -1 | grep -Eq '^MemTotal: +[0-9]+ kB$'"
t "B2 stat starts with the cpu line"  bash -c "$SSH 'cat /proc/stat' | head -1 | grep -Eq '^cpu  [0-9]+ '"
t "B3 version looks like Linux"       bash -c "$SSH 'cat /proc/version' | grep -q '^Linux version '"
U1=$(r "cat /proc/uptime" | cut -d' ' -f1); sleep 2; U2=$(r "cat /proc/uptime" | cut -d' ' -f1)
t "B4 uptime moves forward ($U1 -> $U2)" awk "BEGIN { exit !($U2 > $U1 + 1.5) }"
t "B5 QNX's own /proc still works: pidin"            bash -c "$SSH 'pidin info' | grep -qi 'cpu'"
t "B6 QNX's own /proc still works: /proc/1/cmdline"  bash -c "$SSH 'cat /proc/1/cmdline' | tr '\0' ' ' | grep -q procnto"
t "B7 QNX's own /proc still works: /proc/boot"       bash -c "$SSH 'ls /proc/boot' | grep -q ."
t "B8 files are read only"            fails "(echo x > /proc/meminfo)"
t "B8b a refused write leaves the file as it was" bash -c "$SSH 'cat /proc/meminfo' | head -1 | grep -q '^MemTotal:'"
t "B9 the Linux sample now runs unchanged" bash -c "$SSH '$DIR/memwatch' | grep -Eq '^memory: [0-9]+ MB total'"
t "B10 the Linux shell one liners run"     bash -c "$SSH 'sh $DIR/sysinfo.sh' | grep -Eq '^cpus: +[1-9]'"
stop_all; r "cd $DIR && (LINPROC_NO_VMSTATS=1 ./linproc >linproc.out 2>&1 &); sleep 1" >/dev/null
t "B11 the memory fallback path also reports a total" bash -c "$SSH 'cat /proc/meminfo' | head -1 | grep -Eq '^MemTotal: +[1-9][0-9]* kB$'"

# ---- C. per process files (overlay) ---------------------------------------
if [ -n "$P" ]; then
stop_all; start -v -p | tee -a "$LOG"
r "$DIR/lp_check" | tee -a "$LOG" > evidence/lp_check_qnx.txt
t "C1 the shared checker passes on QNX"        grep -q ' 0 failed' evidence/lp_check_qnx.txt
t "C2 /proc/1/stat names procnto"              bash -c "$SSH 'cat /proc/1/stat' | grep -Eq '^1 \(procnto[^)]{0,8}\) [RS] '"
t "C2b process 1 has no parent, as on Linux"   bash -c "$SSH 'cat /proc/1/stat' | grep -Eq '^1 \(.*\) . 0 '"
t "C3 a missing pid gives an error, not data"  fails "cat /proc/999999/stat"
t "C4 native files under a pid still work"     bash -c "$SSH 'ls /proc/1' | grep -q ctl"
t "C5 pidin still lists processes with the overlay on" bash -c "$SSH 'pidin' | grep -q linproc"
# Wrong idle threads show up as 100% on an idle machine, or as 0% on a busy one.
t "C5b cpuinfo lists the $NCPU CPUs that pidin reports" test "$(r "cat /proc/cpuinfo" | grep -c '^processor')" = "$NCPU"
busiest() { printf '%s\n' "$1" | awk '/^cpu[0-9]+ +[0-9.]+% busy$/ { v = $2 + 0; n++; if (v > 100) exit; if (v > max) max = v } END { if (n < 1 || v > 100) print -1; else print max }'; }
sleep 2
IDLE=$(busiest "$(r "$DIR/cpuload")")
BUSY=$(busiest "$(r "i=0; p=; while [ \$i -lt $NCPU ]; do (while :; do :; done) & p=\"\$p \$!\"; i=\$((i+1)); done; $DIR/cpuload; kill \$p")")
t "C6 cpuload runs unchanged: busiest of $NCPU CPUs is $IDLE% on an idle system, $BUSY% with a loop per CPU" \
    awk "BEGIN { exit !($NCPU > 0 && $IDLE >= 0 && $IDLE < 50 && $BUSY > 80) }"
# A second copy must refuse to start. Two overlays on /proc can wait for each other for ever.
SECOND=$(r "cd $DIR && (./linproc -p 2>&1 & p=\$!; sleep 2; kill \$p 2>/dev/null && echo STILL RUNNING)")
OUT=$(r 'for i in 1 2 3 4 5 6 7 8; do (n=0; while [ $n -lt 50 ]; do cat /proc/stat /proc/meminfo /proc/self/stat >/dev/null || echo ERR; n=$((n+1)); done) & done; wait; echo DONE')
t "C7 a second copy refuses to start, and eight readers at once get no errors" bash -c "echo '$SECOND' | grep -q 'another copy is running' && ! echo '$SECOND' | grep -q 'STILL RUNNING' && echo '$OUT' | grep -q DONE && ! echo '$OUT' | grep -q ERR"
OUT=$(r 'n=0; while [ $n -lt 200 ]; do (sleep 0 &) ; for d in /proc/[0-9]*; do cat $d/stat >/dev/null 2>&1; done; n=$((n+20)); done; pidin info >/dev/null && echo ALIVE')
t "C8 processes that exit while being read do not break LinProc" bash -c "echo '$OUT' | grep -q ALIVE && $SSH 'cat /proc/meminfo' | grep -q MemTotal"
EVIL=$(r "cp $DIR/cpuload '$DIR/ev il)'; '$DIR/ev il)' >/dev/null 2>&1 & p=\$!; sleep 0.3; cat /proc/\$p/stat; wait" | grep 'ev il')
t "C9 a hostile process name still parses by the last ')' rule" bash -c "echo '$EVIL' | sed 's/.*) //' | grep -Eq '^[RSTZ] [0-9]+ '"
# A round trip to the kernel puts the caller at the back of the queue. LinProc makes over a hundred
# of them for one open of stat, so on an overloaded system it must not queue again for each.
load_reads() { r "i=0; p=; while [ \$i -lt $((2 * NCPU)) ]; do (while :; do :; done) & p=\"\$p \$!\"; i=\$((i+1)); done; sleep 1; a=\$(date +%s); n=0; while [ \$n -lt 10 ]; do read x < $1; n=\$((n+1)); done; b=\$(date +%s); kill \$p; echo took \$((b-a))" | sed -n 's/^took //p'; }
NATIVE=$(load_reads /proc/vm/stats); OURS=$(load_reads /proc/stat)
t "C10 with two busy loops per CPU, 10 reads take ${OURS:-?} s (QNX's own /proc/vm/stats: ${NATIVE:-?} s)" \
    awk "BEGIN { exit !(\"$OURS\" != \"\" && \"$NATIVE\" != \"\" && ${OURS:-99} <= 2 * ${NATIVE:-0} + 1) }"
fi
# ---- D. least privilege -----------------------------------------------------
stop_all; start -v $P -U 990:990 | tee -a "$LOG"
t "D1 LinProc dropped root"                  bash -c "$SSH 'cat $DIR/linproc.out' | grep -q 'ready (uid 990)'"
t "D2 files still readable after the drop"   bash -c "$SSH 'cat /proc/meminfo' | grep -q MemTotal"
t "D3 shell redirection still works"         bash -c "$SSH 'cat < /proc/uptime' | grep -Eq '^[0-9]+\.[0-9]+ '"
[ -n "$P" ] && t "D4 process files still work"              bash -c "$SSH 'cat /proc/1/status' | grep -q '^Name:'"
[ -n "$P" ] && t "D5 memory of another user's process is still reported" bash -c "$SSH 'cat /proc/self/status' | grep '^VmRSS:' | grep -Eq '[1-9][0-9]* kB'"
t "D6 the load average still sees other processes" bash -c "$SSH 'cat /proc/loadavg' | grep -Eq '/[1-9][0-9]+ [0-9]+$'"
t "D6b the memory numbers still come from /proc/vm/stats"  bash -c "$SSH 'cat $DIR/linproc.out' | grep -q 'memory numbers come from /proc/vm/stats'"
# LinProc must not count the kernel thread that answers its own questions: that alone would
# bring an idle system to 1.00 (0.39 after 30 seconds, and rising). A system that has just started
# still has work of its own, which fades, so look up to three times.
for i in 1 2 3; do
    sleep 30; L0=$(r "cat /proc/loadavg" | cut -d' ' -f1)
    awk "BEGIN { exit !(\"$L0\" != \"\" && ${L0:-1} < 0.1) }" && break
done
t "D6d an idle system has a load average near 0 (${L0:-none})" awk "BEGIN { exit !(\"$L0\" != \"\" && ${L0:-1} < 0.1) }"
# The average only moves when the 5 second timer pulse arrives and sees the two loops.
OUT=$(r "cat /proc/loadavg; (while :; do :; done) & a=\$!; (while :; do :; done) & b=\$!; sleep 12; cat /proc/loadavg; kill \$a \$b")
L1=$(printf '%s\n' "$OUT" | grep -E '^[0-9.]+ [0-9.]+ ' | head -1 | cut -d' ' -f1); L2=$(printf '%s\n' "$OUT" | grep -E '^[0-9.]+ [0-9.]+ ' | tail -1 | cut -d' ' -f1)
t "D6c the load average rises while two loops run (${L1:-none} -> ${L2:-none})" awk "BEGIN { exit !(${L2:-0} > ${L1:-0} + 0.1) }"
if [ -n "$P" ]; then
OPEN=$(r "on -u 1000:1000 cat /proc/1/stat")
stop_all; start -v -p -M 400 -U 990:990 | tee -a "$LOG"
SHUT=$(r "on -u 1000:1000 cat /proc/1/stat 2>&1; echo DONE")
d7() { shows "$OPEN" '^1 \(' && shows "$SHUT" '^DONE' && ! shows "$SHUT" '^1 \('; }
t "D7 another user can read process files, and cannot with -M 400" d7
t "D8 with -M 400 the system files stay open to everyone"  bash -c "$SSH 'on -u 1000:1000 cat /proc/meminfo' | grep -q '^MemTotal:'"
fi

# ---- F. the known limit: a frozen LinProc ------------------------------------
stop_all; start -v | tee -a "$LOG"
r "slay -f -h linproc" >/dev/null
timeout 4 $SSH 'cat /proc/meminfo' >/dev/null 2>&1; FROZEN=$?      # 124: it had to be interrupted
f1() { [ $FROZEN = 124 ] && shows "$(timeout 8 $SSH 'pidin info' 2>&1)" '[Cc][Pp][Uu]'; }
t "F1 while LinProc is frozen without -p, its own files wait and QNX's /proc works" f1
r "slay -f -u linproc" >/dev/null; sleep 1
t "F2 LinProc answers again when it is resumed" bash -c "timeout 8 $SSH 'cat /proc/meminfo' | grep -q '^MemTotal:'"

# ---- E. failure and recovery -------------------------------------------------
stop_all; start -v | tee -a "$LOG"
r "slay -f -9 linproc" >/dev/null; sleep 0.5
t "E1 after LinProc is killed, QNX keeps running"       bash -c "$SSH 'pidin info' | grep -qi cpu"
t "E2 after LinProc is killed, its files are gone"      fails "cat /proc/meminfo"
t "E3 after LinProc is killed, QNX's /proc is intact"   bash -c "$SSH 'ls /proc/1' | grep -q ctl"
[ -n "$P" ] || r "cd $DIR && sed 's/-p -U/-U/' linproc_slm.xml >x.xml && mv x.xml linproc_slm.xml" >/dev/null
r "cd $DIR && cp slm/slm slm_linproc && chmod 755 slm_linproc && (LD_LIBRARY_PATH=\$LD_LIBRARY_PATH:$DIR/slm ./slm_linproc -n /dev/slm_linproc $DIR/linproc_slm.xml >slm.out 2>&1 &); i=0; while [ ! -e /proc/meminfo ] && [ \$i -lt 50 ]; do sleep 0.1; i=\$((i+1)); done" >/dev/null
t "E4 SLM starts LinProc" bash -c "$SSH 'pidin' | grep -q slm_linproc && $SSH 'cat /proc/meminfo' | grep -q MemTotal"
pid_of() { r "slay -f -p linproc" | grep -Eo '[0-9]+' | head -1; }
P0=$(pid_of); T0=$(ms); r "slay -f -9 linproc" >/dev/null
for i in $(seq 1 100); do r "cat /proc/meminfo" 2>/dev/null | grep -q MemTotal && break; sleep 0.05; done
T1=$(ms); P1=$(pid_of)
if r "cat /proc/meminfo" | grep -q MemTotal && [ -n "$P0" ] && [ -n "$P1" ] && [ "$P0" != "$P1" ]; then ok "E5 SLM restarted LinProc after a crash (process $P0 -> $P1), files back in about $((T1 - T0)) ms (includes ssh round trips)"; else bad "E5 SLM did not restart LinProc (process ${P0:-none} -> ${P1:-none})"; fi
stop_all

echo "== $pass passed, $fail failed" | tee -a "$LOG"
[ "$fail" -eq 0 ]
