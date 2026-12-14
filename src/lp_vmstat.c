#include "lp_vmstat.h"
#include <stdlib.h>
#include <string.h>

int lp_vmstat_u64(const char *text, const char *key, uint64_t *out)
{
    size_t k = strlen(key);
    for (const char *p = text; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
        if (strncmp(p, key, k) != 0 || p[k] != '=') continue;
        const char *v = p + k + 1;
        if (*v < '0' || *v > '9') return -1;    /* strtoull would skip the newline and read the next line */
        *out = strtoull(v, NULL, 0);
        return 0;
    }
    return -1;
}

static uint64_t at_most(uint64_t v, uint64_t limit) { return v < limit ? v : limit; }

int lp_mem_from_vmstats(const char *text, lp_mem_t *m)
{
    uint64_t total = 0, mfree = 0, avail = 0, file = 0, shm = 0;
    memset(m, 0, sizeof *m);
    if (lp_vmstat_u64(text, "page_count", &total) != 0 || total == 0) return -1;
    if (lp_vmstat_u64(text, "pages_free", &mfree) != 0) return -1;
    if (lp_vmstat_u64(text, "vmem_avail", &avail) != 0) avail = mfree;
    lp_vmstat_u64(text, "cache_object", &file);             /* optional: 0 when missing */
    lp_vmstat_u64(text, "cache_shmem", &shm);

    mfree = at_most(mfree, total);
    uint64_t cached = at_most(file + shm, total - mfree);   /* Linux counts Shmem inside Cached */
    m->total_kb = total * LP_PAGE_KB;
    m->free_kb = mfree * LP_PAGE_KB;
    m->avail_kb = at_most(avail, total) * LP_PAGE_KB;
    m->cached_kb = cached * LP_PAGE_KB;
    m->shmem_kb = at_most(shm, cached) * LP_PAGE_KB;
    return 0;
}
