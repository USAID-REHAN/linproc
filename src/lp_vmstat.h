#ifndef LP_VMSTAT_H
#define LP_VMSTAT_H
#include "lp_model.h"
/* Parsers for QNX's vmstat files. They hold one "name=value" pair per line. The
 * value is decimal or 0x hex, and may be followed by a size for humans:
 *   vm_aspace=34
 *   page_count=0xe0000 (3.500GB)
 * No OS calls, so the parsing is tested on the host. */

/* Finds key and stores its value. Returns 0, or -1 when the key is missing or
 * has no number after the '='. */
int lp_vmstat_u64(const char *text, const char *key, uint64_t *out);

/* Fills m from the text of /proc/vm/stats. Returns 0, or -1 when the text does
 * not hold the two counters that LinProc cannot do without. */
int lp_mem_from_vmstats(const char *text, lp_mem_t *m);
#endif
