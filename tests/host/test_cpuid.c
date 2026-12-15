/* On a Linux x86 host, CPUID results must agree with the kernel's own /proc/cpuinfo. */
#include "../../src/lp_cpuid.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int field(const char *key, char *out, size_t n)
{
    FILE *f = fopen("/proc/cpuinfo", "r");
    char line[8192];
    if (!f) return -1;
    while (fgets(line, sizeof line, f)) {
        size_t k = strlen(key);
        if (strncmp(line, key, k) == 0 && (line[k] == '\t' || line[k] == ' ')) {
            char *v = strchr(line, ':');
            if (!v) continue;
            v += 2;
            v[strcspn(v, "\n")] = '\0';
            snprintf(out, n, "%s", v);
            fclose(f);
            return 0;
        }
    }
    fclose(f);
    return -1;
}

/* The brand string is padded with spaces on either side, or not padded at all. */
static int brand(const char *raw, const char *want)
{
    char in[48] = {0}, out[64];
    memcpy(in, raw, strlen(raw));
    lp_cpu_brand(out, sizeof out, in);
    if (strcmp(out, want) == 0) return 0;
    printf("FAIL brand: got '%s' want '%s'\n", out, want);
    return 1;
}

int main(void)
{
    lp_cpu_t c = {0};
    static char want[8192], hay[8200];
    int fails = 0;
    fails += brand("AMD EPYC 7763 64-Core Processor                ", "AMD EPYC 7763 64-Core Processor");
    fails += brand("       Intel(R) Xeon(R) CPU E5-2670 0 @ 2.60GHz", "Intel(R) Xeon(R) CPU E5-2670 0 @ 2.60GHz");
    fails += brand("123456789012345678901234567890123456789012345678", "123456789012345678901234567890123456789012345678");
    fails += brand("    ", "");
    if (fails) return 1;
    if (lp_cpu_from_cpuid(&c) != 0) { printf("skip: not an x86 host\n"); return 0; }
#define CMP_STR(key, got) if (field(key, want, sizeof want) == 0 && strcmp(want, got) != 0) { fails++; printf("FAIL %s: got '%s' want '%s'\n", key, got, want); }
#define CMP_INT(key, got) if (field(key, want, sizeof want) == 0 && atoi(want) != (got)) { fails++; printf("FAIL %s: got %d want %s\n", key, got, want); }
    CMP_STR("vendor_id", c.vendor)
    CMP_STR("model name", c.model_name)
    CMP_INT("cpu family", c.family)
    CMP_INT("model", c.model)
    CMP_INT("stepping", c.stepping)
    if (field("flags", want, sizeof want) == 0) {
        char copy[256]; snprintf(copy, sizeof copy, "%s", c.flags);
        for (char *t = strtok(copy, " "); t; t = strtok(NULL, " ")) {
            char pat[40]; snprintf(pat, sizeof pat, " %s ", t);
            snprintf(hay, sizeof hay, " %s ", want);
            if (!strstr(hay, pat)) { fails++; printf("FAIL flag '%s' not reported by the kernel\n", t); }
        }
    }
    if (fails) printf("%d FAILED\n", fails);
    else printf("cpuid matches /proc/cpuinfo (%s)\n", c.model_name);
    return fails != 0;
}
