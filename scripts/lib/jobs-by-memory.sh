#!/bin/sh
#
# Task: prints how many jobs of a kind fit the processors and free memory
#
# Print how many jobs of one kind to run at once: as many as there are
# processors, but no more than the memory the kernel says is available now,
# less a reserve and less what the compiles and lints already running are
# still to take, holds at that kind's peak (memory-budget). A clang-tidy of a
# toolkit test was killed for memory at 1.3 to 1.5 GB and a test compile at
# 1.7 to 1.8 GB (2026-12-22, W85), so ten at once on ten processors would
# want 15 to 19 GB: more than the engine's VM holds. Never less than one.
#
# Pools of jobs start at different moments and grow after they start: a lint
# and a rules-bite proof's build, or a commit's tests and the audit's, side
# by side in one container. Each running clang-tidy, clang or cc1 process is
# counted at its kind's peak less what it holds now, so a pool counted while
# another's jobs are still small leaves room for their growth (W85).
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
# Prints the count on stdout, and on stderr one line of how it came to it,
# for the run's log.
#
# The kinds, and the peak in MB each job is counted at: tidy (one slot of
# c++ lint, 1100: a clang-tidy of a source outside the render tests, which
# peaked at 1030, holds one, and one of a render test, which peaked at 1821,
# holds two, W93), compile (one slot of a make build, 1250: a compile outside
# the render sources, which peaked at 1046, holds one, and one of a render
# source, which peaked at 2475, holds two, through the Makefile's
# compile_slot, W93), test (a test program, under the sanitizers, 400),
# mutation (one program's mutation step: its build, then four Mull workers
# each running the program, 2500). A clang-tidy already running is counted
# at 2000 less what it holds, and a clang or cc1 at 2500, as either may be a
# render source's.
# With JOBS_AFTER_OOM set, as scripts/lib/again-if-killed-for-memory.sh sets
# it for a second try, a compile or clang-tidy pool gets one job.
# JOBS_RESERVE_MB (default 1024) is kept free for the run's own shells, make
# and the engine. MEMINFO names the file to read (default /proc/meminfo) and
# PROC the process folder (default /proc), for the tests.
#
# Guides: languages/SH

set -eu

readonly USAGE='usage: jobs-by-memory.sh tidy|compile|test|mutation'
# What a running clang-tidy and a running compile may grow to: a render
# source's peak (W93).
readonly RUNNING_TIDY_PEAK_MB=2000 RUNNING_COMPILE_PEAK_MB=2500

# Prints the peak in MB of one job of the kind given.
peak_of() {
  case "$1" in
    tidy) echo 1100 ;;
    compile) echo 1250 ;;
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

# Prints in MB what the compiles and lints running now are still to take:
# for each, its kind's peak less what it holds now, when that is more.
growth_mb() {
  for status in "${PROC:-/proc}"/[0-9]*/status; do
    cat -- "${status}" 2>/dev/null || true
  done | awk -v tidy="${RUNNING_TIDY_PEAK_MB}" \
    -v compile="${RUNNING_COMPILE_PEAK_MB}" '
    $1 == "Name:" { name = $2; next }
    $1 == "VmRSS:" {
      peak = 0
      if (name ~ /^clang-tidy/) peak = tidy
      else if (name ~ /^(clang|cc1)/) peak = compile
      held = $2 / 1024
      if (peak > held) sum += peak - held
    }
    END { printf "%d\n", sum }'
}

# Prints, on stderr, the count and why, so a run's log shows when memory held
# its jobs back: a gate's test build ran one compile at a time for 21 min
# with no line that said so (2026-12-27). It is a time line, as
# scripts/lib/script-log.sh's notes are, since a passing step's report keeps
# only those. SCRIPT_LOG=off, as for a value the Makefile reads, prints
# nothing. Arguments: the kind, the count, the reason.
note() {
  [ "${SCRIPT_LOG-}" != off ] || return 0
  printf '[%s] script note: scripts/lib/jobs-by-memory.sh: %s: %s at once: %s\n' \
    "$(date '+%F %T')" "$1" "$2" "$3" >&2
}

main() {
  [ "$#" -eq 1 ] || {
    printf '%s\n' "${USAGE}" >&2
    exit 2
  }
  peak="$(peak_of "$1")"
  case "$1" in
    tidy | compile)
      if [ -n "${JOBS_AFTER_OOM:-}" ]; then
        note "$1" 1 'a second try after the kernel killed a job for memory'
        echo 1
        return 0
      fi
      ;;
    *) ;;
  esac
  cpus="$(nproc)"
  available="$(available_mb)"
  if [ -z "${available}" ]; then
    note "$1" "${cpus}" "one a processor: no MemAvailable to count by"
    echo "${cpus}"
    return 0
  fi
  reserve="${JOBS_RESERVE_MB:-1024}"
  growth="$(growth_mb)"
  fit=$(((available - reserve - growth) / peak))
  [ "${fit}" -ge 1 ] || fit=1
  [ "${fit}" -le "${cpus}" ] || fit="${cpus}"
  note "$1" "${fit} of ${cpus}" "${available} MB free, less ${reserve} MB kept and ${growth} MB the running compiles and lints may still take, at ${peak} MB a job"
  echo "${fit}"
}

main "$@"
