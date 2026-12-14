#include "lp_format.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* Bounded append. Keeps the running length honest even when the buffer fills. */
typedef struct { char *buf; size_t cap, len; } out_t;

static void put(out_t *o, const char *fmt, ...)
{
    if (o->cap == 0 || o->len >= o->cap - 1) return;
    va_list ap;
    va_start(ap, fmt);
    int w = vsnprintf(o->buf + o->len, o->cap - o->len, fmt, ap);
    va_end(ap);
    if (w < 0) return;
    size_t room = o->cap - o->len - 1;
    o->len += ((size_t)w > room) ? room : (size_t)w;
}

static out_t begin(char *buf, size_t n) { if (n) buf[0] = '\0'; return (out_t){ buf, n, 0 }; }

/* Linux prints the label padded to 16 columns, then the value right aligned in 8. */
static void kb(out_t *o, const char *label, uint64_t v)
{
    put(o, "%-16s%8llu kB\n", label, (unsigned long long)v);
}

size_t lp_fmt_meminfo(char *buf, size_t n, const lp_mem_t *m)
{
    out_t o = begin(buf, n);
    kb(&o, "MemTotal:", m->total_kb);
    kb(&o, "MemFree:", m->free_kb);
    kb(&o, "MemAvailable:", m->avail_kb);
    kb(&o, "Buffers:", m->buffers_kb);
    kb(&o, "Cached:", m->cached_kb);
    kb(&o, "SwapCached:", 0);
    kb(&o, "Active:", 0);
    kb(&o, "Inactive:", 0);
    kb(&o, "SwapTotal:", m->swap_total_kb);
    kb(&o, "SwapFree:", m->swap_free_kb);
    kb(&o, "Dirty:", 0);
    kb(&o, "Writeback:", 0);
    kb(&o, "Shmem:", m->shmem_kb);
    kb(&o, "Slab:", 0);
    kb(&o, "SReclaimable:", 0);
    kb(&o, "SUnreclaim:", 0);
    return o.len;
}

size_t lp_fmt_cpuinfo(char *buf, size_t n, const lp_cpu_t *c)
{
    out_t o = begin(buf, n);
    for (int i = 0; i < c->ncpu; i++) {
        put(&o, "processor\t: %d\n", i);
        put(&o, "vendor_id\t: %s\n", c->vendor);
        put(&o, "cpu family\t: %d\n", c->family);
        put(&o, "model\t\t: %d\n", c->model);
        put(&o, "model name\t: %s\n", c->model_name);
        put(&o, "stepping\t: %d\n", c->stepping);
        put(&o, "cpu MHz\t\t: %.3f\n", c->mhz);
        put(&o, "physical id\t: 0\n");
        put(&o, "siblings\t: %d\n", c->ncpu);
        put(&o, "core id\t\t: %d\n", i);
        put(&o, "cpu cores\t: %d\n", c->ncpu);
        put(&o, "flags\t\t: %s\n", c->flags);
        put(&o, "bogomips\t: %.2f\n", c->mhz * 2.0);
        put(&o, "\n");
    }
    return o.len;
}

static void ticks(out_t *o, const lp_ticks_t *t)
{
    put(o, "%llu %llu %llu %llu %llu %llu %llu %llu 0 0\n",
        (unsigned long long)t->user, (unsigned long long)t->nice,
        (unsigned long long)t->system, (unsigned long long)t->idle,
        (unsigned long long)t->iowait, (unsigned long long)t->irq,
        (unsigned long long)t->softirq, (unsigned long long)t->steal);
}

size_t lp_fmt_stat(char *buf, size_t n, const lp_stat_t *s)
{
    out_t o = begin(buf, n);
    put(&o, "cpu  ");                       /* two spaces: Linux quirk parsers rely on */
    ticks(&o, &s->total);
    for (int i = 0; i < s->ncpu && i < LP_MAX_CPU; i++) {
        put(&o, "cpu%d ", i);
        ticks(&o, &s->cpu[i]);
    }
    put(&o, "intr 0\n");
    put(&o, "ctxt %llu\n", (unsigned long long)s->ctxt);
    put(&o, "btime %llu\n", (unsigned long long)s->btime);
    put(&o, "processes %llu\n", (unsigned long long)s->processes);
    put(&o, "procs_running %u\n", s->procs_running);
    put(&o, "procs_blocked %u\n", s->procs_blocked);
    put(&o, "softirq 0 0 0 0 0 0 0 0 0 0 0\n");
    return o.len;
}

size_t lp_fmt_uptime(char *buf, size_t n, const lp_uptime_t *u)
{
    out_t o = begin(buf, n);
    put(&o, "%.2f %.2f\n", u->uptime_s, u->idle_s);
    return o.len;
}

size_t lp_fmt_loadavg(char *buf, size_t n, const lp_load_t *l)
{
    out_t o = begin(buf, n);
    put(&o, "%.2f %.2f %.2f %u/%u %d\n", l->l1, l->l5, l->l15, l->running, l->total, l->last_pid);
    return o.len;
}

size_t lp_fmt_version(char *buf, size_t n, const lp_version_t *v)
{
    out_t o = begin(buf, n);
    put(&o, "Linux version %s (linproc@%s) (%s) #1 SMP %s\n",
        v->release, v->host_os, v->compiler, v->build_date);
    return o.len;
}

/* Linux replaces nothing in comm, but a ')' inside it breaks naive parsers.
 * Real Linux allows it, and correct parsers search for the LAST ')', so we keep it. */
size_t lp_fmt_pid_stat(char *buf, size_t n, const lp_proc_t *p)
{
    out_t o = begin(buf, n);
    put(&o, "%d (%.*s) %c %d %d %d 0 -1 0 0 0 0 0 %llu %llu 0 0 %ld %ld %d 0 %llu %llu %llu "
            "18446744073709551615 0 0 0 0 0 0 0 0 0 0 0 0 17 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n",
        p->pid, LP_COMM_MAX, p->comm, p->state, p->ppid, p->pgrp, p->sid,
        (unsigned long long)p->utime, (unsigned long long)p->stime,
        p->priority, p->nice, p->num_threads,
        (unsigned long long)p->starttime,
        (unsigned long long)p->vsize_bytes, (unsigned long long)p->rss_pages);
    return o.len;
}

static const char *state_name(char s)
{
    switch (s) {
    case 'R': return "running";
    case 'T': return "stopped";
    case 'Z': return "zombie";
    default:  return "sleeping";
    }
}

size_t lp_fmt_pid_status(char *buf, size_t n, const lp_proc_t *p)
{
    out_t o = begin(buf, n);
    put(&o, "Name:\t");
    for (int i = 0; i < LP_COMM_MAX && p->comm[i]; i++) {   /* one field per line: escape like Linux */
        if (p->comm[i] == '\n') put(&o, "\\n");
        else if (p->comm[i] == '\\') put(&o, "\\\\");
        else put(&o, "%c", p->comm[i]);
    }
    put(&o, "\n");
    put(&o, "Umask:\t%04o\n", p->umask & 0777u);
    put(&o, "State:\t%c (%s)\n", p->state, state_name(p->state));
    put(&o, "Tgid:\t%d\n", p->pid);
    put(&o, "Ngid:\t0\n");
    put(&o, "Pid:\t%d\n", p->pid);
    put(&o, "PPid:\t%d\n", p->ppid);
    put(&o, "TracerPid:\t0\n");
    put(&o, "Uid:\t%u\t%u\t%u\t%u\n", p->uid, p->euid, p->euid, p->euid);
    put(&o, "Gid:\t%u\t%u\t%u\t%u\n", p->gid, p->egid, p->egid, p->egid);
    put(&o, "FDSize:\t0\n");
    put(&o, "Groups:\t \n");
    put(&o, "VmSize:\t%8llu kB\n", (unsigned long long)(p->vsize_bytes / 1024));
    put(&o, "VmRSS:\t%8llu kB\n", (unsigned long long)(p->rss_pages * LP_PAGE_KB));
    put(&o, "Threads:\t%d\n", p->num_threads);
    put(&o, "voluntary_ctxt_switches:\t0\n");
    put(&o, "nonvoluntary_ctxt_switches:\t0\n");
    return o.len;
}
