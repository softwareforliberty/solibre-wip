# shellcheck shell=bash
# shellcheck disable=SC2034 # The globals are read by instance.bash.
#
# What runs in the shared instance (two-instances design, Instance's shared
# functions): a shared scratch folder per call, in the shared container's own
# file system and never in the store, with files streamed into it from the
# host, the command run in it under the sandbox's drop, and the folder removed
# on every exit path. The Store's commands, the vendor fill, the amd64 root
# file system and the scanners all run through it.
#
# Guides: languages/BASH

# Where the shared scratch folders are in the shared container: a folder per
# id of a shell, a folder per call below it.
readonly _INSTANCE_SHARED_ROOT=/var/tmp/solibre
# Where the shared container mounts the store, which only tools/store writes.
STORE=/store
# The image's Python, which runs tools/store.
readonly _INSTANCE_PYTHON=/opt/solibre-python/bin/python

# The folder the last shared call made, removed again when the call ended, and
# the number of calls this shell has made.
INSTANCE_SHARED_DIR=''
_INSTANCE_SHARED_N=0
# Whether this shell has run anything in the shared container, so close ends
# its cgroup there.
_INSTANCE_SHARED_USED=''
# What the call in hand was asked for: the commit whose files it streams, the
# untracked files and the paths it streams, whether its command reads the
# caller's input, whether it may write the store's seed trees and root file
# systems, whether it may write the store's vendor folders, and the image it
# saves.
_INSTANCE_CALL_COMMIT=''
declare -a _INSTANCE_CALL_WITH=() _INSTANCE_CALL_PATHS=()
_INSTANCE_CALL_STDIN=''
_INSTANCE_CALL_WRITER=''
_INSTANCE_CALL_VENDOR_WRITER=''
_INSTANCE_CALL_IMAGE=''
# How many arguments of a call come before its command.
_INSTANCE_CALL_SHIFT=0

#######################################
# Opens the shared instance unless this shell holds it, and notes in this
# shell, not in a subshell that runs a command of it, that close has a run to
# end in the shared container (R34).
# Globals:
#   _INSTANCE_SHARED_USED (set)
# Returns:
#   1 when the shared instance can't be opened.
#######################################
_instance::use_shared() {
  _instance::holding shared || instance::open shared || return 1
  _INSTANCE_SHARED_USED=1
}

#######################################
# Runs one command in the shared container under the sandbox's drop, in the
# cgroup of this shell's id, which close ends. Every command Instance runs in
# the shared container goes through here or is a sandbox subcommand.
# Globals:
#   INSTANCE_HOLD_ID, _INSTANCE_SHARED_USED (set)
# Arguments:
#   [-i] [-e <k>=<v>]... [--store-writer | --vendor-writer], then --, then
#   the command.
# Returns:
#   The command's status; 2 for an option it does not know.
#######################################
_instance::drop() {
  local -a flags=() writer=()
  while (($# > 0)); do
    case "$1" in
      -i) flags+=(-i) ;;
      -e)
        flags+=(-e "$2")
        shift
        ;;
      --store-writer | --vendor-writer) writer=("$1") ;;
      --)
        shift
        break
        ;;
      *) return 2 ;;
    esac
    shift
  done
  _INSTANCE_SHARED_USED=1
  docker exec ${flags[@]+"${flags[@]}"} "${SHARED_CONTAINER}" "${_INSTANCE_SANDBOX}" drop --run "${INSTANCE_HOLD_ID}" ${writer[@]+"${writer[@]}"} -- "$@"
}

#######################################
# Prints a tar of the files whose NUL-separated names come on the input,
# relative to the tree's folder. The host's tar leaves its own metadata out.
# Globals:
#   INSTANCE_TREE_DIR
#######################################
_instance::tar_files() {
  local -a flags=()
  if tar --version 2>/dev/null | grep -q bsdtar; then
    flags=(--no-mac-metadata --no-xattrs)
  fi
  (
    cd -- "${INSTANCE_TREE_DIR}" \
      && COPYFILE_DISABLE=1 tar ${flags[@]+"${flags[@]}"} --null -T - -cf -
  )
}

#######################################
# Writes the files a shared call streams to a tar file, whole, so a stream that
# failed never reaches the container: the tree's tracked files under the paths
# and the untracked files asked for, or, with a commit, that commit's files
# under the paths.
# Globals:
#   _INSTANCE_CALL_COMMIT, _INSTANCE_CALL_PATHS, _INSTANCE_CALL_WITH
# Arguments:
#   The file.
# Returns:
#   1 when the files can't be listed or archived.
#######################################
_instance::call_archive() {
  local file="$1" with
  local -
  set -o pipefail
  if [[ -n "${_INSTANCE_CALL_COMMIT}" ]]; then
    git -C "${INSTANCE_ROOT}" archive --format=tar \
      "${_INSTANCE_CALL_COMMIT}" -- \
      ${_INSTANCE_CALL_PATHS[@]+"${_INSTANCE_CALL_PATHS[@]}"} >"${file}"
    return
  fi
  {
    git -C "${INSTANCE_TREE_DIR}" ls-files -z -- \
      ${_INSTANCE_CALL_PATHS[@]+"${_INSTANCE_CALL_PATHS[@]}"} || return 1
    for with in ${_INSTANCE_CALL_WITH[@]+"${_INSTANCE_CALL_WITH[@]}"}; do
      printf '%s\0' "${with}"
    done
  } | _instance::tar_files >"${file}"
}

#######################################
# Makes the call's folder in the shared container, streams the files of the
# call into it and, for scan_image, the saved image.
# Globals:
#   INSTANCE_SHARED_DIR, _INSTANCE_SHARED_N (set)
# Returns:
#   1 when a step fails; the caller removes the folder.
#######################################
_instance::call_prepare() {
  local archive
  _INSTANCE_SHARED_N=$((_INSTANCE_SHARED_N + 1))
  INSTANCE_SHARED_DIR="${_INSTANCE_SHARED_ROOT}/${INSTANCE_HOLD_ID}/${_INSTANCE_SHARED_N}"
  _instance::drop -- mkdir -p -- "${INSTANCE_SHARED_DIR}" || return 1
  archive="${CLEANUP_DIR:?}/call-${_INSTANCE_SHARED_N}.tar"
  _instance::call_archive "${archive}" || return 1
  _instance::drop -i -- tar -x --no-same-owner -C "${INSTANCE_SHARED_DIR}" \
    <"${archive}" || return 1
  rm -f -- "${archive}"
  [[ -n "${_INSTANCE_CALL_IMAGE}" ]] || return 0
  local -
  set -o pipefail
  docker image save "${_INSTANCE_CALL_IMAGE}" \
    | _instance::drop -i -- tee -- "${INSTANCE_SHARED_DIR}/image.tar" >/dev/null
}

#######################################
# Runs a shared call that has been parsed: opens the shared instance when the
# shell has not, makes the call's folder and fills it, runs the command in it
# and removes the folder, whatever happened.
# Arguments:
#   The command and its arguments.
# Returns:
#   The command's status; 1 when the folder could not be made or filled.
#######################################
_instance::call_run() {
  local status=0
  local -a flags=()
  _instance::use_shared || return 1
  if _instance::call_prepare; then
    [[ -z "${_INSTANCE_CALL_STDIN}" ]] || flags+=(-i)
    [[ -z "${_INSTANCE_CALL_IMAGE}" ]] \
      || flags+=(-e "SOLIBRE_IMAGE_ARCHIVE=${INSTANCE_SHARED_DIR}/image.tar")
    [[ -z "${_INSTANCE_CALL_WRITER}" ]] || flags+=(--store-writer)
    [[ -z "${_INSTANCE_CALL_VENDOR_WRITER}" ]] || flags+=(--vendor-writer)
    _instance::log_name step shared "$@"
    _instance::item_begin "${_INSTANCE_LOG_NAME}"
    _instance::timer_open '' "$@"
    # shellcheck disable=SC2016 # The container's shell expands these.
    _instance::drop ${flags[@]+"${flags[@]}"} -- sh -c \
      'cd "$1" && shift && exec "$@"' sh "${INSTANCE_SHARED_DIR}" "$@" \
      || status=$?
    _instance::timer_close "${status}"
    _instance::item_end "${status}"
  else
    status=1
  fi
  _instance::drop -- rm -rf -- "${INSTANCE_SHARED_DIR}" || true
  return "${status}"
}

#######################################
# Parses the options and paths of a shared call, up to the --, into the call's
# globals.
# Arguments:
#   The call's arguments, with the -- among them.
# Returns:
#   0, with _INSTANCE_CALL_SHIFT set; 2 for a usage error.
#######################################
_instance::call_parse() {
  local words=0
  _INSTANCE_CALL_COMMIT='' _INSTANCE_CALL_STDIN=''
  _INSTANCE_CALL_WRITER="${_INSTANCE_STORE_WRITER:-}"
  _INSTANCE_CALL_VENDOR_WRITER="${_INSTANCE_VENDOR_WRITER:-}"
  _INSTANCE_CALL_IMAGE=''
  _INSTANCE_CALL_WITH=() _INSTANCE_CALL_PATHS=()
  while (($# > 0)); do
    words=$((words + 1))
    case "$1" in
      --commit | --with)
        (($# >= 2)) || break
        if [[ "$1" == --commit ]]; then
          _INSTANCE_CALL_COMMIT="$2"
        else
          _INSTANCE_CALL_WITH+=("$2")
        fi
        words=$((words + 1))
        shift
        ;;
      --stdin) _INSTANCE_CALL_STDIN=1 ;;
      --)
        (($# > 1)) || break
        _INSTANCE_CALL_SHIFT="${words}"
        return 0
        ;;
      -*)
        instance::err "shared: unknown option $1"
        return 2
        ;;
      *) _INSTANCE_CALL_PATHS+=("$1") ;;
    esac
    shift
  done
  instance::err 'shared: the arguments are options, paths, --, a command'
  return 2
}

#######################################
# Runs a command in the shared instance, in a shared scratch folder of its own
# (spec Definitions): the files of the context's tree under the paths, or with
# --commit those of that commit, and the untracked files given with --with,
# are streamed into the folder, where the command runs under the sandbox's
# drop, so it holds only Docker's default set and is in the shell's cgroup.
# The folder is removed when the call ends. The shared instance is opened
# first when the shell has not.
#
#   --commit <commit>   the commit's files, not the tree's (flow 8).
#   --with <file>       one untracked file of the tree, besides.
#   --stdin             the command reads the caller's input.
#
# No option lets a command write the store's seed trees and root file systems,
# or its vendor folders: only Instance's own Store calls do
# (_INSTANCE_STORE_WRITER, set by _instance::store --writer) and its vendor
# fill and prune (_INSTANCE_VENDOR_WRITER).
# Globals:
#   INSTANCE_SHARED_DIR (set to the folder the call made)
# Arguments:
#   The options, the paths, --, the command.
# Returns:
#   The command's status; 1 when the call could not be made; 2 for usage.
#######################################
instance::shared() {
  _instance::call_parse "$@" || return
  if [[ -n "${_INSTANCE_CALL_COMMIT}" ]] \
    && ((${#_INSTANCE_CALL_WITH[@]} > 0)); then
    instance::err 'shared: --commit and --with do not go together'
    return 2
  fi
  shift "${_INSTANCE_CALL_SHIFT}"
  _instance::call_run "$@"
}

#######################################
# As instance::shared, with the saved image (`docker image save <tag>`) also
# streamed into image.tar in the folder, whose path the command reads in
# SOLIBRE_IMAGE_ARCHIVE (R46).
# Arguments:
#   The tag, the paths, --, the command.
#######################################
instance::scan_image() {
  local tag="${1:-}"
  if [[ -z "${tag}" ]]; then
    instance::err 'scan_image: no image'
    return 2
  fi
  shift
  _instance::call_parse "$@" || return
  shift "${_INSTANCE_CALL_SHIFT}"
  _INSTANCE_CALL_IMAGE="${tag}"
  _instance::call_run "$@"
}
