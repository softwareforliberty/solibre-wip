# shellcheck shell=bash
# shellcheck disable=SC2034 # The files that source this read the globals.
#
# The step log (step-log design, Instance): the names of the timed items a
# checkout instance's step log holds, and the host's clock the sandbox times
# them by. Nothing here writes a line: the step sandbox does, from the options
# and lines Instance gives it.
#
# Guides: languages/BASH

# The number of names this shell has formed, which keeps its item ids apart.
_INSTANCE_ITEM_COUNT=0
# The name _instance::log_name formed last, the words it joined (or that
# _instance::log_text last joined), and the host's clock the last
# _instance::log_clock read: epoch seconds and the UTC offset in seconds.
_INSTANCE_LOG_NAME='' _INSTANCE_LOG_TEXT=''
_INSTANCE_LOG_AT='' _INSTANCE_LOG_ZONE=''
# The timed items this shell has begun and not ended, each with its name and
# the SECONDS it began at, as parallel arrays, innermost last.
_INSTANCE_ITEM_NAMES=() _INSTANCE_ITEM_STARTS=()
# Whether this shell has found the checkout's container running and its own,
# with a sandbox that takes the step log, which it then does not ask again.
_INSTANCE_LOG_OPEN=''
# Whether the sandbox of the container named in _INSTANCE_SANDBOX_LOGS_OF takes
# the step log (yes or no), as its image's label says.
_INSTANCE_SANDBOX_LOGS='' _INSTANCE_SANDBOX_LOGS_OF=''
# The pid of the shell that registered close, which ends its items, and of the
# subshell whose items are its own, if any.
_INSTANCE_CLOSE_PID='' _INSTANCE_ITEMS_PID=''
# The pipe to the long-step timer of the step in hand and the timer's pid.
_INSTANCE_TIMER_FD='' _INSTANCE_TIMER_PID=''

#######################################
# Forms the name of a timed item, in _INSTANCE_LOG_NAME: its type, the run's id,
# an item id no other timed item of the step log has, the kind when it has
# one, and its words as _instance::log_text forms them. The item id
# is the epoch, then this shell's pid to 7 digits, then its count of names, so
# parallel subshells, which have their own pids, never clash. It sets a
# variable and prints nothing: its count must stay in the shell that calls it.
# Globals:
#   INSTANCE_RUN, _INSTANCE_ITEM_COUNT, _INSTANCE_LOG_NAME (set)
# Arguments:
#   step, wait or build; the kind, or '' for none; then the words.
#######################################
_instance::log_name() {
  local type="$1" kind="$2" id
  shift 2
  _instance::log_text "$@"
  _INSTANCE_ITEM_COUNT=$((_INSTANCE_ITEM_COUNT + 1))
  printf -v id '%(%s)T-%07d%d' -1 "${BASHPID}" "${_INSTANCE_ITEM_COUNT}"
  _INSTANCE_LOG_NAME="${type} ${INSTANCE_RUN} ${id}${kind:+ ${kind}}"
  _INSTANCE_LOG_NAME+=" ${_INSTANCE_LOG_TEXT}"
}

#######################################
# Forms the words of a name as one line, in _INSTANCE_LOG_TEXT: the words
# joined by single spaces, each tab, newline and carriage return a space, and
# cut to 297 characters and ... when over 300. A long step's lines on stderr
# are named by it alone.
# Arguments:
#   The words.
#######################################
_instance::log_text() {
  local IFS=' ' text
  text="$*"
  text="${text//[$'\t\n\r']/ }"
  ((${#text} <= 300)) || text="${text:0:297}..."
  _INSTANCE_LOG_TEXT="${text}"
}

#######################################
# Reads the host's clock for the sandbox: the epoch seconds and the offset of
# the host's local time from UTC in seconds, both from the shell's own
# printf, with no process started.
# Globals:
#   _INSTANCE_LOG_AT, _INSTANCE_LOG_ZONE (set)
#######################################
_instance::log_clock() {
  local offset sign=''
  printf -v _INSTANCE_LOG_AT '%(%s)T' -1
  printf -v offset '%(%z)T' -1
  [[ "${offset}" != -* ]] || sign=-
  offset="${offset#[+-]}"
  offset=$((10#${offset:0:2} * 3600 + 10#${offset:2:2} * 60))
  _INSTANCE_LOG_ZONE="${sign}${offset}"
}

#######################################
# Succeeds when the sandbox of the checkout's container takes the step log's
# options and commands, which its image says by its sandbox label: the
# container may run an image from before the step log, as after a branch
# switch (R7). It asks Docker once, for the container this shell has.
# Globals:
#   INSTANCE_CONTAINER, _INSTANCE_SANDBOX_LOGS, _INSTANCE_SANDBOX_LOGS_OF (set)
#######################################
_instance::sandbox_logs() {
  if [[ "${_INSTANCE_SANDBOX_LOGS_OF}" != "${INSTANCE_CONTAINER}" ]]; then
    _INSTANCE_SANDBOX_LOGS_OF="${INSTANCE_CONTAINER}"
    if [[ "$(_instance::container_label "${INSTANCE_CONTAINER}" \
      "${_INSTANCE_SANDBOX_LABEL}")" == 1 ]]; then
      _INSTANCE_SANDBOX_LOGS=yes
    else
      _INSTANCE_SANDBOX_LOGS=no
    fi
  fi
  [[ "${_INSTANCE_SANDBOX_LOGS}" == yes ]]
}

#######################################
# Writes a time line to the step log of the line's checkout, by the sandbox,
# when its container runs, belongs to this folder (R4) and has a sandbox that
# takes it, and drops it without a word when it can't (R7). It never creates
# or starts anything.
# Globals:
#   INSTANCE_CONTAINER, _INSTANCE_LOG_OPEN (set)
# Arguments:
#   The line.
#######################################
_instance::log_line() {
  if [[ -z "${_INSTANCE_LOG_OPEN}" ]]; then
    [[ "$(_instance::container_state "${INSTANCE_CONTAINER}")" == true* ]] \
      || return 0
    _instance::check_belongs 2>/dev/null || return 0
    _instance::sandbox_logs || return 0
    _INSTANCE_LOG_OPEN=1
  fi
  docker exec "${INSTANCE_CONTAINER}" "${_INSTANCE_SANDBOX}" log "$1" \
    >/dev/null 2>&1 || true
}

#######################################
# Prints the step log of the context's checkout, by the sandbox, when its
# container runs and is this folder's (R13).
# Returns:
#   3 when the container is not running or its image has no step log, 1 when
#   it is another folder's, else the sandbox's status.
#######################################
_instance::log_read() {
  local state
  state="$(_instance::container_state "${INSTANCE_CONTAINER}")"
  if [[ "${state}" != true* ]]; then
    printf 'instance: %s is not running; no step log to read\n' \
      "${INSTANCE_CONTAINER}" >&2
    return 3
  fi
  _instance::check_belongs || return 1
  if ! _instance::sandbox_logs; then
    printf "instance: %s's image has no step log\n" "${INSTANCE_CONTAINER}" >&2
    return 3
  fi
  docker exec "${INSTANCE_CONTAINER}" "${_INSTANCE_SANDBOX}" log-read
}

#######################################
# Makes the items of a subshell its own, once: a subshell, as in a command
# substitution or a pipeline, inherits the items of the shell that began them,
# which that shell ends, so it forgets them, and installs traps that end only
# the items it begins, failed, and the timer it opens, when a signal ends it
# (R6).
# Globals:
#   _INSTANCE_CLOSE_PID, _INSTANCE_ITEMS_PID, _INSTANCE_ITEM_NAMES,
#   _INSTANCE_ITEM_STARTS (set)
#######################################
_instance::own_items() {
  [[ "${BASHPID}" != "${_INSTANCE_CLOSE_PID}" ]] || return 0
  [[ "${BASHPID}" != "${_INSTANCE_ITEMS_PID}" ]] || return 0
  _INSTANCE_ITEMS_PID="${BASHPID}"
  _INSTANCE_ITEM_NAMES=() _INSTANCE_ITEM_STARTS=()
  cleanup_on_signal _instance::interrupted
}

#######################################
# Ends a subshell that a signal ended: its items and its timer end failed,
# then it exits with the signal's status.
# Arguments:
#   The status to exit with.
#######################################
_instance::interrupted() {
  _instance::fail_items
  exit "$1"
}

#######################################
# Ends, failed, the timer and every item this shell has begun and not ended,
# the innermost first.
#######################################
_instance::fail_items() {
  _instance::timer_close 1
  while ((${#_INSTANCE_ITEM_NAMES[@]} > 0)); do
    _instance::item_end 1
  done
}

#######################################
# Begins a timed item that Instance writes itself: writes its start line, and
# keeps it until _instance::item_end.
# Arguments:
#   The item's name, as _instance::log_name formed it.
#######################################
_instance::item_begin() {
  _instance::own_items
  _INSTANCE_ITEM_NAMES+=("$1")
  _INSTANCE_ITEM_STARTS+=("${SECONDS}")
  _instance::log_line "$(step::start "$1")"
}

#######################################
# Ends the innermost timed item: writes its end line, ok for status 0 and
# failed for any other, with its seconds.
# Arguments:
#   The item's status.
#######################################
_instance::item_end() {
  local last=$((${#_INSTANCE_ITEM_NAMES[@]} - 1))
  ((last >= 0)) || return 0
  _instance::log_line "$(step::end "${_INSTANCE_ITEM_NAMES[last]}" "$1" \
    "${_INSTANCE_ITEM_STARTS[last]}")"
  unset "_INSTANCE_ITEM_NAMES[last]" "_INSTANCE_ITEM_STARTS[last]"
}

#######################################
# The timer of a long step, run as a process substitution (R10). It reads the
# step's status from its input: a status, or an end of file, before the limit
# means the step was short and it prints nothing. Past the limit it prints
# the step's start line, with the time the step started, on stderr, then waits
# for the status and prints the end line, failed at an end of file. The pipe
# is held by the shell that opened it and by the step's `docker exec`, so an
# end of file means both are gone: what a shell killed by SIGKILL leaves, once
# its step has ended too. It makes no stdout. It ignores the signals that end
# the shell, to print that line.
# Globals:
#   SOLIBRE_LONG_STEP (the limit in seconds, 5 unless a test says)
# Arguments:
#   The start time as step::now prints it, then the step's name.
#######################################
_instance::timer_run() {
  local start="$1" name="$2" status rc=0
  cleanup_ignore_signals
  SECONDS=0
  IFS= read -r -t "${SOLIBRE_LONG_STEP:-5}" status || rc=$?
  ((rc > 128)) || return 0
  step::start_at "${start}" "${name}" >&2
  IFS= read -r status || status=1
  step::end "${name}" "${status}" 0 >&2
}

#######################################
# Opens the timer of a step that is about to run, unless it is a --tty one,
# whose terminal no time line may interrupt.
# Globals:
#   _INSTANCE_TIMER_FD, _INSTANCE_TIMER_PID (set)
# Arguments:
#   tty or nothing, then the command's words.
#######################################
_instance::timer_open() {
  local tty="$1" start
  shift
  [[ -z "${tty}" ]] || return 0
  _instance::log_text "$@"
  # The format of step::now, read by the shell itself: no process starts.
  printf -v start '%(%F %T)T' -1
  exec {_INSTANCE_TIMER_FD}> \
    >(_instance::timer_run "${start}" "${_INSTANCE_LOG_TEXT}" >/dev/null)
  _INSTANCE_TIMER_PID=$!
}

#######################################
# Closes the step's timer with the step's status, and waits for it to have
# printed its end line, so none is left running.
# Arguments:
#   The step's status.
#######################################
_instance::timer_close() {
  [[ -n "${_INSTANCE_TIMER_FD}" ]] || return 0
  local fd="${_INSTANCE_TIMER_FD}" pid="${_INSTANCE_TIMER_PID}"
  # A signal that comes while this waits runs close again: it must find
  # nothing left to write to or close, as the number may be another file's.
  _INSTANCE_TIMER_FD='' _INSTANCE_TIMER_PID=''
  # A timer that is gone has closed the pipe, which must not end this shell.
  (
    cleanup_ignore_pipe
    printf '%s\n' "$1" >&"${fd}"
  ) 2>/dev/null || true
  exec {fd}>&-
  if [[ -n "${pid}" ]]; then
    wait "${pid}" 2>/dev/null || true
  fi
}
