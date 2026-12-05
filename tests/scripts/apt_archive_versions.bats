# Covers: dev-image-scan R5; two-instances R45
#
# scripts/apt-archive-versions.sh, which the shared instance runs, against a
# stand-in apt-get and apt-cache, which log their arguments and answer from
# the candidates a test gives for each architecture, and a stand-in
# /etc/os-release.

# Each case exports its variables for the stand-ins.
# shellcheck disable=SC2030,SC2031
bats_require_minimum_version 1.5.0

setup() {
  work="${BATS_TEST_TMPDIR}"
  mkdir -p "${work}/bin" "${work}/scratch"
  printf 'NAME="Ubuntu"\nVERSION_ID="24.04"\nVERSION_CODENAME=noble\n' \
    >"${work}/os-release"
  # The stand-ins record each call; apt-cache answers `policy` for the
  # architecture its options name, from CANDIDATES_ARM64 and CANDIDATES_AMD64,
  # "name=version" a word, and no package it is not given.
  cat >"${work}/bin/apt-get" <<'APT'
#!/bin/sh
printf 'apt-get %s\n' "$*" >>"${APT_LOG}"
[ -z "${APT_GET_FAILS:-}" ] || exit 100
APT
  cat >"${work}/bin/apt-cache" <<'APT'
#!/bin/sh
printf 'apt-cache %s\n' "$*" >>"${APT_LOG}"
[ -z "${APT_CACHE_FAILS:-}" ] || exit 100
case "$*" in
  *APT::Architecture=arm64*) candidates="${CANDIDATES_ARM64:-}" ;;
  *APT::Architecture=amd64*) candidates="${CANDIDATES_AMD64:-}" ;;
esac
for pin in ${candidates}; do
  printf '%s:\n  Installed: (none)\n  Candidate: %s\n' "${pin%%=*}" "${pin#*=}"
done
for name in ${NO_CANDIDATE:-}; do
  printf '%s:\n  Installed: (none)\n  Candidate: (none)\n' "${name}"
done
APT
  chmod +x "${work}/bin/apt-get" "${work}/bin/apt-cache"
  export PATH="${work}/bin:${PATH}" APT_LOG="${work}/apt.log"
  export APT_OS_RELEASE="${work}/os-release"
  : >"${APT_LOG}"
}

# Runs the helper in the scratch folder, as the shared call does.
helper() {
  cd "${work}/scratch" || return 1
  run --separate-stderr sh "${BATS_TEST_DIRNAME}/../../scripts/apt-archive-versions.sh" "$@"
}

# Covers: two-instances R45
@test "it prints each package's candidate, the newest of the two architectures' by dpkg" {
  export CANDIDATES_ARM64='curl=8.5.0-2ubuntu10.16 zlib1g=1:1.3.dfsg-3.1ubuntu2.3'
  export CANDIDATES_AMD64='curl=8.5.0-2ubuntu10.17 zlib1g=1:1.3.dfsg-3.1ubuntu2.1'

  helper 24.04 curl zlib1g

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "curl 8.5.0-2ubuntu10.17
zlib1g 1:1.3.dfsg-3.1ubuntu2.3" ]]
}

# Covers: two-instances R45
@test "a package one architecture's archive lacks is the other's, and one neither has is not printed" {
  export CANDIDATES_ARM64='gcc-x86-64-linux-gnu=4:13.2.0-7ubuntu1'
  export CANDIDATES_AMD64='clang-18=1:18.1.3-1ubuntu1'
  export NO_CANDIDATE='ghost'

  helper 24.04 clang-18 gcc-x86-64-linux-gnu ghost

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "clang-18 1:18.1.3-1ubuntu1
gcc-x86-64-linux-gnu 4:13.2.0-7ubuntu1" ]]
}

# Covers: two-instances R45
@test "apt keeps its state, cache and sources in the scratch folder, reads no other source, preference or configuration, and knows both architectures" {
  export CANDIDATES_ARM64='curl=1'

  helper 24.04 curl

  [[ "${status}" -eq 0 ]]
  here="${work}/scratch"
  run grep '^apt-get ' "${APT_LOG}"
  [[ "${lines[0]}" == *"-o Dir::State=${here}/"* ]]
  [[ "${lines[0]}" == *"-o Dir::Cache=${here}/"* ]]
  [[ "${lines[0]}" == *"-o Dir::Etc::SourceList=${here}/sources.list"* ]]
  [[ "${lines[0]}" == *"-o Dir::Etc::SourceParts=/dev/null"* ]]
  [[ "${lines[0]}" == *"-o Dir::Etc::Preferences=/dev/null"* ]]
  [[ "${lines[0]}" == *"-o Dir::Etc::PreferencesParts=/dev/null"* ]]
  [[ "${lines[0]}" == *"-o APT::Architectures::=arm64"* ]]
  [[ "${lines[0]}" == *"-o APT::Architectures::=amd64"* ]]
  [[ "${lines[0]}" == *" update"* ]]
  run grep '^apt-cache ' "${APT_LOG}"
  [[ "${#lines[@]}" -eq 2 ]]
  [[ "${lines[0]}" == *"-o APT::Architecture=arm64"*" policy curl" ]]
  [[ "${lines[1]}" == *"-o APT::Architecture=amd64"*" policy curl" ]]
  for line in "${lines[@]}"; do
    [[ "${line}" == *"-o Dir::State=${here}/"* ]]
    [[ "${line}" == *"-o Dir::Etc::SourceList=${here}/sources.list"* ]]
  done
}

# Covers: two-instances R45
@test "the source lists name both archives and both architectures, in the three suites and all four components" {
  export CANDIDATES_ARM64='curl=1'

  helper 24.04 curl

  [[ "${status}" -eq 0 ]]
  sources="$(<"${work}/scratch/sources.list")"
  for suite in noble noble-updates noble-security; do
    [[ "${sources}" == *"[arch=arm64 "*"] http://ports.ubuntu.com/ubuntu-ports ${suite} main restricted universe multiverse"* ]]
  done
  [[ "${sources}" == *"[arch=amd64 "*"] http://archive.ubuntu.com/ubuntu noble main restricted universe multiverse"* ]]
  [[ "${sources}" == *"[arch=amd64 "*"] http://archive.ubuntu.com/ubuntu noble-updates main restricted universe multiverse"* ]]
  [[ "${sources}" == *"[arch=amd64 "*"] http://security.ubuntu.com/ubuntu noble-security main restricted universe multiverse"* ]]
  [[ "$(wc -l <"${work}/scratch/sources.list")" -eq 6 ]]
}

# Covers: two-instances R45
@test "a base the shared instance's release is not says so and exits 3, before apt runs" {
  helper 22.04 curl

  [[ "${status}" -eq 3 ]]
  [[ "${stderr}" == "apt-pin-versions: the base is ubuntu:22.04, the shared instance runs Ubuntu 24.04" ]]
  [[ ! -s "${APT_LOG}" ]]
}

# Covers: two-instances R45
@test "a failed apt-get update fails the run and prints no version" {
  export APT_GET_FAILS=1 CANDIDATES_ARM64='curl=1'

  helper 24.04 curl

  [[ "${status}" -ne 0 ]]
  [[ -z "${output}" ]]
}

# Covers: two-instances R45
@test "a failed policy query fails the run and prints no version" {
  export APT_CACHE_FAILS=1

  helper 24.04 curl

  [[ "${status}" -ne 0 ]]
  [[ -z "${output}" ]]
}

@test "it needs a base version and a package" {
  helper 24.04

  [[ "${status}" -eq 2 ]]
  [[ "${stderr}" == *usage* ]]
}
