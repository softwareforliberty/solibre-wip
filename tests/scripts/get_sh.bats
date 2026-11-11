# Covers: console-shell R1, R4, R5, R6; gui-toolchain R7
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
readonly LIBRARIES=vendor/libraries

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

# The libraries of gui-toolchain R7: the folder, the version, the SHA-256 and,
# for the four that are signed, the signer's fingerprint.
readonly LLVM=${LIBRARIES}/org.llvm.libcxx
readonly FREETYPE=${LIBRARIES}/org.freetype
readonly HARFBUZZ=${LIBRARIES}/io.github.harfbuzz
readonly LIBEVDEV=${LIBRARIES}/org.freedesktop.libevdev
readonly MTDEV=${LIBRARIES}/org.bitmath.mtdev
readonly LIBINPUT=${LIBRARIES}/org.freedesktop.libinput
readonly XKBCOMMON=${LIBRARIES}/org.xkbcommon
readonly XKEYBOARD_CONFIG=${LIBRARIES}/org.freedesktop.xkeyboard-config

@test "LLVM is pinned at 18.1.8 and its signer's fingerprint (R7)" {
  [[ "$(pin "${LLVM}" VERSION)" == 18.1.8 ]]
  [[ "$(pin "${LLVM}" SHA256)" == 0b58557a6d32ceee97c8d533a59b9212d87e0fc4d2833924eb6c611247db2f2a ]]
  [[ "$(pin "${LLVM}" FINGERPRINT)" == 474E22316ABF4785A88C6E8EA2C794A986419D8A ]]
  [[ "$(pin "${LLVM}" URL)" == 'https://github.com/llvm/llvm-project/releases/download/llvmorg-${VERSION}/llvm-project-${VERSION}.src.tar.xz' ]]
}

@test "FreeType is pinned at 2.15.0 and its signer's fingerprint (R7)" {
  [[ "$(pin "${FREETYPE}" VERSION)" == 2.15.0 ]]
  [[ "$(pin "${FREETYPE}" SHA256)" == 93cd47eb719c325107f2d3cf087d06299e944c3b48a40b55537302304dea1dd5 ]]
  [[ "$(pin "${FREETYPE}" FINGERPRINT)" == E30674707856409FF1948010BE6C3AAC63AD8E3F ]]
  [[ "$(pin "${FREETYPE}" URL)" == 'https://download.savannah.gnu.org/releases/freetype/freetype-${VERSION}.tar.xz' ]]
}

@test "HarfBuzz is pinned at 15.1.0 with a SHA-256 and no signature (R7)" {
  [[ "$(pin "${HARFBUZZ}" VERSION)" == 15.1.0 ]]
  [[ "$(pin "${HARFBUZZ}" SHA256)" == 0fc7c565443a5f4be7da65ac5ee5bd737d9b158dc908708b7689a0a5796b0c8d ]]
  [[ "$(pin "${HARFBUZZ}" URL)" == 'https://github.com/harfbuzz/harfbuzz/releases/download/${VERSION}/harfbuzz-${VERSION}.tar.xz' ]]
}

@test "libevdev is pinned at 1.14.0 and its signer's fingerprint (R7)" {
  [[ "$(pin "${LIBEVDEV}" VERSION)" == 1.14.0 ]]
  [[ "$(pin "${LIBEVDEV}" SHA256)" == 5a0966c7110648665983848bad696c7acba614a2160d2865d535397101007332 ]]
  [[ "$(pin "${LIBEVDEV}" FINGERPRINT)" == 3C2C43D9447D5938EF4551EBE23B7E70B467F0BF ]]
  [[ "$(pin "${LIBEVDEV}" URL)" == 'https://www.freedesktop.org/software/libevdev/libevdev-${VERSION}.tar.xz' ]]
}

@test "mtdev is pinned at 1.1.7 from bitmath.se with only a SHA-256 (R7)" {
  [[ "$(pin "${MTDEV}" VERSION)" == 1.1.7 ]]
  [[ "$(pin "${MTDEV}" SHA256)" == a107adad2101fecac54ac7f9f0e0a0dd155d954193da55c2340c97f2ff1d814e ]]
  [[ "$(pin "${MTDEV}" URL)" == 'https://bitmath.se/org/code/mtdev/mtdev-${VERSION}.tar.bz2' ]]
}

@test "libinput is pinned at 1.32.0 from GitLab's tag archive (R7)" {
  [[ "$(pin "${LIBINPUT}" VERSION)" == 1.32.0 ]]
  [[ "$(pin "${LIBINPUT}" SHA256)" == 7dd6c1ca964c86eb6810ccd6639cda634e68bdca43bf3afec39e94e942fac8d4 ]]
  [[ "$(pin "${LIBINPUT}" URL)" == 'https://gitlab.freedesktop.org/libinput/libinput/-/archive/${VERSION}/libinput-${VERSION}.tar.gz' ]]
}

@test "libxkbcommon is pinned at 1.13.2 from GitHub's tag archive (R7)" {
  [[ "$(pin "${XKBCOMMON}" VERSION)" == 1.13.2 ]]
  [[ "$(pin "${XKBCOMMON}" SHA256)" == acc4d5f7c3cbba5f9f8d08d8bdbeede84ecede46792f47929aa9321873385528 ]]
  [[ "$(pin "${XKBCOMMON}" URL)" == 'https://github.com/xkbcommon/libxkbcommon/archive/refs/tags/xkbcommon-${VERSION}.tar.gz' ]]
}

@test "xkeyboard-config is pinned at 2.48 and its signer's fingerprint (R7)" {
  [[ "$(pin "${XKEYBOARD_CONFIG}" VERSION)" == 2.48 ]]
  [[ "$(pin "${XKEYBOARD_CONFIG}" SHA256)" == b77041324f0109f77161ee43743fe04baa485866af8460d31e476ad3f7648fd5 ]]
  [[ "$(pin "${XKEYBOARD_CONFIG}" FINGERPRINT)" == FFB4CCD275AAA422F5F9808E0661D98FC933A145 ]]
  [[ "$(pin "${XKEYBOARD_CONFIG}" URL)" == 'https://x.org/releases/individual/data/xkeyboard-config/xkeyboard-config-${VERSION}.tar.xz' ]]
}

@test "the signed libraries' keys are single keys with the pinned fingerprints (R7)" {
  local pkg
  for pkg in "${LLVM}" "${FREETYPE}" "${LIBEVDEV}" "${XKEYBOARD_CONFIG}"; do
    [[ -n "$(pin "${pkg}" FINGERPRINT)" ]]
    [[ "$(key_fingerprints "${pkg}")" == "$(pin "${pkg}" FINGERPRINT)" ]]
  done
}

@test "the signed libraries pass the .sig of their archives (R7)" {
  local pkg
  for pkg in "${LLVM}" "${FREETYPE}" "${LIBEVDEV}" "${XKEYBOARD_CONFIG}"; do
    grep -q '"${URL}.sig" "${FINGERPRINT}"' "${pkg}/get.sh"
  done
}

@test "the unsigned libraries pass only a SHA-256 and have no key (R7)" {
  local pkg
  for pkg in "${HARFBUZZ}" "${MTDEV}" "${LIBINPUT}" "${XKBCOMMON}"; do
    run grep -q '^FINGERPRINT=\|"${URL}\.' "${pkg}/get.sh"
    [[ "${status}" -eq 1 ]]
    [[ ! -e "${pkg}/signing-key.asc" ]]
  done
}

@test "git tracks the libraries' keys and ignores their sources (R7)" {
  local pkg
  for pkg in "${LLVM}" "${FREETYPE}" "${LIBEVDEV}" "${XKEYBOARD_CONFIG}"; do
    run git check-ignore "${pkg}/signing-key.asc"
    [[ "${status}" -eq 1 ]]
  done
  run git check-ignore "${LLVM}/src/x" "${FREETYPE}/src/x" "${HARFBUZZ}/src/x" \
    "${LIBEVDEV}/src/x" "${MTDEV}/src/x" "${LIBINPUT}/src/x" \
    "${XKBCOMMON}/src/x" "${XKEYBOARD_CONFIG}/src/x"
  [[ "${status}" -eq 0 ]]
  [[ "${#lines[@]}" -eq 8 ]]
}

@test "each library's get.sh names its package to the helper (R7)" {
  grep -q 'fetch-release.sh" "${HERE}" llvm ' "${LLVM}/get.sh"
  grep -q 'fetch-release.sh" "${HERE}" freetype ' "${FREETYPE}/get.sh"
  grep -q 'fetch-release.sh" "${HERE}" harfbuzz ' "${HARFBUZZ}/get.sh"
  grep -q 'fetch-release.sh" "${HERE}" libevdev ' "${LIBEVDEV}/get.sh"
  grep -q 'fetch-release.sh" "${HERE}" mtdev ' "${MTDEV}/get.sh"
  grep -q 'fetch-release.sh" "${HERE}" libinput ' "${LIBINPUT}/get.sh"
  grep -q 'fetch-release.sh" "${HERE}" libxkbcommon ' "${XKBCOMMON}/get.sh"
  grep -q 'fetch-release.sh" "${HERE}" xkeyboard-config ' "${XKEYBOARD_CONFIG}/get.sh"
}
