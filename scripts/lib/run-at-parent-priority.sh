# shellcheck shell=bash
#
# Runs a command at the priority of the script that started the body it is
# called from (gate-speed-3 R21, R32): a front starts the body at a higher
# niceness and a runner beside it; the body asks the runner, through FIFOs, to
# run a command, which runs at the front's own niceness, and gets back its
# output, each on its own stream, and its status. The front owns the body, the
# runner and every served command, and ends them on every exit.
#
# When:    whenever a script below needs it; never run alone by a person.
# How:     sourced.
# Used by: scripts/on-audit/audit.bash.
#
# A folder holds `requests`, the FIFO the runner reads, `runner.pid`, and one
# numbered folder for each request, with `request` (the caller's folder,
# SOLIBRE_RUN and the command's words, NUL separated) and the FIFOs `stdout`,
# `stderr` and `status`.
#
# Usage: . scripts/lib/run-at-parent-priority.sh
#
# Guides: languages/BASH

# shellcheck source=scripts/lib/remove-what-a-run-made.sh
source "${BASH_SOURCE[0]%/*}/remove-what-a-run-made.sh"

# The count of requests this shell has made, for their folders' names.
_START_PRIORITY_SEQ=0

# What the front owns, for its stop: the folder, and the runner's and the
# body's pids.
_START_PRIORITY_FOLDER=''
_START_PRIORITY_RUNNER=0
_START_PRIORITY_BODY=0

# The job the runner is serving, for its TERM handler to end.
_START_PRIORITY_JOB=0

#######################################
# The front: make the folder and its FIFO, start the runner, run the body at
# a niceness above this shell's with the folder as its last argument, and
# stop them all, through remove-what-a-run-made.sh, on every exit of the shell.
# Arguments:
#   The niceness the body adds, then --, then the body's words.
# Returns:
#   The body's status.
#######################################
start_priority::launch() {
  local increment="$1" status=0
  shift 2
  cleanup_init || return 1
  # Inside the run's scratch folder, which a sweep removes after a KILL.
  _START_PRIORITY_FOLDER="$(mktemp -d "${CLEANUP_DIR}/priority.XXXXXX")" \
    || return 1
  cleanup_call start_priority::stop
  mkfifo -- "${_START_PRIORITY_FOLDER}/requests"
  START_PRIORITY_DIR="${_START_PRIORITY_FOLDER}" start_priority::serve &
  _START_PRIORITY_RUNNER=$!
  printf '%s\n' "${_START_PRIORITY_RUNNER}" \
    >"${_START_PRIORITY_FOLDER}/runner.pid"
  # The body learns the folder from its argument, not from the environment.
  unset START_PRIORITY_DIR
  # The body is a process group of its own, so its stop reaches the command it
  # waits on, not only the body, whose TERM trap waits for that command.
  set -m
  nice -n "${increment}" "$@" "${_START_PRIORITY_FOLDER}" &
  _START_PRIORITY_BODY=$!
  set +m
  wait "${_START_PRIORITY_BODY}" || status=$?
  return "${status}"
}

#######################################
# The front's one stop, on every exit: TERM to the body if it still runs, the
# runner stopped, which ends its served command's process group, then the
# folder removed. The body gets a few seconds to end, then a KILL.
#######################################
start_priority::stop() {
  local body="${_START_PRIORITY_BODY}" runner="${_START_PRIORITY_RUNNER}"
  local tries=0
  if ((body > 0)) && kill -0 "${body}" 2>/dev/null; then
    kill -TERM -- "-${body}" 2>/dev/null || true
  fi
  if ((runner > 0)); then
    kill -TERM "${runner}" 2>/dev/null || true
    wait "${runner}" 2>/dev/null || true
  fi
  while ((body > 0)) && kill -0 "${body}" 2>/dev/null; do
    if ((++tries > 50)); then
      kill -KILL -- "-${body}" 2>/dev/null || true
      break
    fi
    sleep 0.2
  done
  [[ -z "${_START_PRIORITY_FOLDER}" ]] || rm -rf -- "${_START_PRIORITY_FOLDER}"
}

#######################################
# Serve the requests in START_PRIORITY_DIR, one at a time, until a TERM ends
# the runner and, with it, the command it is running.
# Globals:
#   START_PRIORITY_DIR
#######################################
start_priority::serve() {
  local dir="${START_PRIORITY_DIR}" name
  # Each job is a process group of its own, to end whole.
  set -m
  cleanup_on_signal start_priority::end_serving
  # Held both ways, so reading never ends for want of a writer.
  exec 9<>"${dir}/requests"
  while IFS= read -r -d '' name <&9; do
    start_priority::serve_one "${dir}/${name}" &
    _START_PRIORITY_JOB=$!
    wait "${_START_PRIORITY_JOB}" || true
    _START_PRIORITY_JOB=0
  done
}

#######################################
# End the runner: the job it is serving, then itself, with the status of the
# signal that ended it.
# Arguments:
#   The status of the signal.
#######################################
start_priority::end_serving() {
  start_priority::end_job
  exit "$1"
}

#######################################
# End the job being served, with every process in its group.
#######################################
start_priority::end_job() {
  local job="${_START_PRIORITY_JOB}"
  ((job > 0)) || return 0
  kill -TERM -- "-${job}" 2>/dev/null || true
  wait "${job}" 2>/dev/null || true
}

#######################################
# Run one request's command and write its status.
# Arguments:
#   The request's folder.
#######################################
start_priority::serve_one() {
  local request="$1" cwd run status=0
  local -a words
  mapfile -d '' -t words <"${request}/request"
  cwd="${words[0]}"
  run="${words[1]}"
  words=("${words[@]:2}")
  (
    cd -- "${cwd}" || exit 127
    SOLIBRE_RUN="${run}" exec "${words[@]}" 9<&-
  ) >"${request}/stdout" 2>"${request}/stderr" || status=$?
  printf '%s\n' "${status}" >"${request}/status"
}

#######################################
# Run a command through the runner, in the caller's folder with the caller's
# SOLIBRE_RUN, and print its output, each stream on its own.
# Globals:
#   START_PRIORITY_DIR
# Arguments:
#   The command and its arguments.
# Returns:
#   The command's status, 127 when it can't start; 1 when the runner is gone
#   or ended before it wrote a status.
#######################################
start_priority::run() {
  local dir="${START_PRIORITY_DIR}" pid='' request status='' out err
  read -r pid <"${dir}/runner.pid" || true
  if ! kill -0 "${pid}" 2>/dev/null; then
    printf 'start priority: runner %s is gone\n' "${pid}" >&2
    return 1
  fi
  request="${dir}/${BASHPID}.$((++_START_PRIORITY_SEQ))"
  mkdir -- "${request}"
  mkfifo -- "${request}/stdout" "${request}/stderr" "${request}/status"
  printf '%s\0' "${PWD}" "${SOLIBRE_RUN-}" "$@" >"${request}/request"
  # Held both ways, so the status waits here for this reader.
  exec 8<>"${request}/status"
  cat -- "${request}/stdout" &
  out=$!
  cat -- "${request}/stderr" >&2 &
  err=$!
  printf '%s\0' "${request##*/}" >"${dir}/requests"
  until read -r -t 1 status <&8; do
    kill -0 "${pid}" 2>/dev/null || break
  done
  exec 8<&-
  if [[ -z "${status}" ]]; then
    kill "${out}" "${err}" 2>/dev/null || true
    wait "${out}" "${err}" 2>/dev/null || true
    rm -rf -- "${request}"
    printf 'start priority: no status for %s\n' "$*" >&2
    return 1
  fi
  wait "${out}" "${err}"
  rm -rf -- "${request}"
  return "${status}"
}
