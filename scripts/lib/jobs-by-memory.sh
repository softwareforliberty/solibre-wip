#!/bin/sh
#
# Task: prints how many jobs of a kind fit the processors and free memory
#
# Print how many jobs of one kind to run at once: as many as there are
# processors, but no more than the memory the kernel says is available now,
# less a reserve, holds at that kind's peak (memory-budget). A clang-tidy of a
# toolkit test peaks near 700 MB and a coverage compile of a render test near
# 1.1 GB, so ten at once on ten processors would want 7 to 11 GB: more than
# the engine's VM holds once another checkout's run is going too. Never less
# than one.
#
# When:    whenever a run below starts a pool of jobs; never run alone by a
#          person.
# How:     run (sh), in the container, where /proc/meminfo is the engine's.
# Used by: scripts/on-commit/3-lint/cxx-clang-tidy.bash (c++ lint), the
#          Makefile's compile, edge lint and test runs,
#          scripts/on-commit/5-test/unit-tests-make.bash,
#          scripts/by-hand/run-named-tests.bash, scripts/on-audit/audit.bash
#          (its builds, and how many programs it mutates at once) and
#          scripts/on-audit/mutation/steps-and-settings.sh
#          (each program's mutation build).
#
# Usage: jobs-by-memory.sh <kind>
#
# The kinds, and the peak in MB each job is counted at: tidy (clang-tidy, 750),
# compile (clang++ or gcc with the linker, 1100), test (a test program,
# under the sanitizers, 400), mutation (one program's mutation step: its
# build, then four Mull workers each running the program, 2500).
# JOBS_RESERVE_MB (default 1024) is kept free for the run's own shells, make
# and the engine. MEMINFO names the file to read (default /proc/meminfo), for
# the tests.
#
# Guides: languages/SH

set -eu

readonly USAGE='usage: jobs-by-memory.sh tidy|compile|test|mutation'

# Prints the peak in MB of one job of the kind given.
peak_of() {
  case "$1" in
    tidy) echo 750 ;;
    compile) echo 1100 ;;
    test) echo 400 ;;
    mutation) echo 2500 ;;
    *)
      printf '%s\n' "${USAGE}" >&2
      exit 2
      ;;
  esac
}

# Prints the memory available now in MB, from MemAvailable, which counts the
# page cache the kernel can drop; nothing when the file has no such line.
available_mb() {
  awk '$1 == "MemAvailable:" { printf "%d\n", $2 / 1024; exit }' \
    "${MEMINFO:-/proc/meminfo}"
}

main() {
  [ "$#" -eq 1 ] || {
    printf '%s\n' "${USAGE}" >&2
    exit 2
  }
  peak="$(peak_of "$1")"
  cpus="$(nproc)"
  available="$(available_mb)"
  if [ -z "${available}" ]; then
    echo "${cpus}"
    return 0
  fi
  fit=$(((available - ${JOBS_RESERVE_MB:-1024}) / peak))
  [ "${fit}" -ge 1 ] || fit=1
  [ "${fit}" -le "${cpus}" ] || fit="${cpus}"
  echo "${fit}"
}

main "$@"
