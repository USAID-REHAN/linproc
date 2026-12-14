#include "lp_path.h"
#include <string.h>

lp_path_kind_t lp_parse_pid_path(const char *rel, int caller_pid, int *pid_out)
{
    if (!rel || !pid_out) return LP_PATH_NONE;
    const char *slash = strchr(rel, '/');
    if (!slash || slash == rel) return LP_PATH_NONE;
    size_t n = (size_t)(slash - rel);
    long pid = 0;
    if (n == 4 && strncmp(rel, "self", 4) == 0) {
        pid = caller_pid;
    } else {
        if (n > 10 || rel[0] == '0') return LP_PATH_NONE;      /* no leading zeros, no overflow */
        for (size_t i = 0; i < n; i++) {
            if (rel[i] < '0' || rel[i] > '9') return LP_PATH_NONE;
            pid = pid * 10 + (rel[i] - '0');
        }
        if (pid > 0x7fffffffL) return LP_PATH_NONE;
    }
    if (pid <= 0) return LP_PATH_NONE;
    *pid_out = (int)pid;
    if (strcmp(slash + 1, "stat") == 0) return LP_PATH_PID_STAT;
    if (strcmp(slash + 1, "status") == 0) return LP_PATH_PID_STATUS;
    return LP_PATH_NONE;
}
