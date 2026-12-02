# shellcheck shell=sh
#
# The start and end lines a POSIX sh script prints around its whole run, on
# stderr, in the format of the Bash scripts' step times (step-times.sh):
#
#   [2026-12-02 02:34:05] start: prune-checkouts
#   [2026-12-02 02:34:09] ok: prune-checkouts (4 s)
#
# A script sources this file and ends with run_timed <name> main "$@".
#
# Guides: languages/SH
# Test: tests/scripts/run_times.bats

# Runs a command in a subshell, between its start and end lines on stderr,
# and exits with its status. The subshell sets errexit itself: in an "if" or
# "||" the shell would turn it off for the command.
run_timed() {
  _timed_name=$1
  shift
  _timed_started=$(date +%s)
  printf '[%s] start: %s\n' "$(date '+%F %T')" "${_timed_name}" >&2
  set +e
  (
    set -e
    "$@"
  )
  _timed_status=$?
  set -e
  _timed_seconds=$(($(date +%s) - _timed_started))
  if [ "${_timed_status}" -eq 0 ]; then
    printf '[%s] ok: %s (%d s)\n' "$(date '+%F %T')" "${_timed_name}" \
      "${_timed_seconds}" >&2
  else
    printf '[%s] ==> %s failed (%d s)\n' "$(date '+%F %T')" "${_timed_name}" \
      "${_timed_seconds}" >&2
  fi
  exit "${_timed_status}"
}
