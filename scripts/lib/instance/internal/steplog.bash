# shellcheck shell=bash
# shellcheck disable=SC2034 # The globals are read by the files that source this.
#
# The step log (step-log design, Instance): the names of the timed items a
# checkout instance's step log holds, and the host's clock the sandbox times
# them by. Nothing here writes a line: the step sandbox does, from the options
# and lines Instance gives it.
#
# Guides: languages/BASH

# The number of names this shell has formed, which keeps its item ids apart.
_INSTANCE_ITEM_COUNT=0
# The name _instance::log_name formed last, and the host's clock the last
# _instance::log_clock read: epoch seconds and the UTC offset in seconds.
_INSTANCE_LOG_NAME=''
_INSTANCE_LOG_AT='' _INSTANCE_LOG_ZONE=''

#######################################
# Forms the name of a timed item, in _INSTANCE_LOG_NAME: its type, the run's id,
# an item id no other timed item of the step log has, the kind when it has
# one, and its words joined by single spaces, each tab, newline and carriage
# return a space, and cut to 297 characters and ... when over 300. The item id
# is the epoch, then this shell's pid to 7 digits, then its count of names, so
# parallel subshells, which have their own pids, never clash. It sets a
# variable and prints nothing: its count must stay in the shell that calls it.
# Globals:
#   INSTANCE_RUN, _INSTANCE_ITEM_COUNT, _INSTANCE_LOG_NAME (set)
# Arguments:
#   step, wait or build; the kind, or '' for none; then the words.
#######################################
_instance::log_name() {
  local type="$1" kind="$2" text id
  local IFS=' '
  shift 2
  text="$*"
  text="${text//[$'\t\n\r']/ }"
  ((${#text} <= 300)) || text="${text:0:297}..."
  _INSTANCE_ITEM_COUNT=$((_INSTANCE_ITEM_COUNT + 1))
  printf -v id '%(%s)T-%07d%d' -1 "${BASHPID}" "${_INSTANCE_ITEM_COUNT}"
  _INSTANCE_LOG_NAME="${type} ${INSTANCE_RUN} ${id}${kind:+ ${kind}} ${text}"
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
  _INSTANCE_LOG_ZONE="${sign}$((10#${offset:0:2} * 3600 + 10#${offset:2:2} * 60))"
}
