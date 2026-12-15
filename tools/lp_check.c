/* lp_check - checks that a /proc tree follows the Linux file formats.
 * The SAME source is built with gcc for Linux and with qcc for QNX, with no
 * #ifdef. A real Linux kernel must pass it, and so must QNX running LinProc.
 * Usage: lp_check [root] [pid]     defaults: /proc and the caller's own pid   */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fails, passes;
static const char *root = "/proc";

static void result(int ok, const char *file, const char *what)
{
    printf("%s %-12s %s\n", ok ? "PASS" : "FAIL", file, what);
    if (ok) passes++; else fails++;
}

static char *slurp(const char *rel, size_t *len)
{
    static char buf[1 << 20];      /* cpuinfo is long on a machine with many CPUs */
    char path[512];
    snprintf(path, sizeof path, "%s/%s", root, rel);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = '\0';
    if (len) *len = n;
    return buf;
}

/* Returns the value after "key" at the start of a line, or NULL. */
static const char *line_value(const char *text, const char *key)
{
    size_t k = strlen(key);
    for (const char *p = text; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL)
        if (strncmp(p, key, k) == 0) return p + k;
    return NULL;
}

static int count_numbers(const char *p)
{
    int n = 0;
    while (*p && *p != '\n') {
        while (*p == ' ' || *p == '\t') p++;
        if (!isdigit((unsigned char)*p)) break;
        while (isdigit((unsigned char)*p)) p++;
        n++;
    }
    return n;
}

static void check_meminfo(void)
{
    char *t = slurp("meminfo", NULL);
    if (!t) { result(0, "meminfo", "cannot open"); return; }
    static const char *need[] = { "MemTotal:", "MemFree:", "MemAvailable:", "Buffers:", "Cached:", "SwapTotal:", "SwapFree:" };
    int ok = 1;
    for (size_t i = 0; i < sizeof need / sizeof need[0]; i++) {
        const char *v = line_value(t, need[i]);
        if (!v || count_numbers(v) != 1) { ok = 0; printf("     missing or malformed %s\n", need[i]); }
    }
    result(ok, "meminfo", "required keys present, one number each");
    unsigned long long total = 0, mfree = 0, avail = 0;
    const char *v;
    if ((v = line_value(t, "MemTotal:"))) total = strtoull(v, NULL, 10);
    if ((v = line_value(t, "MemFree:"))) mfree = strtoull(v, NULL, 10);
    if ((v = line_value(t, "MemAvailable:"))) avail = strtoull(v, NULL, 10);
    result(total > 0 && mfree <= total && avail <= total, "meminfo", "0 < MemTotal, MemFree and MemAvailable within it");
    result(strstr(t, " kB\n") != NULL, "meminfo", "values carry the kB unit");
}

static int check_cpuinfo(void)
{
    char *t = slurp("cpuinfo", NULL);
    if (!t) { result(0, "cpuinfo", "cannot open"); return 0; }
    int n = 0, ordered = 1;
    for (const char *p = t; (p = strstr(p, "processor\t: ")) != NULL; p += 12) {
        if (p != t && p[-1] != '\n') continue;
        if (atoi(p + 12) != n) ordered = 0;
        n++;
    }
    result(n >= 1 && ordered, "cpuinfo", "processor entries start at 0 and count up");
    return n;
}

static void check_stat(int ncpu)
{
    char *t = slurp("stat", NULL);
    if (!t) { result(0, "stat", "cannot open"); return; }
    result(strncmp(t, "cpu  ", 5) == 0 && count_numbers(t + 5) >= 8, "stat", "first line is 'cpu  ' with at least 8 counters");
    int lines = 0;
    for (const char *p = t; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL)
        if (strncmp(p, "cpu", 3) == 0 && isdigit((unsigned char)p[3])) lines++;
    result(lines == ncpu, "stat", "one cpuN line per processor in cpuinfo");
    result(line_value(t, "btime ") && line_value(t, "ctxt ") && line_value(t, "processes ") && line_value(t, "procs_running "),
           "stat", "btime, ctxt, processes and procs_running present");
}

static void check_small(void)
{
    char *t;
    double a, b, c; unsigned r, n; int last;
    t = slurp("uptime", NULL);
    result(t && sscanf(t, "%lf %lf", &a, &b) == 2 && a > 0 && b >= 0, "uptime", "two decimals, uptime above zero");
    t = slurp("loadavg", NULL);
    result(t && sscanf(t, "%lf %lf %lf %u/%u %d", &a, &b, &c, &r, &n, &last) == 6 && a >= 0 && n >= 1,
           "loadavg", "three averages, running/total, last pid");
    t = slurp("version", NULL);
    result(t && strncmp(t, "Linux version ", 14) == 0, "version", "starts with 'Linux version '");
}

/* A program may read in tiny pieces. The pieces must join into one clean file:
 * the server has to keep one snapshot per open() instead of re-reading live data. */
static void check_chunked(void)
{
    static char whole[1 << 20];
    char path[512];
    size_t n = 0;
    int c;
    snprintf(path, sizeof path, "%s/stat", root);
    FILE *f = fopen(path, "rb");
    if (!f) { result(0, "stat", "cannot open for chunked read"); return; }
    setvbuf(f, NULL, _IONBF, 0);                       /* one read() per byte */
    while (n < sizeof whole - 1 && (c = fgetc(f)) != EOF) whole[n++] = (char)c;
    fclose(f);
    whole[n] = '\0';
    result(strncmp(whole, "cpu  ", 5) == 0 && line_value(whole, "btime ") && whole[n ? n - 1 : 0] == '\n',
           "stat", "byte by byte read gives one complete file");
}

static void check_pid(long pid, int is_self, const char *argv0)
{
    char rel[64];
    size_t len = 0;
    snprintf(rel, sizeof rel, "%ld/stat", pid);
    char *t = slurp(is_self ? "self/stat" : rel, NULL);
    if (!t) { result(0, "pid/stat", "cannot open"); }
    else {
        char *open = strchr(t, '('), *close = strrchr(t, ')');
        int ok = open && close && close > open && atol(t) == pid && close[1] == ' ' && strchr("RSDZTtWXxKPI", close[2]);
        result(ok, "pid/stat", "pid, (comm) and a valid state letter");
        int fields = 2;
        if (close) for (const char *p = close + 1; *p; p++) if (*p == ' ') fields++;
        result(fields >= 44, "pid/stat", "at least 44 fields");
        if (ok && is_self) result(atol(close + 4) == (long)getppid(), "pid/stat", "parent pid matches getppid()");
    }
    snprintf(rel, sizeof rel, "%ld/status", pid);
    t = slurp(is_self ? "self/status" : rel, NULL);
    if (!t) { result(0, "pid/status", "cannot open"); }
    else {
        const char *v = line_value(t, "Pid:\t");
        result(line_value(t, "Name:\t") && line_value(t, "State:\t") && v && atol(v) == pid, "pid/status", "Name, State and matching Pid");
        v = line_value(t, "Uid:\t");
        result(v && count_numbers(v) == 4 && line_value(t, "Gid:\t"), "pid/status", "Uid and Gid carry four ids");
        v = line_value(t, "Threads:\t");
        result(v && atoi(v) >= 1, "pid/status", "Threads is at least 1");
    }
    snprintf(rel, sizeof rel, "%ld/cmdline", pid);
    t = slurp(is_self ? "self/cmdline" : rel, &len);
    if (!t) result(0, "pid/cmdline", "cannot open");
    else if (is_self) result(len > 0 && strcmp(t, argv0) == 0, "pid/cmdline", "first NUL separated argument is argv[0]");
    else result(len > 0 && t[len - 1] == '\0', "pid/cmdline", "NUL separated arguments");
}

int main(int argc, char **argv)
{
    if (argc > 1) root = argv[1];
    long pid = argc > 2 ? atol(argv[2]) : (long)getpid();
    check_meminfo();
    check_stat(check_cpuinfo());
    check_small();
    check_chunked();
    check_pid(pid, argc <= 2, argv[0]);
    printf("%d passed, %d failed\n", passes, fails);
    return fails != 0;
}
