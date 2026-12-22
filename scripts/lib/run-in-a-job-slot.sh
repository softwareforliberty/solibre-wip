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
# When:    whenever a script below runs a job; never run alone by a person.
# How:     run (sh), in the container, once per job.
# Used by: scripts/lib/clang-tidy-with-cache.sh (each clang-tidy of the
#          gate's c++ lint, scripts/on-commit/3-lint/cxx-clang-tidy.bash).
#
# Usage: run-in-a-job-slot.sh <folder> <count> <command> [<argument>]...
#
# Guides: languages/SH

set -eu

readonly SLOTS="$1" COUNT="$2"
shift 2
mkdir -p -- "${SLOTS}"
while :; do
  slot=0
  while [ "${slot}" -lt "${COUNT}" ]; do
    exec 9>"${SLOTS}/${slot}"
    if flock -n 9; then
      "$@"
      exit
    fi
    slot=$((slot + 1))
  done
  sleep 0.1
done
