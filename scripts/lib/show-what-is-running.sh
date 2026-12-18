# shellcheck shell=bash
#
# What each run of scripts/on-commit/gate.bash, scripts/by-hand/run-named-tests.bash and scripts/on-file-write/check-one-file.bash is
# doing, in a file of the checkout's build/activity/ named by the run's
# process id. Its steps run in the instance's container, where the host's
# process list and the checkout see nothing of them, so without this file a
# watch on the checkout, such as vibes' stall watch, sees a long run as a
# stall, and an agent can't tell that a run it started is still going.
#
# When:    whenever a script below needs it; never run alone by a person.
# How:     sourced.
# Used by: scripts/on-commit/gate.bash (and so the file check and
#          run-named-tests.bash, which source it); lib/step-timing-and-
#          reports.sh updates the step.
#
# The file holds four lines: the command, when it started, the run's start
# time as `ps -o lstart=` prints it (to tell a reused process id from the
# run), and the step it started last, with that step's start time:
#
#   command: scripts/on-commit/gate.bash --only c++ lint
#   started: 2026-12-17 06:28:33
#   owner-start: Thu Dec 17 06:28:33 2026
#   step: 2026-12-17 06:44:06 env SOURCES=src/applications/...
#
# The file is touched at least once a minute while the run lives, so the
# watch sees progress during a step that prints nothing for a long time. A
# run removes its file when it ends; a file a killed run left is removed by
# the next run that opens one in the checkout.
#
# A run starts by printing one line for each other live run of the checkout,
# "also running here: <command> (<minutes> min, step: <step>)", and it waits
# for a live run of the very same command line to end before it starts.
# A gate's copy writes its file into the checkout it stands for
# (VIBES_GATE_CHECKOUT) and waits for nothing.
#
# Usage: . scripts/lib/show-what-is-running.sh
#        activity::open <command words>...   (after cleanup_init)
#        activity::step <time> <name>        (step-timing-and-reports.sh calls it)
#
# Guides: languages/BASH

[[ -z "${ACTIVITY_LOADED:-}" ]] || return 0
ACTIVITY_LOADED=1

# How often, in seconds, a live run touches its file, and a waiting run looks
# again.
readonly ACTIVITY_TOUCH_SECONDS=60
readonly ACTIVITY_WAIT_SECONDS=5

#######################################
# Prints the folder of the checkout's activity files: under the checkout a
# gate's copy stands for, or else under the top of the working tree.
# Globals:
#   VIBES_GATE_CHECKOUT (optional)
#######################################
activity::dir() {
  local top="${VIBES_GATE_CHECKOUT:-}"
  [[ -n "${top}" ]] || top="$(git rev-parse --show-toplevel 2>/dev/null)" \
    || return 1
  printf '%s/build/activity\n' "${top}"
}

#######################################
# Prints a process's start time as the activity file keeps it, in the C
# locale, or nothing when it has ended.
# Arguments:
#   The process id.
#######################################
activity::start_of() {
  LC_ALL=C ps -o lstart= -p "$1" 2>/dev/null || true
}

#######################################
# Succeeds when the activity file's run still lives: its process id is
# running and started when the file says.
# Arguments:
#   The activity file.
#######################################
activity::alive() {
  local file="$1" pid recorded
  pid="${file##*/}"
  [[ "${pid}" =~ ^[0-9]+$ ]] || return 1
  recorded="$(sed -n 's/^owner-start: //p' "${file}" 2>/dev/null)"
  [[ -n "${recorded}" ]] || return 1
  [[ "$(activity::start_of "${pid}")" == "${recorded}" ]]
}

#######################################
# Prints one of an activity file's values.
# Arguments:
#   The activity file, then the value's name.
#######################################
activity::value() {
  sed -n "s/^$2: //p" "$1" 2>/dev/null
}

#######################################
# Prints a live run's line for "also running here": its command, how many
# minutes it has run, and its step.
# Arguments:
#   The activity file.
#######################################
activity::describe() {
  local file="$1" started minutes
  started="$(activity::value "${file}" started)"
  minutes=$((($(date +%s) - $(activity::epoch "${started}")) / 60))
  printf '%s (%d min, step: %s)\n' "$(activity::value "${file}" command)" \
    "${minutes}" "$(activity::value "${file}" step)"
}

#######################################
# Prints the seconds since the epoch of a date and time as step::now prints
# them, on the host's date, BSD or GNU.
# Arguments:
#   The date and time.
#######################################
activity::epoch() {
  date -j -f '%Y-%m-%d %H:%M:%S' "$1" +%s 2>/dev/null \
    || date -d "$1" +%s 2>/dev/null || date +%s
}

#######################################
# Removes the files of runs that ended without removing theirs, as a KILL
# leaves them, and prints "also running here" for each live one; the
# command line of each live one goes to ACTIVITY_LIVE, one a line.
# Globals:
#   ACTIVITY_LIVE (set)
# Arguments:
#   The activity folder.
#######################################
activity::survey() {
  local file
  ACTIVITY_LIVE=''
  for file in "$1"/*; do
    [[ -f "${file}" && "${file##*/}" != "$$" ]] || continue
    if ! activity::alive "${file}"; then
      rm -f -- "${file}"
      continue
    fi
    ACTIVITY_LIVE+="$(activity::value "${file}" command)"$'\n'
  done
}

#######################################
# Waits while a live run of the checkout has the same command line, saying
# once what it waits for.
# Arguments:
#   The activity folder, then the command line.
#######################################
activity::wait_for_same() {
  local dir="$1" command="$2" said='' file
  while :; do
    activity::survey "${dir}"
    grep -qxF -- "${command}" <<<"${ACTIVITY_LIVE%$'\n'}" || return 0
    if [[ -z "${said}" ]]; then
      for file in "${dir}"/*; do
        if [[ "$(activity::value "${file}" command)" == "${command}" ]] \
          && activity::alive "${file}"; then
          printf 'waiting for the same run to end first: %s\n' \
            "$(activity::describe "${file}")"
        fi
      done
      said=1
    fi
    sleep "${ACTIVITY_WAIT_SECONDS}"
  done
}

#######################################
# Prints "also running here" for each other live run of the checkout.
# Arguments:
#   The activity folder.
#######################################
activity::announce() {
  local file
  for file in "$1"/*; do
    if [[ -f "${file}" && "${file##*/}" != "$$" ]] \
      && activity::alive "${file}"; then
      printf 'also running here: %s\n' "$(activity::describe "${file}")"
    fi
  done
}

#######################################
# Touches the run's file every ACTIVITY_TOUCH_SECONDS while the run lives.
# Arguments:
#   The file, then the run's process id.
#######################################
activity::keep_touching() {
  while kill -0 "$2" 2>/dev/null; do
    sleep "${ACTIVITY_TOUCH_SECONDS}"
    touch -- "$1" 2>/dev/null || return 0
  done
}

#######################################
# Stops the toucher and removes the run's file: remove-what-a-run-made.sh calls it.
# Globals:
#   ACTIVITY_FILE, _ACTIVITY_TOUCHER
#######################################
activity::close() {
  [[ -z "${_ACTIVITY_TOUCHER:-}" ]] || kill "${_ACTIVITY_TOUCHER}" 2>/dev/null
  [[ -z "${ACTIVITY_FILE:-}" ]] || rm -f -- "${ACTIVITY_FILE}"
}

#######################################
# Opens the run's activity file, after waiting for a live run of the same
# command line, and exports ACTIVITY_FILE for step::start_at. Does nothing
# when the run has a file already, as a script sourced by another does, or
# outside a git working tree. Call it from the script's own shell.
# Globals:
#   ACTIVITY_FILE (set, exported), VIBES_GATE_CHECKOUT (optional)
# Arguments:
#   The command words.
#######################################
activity::open() {
  [[ -z "${ACTIVITY_FILE:-}" ]] || return 0
  local dir command
  dir="$(activity::dir)" || return 0
  mkdir -p -- "${dir}" || return 0
  command="$*"
  if [[ -z "${VIBES_GATE_CHECKOUT:-}" ]]; then
    activity::wait_for_same "${dir}" "${command}"
  else
    activity::survey "${dir}"
  fi
  activity::announce "${dir}"
  ACTIVITY_FILE="${dir}/$$"
  printf 'command: %s\nstarted: %s\nowner-start: %s\nstep: -\n' \
    "${command}" "$(step::now)" "$(activity::start_of "$$")" \
    >"${ACTIVITY_FILE}" || {
    ACTIVITY_FILE=''
    return 0
  }
  export ACTIVITY_FILE
  activity::keep_touching "${ACTIVITY_FILE}" "$$" </dev/null >/dev/null 2>&1 &
  _ACTIVITY_TOUCHER=$!
  cleanup_call activity::close
}

#######################################
# Writes the step a run started last into its file, in place of the one
# before; any shell of the run may call it, a step's subshells too.
# Globals:
#   ACTIVITY_FILE (optional)
# Arguments:
#   The step's start time as step::now prints it, then its name.
#######################################
activity::step() {
  [[ -n "${ACTIVITY_FILE:-}" && -f "${ACTIVITY_FILE}" ]] || return 0
  local next="${ACTIVITY_FILE}.${BASHPID}"
  if {
    sed -n '1,3p' "${ACTIVITY_FILE}"
    printf 'step: %s %s\n' "$1" "${2:0:200}"
  } >"${next}" 2>/dev/null; then
    mv -f -- "${next}" "${ACTIVITY_FILE}" 2>/dev/null || rm -f -- "${next}"
  else
    rm -f -- "${next}"
  fi
}
