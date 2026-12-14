/* Host tests for the QNX vmstat parsers. The line layout ("name=0xhex (size)")
 * is the one shown in the QNX 8.0 System Architecture guide. The numbers here are
 * made up so that every field can be checked by hand. */
#include "../../src/lp_vmstat.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define EXPECT(cond) do { if (!(cond)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const char system_text[] =
    "vm_aspace=34\n"
    "vmem_avail=0xb0000 (2.750GB)\n"
    "page_count=0xe0000 (3.500GB)\n"
    "cache_object=0x100 (1.000MB)\n"
    "cache_shmem=0x40 (256.000kB)\n"
    "pages_free=0xa0000 (2.500GB)\n"
    "pages_kernel=0x4c39 (76.222MB)\n";

int main(void)
{
    uint64_t v = 0;
    EXPECT(lp_vmstat_u64(system_text, "vm_aspace", &v) == 0 && v == 34);
    EXPECT(lp_vmstat_u64(system_text, "page_count", &v) == 0 && v == 0xe0000);
    EXPECT(lp_vmstat_u64(system_text, "pages_kernel", &v) == 0 && v == 0x4c39);

    /* A missing key, a part of a name, or a missing number is not a value. */
    v = 7;
    EXPECT(lp_vmstat_u64(system_text, "pages_wired", &v) == -1 && v == 7);
    EXPECT(lp_vmstat_u64(system_text, "pages", &v) == -1 && v == 7);
    EXPECT(lp_vmstat_u64(system_text, "free", &v) == -1 && v == 7);
    EXPECT(lp_vmstat_u64("page_count=\npages_free=1\n", "page_count", &v) == -1 && v == 7);
    EXPECT(lp_vmstat_u64("page_count=abc\n", "page_count", &v) == -1 && v == 7);
    EXPECT(lp_vmstat_u64("", "page_count", &v) == -1);
    /* The file is cut to the read buffer, so the last line may have no newline. */
    EXPECT(lp_vmstat_u64("as_stats.rss=0x1a7", "as_stats.rss", &v) == 0 && v == 0x1a7);

    lp_mem_t m;
    EXPECT(lp_mem_from_vmstats(system_text, &m) == 0);
    EXPECT(m.total_kb == 0xe0000ull * 4 && m.free_kb == 0xa0000ull * 4);
    EXPECT(m.avail_kb == 0xb0000ull * 4);
    EXPECT(m.shmem_kb == 0x40 * 4);
    EXPECT(m.cached_kb == (0x100 + 0x40) * 4);            /* Linux counts Shmem inside Cached */
    EXPECT(m.buffers_kb == 0 && m.swap_total_kb == 0 && m.swap_free_kb == 0);

    /* Without vmem_avail the free pages are the best answer. */
    EXPECT(lp_mem_from_vmstats("page_count=100\npages_free=40\n", &m) == 0);
    EXPECT(m.total_kb == 400 && m.free_kb == 160 && m.avail_kb == 160 && m.cached_kb == 0);

    /* Counters are read at slightly different moments. Nothing may exceed the
     * total, because tools subtract these fields from it without a check. */
    EXPECT(lp_mem_from_vmstats("page_count=100\npages_free=120\nvmem_avail=500\ncache_object=90\n", &m) == 0);
    EXPECT(m.free_kb == 400 && m.avail_kb == 400 && m.cached_kb == 0);
    EXPECT(lp_mem_from_vmstats("page_count=100\npages_free=40\ncache_object=50\ncache_shmem=50\n", &m) == 0);
    EXPECT(m.cached_kb == 240 && m.shmem_kb == 200);
    EXPECT(lp_mem_from_vmstats("page_count=100\npages_free=90\ncache_shmem=50\n", &m) == 0);
    EXPECT(m.cached_kb == 40 && m.shmem_kb == 40);

    EXPECT(lp_mem_from_vmstats("pages_free=40\n", &m) == -1);
    EXPECT(lp_mem_from_vmstats("page_count=0\npages_free=0\n", &m) == -1);
    EXPECT(m.total_kb == 0 && m.free_kb == 0);            /* still safe to print */

    if (fails) printf("%d FAILED\n", fails);
    else printf("vmstat parser tests passed\n");
    return fails != 0;
}
