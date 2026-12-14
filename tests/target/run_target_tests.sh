#!/bin/bash
# Runs the LinProc acceptance tests against a booted QNX 8.0 target over ssh.
# All text matching happens on the host, so the target only needs cat, ls, kill,
# sleep, slay, pidin and slm. Usage:
#   tests/target/run_target_tests.sh <target-ip>        (mkqnximage --getip prints it)
# Every result line is also appended to evidence/target_tests.log.
#   LP_SSH_KEY=<file>   private key for root on the target (scripts/qnx.ps1 sets it)
# Works from Linux and from Git Bash on Windows.
set -u
IP=${1:?usage: run_target_tests.sh <target-ip>}
DIR=/data/linproc
KEY=${LP_SSH_KEY:+-i $LP_SSH_KEY -o IdentitiesOnly=yes}
SSH="ssh $KEY -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=5 root@$IP"
SCP="scp -q $KEY -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR"
mkdir -p evidence
LOG=evidence/target_tests.log
: > "$LOG"
pass=0; fail=0
ok()   { echo "PASS $*" | tee -a "$LOG"; pass=$((pass + 1)); }
bad()  { echo "FAIL $*" | tee -a "$LOG"; fail=$((fail + 1)); }
t()    { local name=$1; shift; if "$@" >/dev/null 2>&1; then ok "$name"; else bad "$name"; fi; }
r()    { $SSH "$@" 2>&1; }
ms()   { date +%s%3N; }
stop_all() { r "slay -f slm linproc" >/dev/null; sleep 0.5; }
start()    { r "cd $DIR && (./linproc $* >linproc.out 2>&1 &) ; i=0; while [ ! -e /proc/meminfo ] && [ \$i -lt 50 ]; do sleep 0.1; i=\$((i+1)); done; cat linproc.out"; }

echo "== target: $(r uname -a)" | tee -a "$LOG"
r "mkdir -p $DIR" >/dev/null
$SCP build/qnx/linproc build/qnx/lp_check build/qnx/memwatch build/qnx/cpuload \
     linux-samples/sysinfo.sh tests/target/linproc_slm.xml "root@$IP:$DIR/" || { echo "cannot copy files to target"; exit 2; }
r "cd $DIR && chmod 755 linproc lp_check memwatch cpuload sysinfo.sh" >/dev/null   # Windows does not keep the execute bit

# ---- A. baseline: QNX without LinProc -------------------------------------
stop_all
t "A1 without LinProc, /proc/meminfo does not exist" bash -c "! $SSH 'cat /proc/meminfo' 2>/dev/null"
t "A2 without LinProc, the Linux sample fails"        bash -c "! $SSH '$DIR/memwatch' 2>/dev/null"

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
t "B8 files are read only"            bash -c "! $SSH 'echo x > /proc/meminfo' 2>/dev/null && $SSH 'cat /proc/meminfo' | head -1 | grep -q '^MemTotal:'"
t "B9 the Linux sample now runs unchanged" bash -c "$SSH '$DIR/memwatch' | grep -Eq '^memory: [0-9]+ MB total'"
t "B10 the Linux shell one liners run"     bash -c "$SSH 'sh $DIR/sysinfo.sh' | grep -Eq '^cpus: +[1-9]'"
stop_all; r "cd $DIR && (LINPROC_NO_VMSTATS=1 ./linproc >linproc.out 2>&1 &); sleep 1" >/dev/null
t "B11 the memory fallback path also reports a total" bash -c "$SSH 'cat /proc/meminfo' | head -1 | grep -Eq '^MemTotal: +[1-9][0-9]* kB$'"

# ---- C. per process files (overlay) ---------------------------------------
stop_all; start -v -p | tee -a "$LOG"
r "$DIR/lp_check" | tee -a "$LOG" > evidence/lp_check_qnx.txt
t "C1 the shared checker passes on QNX"        grep -q ' 0 failed' evidence/lp_check_qnx.txt
t "C2 /proc/1/stat names procnto"              bash -c "$SSH 'cat /proc/1/stat' | grep -Eq '^1 \(procnto[^)]{0,8}\) [RS] '"
t "C3 a missing pid gives an error, not data"  bash -c "! $SSH 'cat /proc/999999/stat' 2>/dev/null"
t "C4 native files under a pid still work"     bash -c "$SSH 'ls /proc/1' | grep -q ctl"
t "C5 pidin still lists processes with the overlay on" bash -c "$SSH 'pidin' | grep -q linproc"
t "C6 cpuload sample runs unchanged"           bash -c "$SSH '$DIR/cpuload' | grep -Eq '^cpu0 +[0-9.]+% busy'"
OUT=$(r 'for i in 1 2 3 4 5 6 7 8; do (n=0; while [ $n -lt 50 ]; do cat /proc/stat /proc/meminfo /proc/self/stat >/dev/null || echo ERR; n=$((n+1)); done) & done; wait')
t "C7 eight readers at once, no errors" bash -c "! echo '$OUT' | grep -q ERR"
OUT=$(r 'n=0; while [ $n -lt 200 ]; do (sleep 0 &) ; for d in /proc/[0-9]*; do cat $d/stat >/dev/null 2>&1; done; n=$((n+20)); done; pidin info >/dev/null && echo ALIVE')
t "C8 processes that exit while being read do not break LinProc" bash -c "echo '$OUT' | grep -q ALIVE && $SSH 'cat /proc/meminfo' | grep -q MemTotal"
r "cp $DIR/cpuload '$DIR/ev il)'; ('$DIR/ev il)' >/dev/null 2>&1 &); sleep 0.3" >/dev/null
EVIL=$(r "for d in /proc/[0-9]*; do cat \$d/stat 2>/dev/null; done" | grep 'ev il')
t "C9 a hostile process name still parses by the last ')' rule" bash -c "echo '$EVIL' | sed 's/.*) //' | grep -Eq '^[RSTZ] [0-9]+ '"

# ---- D. least privilege -----------------------------------------------------
stop_all; start -v -p -U 990:990 | tee -a "$LOG"
t "D1 LinProc dropped root"                  bash -c "$SSH 'cat $DIR/linproc.out' | grep -q 'ready (uid 990)'"
t "D2 files still readable after the drop"   bash -c "$SSH 'cat /proc/meminfo' | grep -q MemTotal"
t "D3 shell redirection still works"         bash -c "$SSH 'cat < /proc/uptime' | grep -Eq '^[0-9]+\.[0-9]+ '"
t "D4 process files still work"              bash -c "$SSH 'cat /proc/1/status' | grep -q '^Name:'"
t "D5 memory of another user's process is still reported" bash -c "$SSH 'cat /proc/1/status' | grep '^VmRSS:' | grep -Eq '[1-9][0-9]* kB'"
t "D6 the load average still sees other processes" bash -c "$SSH 'cat /proc/loadavg' | grep -Eq '/[1-9][0-9]+ [0-9]+$'"
stop_all; start -v -p -M 400 -U 990:990 | tee -a "$LOG"
t "D7 with -M 400 another user cannot read process files"  bash -c "! $SSH 'on -u 1000:1000 cat /proc/1/stat' 2>/dev/null | grep -q '^1 ('"
t "D8 with -M 400 the system files stay open to everyone"  bash -c "$SSH 'on -u 1000:1000 cat /proc/meminfo' | grep -q '^MemTotal:'"

# ---- F. the known limit: a frozen LinProc ------------------------------------
stop_all; start -v | tee -a "$LOG"
r "slay -f -s STOP linproc" >/dev/null
t "F1 frozen LinProc without -p does not block QNX's own /proc" timeout 8 $SSH 'pidin info'
r "slay -f -s CONT linproc" >/dev/null

# ---- E. failure and recovery -------------------------------------------------
stop_all; start -v | tee -a "$LOG"
r "slay -f -s KILL linproc" >/dev/null; sleep 0.5
t "E1 after LinProc is killed, QNX keeps running"       bash -c "$SSH 'pidin info' | grep -qi cpu"
t "E2 after LinProc is killed, its files are gone"      bash -c "! $SSH 'cat /proc/meminfo' 2>/dev/null"
t "E3 after LinProc is killed, QNX's /proc is intact"   bash -c "$SSH 'ls /proc/1' | grep -q ctl"
r "cd $DIR && (slm $DIR/linproc_slm.xml >slm.out 2>&1 &); i=0; while [ ! -e /proc/meminfo ] && [ \$i -lt 50 ]; do sleep 0.1; i=\$((i+1)); done" >/dev/null
t "E4 SLM starts LinProc" bash -c "$SSH 'cat /proc/meminfo' | grep -q MemTotal"
T0=$(ms); r "slay -f -s KILL linproc" >/dev/null
for i in $(seq 1 100); do r "cat /proc/meminfo" 2>/dev/null | grep -q MemTotal && break; sleep 0.05; done
T1=$(ms)
if r "cat /proc/meminfo" | grep -q MemTotal; then ok "E5 SLM restarted LinProc after a crash, files back in about $((T1 - T0)) ms (includes ssh round trips)"; else bad "E5 SLM did not restart LinProc"; fi
stop_all

echo "== $pass passed, $fail failed" | tee -a "$LOG"
[ "$fail" -eq 0 ]
