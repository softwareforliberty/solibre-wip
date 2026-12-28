# shellcheck shell=bash
#
# Task: lets a long run that holds a heavy slot give other runs a turn
#
# vibes' heavy slots (bin/heavy-slot, hooks/lib/heavy_slots.sh) let one heavy
# run at a time have the machine, and an audit holds its slot from start to
# end: hours, while every commit gate of every other checkout waits behind
# it (heavy-turns R1). Between its parts, at once when a commit gate waits
# (R5) and otherwise at most once every HEAVY_TURN_SECONDS (default 600),
# the audit takes the line of its slot out of the slots' holders file, waits
# long enough for a waiting run to see the free slot and take it, and then
# takes a slot again the way vibes does, waiting while all are held. A
# waiting gate thus runs between two of the audit's parts, and when none
# waits, the audit has lost HEAVY_TURN_GAP_SECONDS (default 7: vibes'
# waiters look every 5 s).
#
# vibes' commit gate writes its live file (.vibes/commit-gate/live, its pid
# on the first line) in the checkout before it waits for a slot, and removes
# it when it ends; a live gate whose pid holds no slot is waiting.
#
# The holders file and its lock are vibes': one "<pid> <what> <checkout>" a
# line, changed only while holding a lock made with mkdir. This changes them
# by the same rules, and counts the slots the way vibes does: VIBES_HEAVY_SLOTS,
# else "builders" in the main checkout's .vibes/capacity.json.
#
# When:    sourced; heavy_turn::maybe runs between an audit's parts.
# How:     source (bash), on the host.
# Used by: scripts/on-audit/audit.bash (between its checks, and between
#          the programs it mutates), and scripts/on-commit/gate.bash in the
#          audit's own gate run, between its slow checks (R6, R7).

# How long, in seconds, a run holds its slot before it gives a turn, and how
# long a turn lasts when nothing takes it.
HEAVY_TURN_SECONDS="${HEAVY_TURN_SECONDS:-600}"
HEAVY_TURN_GAP_SECONDS="${HEAVY_TURN_GAP_SECONDS:-7}"
# How often, in seconds, the run looks for a waiting commit gate: as often as
# vibes' waiters look for a slot.
HEAVY_TURN_LOOK_SECONDS="${HEAVY_TURN_LOOK_SECONDS:-5}"
# The least time, in seconds, between two turns given for a waiting gate, so
# a live file a dead gate left, whose pid another process now has, costs at
# most a turn's gap a minute.
HEAVY_TURN_LEAST_SECONDS="${HEAVY_TURN_LEAST_SECONDS:-60}"
# When the run last looked for a waiting gate.
HEAVY_TURN_LOOKED=""

# Prints when the run holding this slot last had it back, in seconds since
# the epoch, from the slots' folder given: every process of the run shares
# it, the audit and the gate it runs as a child alike (R9). Kept per process,
# the gate's turns never counted for the audit, which gave one at once after
# its gate step, however recently the gate had (2026-12-28). A run with no
# time yet starts it now. Times of runs that have ended are removed.
# Arguments:
#   The slots' folder.
heavy_turn::last() {
  local file="$1/turn.${VIBES_HEAVY_SLOT}" other last
  if ! read -r last 2>/dev/null <"${file}" || [[ ! "${last}" =~ ^[0-9]+$ ]]; then
    for other in "$1"/turn.*; do
      [[ -e "${other}" ]] || continue
      ps -p "${other##*.}" >/dev/null 2>&1 || rm -f -- "${other}"
    done
    last="$(date +%s)"
    printf '%s\n' "${last}" >"${file}"
  fi
  printf '%s\n' "${last}"
}

# Notes, for every process of the run, that it has its slot back now.
heavy_turn::mark() {
  local dir
  dir="$(heavy_turn::dir)" || return 0
  date +%s >"${dir}/turn.${VIBES_HEAVY_SLOT}"
}

# Prints the slots' folder, when this run holds a slot in it; fails when it
# holds none, as when it was started without bin/heavy-slot.
heavy_turn::dir() {
  local dir
  [[ -n "${VIBES_HEAVY_SLOT:-}" ]] || return 1
  dir="$(git rev-parse --path-format=absolute --git-common-dir 2>/dev/null)" \
    || return 1
  dir="${dir}/vibes-heavy-slots"
  grep -q "^${VIBES_HEAVY_SLOT} " "${dir}/holders" 2>/dev/null || return 1
  printf '%s\n' "${dir}"
}

# Prints how many slots there are, as vibes counts them, or 0 when it can't
# tell.
heavy_turn::count() {
  local main
  if [[ "${VIBES_HEAVY_SLOTS:-}" =~ ^[1-9][0-9]*$ ]]; then
    printf '%s\n' "${VIBES_HEAVY_SLOTS}"
    return 0
  fi
  main="$(dirname -- "$(git rev-parse --path-format=absolute \
    --git-common-dir)")/.vibes/capacity.json"
  python3 -I -S -c '
import json, sys
try:
    print(int(json.load(open(sys.argv[1])).get("builders") or 0))
except (OSError, ValueError, TypeError, AttributeError):
    print(0)
' "${main}"
}

# Takes the holders' lock, taking over one older than 30 s, which a process
# that died holding it left (as vibes does).
heavy_turn::lock() {
  local tries=0
  until mkdir -- "$1/lock" 2>/dev/null; do
    tries=$((tries + 1))
    if ((tries > 300)); then
      rmdir -- "$1/lock" 2>/dev/null || true
      tries=0
    fi
    sleep 0.1
  done
}

# Rewrites the holders file, or the queue file when the third argument says
# so, without the processes that have ended, and without the pid given, if
# any. Run with the lock held.
heavy_turn::prune() {
  local dir="$1" drop="${2:-}" file="${3:-holders}" pid rest kept=""
  [[ -f "${dir}/${file}" ]] || return 0
  while read -r pid rest; do
    [[ -n "${pid}" && "${pid}" != "${drop}" ]] || continue
    ps -p "${pid}" >/dev/null 2>&1 || continue
    kept+="${pid} ${rest}"$'\n'
  done <"${dir}/${file}"
  printf '%s' "${kept}" >"${dir}/${file}"
}

# Prints how many live waiters stand ahead of this run in vibes' queue of
# waiters (vibes 2effabf on), putting this run's line at its back first when
# it isn't in it. Run with the lock held, the queue pruned.
# Arguments:
#   The slots' folder, then this run's holder line.
heavy_turn::ahead() {
  local dir="$1" line="$2" place
  place="$(grep -n "^${VIBES_HEAVY_SLOT} " "${dir}/queue" 2>/dev/null \
    | head -n 1 | cut -d : -f 1)"
  if [[ -z "${place}" ]]; then
    printf '%s\n' "${line}" >>"${dir}/queue"
    place="$(wc -l <"${dir}/queue")"
  fi
  printf '%s\n' "$((place - 1))"
}

# Gives up this run's slot for a moment and takes one again, waiting while
# all are held. Taking it back, it joins the back of vibes' queue of
# waiters, as vibes' own runs do (vibes 2effabf on), and takes a free slot
# only when fewer waiters stand ahead of it than slots are free: every gate
# that came while it held the slot goes first. With a vibes that keeps no
# queue, none stands ahead, and the gap lets a waiter poll first. Does
# nothing when the run holds no slot, or vibes' count can't be read.
# Arguments:
#   What gives the turn, for the lines it prints.
heavy_turn::give() {
  local what="$1" dir count line holders ahead began
  dir="$(heavy_turn::dir)" || return 0
  count="$(heavy_turn::count)"
  ((count > 0)) || return 0
  heavy_turn::lock "${dir}"
  line="$(grep "^${VIBES_HEAVY_SLOT} " "${dir}/holders")"
  heavy_turn::prune "${dir}" "${VIBES_HEAVY_SLOT}"
  rmdir -- "${dir}/lock"
  sleep "${HEAVY_TURN_GAP_SECONDS}"
  began="${SECONDS}"
  while :; do
    heavy_turn::lock "${dir}"
    heavy_turn::prune "${dir}"
    heavy_turn::prune "${dir}" '' queue
    holders="$(wc -l <"${dir}/holders")"
    ahead="$(heavy_turn::ahead "${dir}" "${line}")"
    if ((ahead < count - holders)); then
      heavy_turn::prune "${dir}" "${VIBES_HEAVY_SLOT}" queue
      printf '%s\n' "${line}" >>"${dir}/holders"
      rmdir -- "${dir}/lock"
      break
    fi
    rmdir -- "${dir}/lock"
    sleep 1
  done
  if ((SECONDS - began > 0)); then
    printf '%s had its heavy slot back after %d s of other runs\n' \
      "${what}" "$((SECONDS - began))" >&2
  fi
}

# Returns 0 when a commit gate in a checkout of this repository is live and
# holds no slot: it waits for one (heavy-turns R5).
heavy_turn::gate_waits() {
  local dir path pid
  dir="$(heavy_turn::dir)" || return 1
  while read -r path; do
    [[ -f "${path}/.vibes/commit-gate/live" ]] || continue
    read -r pid <"${path}/.vibes/commit-gate/live" || continue
    [[ "${pid}" =~ ^[0-9]+$ ]] || continue
    ps -p "${pid}" >/dev/null 2>&1 || continue
    grep -q "^${pid} " "${dir}/holders" 2>/dev/null || return 0
  done < <(git worktree list --porcelain 2>/dev/null | sed -n 's/^worktree //p')
  return 1
}

# Returns 0 when this run has held its slot for HEAVY_TURN_SECONDS or more,
# or HEAVY_TURN_LEAST_SECONDS and a commit gate waits for one, looked for at
# most once every HEAVY_TURN_LOOK_SECONDS. A run that holds no slot is never
# due.
heavy_turn::due() {
  local dir held
  dir="$(heavy_turn::dir)" || return 1
  held=$(($(date +%s) - $(heavy_turn::last "${dir}")))
  ((held >= HEAVY_TURN_SECONDS)) && return 0
  ((held >= HEAVY_TURN_LEAST_SECONDS)) || return 1
  [[ -z "${HEAVY_TURN_LOOKED}" ]] \
    || ((SECONDS - HEAVY_TURN_LOOKED >= HEAVY_TURN_LOOK_SECONDS)) || return 1
  HEAVY_TURN_LOOKED="${SECONDS}"
  heavy_turn::gate_waits
}

# Gives a turn when one is due, unless the run's work left is expected to
# take less than HEAVY_TURN_SECONDS (R10): a turn costs the run every gate
# that waits, five to 48 minutes each, and audits gave them before as
# little as a minute of checks left (2026-12-28). A waiting gate then has
# the slot when the run ends, sooner than a turn's.
# Arguments:
#   What gives the turn, for the lines it prints; then, optionally, the
#   seconds the run's work left is expected to take.
heavy_turn::maybe() {
  if [[ "${2:-}" =~ ^[0-9]+$ ]] && (($2 < HEAVY_TURN_SECONDS)); then
    return 0
  fi
  heavy_turn::due || return 0
  heavy_turn::give "$1"
  heavy_turn::mark
}

# Runs the lanes' pids given until they all end, giving a turn whenever one
# is due once every lane has parked between two programs or ended. A lane
# parks by heavy_turn::park, before each program.
# Arguments:
#   The folder the lanes and this share, what gives the turn, then the
#   lanes' pids, the n-th being lane n-1.
heavy_turn::between_lanes() {
  local dir="$1" what="$2" lane alive
  shift 2
  local pids=("$@")
  while :; do
    alive=0
    for lane in "${!pids[@]}"; do
      ! kill -0 "${pids[lane]}" 2>/dev/null || alive=1
    done
    ((alive)) || return 0
    if heavy_turn::due; then
      mkdir -p -- "${dir}/pause"
      for lane in "${!pids[@]}"; do
        until [[ -e "${dir}/pause/${lane}" ]] \
          || ! kill -0 "${pids[lane]}" 2>/dev/null; do
          sleep 1
        done
      done
      heavy_turn::give "${what}"
      heavy_turn::mark
      rm -rf -- "${dir}/pause"
    fi
    sleep 1
  done
}

# Waits, before a lane's next program, while a turn is being given. A lane
# marks itself parked and looks again after each second, so a mark always
# means it will not start a program before the turn ends.
# Arguments:
#   The folder heavy_turn::between_lanes was given, and the lane's number.
heavy_turn::park() {
  while [[ -d "$1/pause" ]]; do
    : 2>/dev/null >"$1/pause/$2" || true
    sleep 1
  done
}
