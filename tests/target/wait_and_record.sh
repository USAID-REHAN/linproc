#!/bin/bash
# Waits until the target answers on ssh, then saves what it is into
# evidence/00_environment.txt. Usage: wait_and_record.sh <target-ip>
set -u
export MSYS_NO_PATHCONV=1    # or Git Bash turns /data/... into C:/Program Files/Git/data/... for a Windows ssh
IP=${1:?usage: wait_and_record.sh <target-ip>}
KEY=${LP_SSH_KEY:+-i $LP_SSH_KEY -o IdentitiesOnly=yes}
OPT="$KEY -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=3 -o BatchMode=yes"
for i in $(seq 1 40); do
    ssh $OPT "root@$IP" true 2>/dev/null && break
    [ "$i" = 40 ] && { echo "The target at $IP does not answer on ssh."; exit 1; }
    sleep 2
done
mkdir -p evidence
{
    echo "== toolchain"; qcc -V 2>&1 | head -20
    for cmd in 'uname -a' 'ls /proc' 'ls -l /proc/1' 'cat /proc/vm/stats' 'cat /proc/1/vmstat' 'pidin info' 'pidin -p 1'; do
        echo; echo "== $cmd"; ssh $OPT "root@$IP" "$cmd" 2>&1
    done
} | tee evidence/00_environment.txt
