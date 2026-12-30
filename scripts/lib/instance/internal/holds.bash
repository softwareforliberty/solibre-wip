# shellcheck shell=bash
#
# Holds (two-instances design, State and concurrency): the one place that
# decides who may use a fixed folder, a container or an image build. A hold is
# a record file, <lock dir>/<name>/<run id>.<mode>, holding
# "<script> <pid> <start time>"; a holder whose pid and start time no longer
# match a process has let go (R16), and whoever finds its record reaps it.
#
# Every check of the records, the writing or removal of one and every reap runs
# under a kernel file lock (flock(2)) on <lock dir>/<name>.lock, taken by a
# short-lived Perl helper that runs the operation below and then ends, so the
# kernel drops the lock when its holder dies and nothing is left to reap, and
# two takers never both act on one dead holder.
#
# The file is sourced for the _instance:: functions, and run, as
#   bash holds.bash take|reap|drop <args>
# by that helper, for the operations.
#
# Guides: languages/BASH

# The seconds between two looks at a hold that is busy.
readonly _INSTANCE_POLL="${SOLIBRE_HOLD_POLL:-1}"

# The holds this shell took, as "<name>:<mode>".
declare -a _INSTANCE_HOLDS=()

#######################################
# Ends a run in a container with the sandbox's end-run, which removes the
# run's scratch folders. A failure changes no status; when the container still
# runs, it is said as shared-store R6 words it, since what stays is a folder in
# a long-lived container.
# Arguments:
#   The container, the sandbox's path in it, the run's id.
#######################################
_instance::end_run_in() {
  local state
  docker exec "$1" "$2" end-run "$3" >/dev/null 2>&1 && return 0
  state="$(docker container inspect \
    --format '{{.State.Running}} {{.Config.Image}}' "$1" 2>/dev/null || true)"
  [[ "${state}" == true* ]] || return 0
  printf 'cleanup: could not remove the scratch folders of run %s in %s\n' \
    "$3" "$1" >&2
}

# Prints the id this shell's holds are keyed by.
_instance::hold_id() {
  printf '%s\n' "${INSTANCE_HOLD_ID:?}"
}

# Prints a process's start time, one space between its words, or nothing when
# there is no such process. A trailing space never makes two times differ.
# Arguments:
#   The pid.
_instance::proc_start() {
  ps -o lstart= -p "$1" 2>/dev/null | tr -s ' ' | sed -e 's/^ //' -e 's/ $//'
}

# Succeeds when the process a hold names is still running: its pid has the
# start time the record has.
# Arguments:
#   The pid, the start time.
_instance::holder_alive() {
  local now
  now="$(_instance::proc_start "$1")"
  [[ -n "${now}" && "${now}" == "$2" ]]
}

# Prints where a hold's records are: the machine's, for what Docker's names
# make machine-wide, or this checkout's git dir, for the rest, which
# _instance::set_context keeps in _INSTANCE_LOCK_DIR so it asks git once.
# Arguments:
#   The hold's name.
_instance::lock_dir() {
  case "$1" in
    shared | seed-build | seeds | image)
      printf '%s/%s\n' "${XDG_STATE_HOME:-${HOME}/.local/state}" "${NAME_PREFIX}"
      ;;
    *)
      if [[ -n "${_INSTANCE_LOCK_DIR:-}" ]]; then
        printf '%s\n' "${_INSTANCE_LOCK_DIR}"
      else
        printf '%s/solibre-instance\n' \
          "$(git -C "${INSTANCE_ROOT:?}" rev-parse --absolute-git-dir)"
      fi
      ;;
  esac
}

# Prints the container whose runs a hold's holders had: the shared one for a
# machine hold, the checkout's for the rest.
# Arguments:
#   The hold's name.
_instance::hold_container() {
  case "$1" in
    shared | seed-build | seeds | image) printf '%s\n' "${SHARED_CONTAINER}" ;;
    *) printf '%s\n' "${INSTANCE_CONTAINER:-}" ;;
  esac
}

# Prints the place of a hold in State's hold order: the checkout's container,
# then a run's folders and views, then the machine's shared, seed-build, seeds
# and image.
# Arguments:
#   The hold's name.
_instance::hold_rank() {
  case "$1" in
    container) printf '0\n' ;;
    shared) printf '2\n' ;;
    seed-build) printf '3\n' ;;
    seeds) printf '4\n' ;;
    image) printf '5\n' ;;
    *) printf '1\n' ;;
  esac
}

# Fails, saying why, when this shell holds something later in the order than
# the hold asked for, which no run may wait for (State's hold order).
# Arguments:
#   The hold's name.
_instance::check_order() {
  local held want
  want="$(_instance::hold_rank "$1")"
  for held in ${_INSTANCE_HOLDS[@]+"${_INSTANCE_HOLDS[@]}"}; do
    if (($(_instance::hold_rank "${held%%:*}") > want)); then
      instance::err "cannot take the $1 hold while holding ${held%%:*}"
      return 1
    fi
  done
}

#######################################
# Runs one operation of this file under the lock of a hold's name, by a Perl
# helper that takes the flock, runs bash on the operation and ends with its
# status.
# Globals:
#   BASH, INSTANCE_CONTAINER, SHARED_CONTAINER
# Arguments:
#   The hold's name, then the operation and its arguments.
# Outputs:
#   What the operation prints.
# Returns:
#   The operation's status; 125 when the lock can't be taken.
#######################################
_instance::locked() {
  local name="$1" lockdir
  shift
  lockdir="$(_instance::lock_dir "${name}")"
  mkdir -p -- "${lockdir}/${name}" || return 125
  INSTANCE_REAP_CONTAINER="$(_instance::hold_container "${name}")" \
  INSTANCE_SANDBOX="${_INSTANCE_SANDBOX}" \
    perl -MFcntl=:flock -e '
      open(my $lock, ">>", shift @ARGV) or exit 125;
      flock($lock, LOCK_EX) or exit 125;
      my $status = system(@ARGV);
      exit($status == -1 ? 125 : ($status & 127 ? 128 + ($status & 127) : $status >> 8));
    ' "${lockdir}/${name}.lock" "${BASH}" \
    "${_INSTANCE_LIB}/internal/holds.bash" "$@" "${lockdir}/${name}"
}

#######################################
# Takes a hold, waiting for the holders that conflict with it: an exclusive
# one for every other holder, a shared one for the exclusive ones. Prints
# R16's line once while it waits. A holder whose process is gone has let go,
# and is reaped by the operation.
# Globals:
#   INSTANCE_HOLD_ID, _INSTANCE_HOLDS (set)
# Arguments:
#   The hold's name, its mode (shared or exclusive), what it is for, as R16
#   says it: a folder's path, a container's name, seed tree <commit> and so
#   on.
# Returns:
#   0 once held; 1 when the order forbids it or the lock can't be taken.
#######################################
_instance::hold() {
  local name="$1" mode="$2" what="$3" out status said='' script pid
  _instance::check_order "${name}" || return 1
  while :; do
    status=0
    out="$(_instance::take_once "${name}" "${mode}")" || status=$?
    case "${status}" in
      0)
        _INSTANCE_HOLDS+=("${name}:${mode}")
        [[ -z "${said}" ]] || _instance::item_end 0
        return 0
        ;;
      3)
        read -r script pid <<<"${out}"
        if [[ -z "${said}" ]]; then
          printf 'waiting for %s: in use by %s (pid %s)\n' "${what}" \
            "${script}" "${pid}" >&2
          said=1
          _instance::log_name wait '' "${what}" held by "${script}" \
            pid "${pid}"
          _instance::item_begin "${_INSTANCE_LOG_NAME}"
        fi
        sleep "${_INSTANCE_POLL}"
        ;;
      *)
        [[ -z "${said}" ]] || _instance::item_end 1
        instance::err "cannot take the ${name} hold"
        return 1
        ;;
    esac
  done
}

# Tries a hold's take once, for this shell. Prints, when the hold is busy,
# "<script> <pid>" of a holder in the way.
# Arguments:
#   The hold's name, its mode.
# Returns:
#   0 when taken, 3 when busy, another status when the lock can't be taken.
_instance::take_once() {
  _instance::locked "$1" take "$2" \
    "$(_instance::hold_id)" "${0##*/}" "$$" "$(_instance::proc_start "$$")"
}

#######################################
# Takes a hold only if no holder is in its way now, for work that is worth
# doing only without a wait (instance::copy_view).
# Globals:
#   INSTANCE_HOLD_ID, _INSTANCE_HOLDS (set)
# Arguments:
#   The hold's name, its mode.
# Returns:
#   0 once held; 3 when busy; 1 when the order forbids it or the lock can't
#   be taken.
#######################################
_instance::try_hold() {
  local status=0
  _instance::check_order "$1" || return 1
  _instance::take_once "$1" "$2" >/dev/null || status=$?
  case "${status}" in
    0) _INSTANCE_HOLDS+=("$1:$2") ;;
    3) ;;
    *)
      instance::err "cannot take the $1 hold"
      status=1
      ;;
  esac
  return "${status}"
}

# Drops one hold this shell took.
# Arguments:
#   The hold's name, its mode.
_instance::unhold() {
  local held kept=()
  _instance::locked "$1" drop "$(_instance::hold_id).$2" >/dev/null || true
  for held in ${_INSTANCE_HOLDS[@]+"${_INSTANCE_HOLDS[@]}"}; do
    [[ "${held}" == "$1:$2" ]] || kept+=("${held}")
  done
  _INSTANCE_HOLDS=(${kept[@]+"${kept[@]}"})
}

# Succeeds when this shell holds the hold, in any mode. Arguments: the name.
_instance::holding() {
  local held
  for held in ${_INSTANCE_HOLDS[@]+"${_INSTANCE_HOLDS[@]}"}; do
    [[ "${held%%:*}" != "$1" ]] || return 0
  done
  return 1
}

# Drops every hold this shell took, the latest first.
_instance::release_holds() {
  local held
  while ((${#_INSTANCE_HOLDS[@]} > 0)); do
    held="${_INSTANCE_HOLDS[${#_INSTANCE_HOLDS[@]} - 1]}"
    _instance::unhold "${held%%:*}" "${held#*:}"
  done
}

#######################################
# Reaps every dead holder of every hold in the lock dirs of this context and
# of the machine, so a killed run's steps, records, cgroups and folders go at
# the next command, not only when another run contends for its names. A hold
# whose folder has no records has no holder to reap, so its lock isn't taken:
# every command runs this, and most find every folder empty.
#######################################
_instance::reap_dead() {
  local name dir records
  for name in container gate only audit check-all base scratch-checkout \
    scratch-gate scratch-audit scratch-check-all scratch-base mutants mutants-2 \
    reports shared seed-build seeds image; do
    dir="$(_instance::lock_dir "${name}")/${name}"
    records=("${dir}"/*)
    [[ -e "${records[0]}" ]] || continue
    _instance::locked "${name}" reap >/dev/null || true
  done
}

#######################################
# The operations the lock helper runs, each with the hold's folder as its last
# argument.
#######################################

# Ends a dead run: every process of its steps, in the container its record
# was taken for, and so its records, cgroups and folders.
# Arguments:
#   The run's id.
_instance::holds_end_run() {
  [[ -z "${INSTANCE_REAP_CONTAINER:-}" ]] && return 0
  _instance::end_run_in "${INSTANCE_REAP_CONTAINER}" "${INSTANCE_SANDBOX}" "$1"
}

# Reads the records of a hold's folder and removes each dead holder's, ending
# its run. Prints the script and pid of a live holder that conflicts with a
# hold of the mode given and returns 3 for it; 0 when none does.
# Arguments:
#   The mode asked for ("none" to only reap), the asker's run id, the folder.
_instance::holds_scan() {
  local mode="$1" run="$2" dir="$3" record base other_run other_mode
  local script pid start busy=''
  for record in "${dir}"/*; do
    [[ -e "${record}" ]] || continue
    base="${record##*/}"
    other_run="${base%.*}"
    other_mode="${base##*.}"
    if ! read -r script pid start <"${record}" 2>/dev/null \
      || ! _instance::holder_alive "${pid}" "${start}"; then
      _instance::holds_end_run "${other_run}"
      rm -f -- "${record}"
      continue
    fi
    [[ "${other_run}" != "${run}" ]] || continue
    if [[ "${mode}" == exclusive || ("${mode}" == shared &&
      "${other_mode}" == exclusive) ]]; then
      busy="${script} ${pid}"
    fi
  done
  [[ -n "${busy}" ]] || return 0
  printf '%s\n' "${busy}"
  return 3
}

# Takes the hold if no live holder conflicts: writes the asker's record.
# Arguments:
#   The mode, the run's id, the script, the pid, the start time, the folder.
_instance::holds_take() {
  local mode="$1" run="$2" script="$3" pid="$4" start="$5" dir="$6"
  local status=0
  _instance::holds_scan "${mode}" "${run}" "${dir}" || status=$?
  ((status == 0)) || return "${status}"
  printf '%s %s %s\n' "${script}" "${pid}" "${start}" >"${dir}/${run}.${mode}"
}

# Reaps the dead holders of a hold's folder. Arguments: the folder.
_instance::holds_reap() {
  _instance::holds_scan none none "$1" || true
}

# Removes one record of a hold's folder. Arguments: the record's name, the
# folder.
_instance::holds_drop() {
  rm -f -- "$2/$1"
}

# Runs the operation the helper was given. Arguments: the operation and its
# arguments, the folder last.
_instance::holds_main() {
  case "$1" in
    take) shift && _instance::holds_take "$@" ;;
    reap) shift && _instance::holds_reap "$@" ;;
    drop) shift && _instance::holds_drop "$@" ;;
    *) return 2 ;;
  esac
}

# Not run when instance.bash sources this file.
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  _instance::holds_main "$@"
fi
