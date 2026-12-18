# shellcheck shell=sh
#
# The one place that removes what a run made (shared-store R4, R6; two-instances
# R5, R35): a script sources this file, calls cleanup_init, and registers each
# throwaway thing it makes. One trap, on EXIT, INT, TERM and HUP, removes them
# all on every way the script can end, then ends the script with its own
# status: the result it had, or 130 after INT, 143 after TERM, 129 after HUP.
#
# When:    whenever a script below needs it; never run alone by a person.
# How:     sourced.
# Used by: nearly every script and Makefile recipe that makes a temporary file,
#          folder or process.
#
# No run makes a container or a volume of its own, so there are none to sweep:
# what a run's steps leave in an instance, Instance's close ends (R34).
#
# The removals run in this order: the registered calls, last registered first;
# CLEANUP_DIR; the registered paths. Then the script's end line is printed
# (script-log.sh), when the script printed a start line. A removal that fails prints "cleanup:
# could not remove <what>" on stderr and changes no status.
#
# Register from the script's own shell, not from a command substitution or a
# pipeline, whose subshell would lose the registration.
#
# Usage: . scripts/lib/remove-what-a-run-made.sh
#        cleanup_init
#        cleanup_path <path>
#        cleanup_call <function>
#
# Guides: languages/SH

# Sets the traps and CLEANUP_DIR, a new folder under TMPDIR that every
# temporary file of the run goes under, and exports it. A second call keeps the
# one trap and the one folder, so a script sourced by another shares them.
# A KILL runs no trap, so the folder says whose it is for a later sweep
# (scripts/by-hand/prune-gone-checkout-instances.sh): its name is
# solibre-run.<pid>.<random>, and its file .owner-start holds the start time ps
# gives for that pid in the C locale, which tells a reused pid apart.
# Globals:
#   CLEANUP_DIR (set, exported)
# Returns:
#   0, or 1 when the folder can't be made.
cleanup_init() {
  [ -z "${_CLEANUP_PID-}" ] || return 0
  CLEANUP_DIR=$(mktemp -d "${TMPDIR:-/tmp}/solibre-run.$$.XXXXXX") || return 1
  export CLEANUP_DIR
  LC_ALL=C ps -o lstart= -p "$$" >"${CLEANUP_DIR}/.owner-start" 2>/dev/null \
    || true
  _CLEANUP_PID=$$
  trap cleanup_run EXIT
  trap 'exit 129' HUP
  trap 'exit 130' INT
  trap 'exit 143' TERM
}

# Registers a file or folder to remove at the end.
cleanup_path() {
  _CLEANUP_PATHS="${_CLEANUP_PATHS-}$1
"
}

# Registers a function to call at the end, before anything is removed; the
# last registered goes first.
cleanup_call() {
  _CLEANUP_CALLS="$1
${_CLEANUP_CALLS-}"
}

# The EXIT trap: removes everything registered, then ends the script with the
# status it had. Nothing in it can change that status, and a second signal
# does not interrupt it.
cleanup_run() {
  _cleanup_status=$?
  trap '' HUP INT TERM
  trap - EXIT
  set +e
  while IFS= read -r _cleanup_function; do
    [ -z "${_cleanup_function}" ] || "${_cleanup_function}"
  done <<EOF
${_CLEANUP_CALLS-}
EOF
  [ -z "${CLEANUP_DIR-}" ] || cleanup_remove "${CLEANUP_DIR}"
  while IFS= read -r _cleanup_path; do
    [ -z "${_cleanup_path}" ] || cleanup_remove "${_cleanup_path}"
  done <<EOF
${_CLEANUP_PATHS-}
EOF
  # The script's end line (script-log.sh), when it printed a start line.
  if command -v script_log_end >/dev/null 2>&1; then
    script_log_end "${_cleanup_status}"
  fi
  exit "${_cleanup_status}"
}

# Makes a subshell, which runs no EXIT trap of its own, end through a function
# when a signal ends it: the function is called with the status of the signal
# (129 for HUP, 130 for INT, 143 for TERM), and is to end the subshell with it.
# Arguments:
#   The function.
cleanup_on_signal() {
  # shellcheck disable=SC2064 # The function's name is wanted now.
  trap "$1 129" HUP
  # shellcheck disable=SC2064 # The same.
  trap "$1 130" INT
  # shellcheck disable=SC2064 # The same.
  trap "$1 143" TERM
}

# Makes a helper process outlive the signals that end its script and its
# group, as a timer that must still print its last line.
cleanup_ignore_signals() {
  trap '' HUP INT TERM
}

# Makes a write to a pipe that nobody reads fail, with a status, in place of
# ending the shell.
cleanup_ignore_pipe() {
  trap '' PIPE
}

# Removes one file or folder, and says on stderr when it is still there
# afterwards. A path that was never made is no failure.
# Arguments:
#   The path.
cleanup_remove() {
  rm -rf -- "$1" 2>/dev/null || [ ! -e "$1" ] \
    || printf 'cleanup: could not remove %s\n' "$1" >&2
}
