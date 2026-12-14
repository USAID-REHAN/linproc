#!/bin/sh
# sysinfo.sh - the kind of one liners Linux admins type every day. No QNX awareness.
echo "cpus:      $(grep -c '^processor' /proc/cpuinfo)"
echo "cpu model: $(grep -m1 '^model name' /proc/cpuinfo | cut -d: -f2-)"
echo "mem total: $(grep '^MemTotal:' /proc/meminfo | tr -s ' ' | cut -d' ' -f2) kB"
echo "uptime:    $(cut -d' ' -f1 /proc/uptime) s"
echo "load:      $(cut -d' ' -f1-3 /proc/loadavg)"
echo "kernel:    $(cut -d' ' -f1-3 /proc/version)"
