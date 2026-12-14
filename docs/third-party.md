# Third party software

LinProc contains no third party code. The tests use these programs, unmodified, from the host system.
The versions of the last run are at the top of `evidence/02_host_tests.txt`.

| Program | Used for | Source |
|---|---|---|
| psutil | `tests/host/test_psutil.py` | https://github.com/giampaolo/psutil |
| procps-ng (`free`, `uptime`) | `tests/host/test_procps.sh` | https://gitlab.com/procps-ng/procps |
