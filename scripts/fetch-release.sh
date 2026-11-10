#!/bin/sh
#
# Fetch one pinned release into <package dir>/src: download it, check the
# pinned SHA-256, then replace the contents of src/ and write the release
# record and the version stamp, in that order.
#
# Usage: fetch-release.sh <package dir> <name> <version> <url> <sha256>
#
# PYTHON names the interpreter that runs vendortree (default: python3).
#
# Guides: languages/SH
# Test: tests/scripts/fetch_release.bats

set -eu

HERE=$(cd "$(dirname "$0")" && pwd)

die() {
  echo "error: $*" >&2
  exit 1
}

# Runs vendortree, which lives beside the scripts.
vendortree() {
  PYTHONPATH="${HERE}/../tools" "${PYTHON:-python3}" -m vendortree "$@"
}

# Refuses to extract onto a case-insensitive filesystem.
check_case() {
  touch "$1/.case-probe"
  if [ -e "$1/.CASE-PROBE" ]; then
    rm -f "$1/.case-probe"
    die "$1 is on a case-insensitive filesystem; run this via 'make vendor'"
  fi
  rm -f "$1/.case-probe"
}

main() {
  [ $# -eq 5 ] || die "usage: fetch-release.sh <package dir> <name> <version> <url> <sha256>"
  pkg=$1 name=$2 version=$3 url=$4 sha256=$5
  src="${pkg}/src"
  stamp="${src}/.get-version"

  mkdir -p "${src}"
  check_case "${src}"
  if [ -f "${stamp}" ] && [ "$(cat "${stamp}")" = "${version}" ] \
    && vendortree has-record "${src}"; then
    echo "${name} ${version} already present"
    return 0
  fi

  work=$(mktemp -d)
  trap 'rm -rf "${work}"' EXIT
  archive="${work}/${url##*/}"
  echo "fetching ${name} ${version}"
  curl -fsL --retry 3 -o "${archive}" "${url}" \
    || die "${name} ${version}: cannot download ${url}"
  [ "$(sha256sum "${archive}" | cut -d' ' -f1)" = "${sha256}" ] \
    || die "${name} ${version}: ${archive##*/} does not match the pinned SHA-256"

  # src/ may be a volume mountpoint, so empty it rather than removing it.
  find "${src}" -mindepth 1 -delete
  tar -xf "${archive}" -C "${src}" --strip-components=1
  vendortree record "${src}"
  echo "${version}" >"${stamp}"
  echo "${name} ${version} extracted to ${src}"
}

main "$@"
