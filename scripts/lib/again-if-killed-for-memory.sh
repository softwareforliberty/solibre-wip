#!/bin/sh
#
# Task: reruns a command one job at a time after a kill for memory
#
# Run a command; when it fails and the kernel's count of processes it killed
# for want of memory (oom_kill in /proc/vmstat, the engine's VM as a whole)
# grew while it ran, run it once more with JOBS_AFTER_OOM=1, which makes
# scripts/lib/jobs-by-memory.sh count one compile or clang-tidy at a time. A
# compile or lint the kernel killed says nothing about the code, so the run
# goes on instead of refusing the commit; make keeps what the first try
# built, and the lint cache what it found clean (W85). A real failure fails
# again and is reported.
#
# When:    whenever a run below starts a pool of compiles or lints; never
#          run alone by a person.
# How:     run (sh), in the container.
# Used by: scripts/on-commit/5-test/unit-tests-make.bash (tests),
#          scripts/on-commit/3-lint/cxx-clang-tidy.bash (c++ lint, through
#          its --count).
#
# Usage: again-if-killed-for-memory.sh <command> [<argument>]...
#        again-if-killed-for-memory.sh --count
#
# --count prints the kernel's count alone. VMSTAT names the file to read
# (default /proc/vmstat), for the tests.
#
# Guides: languages/SH

set -u

# Prints how many processes the kernel has killed for memory since it
# started, or 0 when the file has no such line.
kills() {
  awk '$1 == "oom_kill" { found = $2 } END { print found + 0 }' \
    "${VMSTAT:-/proc/vmstat}" 2>/dev/null || echo 0
}

if [ "${1:-}" = --count ]; then
  kills
  exit 0
fi
before="$(kills)"
"$@" && exit 0
status=$?
[ "$(kills)" -gt "${before}" ] || exit "${status}"
printf '%s\n' 'The kernel killed a job for memory: running again one compile' \
  'and one clang-tidy at a time.' >&2
JOBS_AFTER_OOM=1 "$@"
