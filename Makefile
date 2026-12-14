# LinProc build. Host targets need gcc and python3 with psutil. QNX targets need
# the SDP 8.0 environment:  source ~/qnx800/qnxsdp-env.sh
ARCH    ?= x86_64
QCC     := qcc -Vgcc_nto$(ARCH)
CFLAGS  := -std=gnu11 -Wall -Wextra -O2
PORTABLE := src/lp_format.c src/lp_load.c src/lp_path.c src/lp_cpuid.c
QNX_SRC  := src/qnx/lp_main.c src/qnx/lp_collect_qnx.c $(PORTABLE)
H := build/host
Q := build/qnx

.PHONY: host test-host qnx clean
host:
	mkdir -p $(H)
	gcc $(CFLAGS) -Werror -o $(H)/test_format tests/host/test_format.c src/lp_format.c
	gcc $(CFLAGS) -Werror -o $(H)/test_load tests/host/test_load.c src/lp_load.c -lm
	gcc $(CFLAGS) -Werror -o $(H)/test_path tests/host/test_path.c src/lp_path.c
	gcc $(CFLAGS) -Werror -o $(H)/test_cpuid tests/host/test_cpuid.c src/lp_cpuid.c
	gcc $(CFLAGS) -Werror -o $(H)/gen_tree tests/host/gen_tree.c src/lp_format.c
	gcc $(CFLAGS) -Werror -o $(H)/lp_check tools/lp_check.c
	gcc $(CFLAGS) -Werror -o $(H)/memwatch linux-samples/memwatch.c
	gcc $(CFLAGS) -Werror -o $(H)/cpuload linux-samples/cpuload.c

test-host: host
	$(H)/test_format
	$(H)/test_load
	$(H)/test_path
	$(H)/test_cpuid
	$(H)/lp_check
	T=$$(mktemp -d) && $(H)/gen_tree $$T && $(H)/lp_check $$T 4242
	python3 tests/host/test_psutil.py
	sh tests/host/test_procps.sh
	@echo "ALL HOST TESTS PASSED"

qnx:
	mkdir -p $(Q)
	$(QCC) $(CFLAGS) -o $(Q)/gate_spike src/qnx/gate_spike.c
	$(QCC) $(CFLAGS) -o $(Q)/linproc $(QNX_SRC) -lm -lsecpol
	$(QCC) $(CFLAGS) -o $(Q)/lp_check tools/lp_check.c
	$(QCC) $(CFLAGS) -o $(Q)/memwatch linux-samples/memwatch.c
	$(QCC) $(CFLAGS) -o $(Q)/cpuload linux-samples/cpuload.c

clean:
	rm -rf build
