# shellcheck shell=bash
# shellcheck disable=SC2034 # The globals are read by instance.bash.
#
# Runs (two-instances design, flows 3, 5 and 6): what a script that opens an
# instance holds and has made for it: the context it runs in, the folders of
# the work volume a run holds and empties (R26), the view a gate copy or a
# child worktree sees the build tree through, a gate copy's files, and the Run
# handle a command it starts joins.
#
# Guides: languages/BASH

# The separators of the Run handle's fields and of its vendor pairs: ASCII's
# unit and record separators, which no name holds.
readonly _INSTANCE_FIELD=$'\x1f'
readonly _INSTANCE_ITEM=$'\x1e'

# The options that give a run's cgroup its CPU weight: empty, or --weight and
# the number of SOLIBRE_RUN_WEIGHT (gate-speed-3 R22).
_INSTANCE_WEIGHT=()

#######################################
# Sets _INSTANCE_WEIGHT from SOLIBRE_RUN_WEIGHT: empty when the variable is
# not set, so a run keeps the default weight (R23), else --weight and its
# value, which must be a whole number from 1 to 10000. Every call of the setup
# that may make a run's cgroup passes it.
# Globals:
#   SOLIBRE_RUN_WEIGHT, _INSTANCE_WEIGHT (set)
# Returns:
#   1, with a message, for any other value.
#######################################
_instance::weight_words() {
  _INSTANCE_WEIGHT=()
  [[ -n "${SOLIBRE_RUN_WEIGHT+set}" ]] || return 0
  if [[ ! "${SOLIBRE_RUN_WEIGHT}" =~ ^([1-9][0-9]{0,3}|10000)$ ]]; then
    printf 'instance: %s\n' \
      'SOLIBRE_RUN_WEIGHT must be a whole number from 1 to 10000' >&2
    return 1
  fi
  _INSTANCE_WEIGHT=(--weight "${SOLIBRE_RUN_WEIGHT}")
}

#######################################
# Sets the weight of this run's cgroup in the checkout's container, as the
# audit asks around a timed check (R32).
# Globals:
#   INSTANCE_CONTAINER, INSTANCE_RUN
# Arguments:
#   The weight.
# Returns:
#   The setup's status.
#######################################
_instance::run_weight() {
  docker exec "${INSTANCE_CONTAINER}" "${_INSTANCE_SANDBOX}" weight \
    --run "${INSTANCE_RUN}" "$1"
}

#######################################
# Sets the context of the current folder (Docker names' instance_context): the
# checkout's root, name and container, the kind of tree and its folder, and
# the view and the tree argument its steps get. A gate copy's files reach
# the container by _instance::receive, so its tree argument is set by whoever
# makes the folder they land in.
# Globals:
#   INSTANCE_ROOT, INSTANCE_NAME, INSTANCE_KIND, INSTANCE_TREE,
#   INSTANCE_TREE_DIR, INSTANCE_CONTAINER, INSTANCE_VIEW, INSTANCE_TREE_ARG,
#   _INSTANCE_LOCK_DIR (set)
# Returns:
#   1 when the folder has no context.
#######################################
_instance::set_context() {
  local -a ctx
  mapfile -t ctx < <(instance_context "${PWD}")
  if ((${#ctx[@]} != 4)); then
    instance::err "no instance for ${PWD}"
    return 1
  fi
  INSTANCE_ROOT="${ctx[0]}" INSTANCE_NAME="${ctx[1]}"
  INSTANCE_KIND="${ctx[2]}" INSTANCE_TREE="${ctx[3]}"
  INSTANCE_CONTAINER="$(instance_container "${INSTANCE_NAME}")"
  _INSTANCE_LOCK_DIR=''
  _INSTANCE_LOCK_DIR="$(_instance::lock_dir container)" || return
  INSTANCE_VIEW='' INSTANCE_TREE_ARG=checkout
  INSTANCE_TREE_DIR="${INSTANCE_TREE}"
  INSTANCE_RUN_DIR="${CLEANUP_DIR:-}"
  case "${INSTANCE_KIND}" in
    # A gate copy's commands that are not its run see a view of their own
    # (scripts/on-commit/lib/run.bash exports INSTANCE_SIDE_RUN for --only and rules-bite), so
    # nothing they build reaches the view the next run may reuse.
    gate)
      INSTANCE_VIEW=gate
      [[ -z "${INSTANCE_SIDE_RUN:-}" ]] || INSTANCE_VIEW=only
      ;;
    audit | check-all | base)
      INSTANCE_VIEW="${INSTANCE_KIND}"
      INSTANCE_TREE_ARG="child:${INSTANCE_TREE}"
      INSTANCE_TREE_DIR="${INSTANCE_ROOT}/${INSTANCE_TREE}"
      ;;
    *) ;;
  esac
}

# Prints the work volume folder a hold's name stands for. Arguments: the name.
_instance::hold_folder() {
  case "$1" in
    scratch-*) printf 'scratch/%s\n' "${1#scratch-}" ;;
    *) printf '%s\n' "$1" ;;
  esac
}

# Prints, one a line, the holds a run of this context takes (R26), exclusively:
# its own folders and its kind's scratch folder, and with --audit also the
# audit's mutants/, mutants-2/ and reports/. A gate copy's cppcheck/ goes with
# its gate/. A side run (--only, rules-bite) holds the only/ view too, for the
# whole run: its steps join the run and take no hold of their own, so without
# it a gate copy's cleanup (empty-view) could empty the view under a build.
# Globals:
#   INSTANCE_KIND, INSTANCE_VIEW
# Arguments:
#   audit, to hold the audit's folders too, or nothing.
_instance::run_holds() {
  case "${INSTANCE_KIND}" in
    checkout) printf '%s\n' scratch-checkout ;;
    *) printf '%s\n' "${INSTANCE_KIND}" "scratch-${INSTANCE_KIND}" ;;
  esac
  [[ "${INSTANCE_VIEW}" != only ]] || printf '%s\n' only
  [[ "${1:-}" != audit ]] || printf '%s\n' mutants mutants-2 reports
}

# Runs a command of the sandbox's setup in the checkout's container. Arguments:
# its command and options.
_instance::setup() {
  local status=0 started="${SECONDS}"
  docker exec "${INSTANCE_CONTAINER}" "${_INSTANCE_SANDBOX}" "$@" || status=$?
  # The sandbox's own commands, which its step log does not hold.
  _instance::log_note "sandbox $*: exit ${status} after" \
    "$((SECONDS - started)) s in ${INSTANCE_CONTAINER}"
  return "${status}"
}

# Prints a note line of the script's log (script-log.sh), when the script
# printed a start line; a test that sources this file has none.
_instance::log_note() {
  if declare -F script_log_note >/dev/null; then
    script_log_note "$@"
  fi
}

# Empties a folder of the work volume, which the setup makes if it is missing
# (R26). Arguments: the folder, relative to the volume.
_instance::empty_folder() {
  _instance::setup empty "/work/$1"
}

#######################################
# Takes the holds of a run, exclusively, and empties each folder it uses, but
# for the build tree, which is never emptied or held, and cppcheck/, which is
# kept (R26). In a gate copy or child worktree the view is mounted afresh,
# with its folder emptied by it, but kept as the last run left it when
# INSTANCE_KEEP_VIEW is set (take_checkout_times, scripts/on-commit/lib/run.bash,
# and take_audit_view_times, scripts/lib/checkout-times.sh).
# Globals:
#   INSTANCE_VIEW, INSTANCE_KEEP_VIEW (optional)
# Arguments:
#   audit, for the audit's folders too, or nothing.
#######################################
_instance::open_folders() {
  local name
  while read -r name; do
    _instance::hold "${name}" exclusive "/work/$(_instance::hold_folder "${name}")" \
      || return 1
  done < <(_instance::run_holds "$@")
  while read -r name; do
    case "${name}" in
      gate | only | audit | check-all | base) ;;
      *) _instance::empty_folder "$(_instance::hold_folder "${name}")" || return 1 ;;
    esac
  done < <(_instance::run_holds "$@")
  [[ -z "${INSTANCE_VIEW}" ]] \
    || _instance::setup open-view \
      ${INSTANCE_KEEP_VIEW:+--reuse} "${INSTANCE_VIEW}"
}

#######################################
# Starts the run's view from a copy of another (instance::copy_view). The
# other view's hold is taken shared, and only if free now: a gate copy's run
# holds its view for the whole run, and an audit waiting for one would only
# lose the time it means to save.
# Globals:
#   INSTANCE_VIEW
# Arguments:
#   The view to copy, then the check and its arguments.
#######################################
_instance::copy_view() {
  local from="$1" status=0
  shift
  [[ -n "${INSTANCE_VIEW}" && "${from}" != "${INSTANCE_VIEW}" ]] || return 1
  _instance::try_hold "${from}" shared || return
  if "$@"; then
    _instance::setup copy-view "${from}" "${INSTANCE_VIEW}" || status=$?
  else
    status=3
  fi
  _instance::unhold "${from}" shared
  return "${status}"
}

#######################################
# Prints, NUL separated, the tracked files of the tree as one tar, with the
# times they have, for a gate copy's files to reach the instance (flow 5). The
# host's tar leaves its own metadata out.
# Globals:
#   INSTANCE_TREE_DIR
#######################################
_instance::tracked_tar() {
  git -C "${INSTANCE_TREE_DIR}" ls-files -z | _instance::tar_files
}

#######################################
# Streams the tree's tracked files into a folder of the work volume's scratch,
# emptied first, by a `receive` step, which is every step's /os after it (flow
# 5). The folder is the tree argument of the steps that follow.
# Arguments:
#   The folder, relative to the volume, under scratch/.
#######################################
_instance::receive() {
  _instance::empty_folder "$1" || return 1
  INSTANCE_TREE_ARG="copy:/work/$1"
  _instance::tracked_tar | instance::step receive --stdin -- tar -x -f - -C /os
}

#######################################
# Gives the context of a gate copy or child worktree the tree a command sees:
# the copy's files, streamed into a scratch folder of the command's own, and
# the view, held shared and mounted when no run has. A child sees its own
# folder through the tree argument already set.
# Globals:
#   INSTANCE_HOLD_ID, INSTANCE_KIND, INSTANCE_VIEW
#######################################
_instance::open_view_for_command() {
  [[ -n "${INSTANCE_VIEW}" ]] || return 0
  _instance::hold "${INSTANCE_VIEW}" shared "/work/${INSTANCE_VIEW}" || return 1
  _instance::setup open-view --keep "${INSTANCE_VIEW}" || return 1
  if [[ "${INSTANCE_KIND}" == gate ]]; then
    _instance::receive "scratch/own/${INSTANCE_HOLD_ID}/os"
  fi
}

#######################################
# Exports the Run handle, SOLIBRE_RUN: one environment value that carries the
# run's id, its context, its container, its image, its seed, its view and
# tree argument, whether its sandbox takes the step log, its vendor folders
# and the run's host folder, so a command started under it joins the run and
# ensures nothing (flow 3).
#######################################
_instance::export_handle() {
  local vendor
  vendor="$(printf '%s'"${_INSTANCE_ITEM}" ${INSTANCE_VENDOR[@]+"${INSTANCE_VENDOR[@]}"})"
  SOLIBRE_RUN="${INSTANCE_RUN}${_INSTANCE_FIELD}${INSTANCE_ROOT}"
  SOLIBRE_RUN+="${_INSTANCE_FIELD}${INSTANCE_NAME}${_INSTANCE_FIELD}${INSTANCE_KIND}"
  SOLIBRE_RUN+="${_INSTANCE_FIELD}${INSTANCE_TREE}${_INSTANCE_FIELD}${INSTANCE_TAG}"
  SOLIBRE_RUN+="${_INSTANCE_FIELD}${INSTANCE_SEED}${_INSTANCE_FIELD}${INSTANCE_VIEW}"
  SOLIBRE_RUN+="${_INSTANCE_FIELD}${INSTANCE_TREE_ARG}${_INSTANCE_FIELD}${INSTANCE_RUN_DIR}"
  SOLIBRE_RUN+="${_INSTANCE_FIELD}${_INSTANCE_SANDBOX_LOGS}"
  SOLIBRE_RUN+="${_INSTANCE_FIELD}${vendor}"
  export SOLIBRE_RUN
}

#######################################
# Takes the state a run exported, for a command started under it: it takes no
# hold and ensures nothing, and its steps are the run's. Its own holds, such
# as the shared instance's, are keyed by its own pid and start time.
# Globals:
#   SOLIBRE_RUN
#######################################
_instance::join() {
  local vendor item
  IFS="${_INSTANCE_FIELD}" read -r INSTANCE_RUN INSTANCE_ROOT INSTANCE_NAME \
    INSTANCE_KIND INSTANCE_TREE INSTANCE_TAG INSTANCE_SEED INSTANCE_VIEW \
    INSTANCE_TREE_ARG INSTANCE_RUN_DIR _INSTANCE_SANDBOX_LOGS vendor \
    <<<"${SOLIBRE_RUN}"
  INSTANCE_H="${INSTANCE_TAG##*:}"
  INSTANCE_CONTAINER="$(instance_container "${INSTANCE_NAME}")"
  _INSTANCE_SANDBOX_LOGS_OF="${INSTANCE_CONTAINER}"
  INSTANCE_TREE_DIR="${INSTANCE_TREE}"
  [[ "${INSTANCE_KIND}" != audit && "${INSTANCE_KIND}" != check-all &&
    "${INSTANCE_KIND}" != base ]] \
    || INSTANCE_TREE_DIR="${INSTANCE_ROOT}/${INSTANCE_TREE}"
  INSTANCE_VENDOR=()
  while IFS= read -r -d "${_INSTANCE_ITEM}" item; do
    INSTANCE_VENDOR+=("${item}")
  done <<<"${vendor}"
  [[ "${INSTANCE_HOLD_ID%%.*}" == "$$" ]] || INSTANCE_HOLD_ID="$$.$(date +%s)"
  _INSTANCE_OWNS_RUN=''
}

#######################################
# Runs one step (flow 4): one `docker exec` of the setup, whose options are
# those of the kind (kinds.bash), the vendor folders of the kinds that see
# them, the run's view and tree, and, in a gate copy, cppcheck/ at
# /os/build/cppcheck (R26). The exit status is the command's, 128 plus the
# number of the signal that ended it, or 125 for a refusal of the sandbox.
# Arguments:
#   The kind, its options (--tty, --stdin, --env <k>=<v>, --tmp
#   <bytes>[,exec], --tidy for the tidy cache in a kind without it), --, then
#   the command.
#######################################
_instance::step() {
  local kind="$1" kind_options pair status=0 tty=''
  local -a exec_flags=() env=() options=() words=() log_words=()
  shift
  while (($# > 0)); do
    case "$1" in
      --tty)
        exec_flags+=(-i -t)
        tty=1
        ;;
      --stdin) exec_flags+=(-i) ;;
      --env)
        env+=(-e "$2")
        shift
        ;;
      --tmp)
        options+=(--tmp "$2")
        shift
        ;;
      --tidy) options+=(--tidy) ;;
      --)
        shift
        break
        ;;
      *)
        instance::err "step: unknown option $1"
        return 2
        ;;
    esac
    shift
  done
  if (($# == 0)); then
    instance::err 'step: no command'
    return 2
  fi
  kind_options="$(_instance::kind_options "${kind}")" || {
    instance::err "step: no step kind ${kind}"
    return 2
  }
  _instance::weight_words || return 1
  # The vendor folders are in the store, once a run, before a step sees them.
  if _instance::kind_has_vendor "${kind}"; then
    _instance::ensure_vendor || return 1
  fi
  mapfile -t words <<<"${kind_options}"
  if _instance::kind_has_vendor "${kind}"; then
    for pair in ${INSTANCE_VENDOR[@]+"${INSTANCE_VENDOR[@]}"}; do
      words+=(--vendor "${pair}")
    done
  fi
  [[ -z "${INSTANCE_VIEW}" ]] || words+=(--view "${INSTANCE_VIEW}")
  if [[ "${INSTANCE_KIND}" == gate && "${kind}" != receive ]]; then
    words+=(--work-bind cppcheck=/os/build/cppcheck)
  fi
  # A container that runs an image from before the step log refuses its
  # options, so its steps run unlogged (R7).
  if _instance::sandbox_logs; then
    _instance::log_clock
    _instance::log_name step "${kind}" "$@"
    log_words=(--log-name "${_INSTANCE_LOG_NAME}" --log-at "${_INSTANCE_LOG_AT}"
      --log-zone "${_INSTANCE_LOG_ZONE}")
  fi
  # The script log's caller and depth (script-log.sh), so a script the step
  # runs says which script ran it, through which step.
  if [[ -n "${SCRIPT_LOG_CALLER:-}" ]]; then
    env+=(-e "SCRIPT_LOG_CALLER=${SCRIPT_LOG_CALLER} on the host, in a ${kind} step"
      -e "SCRIPT_LOG_DEPTH=${SCRIPT_LOG_DEPTH:-1}")
  fi
  [[ -z "${SCRIPT_LOG:-}" ]] || env+=(-e "SCRIPT_LOG=${SCRIPT_LOG}")
  _instance::timer_open "${tty}" "$@"
  # mutation-2, the second lane's kind, is a mutation step to the sandbox,
  # with a work folder of its own (mutation-speed R3).
  docker exec ${exec_flags[@]+"${exec_flags[@]}"} ${env[@]+"${env[@]}"} \
    "${INSTANCE_CONTAINER}" "${_INSTANCE_SANDBOX}" run \
    --run "${INSTANCE_RUN}" ${_INSTANCE_WEIGHT[@]+"${_INSTANCE_WEIGHT[@]}"} \
    --kind "${kind%-2}" --tree "${INSTANCE_TREE_ARG}" \
    "${words[@]}" ${options[@]+"${options[@]}"} \
    ${log_words[@]+"${log_words[@]}"} -- "$@" || status=$?
  _instance::timer_close "${status}"
  return "${status}"
}

#######################################
# Ends the run this shell started: every process of its steps, with the
# records, cgroups and folders the setup keeps for it, and its scratch folder
# of its own.
# Globals:
#   INSTANCE_CONTAINER, INSTANCE_RUN, _INSTANCE_OWNS_RUN
#######################################
_instance::end_run() {
  if [[ -n "${_INSTANCE_OWNS_RUN}" && -n "${INSTANCE_CONTAINER}" ]]; then
    _instance::end_run_in "${INSTANCE_CONTAINER}" "${_INSTANCE_SANDBOX}" \
      "${INSTANCE_RUN}"
  fi
  [[ -n "${_INSTANCE_SHARED_USED}" ]] || return 0
  # What this shell ran in the shared container is its own cgroup's, and its
  # shared scratch folders go with it.
  _instance::end_run_in "${SHARED_CONTAINER}" "${_INSTANCE_SANDBOX}" \
    "${INSTANCE_HOLD_ID}"
  _INSTANCE_SHARED_USED=''
}

# Prints the id of the context's dev image, which keys the unit tests' pass
# records.
_instance::image_id() {
  docker image inspect --format '{{.Id}}' "${INSTANCE_TAG:?}"
}

#######################################
# Removes the checkout's instance, or, in a child worktree, empties its folder
# of its parent's work volume and removes nothing on Docker (R30). A container
# or volume of another folder is left, with R2's line, and nothing changes.
# Globals:
#   INSTANCE_CONTAINER, INSTANCE_KIND, INSTANCE_NAME, INSTANCE_VIEW
# Returns:
#   1 when R2 refuses.
#######################################
_instance::remove() {
  case "${INSTANCE_KIND}" in
    checkout)
      _instance::check_belongs || return 1
      _instance::remove_checkout "${INSTANCE_NAME}"
      ;;
    audit | check-all | base) _instance::empty_view ;;
    *) ;;
  esac
}

# Empties the context's view in its checkout's work volume, when the container
# runs, once no run or command uses it: it takes the view's hold exclusively
# first, with R16's wait line, so it never empties the upper of a view another
# gate copy's run has mounted. The gate and audit views are left as they are:
# the next gate copy's or audit's run reuses its view, or empties it as it
# opens it (scripts/on-commit/lib/run.bash's take_checkout_times,
# scripts/lib/checkout-times.sh's take_audit_view_times). It mounts the view
# afresh, which empties its upper and work folders, rather than empty the upper under a view that stays
# mounted: through such a view, which the next command keeps (open-view
# --keep), every write that copies a folder up fails with EIO. Arguments: none.
_instance::empty_view() {
  local status=0
  case "${INSTANCE_VIEW}" in
    '' | gate | audit) return 0 ;;
    *) ;;
  esac
  [[ "$(_instance::container_state "${INSTANCE_CONTAINER}")" == true* ]] \
    || return 0
  _instance::hold "${INSTANCE_VIEW}" exclusive "/work/${INSTANCE_VIEW}" \
    || return 1
  _instance::setup open-view "${INSTANCE_VIEW}" || status=$?
  _instance::unhold "${INSTANCE_VIEW}" exclusive
  return "${status}"
}

# Prints the vendor folders the steps running in a checkout's container see,
# one a line, and nothing when the container is not running. It opens and
# creates nothing.
# Arguments:
#   The checkout's container.
_instance::vendor_in_use() {
  [[ "$(_instance::container_state "$1")" == true* ]] || return 0
  docker exec "$1" "${_INSTANCE_SANDBOX}" vendor-in-use
}

#######################################
# Prints `df -Pk /` of the context's checkout instance as a plain step when
# its container runs, else of the shared instance's, through the sandbox's
# drop, and ends the run it made for it (R37). It creates nothing.
# Globals:
#   INSTANCE_CONTAINER, INSTANCE_RUN, SHARED_CONTAINER
# Returns:
#   The command's status; 3 when no instance runs.
#######################################
_instance::floor_df() {
  local status=0
  # A container labelled with another folder runs no step of ours (R2).
  if [[ "$(_instance::container_state "${INSTANCE_CONTAINER}")" == true* ]] \
    && _instance::check_belongs 2>/dev/null; then
    _instance::fill_from_container
    INSTANCE_VIEW='' INSTANCE_TREE_ARG=checkout
    _instance::step plain -- df -Pk / || status=$?
    _instance::end_run
    return "${status}"
  fi
  [[ "$(_instance::container_state "${SHARED_CONTAINER}")" == true* ]] \
    || return 3
  docker exec "${SHARED_CONTAINER}" "${_INSTANCE_SANDBOX}" drop \
    --run "${INSTANCE_RUN}" -- df -Pk / || status=$?
  _instance::end_run_in "${SHARED_CONTAINER}" "${_INSTANCE_SANDBOX}" \
    "${INSTANCE_RUN}"
  return "${status}"
}
