#include "lp_cpuid.h"
#include <string.h>
#include <stdio.h>

void lp_cpu_brand(char *out, size_t n, const char raw[48])
{
    char s[49];
    memcpy(s, raw, 48);
    s[48] = '\0';
    const char *p = s;
    while (*p == ' ') p++;
    size_t len = strlen(p);
    while (len && p[len - 1] == ' ') len--;
    snprintf(out, n, "%.*s", (int)len, p);
}

#if defined(__x86_64__) || defined(__i386__)
#include <cpuid.h>

static void add_flag(lp_cpu_t *c, unsigned reg, int bit, const char *name)
{
    if (!(reg & (1u << bit))) return;
    size_t len = strlen(c->flags);
    snprintf(c->flags + len, sizeof c->flags - len, "%s%s", len ? " " : "", name);
}

int lp_cpu_from_cpuid(lp_cpu_t *c)
{
    unsigned a, b, cx, d;
    c->vendor[0] = c->model_name[0] = c->flags[0] = '\0';
    if (!__get_cpuid(0, &a, &b, &cx, &d)) return -1;
    memcpy(c->vendor + 0, &b, 4);          /* vendor string order is EBX, EDX, ECX */
    memcpy(c->vendor + 4, &d, 4);
    memcpy(c->vendor + 8, &cx, 4);
    c->vendor[12] = '\0';

    __get_cpuid(1, &a, &b, &cx, &d);
    unsigned base_family = (a >> 8) & 0xf, base_model = (a >> 4) & 0xf;
    c->stepping = (int)(a & 0xf);
    c->family = (int)(base_family == 0xf ? base_family + ((a >> 20) & 0xff) : base_family);
    c->model = (int)((base_family == 6 || base_family == 0xf) ? base_model + (((a >> 16) & 0xf) << 4) : base_model);

    static const struct { int bit; const char *name; } edx[] = {
        {0, "fpu"}, {4, "tsc"}, {5, "msr"}, {6, "pae"}, {8, "cx8"}, {9, "apic"}, {11, "sep"},
        {15, "cmov"}, {23, "mmx"}, {24, "fxsr"}, {25, "sse"}, {26, "sse2"}, {28, "ht"} };
    static const struct { int bit; const char *name; } ecx[] = {
        {0, "pni"}, {9, "ssse3"}, {13, "cx16"}, {19, "sse4_1"}, {20, "sse4_2"}, {23, "popcnt"},
        {25, "aes"}, {28, "avx"}, {31, "hypervisor"} };
    for (size_t i = 0; i < sizeof edx / sizeof edx[0]; i++) add_flag(c, d, edx[i].bit, edx[i].name);
    for (size_t i = 0; i < sizeof ecx / sizeof ecx[0]; i++) add_flag(c, cx, ecx[i].bit, ecx[i].name);

    unsigned max_ext = __get_cpuid_max(0x80000000u, NULL);
    if (max_ext >= 0x80000004u) {
        unsigned regs[12];
        for (unsigned i = 0; i < 3; i++)
            __get_cpuid(0x80000002u + i, &regs[i * 4], &regs[i * 4 + 1], &regs[i * 4 + 2], &regs[i * 4 + 3]);
        lp_cpu_brand(c->model_name, sizeof c->model_name, (const char *)regs);
    } else {
        snprintf(c->model_name, sizeof c->model_name, "%s family %d model %d", c->vendor, c->family, c->model);
    }
    return 0;
}
#else
int lp_cpu_from_cpuid(lp_cpu_t *c)
{
    snprintf(c->vendor, sizeof c->vendor, "unknown");
    snprintf(c->model_name, sizeof c->model_name, "unknown");
    c->family = c->model = c->stepping = 0;
    c->flags[0] = '\0';
    return -1;
}
#endif
