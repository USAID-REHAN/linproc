#!/bin/sh
# Runs the host's stock procps tools (free, uptime) against a tree written by the
# LinProc formatters. A private mount namespace puts the tree at /proc for these
# two commands only, so the unmodified binaries read it exactly as on a real system.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
TREE=$(mktemp -d)
"$ROOT/build/host/gen_tree" "$TREE"
if ! unshare -rm true 2>/dev/null; then echo "SKIP: user namespaces are not available on this host"; exit 0; fi
OUT=$(unshare -rm sh -c "mount --bind '$TREE' /proc && free -k && uptime")
echo "$OUT"
fail=0
echo "$OUT" | grep -Eq '^Mem: +2097152 +[0-9]+ +1500000 +4096 +120000 +1600000$' || { echo "FAIL free did not report the values LinProc wrote"; fail=1; }
echo "$OUT" | grep -q 'load average: 0.10, 0.05, 0.01' || { echo "FAIL uptime did not report the load averages LinProc wrote"; fail=1; }
[ "$fail" -eq 0 ] && echo "procps conformance passed"
exit "$fail"
