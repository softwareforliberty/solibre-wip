# Covers: console-shell R1, R4, R5, R6
#
# Each get.sh holds its pins and hands them to the fetch helper; the committed
# keys are the pinned signers' and git tracks them. Offline: the downloads are
# the audit's and `make vendor`'s.
#
# shellcheck disable=SC2016 # the patterns and lines hold a literal ${...}

readonly MUSL=vendor/libraries/org.libc.musl
readonly BASH_PKG=vendor/commands/org.gnu.bash
readonly TOYBOX=vendor/commands/net.landley.toybox
readonly KERNEL=vendor/kernel/org.kernel.linux

# Prints a variable's value as a get.sh assigns it, quotes removed.
pin() {
  sed -n "s/^$2=\"\{0,1\}\([^\"]*\)\"\{0,1\}\$/\1/p" "$1/get.sh"
}

# Prints the fingerprints of a key file's primary keys.
key_fingerprints() {
  gpg --batch --show-keys --with-colons "$1/signing-key.asc" \
    | awk -F: '$1 == "pub" { want = 1 } $1 == "fpr" && want { print $10; want = 0 }'
}

@test "musl is pinned at 1.2.6 with the release's SHA-256 (R1)" {
  [[ "$(pin "${MUSL}" VERSION)" == 1.2.6 ]]
  [[ "$(pin "${MUSL}" SHA256)" == d585fd3b613c66151fc3249e8ed44f77020cb5e6c1e635a616d3f9f82460512a ]]
}

@test "Bash is pinned at the plain 5.3 release (R1)" {
  [[ "$(pin "${BASH_PKG}" VERSION)" == 5.3 ]]
  [[ "$(pin "${BASH_PKG}" SHA256)" == 0d5cd86965f869a26cf64f4b71be7b96f90a3ba8b3d74e27e8e9d9d5550f31ba ]]
  [[ "$(pin "${BASH_PKG}" URL)" == 'https://ftp.gnu.org/gnu/bash/bash-${VERSION}.tar.gz' ]]
}

@test "toybox is pinned at 0.8.15 with a SHA-256 and no signature (R1, R4)" {
  [[ "$(pin "${TOYBOX}" VERSION)" == 0.8.15 ]]
  [[ "$(pin "${TOYBOX}" SHA256)" == 44e2bab43dfe2c171743297631ce558c6d9ed38b87a66fd751cef617574b375e ]]
  run grep -q '^FINGERPRINT=\|"${URL}\.' "${TOYBOX}/get.sh"
  [[ "${status}" -eq 1 ]]
}

@test "the kernel keeps its pin and passes no signature (R6)" {
  [[ "$(pin "${KERNEL}" VERSION)" == 7.3.3 ]]
  [[ "$(pin "${KERNEL}" SHA256)" == 79c66dde66cd96877fcde8f7d36aec946b1f423d2b97b5a7b1751b75c764f3d1 ]]
  run grep -q '^FINGERPRINT=\|"${URL}\.' "${KERNEL}/get.sh"
  [[ "${status}" -eq 1 ]]
}

@test "each get.sh ends in one exec of the fetch helper (R5)" {
  local get
  for get in vendor/*/*/get.sh; do
    [[ "$(grep -c 'exec sh .*scripts/fetch-release.sh' "${get}")" -eq 1 ]]
    [[ "$(grep -c '^exec ' "${get}")" -eq 1 ]]
  done
}

@test "the keys of musl and Bash are single keys with the pinned fingerprints (R4)" {
  [[ "$(key_fingerprints "${MUSL}")" == "$(pin "${MUSL}" FINGERPRINT)" ]]
  [[ "$(key_fingerprints "${BASH_PKG}")" == "$(pin "${BASH_PKG}" FINGERPRINT)" ]]
  [[ "$(pin "${MUSL}" FINGERPRINT)" == 836489290BB6B70F99FFDA0556BCDB593020450F ]]
  [[ "$(pin "${BASH_PKG}" FINGERPRINT)" == 7C0135FB088AAF6C66C650B9BB5869F064EA74AB ]]
}

@test "the signed packages pass the .asc and .sig of their archives (R4)" {
  grep -q '"${URL}.asc" "${FINGERPRINT}"' "${MUSL}/get.sh"
  grep -q '"${URL}.sig" "${FINGERPRINT}"' "${BASH_PKG}/get.sh"
}

@test "git tracks the keys and ignores the sources (R1)" {
  run git check-ignore "${MUSL}/signing-key.asc" "${BASH_PKG}/signing-key.asc"
  [[ "${status}" -eq 1 ]]
  run git check-ignore "${MUSL}/src/x" "${BASH_PKG}/src/x" "${TOYBOX}/src/x"
  [[ "${status}" -eq 0 ]]
  [[ "${#lines[@]}" -eq 3 ]]
}
