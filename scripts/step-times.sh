# shellcheck shell=bash
#
# The lines the gate's scripts print around each step, so a slow run's log
# shows where its time went: the date and time a step starts, and the date
# and time it ends with its seconds, whether it passed or failed:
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
# Test: tests/scripts/step_times.bats

# This file, by a path that holds from any folder, for the shells a script
# starts, such as its parallel jobs', to source too.
# shellcheck disable=SC2034 # The scripts that source this read it.
STEP_TIMES_LIB="$(cd -- "${BASH_SOURCE[0]%/*}" && pwd)/step-times.sh"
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
  printf '[%s] start: %s\n' "$(step::now)" "$1"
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
# Run a step with its output kept back: print its start line, then its end
# line, the time lines of the steps inside it when it passed, and its output
# when it failed, and keep its seconds in step_seconds.
# Globals:
#   step_seconds
# Arguments:
#   The step's name, then the command.
# Returns:
#   The command's status.
#######################################
step::run() {
  local name="$1" output started="${SECONDS}" status=0
  shift
  step::start "${name}"
  output="$("$@" 2>&1)" || status=$?
  step::report "${name}" "${status}" "${started}" "${output}"
  step_seconds["${name}"]=$((SECONDS - started))
  return "${status}"
}

#######################################
# Print the end line of a step run with its output captured: when it passed,
# then the time lines of the steps inside it; when it failed, then its
# output.
# Arguments:
#   The step's name, its status, the SECONDS it started at, its output.
#######################################
step::report() {
  if (($2 == 0)); then
    step::end "$1" 0 "$3"
    step::lines "$4"
  else
    printf '%s:\n%s\n' "$(step::end "$1" "$2" "$3")" "$4"
  fi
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
