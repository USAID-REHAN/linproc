# Runs the host test suite on any machine with Docker (Windows and macOS included):
#   docker build -t linproc-host tests/host
#   docker run --rm --privileged -v "$PWD":/src:ro linproc-host
# --privileged is only needed by test_procps.sh, which mounts a private /proc.
# Without it that one test prints SKIP and the others still run.
FROM ubuntu:24.04
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends \
    gcc libc6-dev make python3 python3-psutil procps util-linux >/dev/null
# Build in a copy so that the checkout stays clean and may be mounted read only.
CMD ["sh", "-c", "cp -r /src /tmp/linproc && cd /tmp/linproc && rm -rf build && make test-host"]
