#!/usr/bin/env bash
#
# Task: lints every group's C++ sources in one pool the size of the machine
#
# Run scripts/lib/clang-tidy-with-cache.sh on every source of c++ lint's
# groups from one pool of workers, the processors plus TIDY_JOBS, and print
# each group's findings in the groups' order once all ended. Each group had
# a pool of its own, as many workers as the processors: 106 groups started
# about 880 key checks at once, 3,000 processes in a 10-processor container,
# which squeezed the memory and made each clang-tidy of the same gate take
# ten times its 12 to 41 s alone (files-app, 2026-12-27). The workers past
# the processors wait in run-in-a-job-slot.sh for a TIDY_JOBS slot, so the
# key checks go on while every slot lints.
#
# When:    whenever c++ lint runs; never run alone by a person.
# How:     run (bash) in the dev container, once per lint.
# Used by: scripts/on-commit/3-lint/cxx-clang-tidy.bash (cxx_lint_groups).
#
# Usage: clang-tidy-pool.bash <compiler argument>...
#        clang-tidy-pool.bash --one <folder> <job> <compiler argument>...
#
# TIDY_POOL_JOBS holds the work, one "<group number><tab><source>" line
# each; TIDY_POOL_FLAGS_<group number> holds that group's own compiler
# arguments, joined by the unit separator, which follow the arguments given.
# For each group, in order, it prints a line "@@group <number> <status>
# <seconds>", the seconds from the pool's start to its last source's end,
# then the group's findings; then a line "@@source <status> <source>" for
# each source, its clang-tidy-with-cache.sh status, or 75 for one the pool
# left unlinted, which keeps the gate's list of the sources it refused
# (lint_note_refused). It exits 0; each group's status says whether it
# failed. The environment clang-tidy-with-cache.sh reads (TIDY_CACHE,
# STORE, SOLIBRE_IMAGE_ID, TIDY_SLOTS, TIDY_JOBS, TIDY_USED) passes through.
# --one is a worker's run: it lints one job, "<number><tab><group
# number><tab><source>", into <folder>/<number>.out and .end.
#
# With TIDY_POOL_STOP=1, as a commit's lint runs it, the pool stops at its
# first finding: the clang-tidys running finish, and no other starts
# (JOB_SLOT_STOP, scripts/lib/run-in-a-job-slot.sh). A commit's gate stops
# at its first failed check, and its lint went on over the rest of up to
# 907 sources first: its twelve refusals in a day took 4.9 hours, ten of
# them 13 to 44 minutes in (files-app, 2026-12-28). The sources most likely
# to fail come first, TIDY_POOL_FIRST of them, and take the slots ahead of
# the others (JOB_SLOT_AHEAD): xargs starts the processors plus TIDY_JOBS
# at once, which took the slots in no order. The last line then says how
# many sources the pool left unlinted.
#
# Guides: languages/BASH

set -euo pipefail

# The status of a job the pool stopped before it linted (TIDY_POOL_STOP),
# as scripts/lib/clang-tidy-with-cache.sh exits then.
readonly NOT_LINTED=75

# Lints one job, its findings and its end ("<group> <status> <seconds>") in
# files of its own under the pool's folder, named by the job's number. In a
# pool that stops (JOB_SLOT_STOP), a job starts nothing once it stopped, and
# a job that fails stops it.
# Arguments:
#   The pool's folder, the job, then the arguments every group takes.
lint_one() {
  local folder="$1" number group source status=0
  IFS=$'\t' read -r number group source <<<"$2"
  shift 2
  local flags_name="TIDY_POOL_FLAGS_${group}" own=()
  IFS=$'\x1f' read -r -a own <<<"${!flags_name:-}"
  if ((number <= ${TIDY_POOL_FIRST:-0})); then
    export JOB_SLOT_FIRST=1
  fi
  if [[ -n "${JOB_SLOT_STOP:-}" && -e "${JOB_SLOT_STOP}" ]]; then
    status="${NOT_LINTED}"
    : >"${folder}/${number}.out"
  else
    sh "${0%/*}/clang-tidy-with-cache.sh" "${source}" "$@" \
      ${own[@]+"${own[@]}"} >"${folder}/${number}.out" || status=$?
  fi
  if [[ -n "${JOB_SLOT_STOP:-}" && "${status}" != 0 &&
    "${status}" != "${NOT_LINTED}" ]]; then
    : >"${JOB_SLOT_STOP}"
  fi
  printf '%s %s %s\n' "${group}" "${status}" "$(date +%s)" \
    >"${folder}/${number}.end"
}

# Prints, in the groups' order, each group's line and findings, from the
# jobs' files, then each source's status, then how many sources a pool that
# stopped left unlinted. A job left unlinted fails no group.
# Arguments:
#   The pool's folder, the second the pool started.
report_groups() {
  local folder="$1" started="$2" number group source status ended unlinted=0
  local -A group_status=() group_end=() group_jobs=()
  local -a sources=()
  while IFS=$'\t' read -r number group source; do
    read -r _ status ended <"${folder}/${number}.end"
    sources+=("${status} ${source}")
    if [[ "${status}" == "${NOT_LINTED}" ]]; then
      unlinted=$((unlinted + 1))
      : "${group_status[${group}]:=0}"
    elif [[ "${status}" != 0 ]]; then
      group_status[${group}]=1
    else
      : "${group_status[${group}]:=0}"
    fi
    ((ended <= ${group_end[${group}]:-0})) || group_end[${group}]="${ended}"
    group_jobs[${group}]+=" ${number}"
  done <"${folder}/jobs"
  while read -r group; do
    printf '@@group %s %s %s\n' "${group}" "${group_status[${group}]}" \
      "$((group_end[${group}] - started))"
    for number in ${group_jobs[${group}]}; do
      cat -- "${folder}/${number}.out"
    done
  done < <(printf '%s\n' "${!group_status[@]}" | sort -n)
  ((${#sources[@]} == 0)) || printf '@@source %s\n' "${sources[@]}"
  if ((unlinted > 0)); then
    printf 'Stopped at the first finding: %d sources not linted.\n' \
      "${unlinted}"
  fi
}

main() {
  if [[ "${1:-}" == --one ]]; then
    shift
    lint_one "$@"
    return
  fi
  local folder started
  folder="$(mktemp -d)"
  started="$(date +%s)"
  awk 'NF { printf "%d\t%s\n", NR, $0 }' <<<"${TIDY_POOL_JOBS}" \
    >"${folder}/jobs"
  if [[ "${TIDY_POOL_STOP:-}" == 1 ]]; then
    export JOB_SLOT_STOP="${folder}/stop"
  fi
  if ((${TIDY_POOL_FIRST:-0} > 0)); then
    export JOB_SLOT_AHEAD="${folder}/ahead"
  fi
  xargs -r -d '\n' -P "$(($(nproc) + ${TIDY_JOBS:-1}))" -I{} \
    bash "$0" --one "${folder}" {} "$@" <"${folder}/jobs"
  report_groups "${folder}" "${started}"
  rm -rf -- "${folder}"
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/script-log.sh"
script_log_start "$@"
main "$@"
