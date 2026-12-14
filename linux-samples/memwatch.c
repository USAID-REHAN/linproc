/* memwatch - an ordinary Linux program. It knows nothing about QNX.
 * Prints memory use from /proc/meminfo, the way countless Linux tools do. */
#include <stdio.h>
#include <string.h>

static long field(const char *key)
{
    char line[256];
    long value = -1;
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f) return -1;
    while (fgets(line, sizeof line, f))
        if (strncmp(line, key, strlen(key)) == 0) { sscanf(line + strlen(key), "%ld", &value); break; }
    fclose(f);
    return value;
}

int main(void)
{
    long total = field("MemTotal:"), avail = field("MemAvailable:");
    if (total <= 0 || avail < 0) { fprintf(stderr, "memwatch: cannot read /proc/meminfo\n"); return 1; }
    printf("memory: %ld MB total, %ld MB available, %.1f%% used\n",
           total / 1024, avail / 1024, 100.0 * (double)(total - avail) / (double)total);
    return 0;
}
