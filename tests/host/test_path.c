#include "../../src/lp_path.h"
#include <stdio.h>
int main(void)
{
    int fails = 0, pid = -1;
#define T(path, kind, want_pid) do { pid = -1; \
    if (lp_parse_pid_path(path, 77, &pid) != (kind) || ((kind) != LP_PATH_NONE && pid != (want_pid))) { \
        fails++; printf("FAIL '%s'\n", path ? path : "(null)"); } } while (0)
    T("123/stat", LP_PATH_PID_STAT, 123);
    T("123/status", LP_PATH_PID_STATUS, 123);
    T("self/stat", LP_PATH_PID_STAT, 77);
    T("2147483647/stat", LP_PATH_PID_STAT, 2147483647);
    /* Everything below belongs to QNX's own /proc or to nobody. */
    T("", LP_PATH_NONE, 0);            T("123", LP_PATH_NONE, 0);
    T("123/", LP_PATH_NONE, 0);        T("/stat", LP_PATH_NONE, 0);
    T("123/as", LP_PATH_NONE, 0);      T("123/ctl", LP_PATH_NONE, 0);
    T("123/cmdline", LP_PATH_NONE, 0); T("123/stat/x", LP_PATH_NONE, 0);
    T("123/statx", LP_PATH_NONE, 0);   T("abc/stat", LP_PATH_NONE, 0);
    T("12a/stat", LP_PATH_NONE, 0);    T("0/stat", LP_PATH_NONE, 0);
    T("0123/stat", LP_PATH_NONE, 0);   T("-5/stat", LP_PATH_NONE, 0);
    T("2147483648/stat", LP_PATH_NONE, 0);
    T("99999999999/stat", LP_PATH_NONE, 0);
    T("../etc/passwd", LP_PATH_NONE, 0);
    T("boot/stat", LP_PATH_NONE, 0);   T("selfx/stat", LP_PATH_NONE, 0);
    T(NULL, LP_PATH_NONE, 0);
    printf(fails ? "%d FAILED\n" : "path parser tests passed\n", fails);
    return fails != 0;
}
