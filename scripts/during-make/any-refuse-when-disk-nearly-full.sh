#!/bin/sh
#
# Task: refuses to start a build when the host or Docker disk is nearly full
#
# Refuse to start a build when a disk is nearly full (shared-store R1, R2):
# the host disk that holds the checkout, and Docker's disk. Run it before
# anything else that starts a step. Prints the Refusal on stderr and exits 1
# when either has less free space than the floor, in whole GB.
#
# When:    at the start of make's build targets, before anything is written.
# How:     run (sh).
# Started: the Makefile's build, run and vendor goals.
#
# The floor is 60 GB. SOLIBRE_DISK_FLOOR_GB, in the environment, sets it in
# whole GB, and 0 turns the check off. Any other value exits 2.
#
# Docker's disk is measured in a running instance, the checkout's or the
# shared one (scripts/instance floor-df), which this never starts; with none
# running only the host disk counts. Any other failure to measure it is a
# refusal.
#
# Usage: any-refuse-when-disk-nearly-full.sh
#
# Guides: languages/SH

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE
readonly DEFAULT_FLOOR_GB=60
readonly KB_PER_GB=1048576

# Prints the floor in whole GB, or prints R2's message on stderr and fails.
floor_gb() {
  _floor_value=${SOLIBRE_DISK_FLOOR_GB-${DEFAULT_FLOOR_GB}}
  case "${_floor_value}" in
    '' | *[!0-9]*)
      printf "disk floor: SOLIBRE_DISK_FLOOR_GB must be a whole number of GB, not '%s'\n" \
        "${_floor_value}" >&2
      return 1
      ;;
    *) printf '%s\n' "${_floor_value}" ;;
  esac
}

# Prints the free space, in whole GB rounded down, that the df output on stdin
# reports for its one file system.
free_gb() {
  awk -v kb="${KB_PER_GB}" 'NR == 2 { printf "%d\n", $4 / kb }'
}

# Prints the free GB of the disk holding the checkout.
host_free_gb() {
  df -Pk -- "${HERE}/../.." | free_gb
}

# Prints the free GB of Docker's disk: the root of a running instance's
# container, or nothing when none runs, which floor-df says by status 3. Any
# other status fails.
docker_free_gb() {
  _docker_status=0
  _docker_df=$("${HERE}/../instance" floor-df 2>/dev/null) || _docker_status=$?
  case "${_docker_status}" in
    0) printf '%s\n' "${_docker_df}" | free_gb ;;
    3) ;;
    *) return 1 ;;
  esac
}

# Prints the Refusal for a place, its free GB and the floor, and exits 1.
refuse() {
  printf 'disk floor: %s GB free on %s, under the floor of %s GB; ' \
    "$2" "$1" "$3" >&2
  printf 'free some with make prune-checkouts or make trim-store, ' >&2
  printf 'or set SOLIBRE_DISK_FLOOR_GB\n' >&2
  script_log_reason "$2 GB free on $1, under the floor of $3 GB"
  exit 1
}

main() {
  floor=$(floor_gb) || script_fail 'SOLIBRE_DISK_FLOOR_GB is not a number' 2
  [ "${floor}" -gt 0 ] || script_skip 'the floor is 0, so no disk is measured'
  free=$(host_free_gb)
  [ "${free}" -ge "${floor}" ] || refuse 'the host disk' "${free}" "${floor}"
  if ! free=$(docker_free_gb); then
    printf "disk floor: could not measure Docker's disk\n" >&2
    script_fail "could not measure Docker's disk"
  fi
  [ -n "${free}" ] || script_skip 'no Docker disk to measure'
  [ "${free}" -ge "${floor}" ] || refuse "Docker's disk" "${free}" "${floor}"
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../lib/script-log.sh"
script_log_start "$@"
main "$@"
