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
# When JOB_SLOT_STOP names a file, a job still waiting when that file exists
# never starts: it exits 75. A commit's c++ lint makes the file at its first
# finding, so the sources after it, which can no longer save the commit,
# take no clang-tidy (scripts/lib/clang-tidy-pool.bash).
#
# When JOB_SLOT_AHEAD names a folder, a job with JOB_SLOT_FIRST=1 goes ahead
# of the others: while it waits, it keeps a file named by its process in the
# folder, and a job without tries for no slot while one of those lives.
# The slots go to no job in turn otherwise: the sources a commit's lint
# lints first waited behind the others for a slot.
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

# This job's file in JOB_SLOT_AHEAD while it waits, when it goes first.
ahead=''
if [ -n "${JOB_SLOT_AHEAD:-}" ] && [ "${JOB_SLOT_FIRST:-}" = 1 ]; then
  mkdir -p -- "${JOB_SLOT_AHEAD}"
  ahead="${JOB_SLOT_AHEAD}/$$"
  : >"${ahead}"
fi

# Succeeds while a job that goes first waits, and this one doesn't go first.
# A file whose process has ended, one killed while it waited, holds no job
# back. Its number taken by a new process meanwhile would hold them until
# that ends: the container counts to 4,194,304 before it reuses one, and a
# lint starts some thousands. Looked up in /proc, it starts no process,
# where each waiting job looks every 0.1 s.
behind() {
  [ -n "${JOB_SLOT_AHEAD:-}" ] && [ -z "${ahead}" ] || return 1
  for mark in "${JOB_SLOT_AHEAD}"/*; do
    [ ! -d "/proc/${mark##*/}" ] || return 0
  done
  return 1
}

# Runs the job in the slots held, its file in JOB_SLOT_AHEAD gone first, and
# exits with its status.
run_job() {
  [ -z "${ahead}" ] || rm -f -- "${ahead}"
  "$@"
  exit
}

while :; do
  if [ -n "${JOB_SLOT_STOP:-}" ] && [ -e "${JOB_SLOT_STOP}" ]; then
    [ -z "${ahead}" ] || rm -f -- "${ahead}"
    exit 75
  fi
  if behind; then
    sleep 0.1
    continue
  fi
  slot=0
  held=0
  while [ "${slot}" -lt "${COUNT}" ]; do
    if [ "${held}" -eq 0 ]; then
      exec 9>"${SLOTS}/${slot}"
      if flock -n 9; then
        held=1
        [ "${weight}" -ge 2 ] || run_job "$@"
      fi
    else
      exec 8>"${SLOTS}/${slot}"
      if flock -n 8; then
        run_job "$@"
      fi
    fi
    slot=$((slot + 1))
  done
  # A second slot wasn't free: let the first go, so no job waits holding one.
  exec 9>&- 8>&-
  sleep 0.1
done
