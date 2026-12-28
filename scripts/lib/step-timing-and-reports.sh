# shellcheck shell=bash
#
# The lines the gate's scripts print around each step, so a slow run's log
# shows where its time went: the date and time a step starts, and the date
# and time it ends with its seconds, whether it passed or failed:
#
# When:    whenever a script below needs it; never run alone by a person.
# How:     sourced.
# Used by: scripts/on-commit/gate.bash, scripts/on-audit/audit.bash, lib/instance/instance.bash.
#
#   [2026-12-02 02:34:05] start: gate
#   [2026-12-02 03:33:05] ok: gate (3540 s)
#   [2026-12-02 03:33:05] ==> shell coverage failed (5070 s)
#
# A script sources this file, times its steps with step::timed, or with
# step::start and step::end around a step it runs itself, keeps each step's
# seconds in step_seconds, and ends with step::print_slowest.
#
# Guides: languages/BASH

# Sourcing the file again, as a script and the library it sources may both
# do, changes nothing: step_seconds keeps what it holds.
[[ -z "${STEP_TIMES_LOADED:-}" ]] || return 0
STEP_TIMES_LOADED=1

# This file, by a path that holds from any folder, for the shells a script
# starts, such as its parallel jobs', to source too.
# shellcheck disable=SC2034 # The scripts that source this read it.
STEP_TIMES_LIB="$(cd -- "${BASH_SOURCE[0]%/*}" && pwd)/step-timing-and-reports.sh"
# shellcheck disable=SC2034 # The same.
readonly STEP_TIMES_LIB

# Each finished step's seconds, by name, for step::print_slowest.
declare -gA step_seconds=()

#######################################
# Print the date and time, for the lines before and after each step.
#######################################
step::now() {
  date '+%F %T'
}

#######################################
# Print the line a step starts with.
# Arguments:
#   The step's name.
#######################################
step::start() {
  step::start_at "$(step::now)" "$1"
}

#######################################
# Print the line a step starts with, at a time the caller read earlier: for a
# step whose start the caller logs after the fact.
# Arguments:
#   The date and time as step::now prints them, and the step's name.
#######################################
step::start_at() {
  printf '[%s] start: %s\n' "$1" "$2"
  # The run's activity file names the step too (scripts/lib/show-what-is-running.sh).
  if declare -F activity::step >/dev/null; then
    activity::step "$1" "$2"
  fi
}

#######################################
# Print the line a step ends with: ok, or failed, with its seconds.
# Arguments:
#   The step's name, its status, and the SECONDS it started at.
#######################################
step::end() {
  local seconds=$((SECONDS - $3))
  if (($2 == 0)); then
    printf '[%s] ok: %s (%d s)\n' "$(step::now)" "$1" "${seconds}"
  else
    printf '[%s] ==> %s failed (%d s)\n' "$(step::now)" "$1" "${seconds}"
  fi
}

#######################################
# Run a command, its output passing through, between its start and end lines
# on stderr: for a step inside another, such as one program of a check's.
# Arguments:
#   The step's name, then the command.
# Returns:
#   The command's status.
#######################################
step::timed() {
  local name="$1" started="${SECONDS}" status=0
  shift
  step::start "${name}" >&2
  "$@" || status=$?
  step::end "${name}" "${status}" "${started}" >&2
  return "${status}"
}

#######################################
# Run a step with its output kept back: print its start line, the time lines
# of the steps inside it as they happen, indented, so a long step's log shows
# it working, then its end line, and its output when it failed; and keep its
# seconds in step_seconds.
# Globals:
#   step_seconds
# Arguments:
#   The step's name, then the command.
# Returns:
#   The command's status, or 1 when it left none, as when it was killed.
#######################################
step::run() {
  local name="$1" kept started="${SECONDS}" status=1 opened=''
  shift
  step::start "${name}"
  kept="$(mktemp "${CLEANUP_DIR:-${TMPDIR:-/tmp}}/step.XXXXXX")" || return 1
  # The outermost step keeps a way to the run's own output, which its output
  # passes by, for step::report_now.
  if [[ -z "${STEP_REPORT_FD:-}" ]]; then
    exec {STEP_REPORT_FD}>&1
    export STEP_REPORT_FD
    opened=1
  fi
  # The command runs in a subshell, as in a command substitution, and leaves
  # its status in a file, as a pipeline's first part can't set a variable.
  {
    "$@" 2>&1
    printf '%d\n' "$?" >"${kept}.status"
  } \
    | tee -- "${kept}" | step::live
  [[ ! -s "${kept}.status" ]] || status="$(<"${kept}.status")"
  if ((status == 0)); then
    step::end "${name}" 0 "${started}"
  else
    step::report "${name}" "${status}" "${started}" "$(<"${kept}")"
  fi
  rm -f -- "${kept}" "${kept}.status"
  if [[ -n "${opened}" ]]; then
    exec {STEP_REPORT_FD}>&-
    unset STEP_REPORT_FD
  fi
  step_seconds["${name}"]=$((SECONDS - started))
  return "${status}"
}

#######################################
# Prints a failure inside a running step at once, on the run's own output,
# as a failed line of its own, so a watch on the output, such as vibes'
# watch-gate, hears of it before the step ends; the step's own end line and
# output follow when it ends. Does nothing outside step::run.
# Globals:
#   STEP_REPORT_FD (optional)
# Arguments:
#   The step's name, what failed in it, and its output.
#######################################
step::report_now() {
  [[ -n "${STEP_REPORT_FD:-}" ]] || return 0
  {
    printf '[%s] ==> %s failed (%s):\n%s\n' "$(step::now)" "$1" "$2" "$3" \
      >&"${STEP_REPORT_FD}"
  } 2>/dev/null || true
}

#######################################
# Print each time line read, indented, as it comes, and nothing else: the
# lines of the steps inside a running step.
#######################################
step::live() {
  local line
  while IFS= read -r line || [[ -n "${line}" ]]; do
    [[ ! "${line}" =~ ^\ *\[[0-9]{4}-[0-9]{2}-[0-9]{2}\ [0-9]{2}:[0-9]{2}:[0-9]{2}\]\  ]] \
      || printf '  %s\n' "${line}"
  done
}

#######################################
# Print the end line of a step run with its output captured: when it passed,
# then the time lines of the steps inside it; when it failed, then its
# output, which also goes, its first STEP_FAILURE_LINES lines, to the end of
# STEP_FAILURE_LOG when that names a file: the gate keeps its refusals there
# longer than vibes keeps its logs (W98).
# Globals:
#   STEP_FAILURE_LOG (optional)
# Arguments:
#   The step's name, its status, the SECONDS it started at, its output.
#######################################
step::report() {
  local report
  if (($2 == 0)); then
    step::end "$1" 0 "$3"
    step::lines "$4"
    return
  fi
  report="$(printf '%s:\n%s' "$(step::end "$1" "$2" "$3")" "$4")"
  printf '%s\n' "${report}"
  [[ -z "${STEP_FAILURE_LOG:-}" ]] \
    || step::findings <<<"${report}" >>"${STEP_FAILURE_LOG}" \
    || true
}

# The lines of a failed step's output that STEP_FAILURE_LOG keeps: enough for
# the first findings of a lint, not a whole failed build's.
readonly STEP_FAILURE_LINES=60

#######################################
# Print, from a failed step's report read, its end line, then its first
# STEP_FAILURE_LINES distinct lines that look like findings, or, when none
# does, its first lines. A failed build's or test run's first lines are make's
# commands and the time lines of its steps; its findings come thousands of
# lines later, and half the refusals kept held none (2026-12-28).
#######################################
step::findings() {
  awk -v most="${STEP_FAILURE_LINES}" '
    NR == 1 { print; next }
    NR <= most { first[NR] = $0 }
    /(error|warning|fatal): |check failed|program failed|FAILED|Error [0-9]|^\[[^]]*\] ==> / {
      if (!seen[$0]++ && kept < most) { print; kept++ }
    }
    END {
      if (kept == 0) for (i = 2; i <= most && i in first; i++) print first[i]
    }'
}

#######################################
# Print the start and end lines of the steps inside a passing step, from its
# output, indented under it, so its log shows them though it hides the rest.
# Arguments:
#   The step's output.
#######################################
step::lines() {
  grep -E '^ *\[[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\] ' \
    <<<"$1" | sed -e 's/^/  /' || true
}

#######################################
# Print the run's seconds, then the ten slowest steps', slowest first, so a
# slow run shows which step to look at. Steps run in the background overlap
# the others, so their seconds can add up to more than the run's.
# Globals:
#   step_seconds
#######################################
step::print_slowest() {
  local name seconds
  printf 'took: %d s in all\n' "${SECONDS}"
  for name in "${!step_seconds[@]}"; do
    printf '%s\t%s\n' "${step_seconds[${name}]}" "${name}"
  done | sort -rn | head -n 10 | while IFS=$'\t' read -r seconds name; do
    printf 'took: %s s %s\n' "${seconds}" "${name}"
  done
}
