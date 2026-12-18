# shellcheck shell=bash
#
# The smoke test's image comparer (smoke-speed R4 to R7): the one long-lived
# compare step, `python -m tools.imagecmp serve`, that every screen comparison
# of a run goes to, one request a line, and the checkout's instance it runs
# in. Source it from boot-smoke-test-qemu.sh (display-screendumps.sh sources it
# too); it sources Instance's library itself.
#
# The comparer is a Bash coproc of the main shell: its pid and file
# descriptors are globals, changed only by the functions here, which no
# caller runs in a subshell, so a restart is never lost with one. Requests
# are strictly one at a time: each call reads its reply before it returns.
#
# When:    during the boot smoke test, for each screendump compared.
# How:     sourced; runs its compare steps in the dev container.
# Started: on-audit/boot-smoke/display-screendumps.sh.
#
# Globals it sets: smoke_opened, and _SMOKE_COMPARER_ (the coproc's name and
# the _SMOKE_COMPARER_PID of its process).
#
# Guides: languages/BASH

# Instance's library, whose steps run the comparisons; a seam for the tests.
readonly SMOKE_INSTANCE_LIB="${SMOKE_INSTANCE_LIB:-${BASH_SOURCE[0]%/*}/../../lib/instance/instance.bash}"
# shellcheck source=scripts/lib/instance/instance.bash
source "${SMOKE_INSTANCE_LIB}"

readonly _SMOKE_COMPARER_PYTHON="/opt/solibre-python/bin/python"
# The seconds a request may wait for its reply, and the tenths of a second the
# comparer's end may take once its input is closed, before it is killed.
readonly _SMOKE_COMPARER_REPLY_SECONDS=60
readonly _SMOKE_COMPARER_END_TENTHS=50

smoke_opened=""

#######################################
# Opens the checkout's instance, if this shell has not: the comparisons are
# steps of kind compare in it, which see the repository read-only, the tree's
# build/smoke/scratch at /scratch, and have no network (two-instances R36).
# Globals:
#   smoke_opened
# Returns:
#   Instance's status when it can't be opened.
#######################################
smoke::open_instance() {
  [[ -z "${smoke_opened}" ]] || return 0
  instance::open command || return
  smoke_opened=1
}

#######################################
# Ends the run of the instance this shell opened, if it did; the run's cleanup
# does it too, so a second end is no harm.
# Globals:
#   smoke_opened
#######################################
smoke::close_instance() {
  if [[ -n "${smoke_opened}" ]]; then
    instance::close
    smoke_opened=""
  fi
}

#######################################
# Starts the comparer if none runs, after opening the instance. The step ends
# when its input does.
# Globals:
#   _SMOKE_COMPARER_
#   _SMOKE_COMPARER_PID
# Returns:
#   Instance's status when it can't be opened.
#######################################
smoke::comparer_open() {
  [[ -z "${_SMOKE_COMPARER_PID:-}" ]] || return 0
  smoke::open_instance || return
  # Registered after the instance's close, so it runs first: the run's end
  # would otherwise kill the step before it can end on its own.
  if [[ -z "${_SMOKE_COMPARER_REGISTERED:-}" ]]; then
    cleanup_call smoke::comparer_close
    # A write to a comparer that has ended must fail, not stop this shell.
    cleanup_ignore_pipe
    _SMOKE_COMPARER_REGISTERED=1
  fi
  coproc _SMOKE_COMPARER {
    instance::step compare --stdin -- "${_SMOKE_COMPARER_PYTHON}" \
      -m tools.imagecmp serve
  }
}

#######################################
# Ends the comparer without waiting for it: closes its descriptors and kills
# what runs it, so the next call starts another. After a failure it may run on
# in the instance until the run ends (smoke-speed R4).
# Globals:
#   _SMOKE_COMPARER_
#   _SMOKE_COMPARER_PID
#######################################
_smoke_comparer::drop() {
  local pid="${_SMOKE_COMPARER_PID:-}" reading="${_SMOKE_COMPARER[0]:-}"
  local writing="${_SMOKE_COMPARER[1]:-}"
  [[ -n "${pid}" ]] || return 0
  [[ -z "${writing}" ]] || exec {writing}>&-
  [[ -z "${reading}" ]] || exec {reading}<&-
  pkill -P "${pid}" 2>/dev/null || true
  kill "${pid}" 2>/dev/null || true
  wait "${pid}" 2>/dev/null || true
}

#######################################
# Prints a comparer failure (smoke-speed R7) and ends the comparer.
# Arguments:
#   What went wrong: "no reply within 60 s" or "ended".
# Outputs:
#   The failure's line, on standard error.
#######################################
_smoke_comparer::fail() {
  printf 'smoke test: image comparer: %s\n' "$1" >&2
  _smoke_comparer::drop
}

#######################################
# Sends one request to the comparer and reads its reply, starting a comparer
# first if none runs.
# Globals:
#   _SMOKE_COMPARER_
# Arguments:
#   The words of the image tool's command line.
# Outputs:
#   On a comparer failure, its line on standard error.
# Returns:
#   The reply's status: 0, 1 or 2; 3 on a comparer failure, which no
#   comparison that expects a mismatch may take for one (R7).
#######################################
smoke::comparer_call() {
  local reply="" status=0 IFS=' '
  smoke::comparer_open || return 3
  # The write is no subshell: bash closes a coproc's descriptors in those.
  { printf '%s\n' "$*"; } 1>&"${_SMOKE_COMPARER[1]}" 2>/dev/null || status=$?
  if ((status != 0)); then
    _smoke_comparer::fail ended
    return 3
  fi
  read -r -t "${_SMOKE_COMPARER_REPLY_SECONDS}" -u "${_SMOKE_COMPARER[0]}" \
    reply || status=$?
  if ((status > 128)); then
    _smoke_comparer::fail "no reply within ${_SMOKE_COMPARER_REPLY_SECONDS} s"
    return 3
  elif ((status != 0)) || [[ ! "${reply}" =~ ^[0-9]+$ ]]; then
    _smoke_comparer::fail ended
    return 3
  fi
  return "${reply}"
}

#######################################
# Ends the comparer: closes its input, waits up to 5 s for the step to end,
# then kills the host's docker exec. Safe to call twice.
# Globals:
#   _SMOKE_COMPARER_
#   _SMOKE_COMPARER_PID
#######################################
smoke::comparer_close() {
  local pid="${_SMOKE_COMPARER_PID:-}" writing="${_SMOKE_COMPARER[1]:-}"
  local waited
  [[ -n "${pid}" ]] || return 0
  [[ -z "${writing}" ]] || exec {writing}>&-
  for ((waited = 0; waited < _SMOKE_COMPARER_END_TENTHS; waited++)); do
    kill -0 "${pid}" 2>/dev/null || break
    sleep 0.1
  done
  _smoke_comparer::drop
}
