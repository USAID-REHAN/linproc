#!/bin/sh
# Cross compiles LinProc for QNX 8.0 into build/qnx. Works in any shell that has the
# SDP environment loaded, on Linux and in Git Bash on Windows (see scripts/qnx.ps1).
#   ARCH=aarch64le scripts/build-qnx.sh      builds for 64 bit Arm instead of x86_64
set -eu
cd "$(dirname "$0")/.."
command -v qcc >/dev/null || { echo "qcc not found: load the QNX SDP 8.0 environment first (qnxsdp-env)" >&2; exit 1; }
ARCH=${ARCH:-x86_64}
OUT=build/qnx
PORTABLE="src/lp_format.c src/lp_load.c src/lp_path.c src/lp_cpuid.c src/lp_vmstat.c"
cc() { out=$1; shift; echo "qcc $out"; qcc "-Vgcc_nto$ARCH" -std=gnu11 -Wall -Wextra -O2 -o "$OUT/$out" "$@"; }
mkdir -p "$OUT"
cc gate_spike src/qnx/gate_spike.c
cc linproc src/qnx/lp_main.c src/qnx/lp_collect_qnx.c $PORTABLE -lm -lsecpol
cc lp_check tools/lp_check.c
cc memwatch linux-samples/memwatch.c
cc cpuload linux-samples/cpuload.c
# mkqnximage leaves SLM out of the image unless it is asked for, so the restart test brings
# the one from the SDP with it. It stays in build/, which git ignores: it is QNX's, not ours.
mkdir -p "$OUT/slm"
for f in usr/sbin/slm usr/lib/libexpat.so.2 usr/lib/libqh.so.1 lib/libqh.so.1 lib/libsecpol.so.1 usr/lib/libsecpol.so.1 lib/libgcc_s.so.1 usr/lib/libgcc_s.so.1; do
    if [ -f "$QNX_TARGET/$ARCH/$f" ]; then cp "$QNX_TARGET/$ARCH/$f" "$OUT/slm/"; fi
done
echo "built for $ARCH: $OUT"
