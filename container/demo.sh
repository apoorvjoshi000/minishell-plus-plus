#!/usr/bin/env bash
# Build crun + the static cinit workload, assemble a one-file rootfs, and run
# two demos: namespace isolation, and the cgroup v2 memory cap doing an
# OOM-kill exactly at the limit. Run this as root inside a Linux environment
# with cgroup v2 (the project's Colima VM, or the container/run_in_docker.sh
# wrapper). See container/README.md.
set -eu

HERE="$(cd "$(dirname "$0")" && pwd)"
cd "$HERE"

echo "== building crun and cinit =="
g++ -std=c++17 -O2 -o crun crun.cpp
gcc -O2 -static -o cinit cinit.c

echo "== assembling rootfs (one static binary) =="
rm -rf rootfs
mkdir -p rootfs
cp cinit rootfs/cinit

echo
echo "== demo 1: namespace isolation =="
echo "host sees $(ls -d /proc/[0-9]* 2>/dev/null | wc -l) processes; \
host hostname is $(hostname)"
./crun run rootfs -- /cinit

echo
echo "== demo 2: cgroup v2 memory cap (32 MiB) vs a 256 MiB hog =="
echo "expect the kernel to OOM-kill the contained process near the cap"
./crun run --mem $((32 * 1024 * 1024)) rootfs -- /cinit hog 256 || true

echo
echo "== demo 3: under the cap (16 MiB hog, 64 MiB limit) succeeds =="
./crun run --mem $((64 * 1024 * 1024)) rootfs -- /cinit hog 16 || true
