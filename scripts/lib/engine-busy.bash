#!/usr/bin/env bash
#
# Task: prints how busy the engine's processors are, or waits until they are quiet
#
# Prints the share of the engine's CPU time, over every processor, that was
# not idle between two reads of /proc/stat's aggregate `cpu` line 2 s apart:
# 100 x (1 - (idle + iowait delta) / total delta), total summing the line's
# user, nice, system, idle, iowait, irq, softirq and steal fields, as a whole
# percent rounded down. Inside the checkout's instance the line counts every
# container's CPU use on all the engine's processors, a cpuset limit
# included (docs/specs/steadier-speed-checks/research/proc-stat-in-container.md).
#
# The audit's timed checks wait for a quiet engine with it, so the load of
# other runs does not fail a timing (steadier-speed-checks R1, R2).
#
# When:    before each timed program's run in the audit, and again before its
#          retry.
# How:     run (bash), inside the instance, as a read-only step.
# Used by: scripts/on-audit/audit.bash (quiet_wait, timed_run).
#
# Usage: engine-busy.bash sample
#        engine-busy.bash wait <seconds>
#
# sample prints the busy share, or `unknown`. wait takes samples one after
# another until two in a row are under 15% busy, or until <seconds> have
# passed, always taking at least one, and prints `quiet <n> <s>`,
# `timed-out <n> <s>` (n the last sample's share) or, on the first sample it
# cannot take, `unknown`; s is the whole seconds the wait took. The one
# result line is alone on stdout; the log lines go to stderr.
# PROC_STAT names the file to read (default /proc/stat), for the tests.
#
# Exit status: 0 for every result above, 2 for a usage error.
#
# Guides: languages/BASH

set -euo pipefail

readonly SAMPLE_GAP_SECONDS=2
readonly QUIET_UNDER_PERCENT=15
readonly QUIET_SAMPLES_IN_A_ROW=2

#######################################
# Print the idle and total CPU time of the `cpu` line, as "<idle> <total>".
# Outputs:
#   The pair on standard output, or nothing when the line is missing or any
#   of its first eight fields is not a number.
#######################################
cpu_times() {
  local user nice system idle iowait irq softirq steal field
  read -r _ user nice system idle iowait irq softirq steal _ \
    < <(grep -m1 '^cpu ' -- "${PROC_STAT:-/proc/stat}" 2>/dev/null) || return 0
  for field in "${user}" "${nice}" "${system}" "${idle}" "${iowait}" \
    "${irq}" "${softirq}" "${steal}"; do
    [[ "${field}" =~ ^[0-9]+$ ]] || return 0
  done
  printf '%d %d\n' "$((idle + iowait))" \
    "$((user + nice + system + idle + iowait + irq + softirq + steal))"
}

#######################################
# Take one sample: two reads of the cpu line, 2 s apart.
# Outputs:
#   The busy share as a whole percent, or "unknown" when a read fails or no
#   time passed between the reads.
#######################################
sample() {
  local first second idle_1 total_1 idle_2 total_2 total_delta
  first="$(cpu_times)"
  sleep "${SAMPLE_GAP_SECONDS}"
  second="$(cpu_times)"
  if [[ -z "${first}" || -z "${second}" ]]; then
    printf 'unknown\n'
    return 0
  fi
  read -r idle_1 total_1 <<<"${first}"
  read -r idle_2 total_2 <<<"${second}"
  total_delta=$((total_2 - total_1))
  if ((total_delta <= 0)); then
    printf 'unknown\n'
    return 0
  fi
  # Busy time first, so the division rounds the busy share down.
  printf '%d\n' "$((100 * (total_delta - (idle_2 - idle_1)) / total_delta))"
}

#######################################
# Sample until the engine is quiet or the seconds pass.
# Arguments:
#   The most seconds to wait.
# Outputs:
#   The result line (see the header).
#######################################
wait_until_quiet() {
  local limit="$1" busy quiet_in_a_row=0 started="${SECONDS}" elapsed
  while true; do
    busy="$(sample)"
    if [[ "${busy}" == unknown ]]; then
      printf 'unknown\n'
      return 0
    fi
    elapsed=$((SECONDS - started))
    if ((busy < QUIET_UNDER_PERCENT)); then
      quiet_in_a_row=$((quiet_in_a_row + 1))
    else
      quiet_in_a_row=0
    fi
    if ((quiet_in_a_row >= QUIET_SAMPLES_IN_A_ROW)); then
      printf 'quiet %d %d\n' "${busy}" "${elapsed}"
      return 0
    fi
    if ((elapsed >= limit)); then
      printf 'timed-out %d %d\n' "${busy}" "${elapsed}"
      return 0
    fi
  done
}

main() {
  case "${1-}" in
    sample)
      (($# == 1)) || script_fail 'usage: engine-busy.bash sample' 2
      sample
      ;;
    wait)
      (($# == 2)) && [[ "$2" =~ ^[0-9]+$ ]] \
        || script_fail 'usage: engine-busy.bash wait <seconds>' 2
      wait_until_quiet "$2"
      ;;
    *) script_fail 'usage: engine-busy.bash sample|wait <seconds>' 2 ;;
  esac
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/script-log.sh"
script_log_start "$@"
main "$@"
