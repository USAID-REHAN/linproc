# LinProc build. Host targets need gcc and python3 with psutil, or only Docker for
# test-docker. The qnx target needs the SDP 8.0 environment loaded (qnxsdp-env).
CFLAGS  := -std=gnu11 -Wall -Wextra -O2
H := build/host

.PHONY: host test-host test-docker qnx clean
host:
	mkdir -p $(H)
	gcc $(CFLAGS) -Werror -o $(H)/test_format tests/host/test_format.c src/lp_format.c
	gcc $(CFLAGS) -Werror -o $(H)/test_load tests/host/test_load.c src/lp_load.c -lm
	gcc $(CFLAGS) -Werror -o $(H)/test_path tests/host/test_path.c src/lp_path.c
	gcc $(CFLAGS) -Werror -o $(H)/test_cpuid tests/host/test_cpuid.c src/lp_cpuid.c
	gcc $(CFLAGS) -Werror -o $(H)/test_vmstat tests/host/test_vmstat.c src/lp_vmstat.c
	gcc $(CFLAGS) -Werror -o $(H)/gen_tree tests/host/gen_tree.c src/lp_format.c
	gcc $(CFLAGS) -Werror -o $(H)/lp_check tools/lp_check.c
	gcc $(CFLAGS) -Werror -o $(H)/memwatch linux-samples/memwatch.c
	gcc $(CFLAGS) -Werror -o $(H)/cpuload linux-samples/cpuload.c

test-host: host
	$(H)/test_format
	$(H)/test_load
	$(H)/test_path
	$(H)/test_cpuid
	$(H)/test_vmstat
	$(H)/lp_check
	T=$$(mktemp -d) && $(H)/gen_tree $$T && $(H)/lp_check $$T 4242
	python3 tests/host/test_psutil.py
	sh tests/host/test_procps.sh
	@echo "ALL HOST TESTS PASSED"

test-docker:
	docker build -q -t linproc-host tests/host
	docker run --rm --privileged -v "$(CURDIR)":/src:ro linproc-host

qnx:
	sh scripts/build-qnx.sh

clean:
	rm -rf build
