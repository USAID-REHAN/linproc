/* lp_collect.h - reads live values from QNX into the plain structs of lp_model.h.
 * Every function returns 0 on success or an errno value, and always leaves the
 * struct in a printable state (unknown values are zero). */
#ifndef LP_COLLECT_H
#define LP_COLLECT_H
#include "../lp_model.h"
/* Call once, before root is dropped. Finds procnto's idle threads and describes
 * what it found in note. Returns ENOENT when it had to assume the thread ids. */
int lp_collect_init(char *note, size_t n);
int lp_collect_mem(lp_mem_t *m);
/* Where the last lp_collect_mem() found its numbers, for the -v output. */
const char *lp_collect_mem_source(void);
int lp_collect_cpu(lp_cpu_t *c);
int lp_collect_uptime(lp_uptime_t *u);
int lp_collect_stat(lp_stat_t *s);
int lp_collect_version(lp_version_t *v, const char *release);
int lp_collect_proc(int pid, lp_proc_t *p);
/* Counts processes, and threads that are RUNNING or READY (the kernel's own
 * threads and the calling thread excluded). Also reports the highest pid seen. */
int lp_collect_census(unsigned *runnable, unsigned *total_threads, unsigned *processes, int *last_pid);
#endif
