#!/usr/bin/env bash
# Convenience wrapper for macOS / non-Linux hosts: run the container-runtime
# demo inside a privileged Linux container that shares the host cgroup v2
# namespace, so crun can create real cgroups and the OOM-kill is genuine.
#
# Requires a working Docker (the project uses Colima on Apple Silicon).
set -eu

HERE="$(cd "$(dirname "$0")" && pwd)"

docker run --rm -it \
    --privileged \
    --cgroupns=host \
    -v /sys/fs/cgroup:/sys/fs/cgroup \
    -v "$HERE":/work \
    -w /work \
    gcc:14 \
    bash demo.sh
