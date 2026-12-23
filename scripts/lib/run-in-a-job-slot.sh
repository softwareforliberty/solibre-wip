#!/bin/sh
#
# Task: runs a command once one of a fixed number of job slots is free
#
# Run a command in one of <count> job slots that several pools share, waiting
# while every slot is taken, so pools that run side by side together run no
# more than <count> jobs at once. A slot is a file in <folder> locked with
# flock for as long as the command runs: the lock goes with the process, so
# a job that dies frees its slot. c++ lint lints its program groups side by
# side, each group an xargs pool, and this keeps them to the jobs the free
# memory holds (lint-groups R1).
#
# A job of --weight 2 holds two slots at once, taken together or not at all,
# so two jobs that each hold one can't wait on each other: a clang-tidy of a
# render test peaks at up to 1.8 GB, twice the others' (W93). A weight over
# <count> is taken as <count>, so the job can still run.
#
# When:    whenever a script below runs a job; never run alone by a person.
# How:     run (sh), in the container, once per job.
# Used by: scripts/lib/clang-tidy-with-cache.sh (each clang-tidy of the
#          gate's c++ lint, scripts/on-commit/3-lint/cxx-clang-tidy.bash).
#
# Usage: run-in-a-job-slot.sh <folder> <count> [--weight 1|2] <command>
#          [<argument>]...
#
# Guides: languages/SH

set -eu

readonly SLOTS="$1" COUNT="$2"
shift 2
weight=1
if [ "${1:-}" = --weight ]; then
  weight="$2"
  shift 2
fi
[ "${weight}" -le "${COUNT}" ] || weight="${COUNT}"
mkdir -p -- "${SLOTS}"
while :; do
  slot=0
  held=0
  while [ "${slot}" -lt "${COUNT}" ]; do
    if [ "${held}" -eq 0 ]; then
      exec 9>"${SLOTS}/${slot}"
      if flock -n 9; then
        held=1
        if [ "${weight}" -lt 2 ]; then
          "$@"
          exit
        fi
      fi
    else
      exec 8>"${SLOTS}/${slot}"
      if flock -n 8; then
        "$@"
        exit
      fi
    fi
    slot=$((slot + 1))
  done
  # A second slot wasn't free: let the first go, so no job waits holding one.
  exec 9>&- 8>&-
  sleep 0.1
done
