#!/bin/bash
# Records the outputs that the README, the Devpost text and docs/limits.md refer to.
# Takes about three minutes. Usage: tests/target/run_demo.sh <target-ip>
# Run run_target_tests.sh first: it copies the programs to the target.
set -u
export MSYS_NO_PATHCONV=1    # or Git Bash turns /data/... into C:/Program Files/Git/data/... for a Windows ssh
IP=${1:?usage: run_demo.sh <target-ip>}
DIR=/data/linproc
KEY=${LP_SSH_KEY:+-i $LP_SSH_KEY -o IdentitiesOnly=yes}
r() { ssh $KEY -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=5 -o BatchMode=yes "root@$IP" "$@" 2>&1; }
start() { r "cd $DIR && (./linproc $* >linproc.out 2>&1 &); sleep 1; cat linproc.out"; }
stop() { r "slay -f slm_linproc; slay -f linproc" >/dev/null; sleep 0.5; }
mkdir -p evidence
P=-p; if grep -Eq '^GATE [BC].*FAIL' evidence/01_gate.txt 2>/dev/null; then P=; fi      # no overlay on this target
r true || { echo "the target at $IP does not answer on ssh"; exit 2; }

stop
{
    echo "# cat /proc/meminfo";  r "cat /proc/meminfo"
    echo "# ./memwatch";         r "cd $DIR; ./memwatch"
    echo "# ./linproc -v $P &";  start -v $P
    echo "# ./memwatch";         r "cd $DIR; ./memwatch"
    echo "# ./cpuload";          r "cd $DIR; ./cpuload"
    echo "# sh sysinfo.sh";      r "cd $DIR; sh sysinfo.sh"
} | tee evidence/08_samples.txt

# Do the numbers agree with QNX's own tools? Read this file, it is not judged here.
{
    for cmd in 'pidin info' 'cat /proc/vm/stats' 'cat /proc/meminfo' 'cat /proc/uptime; sleep 5; cat /proc/uptime' \
               'cat /proc/stat' 'cat /proc/cpuinfo' 'cat /proc/1/status' 'pidin -p 1' 'cat /proc/1/vmstat'; do
        echo "== $cmd"; r "$cmd"; echo
    done
} > evidence/03_sanity.txt
echo "wrote evidence/03_sanity.txt"

# Two busy loops for a minute: the 1 minute average must rise to about 1.26, then fall.
r "printf 'while :; do :; done\n' > $DIR/busy.sh"
{
    echo "idle:                    $(r 'cat /proc/loadavg')"
    r "cd $DIR; sh busy.sh >/dev/null 2>&1 & a=\$!; sh busy.sh >/dev/null 2>&1 & b=\$!; sleep 60; echo \"after 60 s of two loops: \$(cat /proc/loadavg)\"; kill \$a \$b"
    sleep 60
    echo "60 s after they stopped: $(r 'cat /proc/loadavg')"
} | tee evidence/04_loadavg.txt
stop

# The same checks, in the same order, must have run and passed on Linux and on QNX.
if [ -s evidence/lp_check_qnx.txt ] && diff <(tr -d '\r' < evidence/lp_check_linux.txt) <(tr -d '\r' < evidence/lp_check_qnx.txt) > evidence/05_match.txt; then
    echo "lp_check: identical results on Linux and on QNX" | tee evidence/05_match.txt
else
    echo "lp_check: results differ, see evidence/05_match.txt"
fi
