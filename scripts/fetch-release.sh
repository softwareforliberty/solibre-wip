#!/bin/sh
#
# Fetch one pinned release into <package dir>/src: download it, check upstream's
# signature where there is one, check the pinned SHA-256, then replace the
# contents of src/ and write the release record and the version stamp, in that
# order.
#
# Usage: fetch-release.sh <package dir> <name> <version> <url> <sha256>
#            [<signature url> <fingerprint>]
#        fetch-release.sh --files <package dir> <name> <version> <url> <sha256>
#            [<url> <sha256>...]
#
# The archive is a .tar.gz, .tar.xz, .tar.bz2 or .zip, by the URL's suffix.
# When every entry sits under one top folder it is extracted without that
# folder, otherwise whole. With --files each URL is a single file, not an
# archive: all of them are checked against their SHA-256, then each is stored
# as it is under its file name.
#
# With a signature the key is <package dir>/signing-key.asc, which must hold
# one primary key, the one with the pinned fingerprint. PYTHON names the
# interpreter that runs vendortree (default: python3).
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
  PYTHONPATH="${HERE}/.." "${PYTHON:-python3}" -m tools.vendortree "$@"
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

# Checks <archive> against <signature file> with the key file. The key file
# must hold exactly one primary key, whose first fingerprint is the pinned one;
# gpgv gets a keyring, in a home of its own, holding only that key.
verify_signature() {
  keyfile=$1 fingerprint=$2 archive=$3 signature=$4 work=$5
  GNUPGHOME="${work}/gnupg"
  export GNUPGHOME
  mkdir -m 0700 "${GNUPGHOME}"
  [ -n "${fingerprint}" ] || return 1
  found=$(gpg --batch --show-keys --with-colons "${keyfile}" 2>/dev/null \
    | awk -F: '$1 == "pub" { keys++ } $1 == "fpr" && !fpr { fpr = $10 }
      END { if (keys == 1) print fpr }')
  [ "${found}" = "${fingerprint}" ] || return 1
  gpg --batch --quiet --import "${keyfile}" 2>/dev/null || return 1
  gpg --batch --export "${fingerprint}" >"${work}/keyring.gpg" 2>/dev/null \
    || return 1
  gpgv --keyring "${work}/keyring.gpg" "${signature}" "${archive}" \
    >/dev/null 2>&1
}

# Prints the entries of an archive, one per line.
list_archive() {
  case $1 in
    *.zip) unzip -Z1 "$1" ;;
    *) tar -tf "$1" ;;
  esac
}

# Succeeds when every entry of the archive sits under one top folder.
has_single_top() {
  list_archive "$1" | awk '
    { sub(/^\.\//, "") }
    $0 == "" { next }
    { top = $0; sub(/\/.*/, "", top); tops[top] = 1
      if (index($0, "/")) folder[top] = 1 }
    END { for (t in tops) { n++; only = t }
      exit !(n == 1 && only in folder) }'
}

# Extracts the archive into a folder, leaving out a single top folder.
extract() {
  archive=$1 dest=$2 work=$3
  if has_single_top "${archive}"; then strip=1; else strip=0; fi
  case ${archive} in
    *.zip)
      mkdir "${work}/unzip"
      unzip -q "${archive}" -d "${work}/unzip"
      from="${work}/unzip"
      [ "${strip}" -eq 0 ] || from=$(echo "${from}"/*/)
      cp -a "${from}/." "${dest}/"
      ;;
    *.tar.gz | *.tar.xz | *.tar.bz2)
      tar -xf "${archive}" -C "${dest}" --strip-components="${strip}"
      ;;
    *) die "${archive##*/}: not a .tar.gz, .tar.xz, .tar.bz2 or .zip archive" ;;
  esac
}

# Makes src, refuses a case-insensitive filesystem, and says when the version
# pinned is already there, in which case it fails.
prepare() {
  mkdir -p "${src}"
  check_case "${src}"
  if [ -f "${stamp}" ] && [ "$(cat "${stamp}")" = "${version}" ] \
    && vendortree has-record "${src}"; then
    echo "${name} ${version} already present"
    return 1
  fi
}

# Empties src; it may be a volume mountpoint, so it is not removed.
empty_src() {
  find "${src}" -mindepth 1 -delete
}

# Writes the release record and the version stamp, in that order.
publish() {
  vendortree record "${src}"
  echo "${version}" >"${stamp}"
  echo "${name} ${version} extracted to ${src}"
}

# Checks a file against its SHA-256.
check_sha256() {
  [ "$(sha256sum "$1" | cut -d' ' -f1)" = "$2" ]
}

# Downloads each <url> <sha256> pair into ${work}/new, checking each one.
download_files() {
  while [ $# -gt 0 ]; do
    file="${work}/new/${1##*/}"
    curl -fsL --retry 3 -o "${file}" "$1" \
      || die "${name} ${version}: cannot download $1"
    check_sha256 "${file}" "$2" \
      || die "${name} ${version}: ${file##*/} does not match the pinned SHA-256"
    shift 2
  done
}

main() {
  [ $# -eq 5 ] || [ $# -eq 7 ] || die "usage: fetch-release.sh <package dir> <name> <version> <url> <sha256> [<signature url> <fingerprint>]"
  pkg=$1 name=$2 version=$3 url=$4 sha256=$5 sigurl=${6:-} fingerprint=${7:-}
  src="${pkg}/src"
  stamp="${src}/.get-version"

  prepare || return 0
  work=$(mktemp -d)
  trap 'rm -rf "${work}"' EXIT
  archive="${work}/${url##*/}"
  echo "fetching ${name} ${version}"
  curl -fsL --retry 3 -o "${archive}" "${url}" \
    || die "${name} ${version}: cannot download ${url}"
  if [ -n "${sigurl}" ]; then
    curl -fsL --retry 3 -o "${work}/signature" "${sigurl}" \
      || die "${name} ${version}: cannot download ${sigurl}"
    verify_signature "${pkg}/signing-key.asc" "${fingerprint}" "${archive}" \
      "${work}/signature" "${work}" \
      || die "${name} ${version}: bad signature on ${archive##*/}"
  fi
  check_sha256 "${archive}" "${sha256}" \
    || die "${name} ${version}: ${archive##*/} does not match the pinned SHA-256"
  empty_src
  extract "${archive}" "${src}" "${work}"
  publish
}

# Fetches single files: <package dir> <name> <version> then <url> <sha256>
# pairs.
main_files() {
  [ $# -ge 5 ] && [ $(($# % 2)) -eq 1 ] \
    || die "usage: fetch-release.sh --files <package dir> <name> <version> <url> <sha256> [<url> <sha256>...]"
  pkg=$1 name=$2 version=$3
  shift 3
  src="${pkg}/src"
  stamp="${src}/.get-version"

  prepare || return 0
  work=$(mktemp -d)
  trap 'rm -rf "${work}"' EXIT
  mkdir "${work}/new"
  echo "fetching ${name} ${version}"
  download_files "$@"
  empty_src
  cp -a "${work}/new/." "${src}/"
  publish
}

if [ "${1:-}" = --files ]; then
  shift
  main_files "$@"
else
  main "$@"
fi
