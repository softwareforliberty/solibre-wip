#!/usr/bin/env bash
#
# Task: prints each pinned apt package with the version its archive offers now
#
# Print each apt package the Dockerfile pins with the version the base
# image's archive offers now, so bumping the pins needs no lookups by hand
# (dev-image-scan R5):
#
# When:    by hand, when updating the Dockerfile's apt pins.
# How:     run (bash) on the Mac; reads the shared instance.
# Started: a person or agent updating pins.
#
#   curl 8.5.0-2ubuntu10.16 8.5.0-2ubuntu10.17
#
# name, pinned, current; current is "-" when neither architecture's archive
# (arm64's or amd64's) has such a package, as for a cross compiler's. It
# reads the archives once, in a step of the shared instance, which has the
# network (scripts/image-build/print-apt-archive-versions.sh): current is the
# newest version either offers. When the shared instance runs another Ubuntu
# release than the Dockerfile's "FROM ubuntu:" line names, the helper's line
# says so and this
# exits 1 (two-instances R45).
#
# Usage: scripts/image-build/print-apt-pins.sh [<Dockerfile>]
#
# Guides: languages/BASH

set -euo pipefail

# shellcheck source=scripts/lib/instance/instance.bash
source "${BASH_SOURCE[0]%/*}/../lib/instance/instance.bash"

die() {
  printf 'apt-pin-versions: %s\n' "$1" >&2
  script_log_reason "$1"
  exit 1
}

# Prints "<name> <version>" for each pin in the Dockerfile given, sorted by
# name, once each: a lowercase name, "=", and a version starting with a digit,
# outside ENV, ARG and comment lines, and not a 64-digit checksum.
pins() {
  grep -vE '^[[:space:]]*(ENV|ARG|#)' -- "$1" \
    | grep -oE '(^|[[:space:]"])[a-z0-9][a-z0-9.+-]*=[0-9][^[:space:]"\\]*' \
    | sed -E 's/^[[:space:]"]//' \
    | grep -vE '=[0-9a-f]{64}$' \
    | tr '=' ' ' | LC_ALL=C sort -u -k1,1
}

# Prints the base image the Dockerfile's first "FROM ubuntu:" line names.
base_image() {
  # No "--": BSD sed, the host's on macOS, takes it for a file.
  sed -nE 's/^FROM (ubuntu:[^[:space:]]+).*/\1/p' "$1" | head -n 1
}

# Prints the Ubuntu release the base image names, without its digest, such as
# 24.04.
# Arguments:
#   The base image, such as ubuntu:24.04@sha256:...
base_version() {
  local image="${1#ubuntu:}"
  printf '%s\n' "${image%%@*}"
}

# Prints "<name> <candidate>" for each package the archives offer, from the
# helper the shared instance runs in a shared scratch folder, with the
# network, with the log library it sources. Exits 1 at once when the shared instance runs another release than
# the version given, the helper having printed its line; dies when the step or
# apt fails.
# Arguments:
#   The base's version, then the package names.
candidates() {
  local version="$1" status=0 offered
  shift
  offered="$(instance::shared scripts/image-build/print-apt-archive-versions.sh \
    scripts/lib/script-log.sh -- \
    sh scripts/image-build/print-apt-archive-versions.sh "${version}" "$@")" || status=$?
  case "${status}" in
    0) printf '%s\n' "${offered}" ;;
    3) exit 1 ;;
    *) die 'cannot read the archive' ;;
  esac
}

main() {
  local dockerfile="${1:-Dockerfile}" image name pinned offered
  local -A current=()
  [[ -f "${dockerfile}" ]] || die "no file ${dockerfile}"
  image="$(base_image "${dockerfile}")"
  [[ -n "${image}" ]] || die "no FROM ubuntu: line in ${dockerfile}"
  local -a names=()
  mapfile -t names < <(pins "${dockerfile}" | cut -d ' ' -f 1)
  instance::open shared || exit
  # Taken whole first: a failure in a process substitution wouldn't stop
  # the run.
  offered="$(candidates "$(base_version "${image}")" "${names[@]}")" || exit
  while read -r name pinned; do
    [[ -z "${name}" ]] || current[${name}]="${pinned}"
  done <<<"${offered}"
  while read -r name pinned; do
    printf '%s %s %s\n' "${name}" "${pinned}" "${current[${name}]:--}"
  done < <(pins "${dockerfile}")
}

# Runs only when executed, so the tests can source the functions.
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  # shellcheck source=scripts/lib/script-log.sh
  . "$(dirname -- "$0")/../lib/script-log.sh"
  script_log_start "$@"
  main "$@"
fi
