#ifndef LP_PATH_H
#define LP_PATH_H
typedef enum { LP_PATH_NONE = 0, LP_PATH_PID_STAT, LP_PATH_PID_STATUS } lp_path_kind_t;
/* Parses a path relative to the mount point, such as "123/stat" or "self/status".
 * caller_pid is used for "self". Returns LP_PATH_NONE for anything LinProc does
 * not own, so the caller can answer ENOENT and let QNX's own /proc handle it. */
lp_path_kind_t lp_parse_pid_path(const char *rel, int caller_pid, int *pid_out);
#endif
