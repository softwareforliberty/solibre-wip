# shellcheck shell=sh
#
# The start and end lines a POSIX sh script prints, on stderr, in the format
# of the Bash scripts' step times (step-timing-and-reports.sh), in two ways:
#
# When:    whenever a script below needs it; never run alone by a person.
# How:     sourced (POSIX sh).
# Used by: scripts/image-build/build-dev-image.sh, scripts/prune-checkouts.sh.
#
#   [2026-12-02 02:34:05] start: prune-checkouts
#   [2026-12-02 02:34:09] ok: prune-checkouts (4 s)
#
# run_timed times a script's whole run: the script sources this file and ends
# with run_timed <name> main "$@". step_timed times one command inside a
# script and returns its status, as build-dev-image.sh times each docker build.
#
# Guides: languages/SH

# Prints a step's start line on stderr.
# Arguments: the step's name.
_timed_start() {
  printf '[%s] start: %s\n' "$(date '+%F %T')" "$1" >&2
}

# Prints a step's end line on stderr: ok, or failed, with its seconds.
# Arguments: the step's name, its status, and the epoch second it started at.
_timed_end() {
  _timed_seconds=$(($(date +%s) - $3))
  if [ "$2" -eq 0 ]; then
    printf '[%s] ok: %s (%d s)\n' "$(date '+%F %T')" "$1" \
      "${_timed_seconds}" >&2
  else
    printf '[%s] ==> %s failed (%d s)\n' "$(date '+%F %T')" "$1" \
      "${_timed_seconds}" >&2
  fi
}

# Runs a command in this shell, between its start and end lines on stderr,
# and returns its status, so a step inside a script is timed without ending
# the script. The shell's errexit stays as it was.
# Arguments: the step's name, then the command.
step_timed() {
  _step_name=$1
  shift
  _step_started=$(date +%s)
  _timed_start "${_step_name}"
  _step_status=0
  "$@" || _step_status=$?
  _timed_end "${_step_name}" "${_step_status}" "${_step_started}"
  return "${_step_status}"
}

# Runs a command in a subshell, between its start and end lines on stderr,
# and exits with its status. The subshell sets errexit itself: in an "if" or
# "||" the shell would turn it off for the command.
run_timed() {
  _timed_name=$1
  shift
  _timed_started=$(date +%s)
  _timed_start "${_timed_name}"
  set +e
  (
    set -e
    "$@"
  )
  _timed_status=$?
  set -e
  _timed_end "${_timed_name}" "${_timed_status}" "${_timed_started}"
  exit "${_timed_status}"
}
