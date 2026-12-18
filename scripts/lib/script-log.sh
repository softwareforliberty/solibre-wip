# shellcheck shell=sh
#
# The lines every script prints about its own run, on stderr, so a person or
# an agent reading a log sees which script ran, for what, called by whom, how
# long it took, and why it ended:
#
#   [2026-12-18 04:40:01] script start: scripts/on-commit/1-rules/lib/check-lines.sh: checks the
#       code against one boundary rule
#       args (3): api-include src/a.c src/b.c | pid 812 | called by
#       scripts/on-commit/gate.bash (pid 640)
#     [2026-12-18 04:40:01] script start: scripts/lib/checkout-suffix.sh: ...
#     [2026-12-18 04:40:01] script end: scripts/lib/checkout-suffix.sh: exit 0
#         after 0 s
#   [2026-12-18 04:40:04] script end: scripts/on-commit/1-rules/lib/check-lines.sh: exit 1 after
#       3 s: 2 lines break api-include
#
# (each line printed whole; wrapped here). A script called by another is
# indented two spaces more. Stdout is never written, so a script whose output
# is a value keeps it.
#
# When:    whenever a script below runs.
# How:     sourced (POSIX sh, and bash).
# Used by: every executable script but the vendor get.sh files, which
#          fetch-release.sh logs for.
#
# A script says what it does in its header's "# Task:" line, which the start
# line prints, then calls script_log_start "$@" as its run begins. The end
# line comes from the EXIT trap on every way out: its exit status, the
# seconds, and the reason the script gave, by script_skip for an early end
# with nothing to do, script_fail for a failure, or script_log_reason, which a
# script's own error function calls so its message stays as it is. A script
# that also uses remove-what-a-run-made.sh gets its end line from that trap.
# A bash script that fails with no reason given ends with the last command
# that failed, its file and line, from an ERR trap.
#
# None of these lines has the form "==> <name> failed", which vibes' gate
# reads as a failed check, nor the step lines' "ok:" and "failed:", which the
# gate's timing report counts.
#
# SCRIPT_LOG=off prints nothing, for a value the Makefile looks up as it
# reads itself, which is no run.
#
# Usage: . scripts/lib/script-log.sh
#        script_log_start [--top] "$@"
#        script_log_note <message>
#        script_skip <reason>
#        script_fail <reason> [status]
#
# Guides: languages/SH

# Prints one log line on stderr, indented for the script's depth, with the
# time. Arguments: the line's words.
_script_log_line() {
  [ "${SCRIPT_LOG-}" != off ] || return 0
  printf '%s[%s] %s\n' "${_SCRIPT_LOG_INDENT-}" "$(date '+%F %T')" "$*" >&2
}

# Prints a detail line under the last one, indented four spaces more.
_script_log_detail() {
  [ "${SCRIPT_LOG-}" != off ] || return 0
  printf '%s    %s\n' "${_SCRIPT_LOG_INDENT-}" "$*" >&2
}

# Prints the script's name, as from the project's root: scripts/... or
# vendor/..., else the path it was run by.
_script_log_name() {
  case "$1" in
    */scripts/* | scripts/*) printf 'scripts/%s\n' "${1##*scripts/}" ;;
    */vendor/* | vendor/*) printf 'vendor/%s\n' "${1##*vendor/}" ;;
    *) printf '%s\n' "$1" ;;
  esac
}

# Prints the script's "# Task:" header line, or nothing. Only the header,
# the comment lines before the first line of code, is read.
_script_log_task() {
  [ -r "$1" ] || return 0
  sed -n -e '/^#/!q' -e 's/^# Task: *//p' "$1" 2>/dev/null
}

# Prints the arguments on one line, quoted where they need it, each line
# break as a space, cut at 240 characters.
_script_log_args() {
  _sl_args=''
  _sl_nl='
'
  for _sl_arg in "$@"; do
    [ "${#_sl_args}" -le 240 ] || break
    case "${_sl_arg}" in
      *"${_sl_nl}"*) _sl_arg=$(printf '%s' "${_sl_arg}" | tr '\n' ' ') ;;
      *) ;;
    esac
    case "${_sl_arg}" in
      '' | *[[:space:]]*) _sl_args="${_sl_args} '${_sl_arg}'" ;;
      *) _sl_args="${_sl_args} ${_sl_arg}" ;;
    esac
  done
  _sl_args="${_sl_args# }"
  if [ "${#_sl_args}" -gt 240 ]; then
    _sl_args="$(printf '%s' "${_sl_args}" | cut -c1-240)..."
  fi
  printf '%s\n' "${_sl_args:-none}"
}

#######################################
# Prints the script's start line and the details of its run, and sets the
# EXIT trap that prints its end line, unless remove-what-a-run-made.sh's trap
# is set, which prints it. With --top, for the scripts that a person or vibes
# runs (check, check-file, test-one, audit, check-cleanup), it also prints
# where the run is: the checkout, its branch and commit, and the change.
# Globals:
#   SCRIPT_LOG_DEPTH, SCRIPT_LOG_CALLER (read, then set and exported for the
#   scripts it calls)
# Arguments:
#   --top or nothing, then the script's own arguments.
#######################################
script_log_start() {
  _sl_top=''
  if [ "${1-}" = --top ]; then
    _sl_top=1
    shift
  fi
  _SCRIPT_LOG_PID=$$
  _SCRIPT_LOG_STARTED=$(date +%s)
  _SCRIPT_LOG_NAME=$(_script_log_name "$0")
  _SCRIPT_LOG_OWN_DEPTH=${SCRIPT_LOG_DEPTH:-0}
  _SCRIPT_LOG_INDENT=''
  _sl_level=0
  while [ "${_sl_level}" -lt "${_SCRIPT_LOG_OWN_DEPTH}" ]; do
    _SCRIPT_LOG_INDENT="${_SCRIPT_LOG_INDENT}  "
    _sl_level=$((_sl_level + 1))
  done
  _SCRIPT_LOG_REASON=''
  _sl_task=$(_script_log_task "$0")
  _script_log_line "script start: ${_SCRIPT_LOG_NAME}${_sl_task:+: ${_sl_task}}"
  _script_log_detail "args ($#): $(_script_log_args "$@") | pid $$ | called by" \
    "${SCRIPT_LOG_CALLER:-$(_script_log_outside_caller)}"
  [ -z "${_sl_top}" ] || _script_log_context
  SCRIPT_LOG_DEPTH=$((_SCRIPT_LOG_OWN_DEPTH + 1))
  SCRIPT_LOG_CALLER="${_SCRIPT_LOG_NAME} (pid $$)"
  export SCRIPT_LOG_DEPTH SCRIPT_LOG_CALLER
  if [ "${_CLEANUP_PID-}" != "$$" ]; then
    trap '_script_log_exit' EXIT
    trap 'exit 129' HUP
    trap 'exit 130' INT
    trap 'exit 143' TERM
  fi
  # In bash, the last command that failed, for an end line with no reason.
  if [ -n "${BASH_VERSION-}" ]; then
    # shellcheck disable=SC3047 # Only bash runs it.
    trap '_SCRIPT_LOG_FAILED="${BASH_SOURCE[0]##*/} line ${LINENO}: ${BASH_COMMAND}"' ERR
    # shellcheck disable=SC3040 # The same.
    set -o errtrace
  fi
}

# Prints the program that ran a script no script called: its name and pid.
_script_log_outside_caller() {
  _sl_comm=$(ps -o comm= -p "${PPID}" 2>/dev/null) || _sl_comm=''
  printf '%s (pid %s), not a script\n' "${_sl_comm:-a program}" "${PPID}"
}

# Prints where a top-level run is: the folder, the branch and commit, whether
# it is a gate copy, and how many files differ from the commit.
_script_log_context() {
  _sl_root=$(git rev-parse --show-toplevel 2>/dev/null) || {
    _script_log_detail "where: ${PWD}, in no git checkout"
    return 0
  }
  _script_log_detail "where: ${_sl_root}, branch" \
    "$(git branch --show-current 2>/dev/null || true)" \
    "at $(git log -1 --format='%h "%s"' 2>/dev/null || echo 'no commit')"
  if [ -n "${VIBES_RULES_BITE-}" ]; then
    _script_log_detail "kind: a rules-bite copy of ${VIBES_GATE_CHECKOUT-}," \
      "holding a breach"
  elif [ -n "${VIBES_GATE_CHECKOUT-}" ] && [ "${VIBES_GATE_CHECKOUT}" != "${_sl_root}" ]; then
    _script_log_detail "kind: the vibes gate's copy of ${VIBES_GATE_CHECKOUT}"
  else
    _script_log_detail 'kind: a checkout'
  fi
  _script_log_detail "change: $(git diff --cached --name-only 2>/dev/null | wc -l | tr -d ' ')" \
    "staged, $(git diff --name-only 2>/dev/null | wc -l | tr -d ' ') unstaged" \
    "files | host: $(uname -sm), $(getconf _NPROCESSORS_ONLN 2>/dev/null || echo '?') CPUs"
}

# Prints the end line. Arguments: the exit status.
script_log_end() {
  [ -n "${_SCRIPT_LOG_PID-}" ] && [ "${_SCRIPT_LOG_PID}" = "$$" ] || return 0
  [ -z "${_SCRIPT_LOG_ENDED-}" ] || return 0
  _SCRIPT_LOG_ENDED=1
  _sl_what="exit $1"
  case "$1" in
    129) _sl_what="${_sl_what} (hung up)" ;;
    130) _sl_what="${_sl_what} (interrupted)" ;;
    143) _sl_what="${_sl_what} (terminated)" ;;
    *) ;;
  esac
  _sl_reason=${_SCRIPT_LOG_REASON-}
  if [ -z "${_sl_reason}" ] && [ "$1" -ne 0 ]; then
    if [ -n "${_SCRIPT_LOG_FAILED-}" ]; then
      _sl_reason="the last command that failed: ${_SCRIPT_LOG_FAILED}"
    else
      _sl_reason='no reason given: see the lines above'
    fi
  fi
  _script_log_line "script end: ${_SCRIPT_LOG_NAME}: ${_sl_what} after" \
    "$(($(date +%s) - _SCRIPT_LOG_STARTED)) s${_sl_reason:+: ${_sl_reason}}"
}

# The EXIT trap when no other prints the end line.
_script_log_exit() {
  _sl_status=$?
  script_log_end "${_sl_status}"
  exit "${_sl_status}"
}

# Prints a line about what the script is doing now. Arguments: the message.
script_log_note() {
  _script_log_line "script note: ${_SCRIPT_LOG_NAME:-$(_script_log_name "$0")}: $*"
}

# Gives the reason the end line prints, keeping the status. A script's own
# error function calls it, so its message is printed as it always was.
# Arguments: the reason.
script_log_reason() {
  _SCRIPT_LOG_REASON="$*"
}

# Ends the script early, with status 0, saying why there was nothing to do.
# Arguments: the reason.
script_skip() {
  _SCRIPT_LOG_REASON="skipped: $*"
  exit 0
}

# Ends the script with a failure, saying why. Arguments: the reason, then the
# status, 1 when not given.
script_fail() {
  _SCRIPT_LOG_REASON="$1"
  exit "${2:-1}"
}
