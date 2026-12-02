# shellcheck shell=sh
#
# The one place that removes what a run made (shared-store R4, R6): a script
# sources this file, calls cleanup_init, and registers each throwaway thing it
# makes. One trap, on EXIT, INT, TERM and HUP, removes them all on every way
# the script can end, then ends the script with its own status: the result it
# had, or 130 after INT, 143 after TERM, 129 after HUP.
#
# The removals run in this order: the registered calls, last registered first;
# the containers named myfoss-os-*-p<pid><suffix> of the script's shell,
# exactly (so -p12 never takes -p123); the registered volumes, last first;
# CLEANUP_DIR; the registered paths. A removal that fails prints
# "cleanup: could not remove <what>" on stderr and changes no status.
#
# Register from the script's own shell, not from a command substitution or a
# pipeline, whose subshell would lose the registration.
#
# Usage: . scripts/cleanup.sh
#        cleanup_init [<suffix>]
#        cleanup_volume <name>
#        cleanup_path <path>
#        cleanup_call <function>
#
# Guides: languages/SH
# Test: tests/scripts/cleanup.bats

# Sets the traps and CLEANUP_DIR, a new folder under TMPDIR that every
# temporary file of the run goes under, and exports it. With a suffix, which
# may be empty for the main checkout, the containers of the run are removed
# too; with none, Docker is never asked for containers, so the library works
# inside a container. A second call keeps the one trap and the one folder, so
# a script sourced by another shares them; it only sets the suffix, when it
# gives one, as a script learns its checkout's suffix after it starts.
# Globals:
#   CLEANUP_DIR (set, exported)
# Arguments:
#   The checkout's suffix, as scripts/checkout-suffix.sh prints it (optional).
# Returns:
#   0, or 1 when the folder can't be made.
cleanup_init() {
  if [ "$#" -gt 0 ]; then
    _CLEANUP_SUFFIX=$1
    _CLEANUP_CONTAINERS=true
  fi
  [ -z "${_CLEANUP_PID-}" ] || return 0
  CLEANUP_DIR=$(mktemp -d) || return 1
  export CLEANUP_DIR
  _CLEANUP_PID=$$
  : "${_CLEANUP_CONTAINERS:=false}"
  trap cleanup_run EXIT
  trap 'exit 129' HUP
  trap 'exit 130' INT
  trap 'exit 143' TERM
}

# Registers a Docker volume to remove at the end; the last registered goes
# first, so a volume made over another goes before it.
cleanup_volume() {
  _CLEANUP_VOLUMES="$1
${_CLEANUP_VOLUMES-}"
}

# Registers a file or folder to remove at the end.
cleanup_path() {
  _CLEANUP_PATHS="${_CLEANUP_PATHS-}$1
"
}

# Registers a function to call at the end, before anything is removed; the
# last registered goes first.
cleanup_call() {
  _CLEANUP_CALLS="$1
${_CLEANUP_CALLS-}"
}

# The EXIT trap: removes everything registered, then ends the script with the
# status it had. Nothing in it can change that status, and a second signal
# does not interrupt it.
cleanup_run() {
  _cleanup_status=$?
  trap '' HUP INT TERM
  trap - EXIT
  set +e
  while IFS= read -r _cleanup_function; do
    [ -z "${_cleanup_function}" ] || "${_cleanup_function}"
  done <<EOF
${_CLEANUP_CALLS-}
EOF
  [ "${_CLEANUP_CONTAINERS-false}" = false ] || cleanup_containers
  while IFS= read -r _cleanup_volume; do
    [ -z "${_cleanup_volume}" ] || cleanup_remove volume "${_cleanup_volume}"
  done <<EOF
${_CLEANUP_VOLUMES-}
EOF
  [ -z "${CLEANUP_DIR-}" ] || cleanup_remove path "${CLEANUP_DIR}"
  while IFS= read -r _cleanup_path; do
    [ -z "${_cleanup_path}" ] || cleanup_remove path "${_cleanup_path}"
  done <<EOF
${_CLEANUP_PATHS-}
EOF
  exit "${_cleanup_status}"
}

# Removes the containers whose names end -p<pid><suffix>, the pid of the
# shell that sourced this file.
cleanup_containers() {
  if ! _cleanup_names=$(docker container ls --all --format '{{.Names}}'); then
    printf 'cleanup: could not remove the containers of p%s\n' \
      "${_CLEANUP_PID}" >&2
    return 0
  fi
  while IFS= read -r _cleanup_name; do
    case "${_cleanup_name}" in
      myfoss-os-*"-p${_CLEANUP_PID}${_CLEANUP_SUFFIX-}")
        cleanup_remove container "${_cleanup_name}"
        ;;
      *) ;;
    esac
  done <<EOF
${_cleanup_names}
EOF
}

# Removes one thing, a container, a volume or a path, and says on stderr when
# it is still there afterwards. A thing that was never made is no failure.
# Arguments:
#   The kind: container, volume or path; the name or the path.
cleanup_remove() {
  case "$1" in
    container)
      docker container rm -f "$2" >/dev/null 2>&1 \
        || ! docker container inspect "$2" >/dev/null 2>&1
      ;;
    volume)
      docker volume rm "$2" >/dev/null 2>&1 \
        || ! docker volume inspect "$2" >/dev/null 2>&1
      ;;
    *)
      rm -rf -- "$2" 2>/dev/null || [ ! -e "$2" ]
      ;;
  esac || printf 'cleanup: could not remove %s\n' "$2" >&2
}
