#!/bin/bash
# The gate: can an ordinary QNX process add files inside /proc? Runs gate_spike on the
# target and saves everything it prints. Usage: tests/target/run_gate.sh <target-ip>
set -u
export MSYS_NO_PATHCONV=1    # or Git Bash turns /data/... into C:/Program Files/Git/data/... for a Windows ssh
IP=${1:?usage: run_gate.sh <target-ip>}
KEY=${LP_SSH_KEY:+-i $LP_SSH_KEY -o IdentitiesOnly=yes}
OPT="$KEY -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=5 -o BatchMode=yes"
r() { ssh $OPT "root@$IP" "$@" 2>&1; }
mkdir -p evidence
LOG=evidence/01_gate.txt
r "mkdir -p /data/linproc; slay -f gate_spike" >/dev/null
scp -q $OPT build/qnx/gate_spike "root@$IP:/data/linproc/" || { echo "cannot copy gate_spike to the target"; exit 2; }

A=$(r 'cd /data/linproc; chmod 755 gate_spike; (./gate_spike >gate.out 2>&1 &); sleep 1
       cat gate.out; echo "--- cat"; cat /proc/linproc_gate; echo "--- native /proc"; ls /proc/1; pidin info | head -3; slay -f gate_spike >/dev/null')
B=$(r 'cd /data/linproc; (./gate_spike -d >gate.out 2>&1 &); sleep 1
       echo "--- cat"; cat /proc/self/linproc_gate; cat gate.out; echo "--- native /proc"; ls /proc/1; cat /proc/1/cmdline | tr "\0" " "; echo; ls /proc/boot | head -3; pidin | head -5; slay -f gate_spike >/dev/null')
verdict() { if [ "$1" = 1 ]; then echo PASS; else echo FAIL; fi; }
has() { printf '%s\n' "$1" | grep -q -- "$2"; }
a=0; b=0; c=0
has "$A" 'GATE A attach ok' && has "$A" '^LinProc gate OK' && has "$A" '^ctl' && a=1
has "$B" 'GATE B attach ok' && has "$B" '^LinProc gate OK' && has "$B" '^ctl' && has "$B" 'procnto' && b=1
has "$B" 'GATE C ok' && c=1
{
    echo "target: $(r uname -a)"
    echo "GATE A (a file inside /proc):                  $(verdict $a)"
    echo "GATE B (overlay on /proc with pass through):   $(verdict $b)"
    echo "GATE C (opens from inside the overlay server): $(verdict $c)"
    echo; echo "===== gate_spike"; echo "$A"
    echo; echo "===== gate_spike -d"; echo "$B"
} | tee "$LOG"
[ "$a$b$c" = 111 ] && exit 0
[ "$a" = 1 ] && exit 3      # the six system files can be served, the overlay (-p) cannot
exit 1
