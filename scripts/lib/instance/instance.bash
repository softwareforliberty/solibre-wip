# shellcheck shell=bash
# shellcheck disable=SC2034 # The globals are read by internal/ and by callers.
#
# Instance (two-instances design): the host side of the shared instance and of
# each checkout's instance. Every script and make recipe reaches Docker
# through it: it ensures the containers, holds the fixed folders of a run, and
# turns each step into one `docker exec` of the image's step sandbox.
#
# Source it from Bash 4.4 or later. A caller opens an instance, runs steps, and
# the close it registered with cleanup_call ends the run on every exit path.
# Nothing outside this folder reads internal/: the callers and their tests use
# this file and scripts/instance alone.
#
# Guides: languages/BASH

_INSTANCE_LIB="$(cd -- "${BASH_SOURCE[0]%/*}" && pwd)"
INSTANCE_SCRIPTS="$(cd -- "${_INSTANCE_LIB}/../.." && pwd)"
readonly _INSTANCE_LIB INSTANCE_SCRIPTS
# shellcheck source=scripts/lib/docker-names.sh
source "${INSTANCE_SCRIPTS}/lib/docker-names.sh"
# shellcheck source=scripts/lib/remove-what-a-run-made.sh
source "${INSTANCE_SCRIPTS}/lib/remove-what-a-run-made.sh"
# shellcheck source=scripts/lib/step-timing-and-reports.sh
source "${INSTANCE_SCRIPTS}/lib/step-timing-and-reports.sh"
# shellcheck source=scripts/lib/instance/internal/kinds.bash
source "${_INSTANCE_LIB}/internal/kinds.bash"
# shellcheck source=scripts/lib/instance/internal/lifecycle.bash
source "${_INSTANCE_LIB}/internal/lifecycle.bash"
# shellcheck source=scripts/lib/instance/internal/holds.bash
source "${_INSTANCE_LIB}/internal/holds.bash"
# shellcheck source=scripts/lib/instance/internal/shared.bash
source "${_INSTANCE_LIB}/internal/shared.bash"
# shellcheck source=scripts/lib/instance/internal/runs.bash
source "${_INSTANCE_LIB}/internal/runs.bash"
# shellcheck source=scripts/lib/instance/internal/calls.bash
source "${_INSTANCE_LIB}/internal/calls.bash"
# shellcheck source=scripts/lib/instance/internal/vendor.bash
source "${_INSTANCE_LIB}/internal/vendor.bash"
# shellcheck source=scripts/lib/instance/internal/seeds.bash
source "${_INSTANCE_LIB}/internal/seeds.bash"
# shellcheck source=scripts/lib/instance/internal/images.bash
source "${_INSTANCE_LIB}/internal/images.bash"
# shellcheck source=scripts/lib/instance/internal/steplog.bash
source "${_INSTANCE_LIB}/internal/steplog.bash"

# What open sets, for the steps that follow: the context (the checkout's root,
# name and container, the kind of tree and its folder), the image, the seed,
# the run's id, and what the steps see (the view, the tree argument, the vendor
# folders as <package dir>=<folder>).
INSTANCE_ROOT='' INSTANCE_NAME='' INSTANCE_KIND='' INSTANCE_TREE=''
INSTANCE_TREE_DIR='' INSTANCE_CONTAINER='' INSTANCE_TAG='' INSTANCE_H=''
INSTANCE_SEED='' INSTANCE_RUN='' INSTANCE_VIEW='' INSTANCE_RUN_DIR=''
INSTANCE_TREE_ARG=checkout
declare -a INSTANCE_VENDOR=()
# The id this shell's holds are keyed by: its pid and the time it opened.
INSTANCE_HOLD_ID=''
# Whether this shell started the run its steps are in, which close then ends,
# and whether it has registered close.
_INSTANCE_OWNS_RUN=''
_INSTANCE_REGISTERED=''
# The checkout's lock dir, which _instance::set_context asks git for once.
_INSTANCE_LOCK_DIR=''
# Whether this shell has found its run: made one or joined one.
_INSTANCE_OPENED=''

#######################################
# Prints a message on stderr, prefixed with the script's name.
# Arguments:
#   The message.
#######################################
instance::err() {
  printf '%s: %s\n' "${0##*/}" "$*" >&2
  # The end line's reason (script-log.sh), when the script printed a start
  # line; a test that sources this file has none.
  script_log_reason "$*" 2>/dev/null || true
}

# Sets this shell as the owner of a run and finds the context of the folder it
# is in; it also reaps the holders of this checkout and of the machine whose
# process is gone, so a killed run's steps, folders and records go at the next
# command (R16).
_instance::start() {
  # One id for all this shell's holds, however many times it opens.
  [[ "${INSTANCE_HOLD_ID%%.*}" == "$$" ]] || INSTANCE_HOLD_ID="$$.$(date +%s)"
  INSTANCE_RUN="${INSTANCE_HOLD_ID}"
  _instance::set_context || return 1
  _instance::reap_dead
}

# Fills what the steps need once the checkout's instance runs: the image its
# container runs, its seed, its vendor folders.
_instance::fill_from_container() {
  local state
  # Its steps are its run's, which close ends.
  _INSTANCE_OWNS_RUN=1
  state="$(_instance::container_state "${INSTANCE_CONTAINER}")"
  INSTANCE_TAG="${state#* }"
  INSTANCE_H="${INSTANCE_TAG##*:}"
  # What its sandbox takes is asked once here, so no subshell asks again.
  _INSTANCE_SANDBOX_LOGS_OF=''
  _instance::sandbox_logs || true
  INSTANCE_SEED="$(_instance::volume_label "${INSTANCE_CONTAINER}" \
    "${_INSTANCE_SEED_LABEL}")"
  _instance::set_vendor
}

# Opens a command (flow 3): ensures the checkout's instance and, in a gate
# copy, makes a folder of its own for the command with its files; a checkout's
# command needs none, as its steps see the checkout itself. Holds its view
# shared. With --if-running it ensures nothing: it returns 3 unless the
# checkout's own container already runs, whatever image it has.
# Arguments:
#   --if-running, or nothing.
_instance::open_command() {
  if [[ "${1:-}" == --if-running ]]; then
    _instance::open_if_running
    return
  fi
  _instance::ensure_checkout || return 1
  _instance::fill_from_container
  case "${INSTANCE_KIND}" in
    checkout) ;;
    gate)
      _instance::empty_folder "scratch/own/${INSTANCE_HOLD_ID}" || return 1
      _instance::open_view_for_command
      ;;
    *) _instance::open_view_for_command ;;
  esac
}

# Opens the checkout's instance without making anything: its container is
# already running or the status is 3 (R5's write hook never builds an image or
# creates an instance). A copy or child worktree is never one of these.
_instance::open_if_running() {
  local state
  [[ "${INSTANCE_KIND}" == checkout ]] || return 3
  state="$(_instance::container_state "${INSTANCE_CONTAINER}")"
  [[ "${state%% *}" == true ]] || return 3
  _instance::hold container shared "${INSTANCE_CONTAINER}" || return 1
  _instance::fill_from_container
}

# Opens a run (flow 3): ensures the checkout's instance, holds and empties the
# folders the run uses (R26), mounts its view when it is a gate copy's or a
# child worktree's, and streams a gate copy's files in.
# Arguments:
#   --audit, or nothing.
_instance::open_run() {
  local audit=''
  [[ "${1:-}" != --audit ]] || audit=audit
  _instance::ensure_checkout || return 1
  _instance::fill_from_container
  _instance::open_folders "${audit}" || return 1
  [[ "${INSTANCE_KIND}" != gate ]] || _instance::receive scratch/gate/os
}

# Finds this shell's run on its first open: joins the one the Run handle
# names, or starts its own. A later open finds it found already.
# Returns:
#   1 when a run of its own can't be started.
_instance::enter() {
  [[ -z "${_INSTANCE_OPENED}" ]] || return 0
  _INSTANCE_OPENED=1
  if [[ -n "${SOLIBRE_RUN:-}" ]]; then
    _instance::join
  else
    _instance::start
  fi
}

#######################################
# Opens an instance for this shell, in the folder it is in: finds the context,
# ensures the instance, registers the shell as a user of its container, and
# registers close with the cleanup library, which the caller's exit runs. A
# command started under a run joins it from the Run handle in its environment:
# it takes no hold and ensures nothing.
#
#   run [--audit]       a run of the gate or the audit, which holds and empties
#                       its folders (--audit: the audit's too).
#   command [--if-running]
#                       any other command: make targets, scripts/by-hand/run-named-tests.bash, ...
#   shared              the shared instance alone.
#
# Opening a run or command in a shell that already opened the shared
# instance fails: the order of holds is the checkout's first.
# Globals:
#   The INSTANCE_ variables (set), SOLIBRE_RUN (set, exported)
# Returns:
#   0 once open; 3 for command --if-running when nothing runs; 1 when it
#   fails; 2 for a usage error.
#######################################
instance::open() {
  local mode="${1:-}"
  shift || true
  case "${mode}" in
    run | command | shared) ;;
    *)
      instance::err 'usage: instance::open run [--audit]|command [--if-running]|shared'
      return 2
      ;;
  esac
  # shellcheck disable=SC2119 # No suffix: no containers here.
  cleanup_init || return 1
  if [[ -z "${_INSTANCE_REGISTERED}" ]]; then
    cleanup_call instance::close
    _INSTANCE_REGISTERED=1
    _INSTANCE_CLOSE_PID="${BASHPID}"
  fi
  _instance::enter || return 1
  if [[ "${mode}" == shared ]]; then
    _instance::ensure_shared
    return
  fi
  # A command under a run, and a second open of this shell, add nothing but
  # the shared instance.
  [[ -z "${SOLIBRE_RUN:-}" ]] || return 0
  _instance::check_order container || return 1
  "_instance::open_${mode}" "$@" || return
  _instance::export_handle
}

#######################################
# Ends what this shell opened, on every exit path: every process of its
# steps, which the setup ends with the run's records and folders, and every
# hold it took. Safe to call twice.
#######################################
instance::close() {
  _instance::fail_items
  _instance::end_run
  _INSTANCE_OWNS_RUN=''
  _instance::release_holds
}

#######################################
# Runs one step: one `docker exec` of the step sandbox, with the kind's mounts,
# capabilities, user and limits. Its exit status is the command's.
# Arguments:
#   The kind, [--tty] [--stdin] [--env <k>=<v>]... [--tmp <bytes>[,exec]], --,
#   then the command.
#######################################
instance::step() {
  _instance::step "$@"
}

# Sets the CPU weight of this run's cgroup in the checkout's container: the
# audit's around a timed check (gate-speed-3 R32). Needs the run opened.
# Arguments:
#   The weight, a whole number from 1 to 10000.
# Returns:
#   The setup's status; 125 for a refused weight.
instance::run_weight() {
  _instance::run_weight "$1"
}

# Starts this run's view from a copy of another view, before any step has
# used it: an audit's from the gate view (scripts/lib/checkout-times.sh's
# keep_audit_view_record). It copies only when the other view's hold is free
# now and a check passes while it is held. Needs the run opened.
# Arguments:
#   The view to copy, then the check and its arguments.
# Returns:
#   0 when copied; 3 when the hold was busy or the check failed; another
#   status when the copy failed, and the run's view is then open and empty.
instance::copy_view() {
  _instance::copy_view "$@"
}

# Removes the checkout's instance, or in a child worktree empties its folder in
# its parent's work volume (R30). Opens nothing: it needs no instance to run.
instance::remove() {
  _instance::start || return 1
  _instance::remove
}

# Empties a child worktree's folder in its parent's work volume (R30), and
# does nothing in any other tree. Opens nothing.
instance::empty_view() {
  _instance::start || return 1
  _instance::empty_view
}

# Prints `df -Pk /` of the checkout instance, or the shared one's, as the disk
# floor measures Docker's disk (R37). Opens nothing and creates nothing.
# Returns:
#   The command's status; 3 when no instance runs.
instance::floor_df() {
  _instance::start || return 1
  _instance::floor_df
}

# Empties a folder of the work volume that this run holds (R26).
# Arguments:
#   mutants, mutants-2 or reports.
instance::empty() {
  case "${1:-}" in
    mutants | mutants-2 | reports) _instance::empty_folder "$1" ;;
    *)
      instance::err 'empty: mutants, mutants-2 or reports'
      return 2
      ;;
  esac
}

# Prints the vendor folders the steps running in a checkout's container see.
# It opens and creates nothing.
# Arguments:
#   The checkout name, or nothing for the folder's own.
instance::vendor_in_use() {
  local name="${1:-}"
  if [[ -z "${name}" ]]; then
    _instance::set_context || return 1
    name="${INSTANCE_NAME}"
  fi
  _instance::vendor_in_use "$(instance_container "${name}")"
}

# Prints the id of the context's dev image, for the unit tests' pass records.
instance::image_id() {
  _instance::image_id
}

# Prints each container and volume of the project: its kind, name and the
# folder its label names (for prune).
instance::project_names() {
  _instance::project_names
}

# Removes a checkout instance's container and volume (for prune and
# the cleanup job), never the shared instance's or a name this project does not
# form.
# Arguments:
#   The checkout name.
instance::remove_checkout() {
  _instance::remove_checkout "$1"
}

# Removes each seed tree no work volume's label names (State's prune seeds),
# printing `seed <commit>` for each, or with --dry-run for each that would go.
# Opens the shared instance when this shell has not. It is for prune.
# Arguments:
#   --dry-run, or nothing.
instance::prune_seeds() {
  case "${1:-}" in
    --dry-run) _instance::prune_seeds --dry-run ;;
    '') _instance::prune_seeds --print ;;
    *)
      instance::err 'prune-seeds: --dry-run, or nothing'
      return 2
      ;;
  esac
}

# Removes the store's vendor folders that no name given with --keep is, printing
# `vendor <folder>` for each, or with --dry-run for each that would go (the
# Store's vendor prune). The only command but the fill that may write the
# vendor folders. Opens the shared instance when this shell has not. It is for
# prune.
# Arguments:
#   [--dry-run] [--keep <folder>...]
instance::prune_vendor() {
  _instance::use_shared || return 1
  _instance::store --vendor-writer vendor prune "$@"
}

# Removes each dev image no container uses, with its amd64 image and its root
# file system in the store (R6), under the image hold. Opens the shared
# instance when this shell has not. It is for prune, after it removed
# instances.
# Returns:
#   1 when the shared instance can't be opened or the hold can't be taken.
instance::collect_images() {
  _instance::use_shared || return 1
  _instance::hold image exclusive 'the dev images' || return 1
  _instance::collect_images
  _instance::unhold image exclusive
}

# Prints the step log of the line's checkout (R13): the sandbox's log-read, in
# the checkout's container, which a gate copy or child worktree reaches through
# its checkout or parent. Opens nothing, and creates, starts and holds nothing.
# Returns:
#   3 when the container is not running, 1 when it is another folder's (R2's
#   line), else the sandbox's status.
instance::log() {
  _instance::start || return 1
  _instance::log_read
}
