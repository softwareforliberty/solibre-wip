#!/bin/sh
#
# Task: prints the version each Ubuntu archive offers for the packages given
#
# Print the version each Ubuntu archive offers for the packages given, for
# scripts/image-build/print-apt-pins.sh (two-instances R45), as "<name>
# <candidate>", the newest of the arm64 archive's and the amd64 archives', by
# dpkg's order, and nothing for a package neither has:
#
# When:    when image-build/print-apt-pins.sh asks.
# How:     run (sh) in the shared instance.
# Started: image-build/print-apt-pins.sh.
#
#   curl 8.5.0-2ubuntu10.17
#
# The shared instance runs it in a shared scratch folder of its own, where it
# keeps apt's state, cache and source lists, and reads no other source,
# preference or configuration, so nothing the dev image installed, pinned or
# configured changes the answer. The suites are the release's own, its
# codename's, with -updates and -security, and all four components.
#
# Usage: print-apt-archive-versions.sh <version> <package>...
#
# <version> is the Ubuntu release the Dockerfile's base names. When the shared
# instance runs another, it prints the line apt-pin-versions says and exits 3.
#
# The environment names the file it reads, for the tests: APT_OS_RELEASE
# (default /etc/os-release).
#
# Guides: languages/SH

set -eu

readonly USAGE='usage: print-apt-archive-versions.sh <version> <package>...'
readonly KEYRING=/usr/share/keyrings/ubuntu-archive-keyring.gpg
readonly COMPONENTS='main restricted universe multiverse'

# Runs an apt tool with apt's state, cache and source list in the scratch
# folder, and no other source, preference or configuration file, for both
# architectures.
apt_run() (
  tool="$1"
  shift
  "${tool}" \
    -o "Dir::State=${PWD}/state" -o "Dir::Cache=${PWD}/cache" \
    -o "Dir::Etc::SourceList=${PWD}/sources.list" \
    -o Dir::Etc::SourceParts=/dev/null -o Dir::Etc::Preferences=/dev/null \
    -o Dir::Etc::PreferencesParts=/dev/null \
    -o APT::Architectures::=arm64 -o APT::Architectures::=amd64 \
    -o APT::Sandbox::User=root -o Acquire::Languages=none "$@"
)

# Prints "<name> <candidate>" for each package apt-cache policy lists, with the
# architecture given as the native one.
policy() (
  arch="$1"
  shift
  listing="$(LC_ALL=C apt_run apt-cache -o "APT::Architecture=${arch}" \
    policy "$@")" || exit 1
  printf '%s\n' "${listing}" \
    | awk '/^[^ ].*:$/ { name = substr($0, 1, length($0) - 1) }
      /^  Candidate: / && $2 != "(none)" { print name, $2 }'
)

# Writes the source lists: the arm64 archive's three suites of the codename
# given, and the amd64 archives' three.
write_sources() (
  codename="$1"
  : >sources.list
  for suite in "${codename}" "${codename}-updates" "${codename}-security"; do
    printf 'deb [arch=arm64 signed-by=%s] %s %s %s\n' "${KEYRING}" \
      http://ports.ubuntu.com/ubuntu-ports "${suite}" "${COMPONENTS}" \
      >>sources.list
  done
  for suite in "${codename}" "${codename}-updates"; do
    printf 'deb [arch=amd64 signed-by=%s] %s %s %s\n' "${KEYRING}" \
      http://archive.ubuntu.com/ubuntu "${suite}" "${COMPONENTS}" \
      >>sources.list
  done
  printf 'deb [arch=amd64 signed-by=%s] %s %s-security %s\n' "${KEYRING}" \
    http://security.ubuntu.com/ubuntu "${codename}" "${COMPONENTS}" \
    >>sources.list
)

# Prints each name once with its newest candidate, from the "<name> <candidate>"
# lines on the input.
newest() (
  best_name=''
  best=''
  LC_ALL=C sort -k1,1 | {
    while read -r name candidate; do
      if [ "${name}" != "${best_name}" ]; then
        [ -z "${best_name}" ] || printf '%s %s\n' "${best_name}" "${best}"
        best_name="${name}"
        best="${candidate}"
      elif dpkg --compare-versions "${candidate}" gt "${best}"; then
        best="${candidate}"
      fi
    done
    [ -z "${best_name}" ] || printf '%s %s\n' "${best_name}" "${best}"
  }
)

main() {
  if [ "$#" -lt 2 ]; then
    printf '%s\n' "${USAGE}" >&2
    script_log_reason 'the arguments do not match the usage'
    exit 2
  fi
  base="$1"
  shift
  # shellcheck source=/dev/null # The shared instance's own release file.
  . "${APT_OS_RELEASE:-/etc/os-release}"
  if [ "${VERSION_ID}" != "${base}" ]; then
    printf 'apt-pin-versions: the base is ubuntu:%s, the shared instance runs Ubuntu %s\n' \
      "${base}" "${VERSION_ID}" >&2
    exit 3
  fi
  mkdir -p state/lists/partial cache/archives/partial
  write_sources "${VERSION_CODENAME}"
  apt_run apt-get update -qq >/dev/null
  # Each architecture's answer is taken whole first: a failure in a pipeline
  # would not stop the run.
  arm64="$(policy arm64 "$@")"
  amd64="$(policy amd64 "$@")"
  printf '%s\n%s\n' "${arm64}" "${amd64}" | grep . | newest
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../lib/script-log.sh"
script_log_start "$@"
main "$@"
