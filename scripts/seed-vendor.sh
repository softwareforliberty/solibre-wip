#!/bin/sh
#
# Fill a linked worktree's vendor volumes from the main checkout's, so that
# `make vendor` there downloads nothing the main checkout already has. A
# package is seeded when the main volume's stamp (.get-version) equals the
# version this checkout's get.sh pins. The copy is checked with
# tools.vendortree, and only then stamped, so an interrupted seed leaves a
# volume without a stamp, which is never trusted. A package that isn't seeded
# is downloaded by its get.sh as usual: this script never fails the build.
#
# Usage: seed-vendor.sh <image> [<package dir> <main volume> <own volume>]...
#        seed-vendor.sh --copy [<package dir> <main volume>]...
#
# The first form runs on the host, where it makes the main volumes it finds
# available, read-only, to one offline container of <image>, which runs the
# second form on each package. It runs nothing when each package's main and
# own volume are the same, as in the main checkout. SEED_ROOT (default /seed)
# holds <package dir>/main and <package dir>/own in the container, and PYTHON
# names the interpreter that runs vendortree.
#
# Guides: languages/SH
# Test: tests/scripts/seed_vendor.bats

set -eu

# The folder of this script, which holds the helpers it loads and runs.
readonly HERE="${0%/*}"

# shellcheck source=scripts/container-name.sh
. "${HERE}/container-name.sh"
# shellcheck source=scripts/run-times.sh
. "${HERE}/run-times.sh"

readonly SEED_ROOT="${SEED_ROOT:-/seed}"
readonly PYTHON="${PYTHON:-/opt/solibre-python/bin/python}"
readonly STAMP=".get-version"
readonly HOST_USAGE='usage: seed-vendor.sh <image> [<package dir> <main volume> <own volume>]...'
readonly COPY_USAGE='usage: seed-vendor.sh --copy [<package dir> <main volume>]...'

# Prints the pinned version of a package: the value of the one line
# VERSION=<letters, digits, dots, dashes, underscores> in its get.sh, or
# nothing.
pinned_version() {
  sed -n 's/^VERSION=\([A-Za-z0-9._-][A-Za-z0-9._-]*\)$/\1/p' "$1/get.sh"
}

# Empties a volume's mount point, which is not itself removed.
empty_folder() {
  find "$1" -mindepth 1 -delete
}

# Copies everything of the main volume but its stamp into the own volume,
# keeping modes, times and symbolic links, and checks the copy.
copy_and_check() {
  find "$1" -mindepth 1 -maxdepth 1 ! -name "${STAMP}" \
    -exec sh -c 'cp -RPp -- "$@" "$0/"' "$2" {} + || return 1
  "${PYTHON}" -m tools.vendortree check "$2" >&2
}

# Says that seeding a package failed, so that it will be downloaded.
report_failed() {
  printf 'seeding %s failed; it will be downloaded\n' "$1"
}

# Seeds one package, in a subshell, so that its variables are its own.
# Arguments: the package dir and the name of its main volume.
seed_package() (
  pkg=$1
  main_volume=$2
  main="${SEED_ROOT}/${pkg}/main"
  own="${SEED_ROOT}/${pkg}/own"
  [ ! -e "${own}/${STAMP}" ] || exit 0
  pin=$(pinned_version "${pkg}") || exit 0
  [ -n "${pin}" ] || exit 0
  [ -f "${main}/${STAMP}" ] || exit 0
  [ "$(cat "${main}/${STAMP}")" = "${pin}" ] || exit 0

  printf 'seeding %s %s from %s\n' "${pkg}" "${pin}" "${main_volume}"
  # The stamp goes last, and only if the main volume wasn't refetched meanwhile.
  if empty_folder "${own}" \
    && copy_and_check "${main}" "${own}" \
    && [ "$(cat "${main}/${STAMP}")" = "${pin}" ] \
    && cp -p "${main}/${STAMP}" "${own}/${STAMP}"; then
    exit 0
  fi
  empty_folder "${own}" || true
  report_failed "${pkg}"
)

# The container's half: seeds each <package dir> <main volume> pair, in turn.
copy_all() {
  if [ $(($# % 2)) -ne 0 ]; then
    printf '%s\n' "${COPY_USAGE}" >&2
    exit 2
  fi
  while [ "$#" -gt 0 ]; do
    # A failure the package itself didn't report still leaves the others.
    seed_package "$1" "$2" \
      || report_failed "$1"
    shift 2
  done
}

# Prints, one to a line, the triples <package dir> <main volume> <own volume>
# whose two volumes differ: those of a linked worktree.
different_triples() {
  while [ "$#" -gt 0 ]; do
    [ "$2" = "$3" ] || printf '%s %s %s\n' "$1" "$2" "$3"
    shift 3
  done
}

# Succeeds when the volume is among the names that `docker volume inspect`
# listed, kept in "${listed}".
is_listed() {
  printf '%s\n' "${listed}" | grep -qxF -- "$1"
}

# The host's half, in a subshell so that its variables are its own, given the
# image and the triples: finds the main volumes that exist with one inspect,
# then runs the container half on those packages in one offline container. The repository is read-only and every main volume is
# mounted read-only (R10, R11).
host() (
  triple_args=$(($# - 1))
  if [ "$((triple_args % 3))" -ne 0 ]; then
    printf '%s\n' "${HOST_USAGE}" >&2
    exit 2
  fi
  image=$1
  shift
  triples=$(different_triples "$@")
  [ -n "${triples}" ] || exit 0

  # Its status says only that some volume doesn't exist, so it is ignored.
  set --
  while read -r _ main _; do
    set -- "$@" "${main}"
  done <<EOF
${triples}
EOF
  listed=$(docker volume inspect --format '{{.Name}}' "$@" 2>/dev/null) \
    || true
  [ -n "${listed}" ] || exit 0

  set -- run --rm --network none -v "${PWD}:/os:ro" -w /os
  while read -r pkg main own; do
    if is_listed "${main}"; then
      set -- "$@" -v "${main}:/seed/${pkg}/main:ro" \
        -v "${own}:/seed/${pkg}/own"
    fi
  done <<EOF
${triples}
EOF
  # A checkout whose suffix can't be told seeds nothing, as with no main
  # volume: its packages are downloaded (R12).
  suffix=$(sh "${HERE}/checkout-suffix.sh") || exit 0
  # Named for why it exists, after this seeder's pid (gate-speed R15).
  set -- "$@" --name "$(container_name seed-vendor '' '' "$$" "${suffix}")" \
    "${image}" sh scripts/seed-vendor.sh --copy
  while read -r pkg main own; do
    if is_listed "${main}"; then
      set -- "$@" "${pkg}" "${main}"
    fi
  done <<EOF
${triples}
EOF
  # The container's status is ignored: a package that isn't seeded is
  # downloaded (R12).
  docker "$@" || true
)

main() {
  if [ "${1:-}" = "--copy" ]; then
    shift
    copy_all "$@"
  else
    # The whole seeding, between its start and end lines on stderr; the
    # container's copies are inside it.
    run_timed seed-vendor host "$@"
  fi
}

main "$@"
