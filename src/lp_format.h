/* lp_format.h - Linux /proc text formatters. Portable C11, no OS calls.
 * Every function writes at most n bytes (always NUL terminated when n > 0)
 * and returns the number of bytes written, not counting the NUL. */
#ifndef LP_FORMAT_H
#define LP_FORMAT_H
#include "lp_model.h"
size_t lp_fmt_meminfo(char *buf, size_t n, const lp_mem_t *m);
size_t lp_fmt_cpuinfo(char *buf, size_t n, const lp_cpu_t *c);
size_t lp_fmt_stat(char *buf, size_t n, const lp_stat_t *s);
size_t lp_fmt_uptime(char *buf, size_t n, const lp_uptime_t *u);
size_t lp_fmt_loadavg(char *buf, size_t n, const lp_load_t *l);
size_t lp_fmt_version(char *buf, size_t n, const lp_version_t *v);
size_t lp_fmt_pid_stat(char *buf, size_t n, const lp_proc_t *p);
size_t lp_fmt_pid_status(char *buf, size_t n, const lp_proc_t *p);
#endif
