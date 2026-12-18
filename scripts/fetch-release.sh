#!/bin/sh
#
# Task: fetches one pinned vendor release and checks its signature and hash
#
# Fetch one pinned release into <package dir>/src, or into $VENDOR_SRC when
# that is set (the stage `store vendor fill` gives, shared-store R11):
# download it, check upstream's signature where there is one, check the pinned
# SHA-256, then replace the contents of src/ and write the release record and
# the version stamp, in that order.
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

set -eu

HERE=$(cd "$(dirname "$0")" && pwd)

# shellcheck source=scripts/lib/remove-what-a-run-made.sh
. "${HERE}/lib/remove-what-a-run-made.sh"

die() {
  printf 'error: %s\n' "$*" >&2
  script_log_reason "$*"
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
verify_signature() (
  keyfile=$1 fingerprint=$2 archive=$3 signature=$4 scratch=$5
  GNUPGHOME="${scratch}/gnupg"
  export GNUPGHOME
  mkdir -m 0700 "${GNUPGHOME}" || exit 1
  if [ -z "${fingerprint}" ]; then
    echo 'fetch-release: no pinned key fingerprint' >&2
    exit 1
  fi
  found=$(gpg --batch --show-keys --with-colons "${keyfile}" 2>/dev/null \
    | awk -F: '$1 == "pub" { keys++ } $1 == "fpr" && !fpr { fpr = $10 }
      END { if (keys == 1) print fpr }')
  if [ "${found}" != "${fingerprint}" ]; then
    printf 'fetch-release: %s holds key %s, not the pinned %s\n' \
      "${keyfile##*/}" "${found:-none, or more than one}" "${fingerprint}" >&2
    exit 1
  fi
  gpg --batch --quiet --import "${keyfile}" 2>/dev/null || exit 1
  gpg --batch --export "${fingerprint}" >"${scratch}/keyring.gpg" 2>/dev/null \
    || exit 1
  if ! gpgv --keyring "${scratch}/keyring.gpg" "${signature}" "${archive}" \
    >/dev/null 2>&1; then
    echo 'fetch-release: gpgv rejects the signature' >&2
    exit 1
  fi
)

# Prints the entries of an archive, one per line.
list_archive() {
  case $1 in
    *.zip) unzip -Z1 "$1" ;;
    *) tar -tf "$1" ;;
  esac
}

# Prints how many leading path components extraction strips: 0 unless every
# entry of the archive sits under one top folder; 1 for that folder, and 2
# when the entries also begin with ./, which tar counts as a component.
strip_count() {
  list_archive "$1" | awk '
    { dot = ($0 ~ /^\.\//); sub(/^\.\//, "") }
    $0 == "" { next }
    { if (!dot) { undotted = 1 }
      top = $0; sub(/\/.*/, "", top); tops[top] = 1
      if (index($0, "/")) folder[top] = 1 }
    END { for (t in tops) { n++; only = t }
      print (n == 1 && only in folder) ? (undotted ? 1 : 2) : 0 }'
}

# Extracts the archive into a folder, leaving out a single top folder. It runs
# in a subshell, so its variables are its own.
extract() (
  archive=$1 dest=$2 scratch=$3
  strip=$(strip_count "${archive}")
  case ${archive} in
    *.zip)
      mkdir "${scratch}/unzip"
      unzip -q "${archive}" -d "${scratch}/unzip"
      from="${scratch}/unzip"
      if [ "${strip}" -ne 0 ]; then
        for top in "${scratch}/unzip"/*/; do from=${top}; done
      fi
      cp -R -P -p "${from}/." "${dest}/"
      ;;
    *.tar.gz | *.tar.xz | *.tar.bz2)
      tar -xf "${archive}" -C "${dest}" --strip-components="${strip}"
      ;;
    *) die "${archive##*/}: not a .tar.gz, .tar.xz, .tar.bz2 or .zip archive" ;;
  esac
)

# Makes src and refuses a case-insensitive filesystem. A failure of either
# stops the script.
prepare() {
  mkdir -p "${src}"
  check_case "${src}"
}

# Succeeds when the version pinned is already there with its record.
is_current() {
  [ -f "${stamp}" ] && [ "$(cat "${stamp}")" = "${version}" ] \
    && vendortree has-record "${src}"
}

# Empties src; it may be a volume mountpoint, so it is not removed.
empty_src() {
  find "${src}" -mindepth 1 -delete
}

# Writes the release record and the version stamp, in that order.
publish() {
  vendortree record "${src}"
  printf '%s\n' "${version}" >"${stamp}"
  printf '%s %s extracted to %s\n' "${name}" "${version}" "${src}"
}

# Checks a file against its SHA-256.
check_sha256() {
  [ "$(sha256sum "$1" | cut -d' ' -f1)" = "$2" ]
}

# Downloads each <url> <sha256> pair into ${work}/new, checking each one.
download_files() (
  while [ $# -gt 0 ]; do
    file="${work}/new/${1##*/}"
    curl -fsL --retry 3 -o "${file}" "$1" \
      || die "${name} ${version}: cannot download $1"
    check_sha256 "${file}" "$2" \
      || die "${name} ${version}: ${file##*/} does not match the pinned SHA-256"
    shift 2
  done
)

# Fetches one archive: <package dir> <name> <version> <url> <sha256>, then a
# signature URL and the pinned fingerprint when there is a signature.
main_release() {
  [ $# -eq 5 ] || [ $# -eq 7 ] || die "usage: fetch-release.sh <package dir> <name> <version> <url> <sha256> [<signature url> <fingerprint>]"
  pkg=$1 name=$2 version=$3 url=$4 sha256=$5 sigurl=${6:-} fingerprint=${7:-}
  src="${VENDOR_SRC:-${pkg}/src}"
  stamp="${src}/.get-version"

  prepare
  if is_current; then
    printf '%s %s already present\n' "${name}" "${version}"
    return 0
  fi
  # shellcheck disable=SC2119 # No suffix: no containers here.
  cleanup_init
  work=${CLEANUP_DIR}
  archive="${work}/${url##*/}"
  printf 'fetching %s %s\n' "${name}" "${version}"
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
  src="${VENDOR_SRC:-${pkg}/src}"
  stamp="${src}/.get-version"

  prepare
  if is_current; then
    printf '%s %s already present\n' "${name}" "${version}"
    return 0
  fi
  # shellcheck disable=SC2119 # No suffix: no containers here.
  cleanup_init
  work=${CLEANUP_DIR}
  mkdir "${work}/new"
  printf 'fetching %s %s\n' "${name}" "${version}"
  download_files "$@"
  empty_src
  cp -R -P -p "${work}/new/." "${src}/"
  publish
}

main() {
  if [ "${1:-}" = --files ]; then
    shift
    main_files "$@"
  else
    main_release "$@"
  fi
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/lib/script-log.sh"
script_log_start "$@"
main "$@"
