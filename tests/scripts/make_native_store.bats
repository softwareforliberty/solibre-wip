# Covers: shared-store R16, R19, R20
#
# The native builds through the store, with the real Makefile, the real store
# tool and stand-in build tools: a build with an unchanged key is made once,
# in a stage, and found in the store by every other work volume.
# shellcheck disable=SC2016 # The stand-in tools are scripts, whose shell expands these.
# shellcheck disable=SC2030,SC2031 # Each case sets its own status and output.

setup() {
  work="$(mktemp -d)"
  store="${work}/store"
  cp -R Makefile tools config src scripts "${work}/"
  mkdir -p "${work}/bin" "${work}/vendor/libraries/org.llvm.libcxx/src/runtimes"
  printf 'VERSION=1\n' >"${work}/vendor/libraries/org.llvm.libcxx/get.sh"
  printf '1\n' >"${work}/vendor/libraries/org.llvm.libcxx/src/.get-version"
  export LOG="${work}/tools.log"
  : >"${LOG}"
  # CMake says where the build will install; Ninja installs there, under the
  # DESTDIR the store gives, and builds in the folder CMake was given.
  cat >"${work}/bin/cmake" <<'TOOL'
#!/bin/sh
[ "$1" != --version ] || { echo 'fake cmake 1'; exit 0; }
echo cmake >>"${LOG}"
while [ $# -gt 0 ]; do
  case "$1" in
    -B) build="$2"; shift ;;
    -DCMAKE_INSTALL_PREFIX=*) prefix="${1#*=}" ;;
    *) ;;
  esac
  shift
done
printf '%s\n' "${prefix}" >"${build}/prefix"
TOOL
  cat >"${work}/bin/ninja" <<'TOOL'
#!/bin/sh
[ "$1" != --version ] || { echo 'fake ninja 1'; exit 0; }
echo ninja >>"${LOG}"
build="$2"
prefix="$(cat "${build}/prefix")"
mkdir -p "${DESTDIR}${prefix}/lib" "${DESTDIR}${prefix}/include/c++/v1"
echo "libc++ ${LIBCXX_STAND_IN:-1}" >"${DESTDIR}${prefix}/lib/libc++.so.1"
echo vector >"${DESTDIR}${prefix}/include/c++/v1/vector"
TOOL
  # The C compiler says what it is, then does the real work, for the native
  # archives; the C++ compiler is only asked what it is.
  real_clang="$(command -v clang-18)"
  printf '#!/bin/sh\n[ "$1" != --version ] || { echo "fake clang-18 ${FAKE_CLANG_VERSION:-1}"; exit 0; }\nexec "%s" "$@"\n' \
    "${real_clang}" >"${work}/bin/clang-18"
  printf '#!/bin/sh\necho "fake clang++-18 ${FAKE_CLANG_VERSION:-1}"\n' >"${work}/bin/clang++-18"
  # Meson: setup says where the build installs and which library it makes,
  # and install writes that library under the DESTDIR the store gives.
  cat >"${work}/bin/meson" <<'TOOL'
#!/bin/sh
[ "$1" != --version ] || { echo 'fake meson 1'; exit 0; }
case "$1" in
  setup)
    build="$2"
    src="$3"
    shift 3
    for arg; do
      case "${arg}" in --prefix=*) prefix="${arg#*=}" ;; *) ;; esac
    done
    case "${src}" in
      *freetype*) lib=libfreetype.so.6 ;;
      *) lib=libharfbuzz.so.0 ;;
    esac
    echo "meson ${lib}" >>"${LOG}"
    mkdir -p "${build}"
    printf '%s\n%s\n' "${prefix}" "${lib}" >"${build}/where"
    ;;
  install)
    where="${3}/where"
    prefix="$(sed -n 1p "${where}")"
    lib="$(sed -n 2p "${where}")"
    mkdir -p "${DESTDIR}${prefix}/lib/pkgconfig" "${DESTDIR}${prefix}/include"
    echo "${lib} ${LIBRARY_STAND_IN:-1}" >"${DESTDIR}${prefix}/lib/${lib}"
    ;;
  *) ;;
esac
TOOL
  for package in org.freetype io.github.harfbuzz io.github.adah1972.libunibreak \
    io.github.tehreer.sheenbidi; do
    mkdir -p "${work}/vendor/libraries/${package}/src"
    printf 'VERSION=1\n' >"${work}/vendor/libraries/${package}/get.sh"
    printf '1\n' >"${work}/vendor/libraries/${package}/src/.get-version"
  done
  mkdir -p "${work}/vendor/libraries/io.github.adah1972.libunibreak/src/src" \
    "${work}/vendor/libraries/io.github.tehreer.sheenbidi/src/Source" \
    "${work}/vendor/libraries/io.github.tehreer.sheenbidi/src/Headers/SheenBidi"
  printf 'int unibreak_one;\n' >"${work}/vendor/libraries/io.github.adah1972.libunibreak/src/src/one.c"
  printf 'int unibreak_two;\n' >"${work}/vendor/libraries/io.github.adah1972.libunibreak/src/src/two.c"
  printf 'int sheenbidi_unit;\n' >"${work}/vendor/libraries/io.github.tehreer.sheenbidi/src/Source/SheenBidi.c"
  chmod +x "${work}"/bin/*
  PATH="${work}/bin:${PATH}"
}

teardown() {
  rm -rf "${work}"
}

# Runs the native runtime's goal in the scratch checkout.
native_runtime() {
  run make -C "${work}" _libcxx-native "STORE=${store}"
  [[ "${status}" -eq 0 ]] || printf '%s\n' "${output}" >&3
}

# Prints how many times a stand-in tool ran.
ran() {
  grep -c "^$1\$" "${LOG}" || true
}

# Starts again in a work volume of its own, as another checkout's is.
new_work_volume() {
  rm -rf "${work}/build"
}

@test "a miss builds once, in the store, and links the prefix to the entry" {
  native_runtime

  [[ "${status}" -eq 0 ]]
  [[ "$(ran cmake)" -eq 1 ]]
  [[ "$(ran ninja)" -eq 1 ]]
  prefix="${work}/build/obj/libcxx-native/prefix"
  [[ -L "${prefix}" ]]
  [[ "$(readlink "${prefix}")" == "${store}/builds/"* ]]
  [[ "$(cat "${prefix}/lib/libc++.so.1")" == "libc++ 1" ]]
  [[ -f "${prefix}/include/c++/v1/vector" ]]
}

@test "the build is configured with the prefix the Makefile names, which the link holds" {
  native_runtime

  entry="$(readlink "${work}/build/obj/libcxx-native/prefix")"
  [[ -d "${entry}" ]]
  [[ "$(cat "${work}/build/obj/libcxx-native/prefix/lib/libc++.so.1")" == "libc++ 1" ]]
  [[ "${status}" -eq 0 ]]
}

@test "the work volume keeps no build tree, only the link and the stamp" {
  native_runtime

  [[ "$(ls -A "${work}/build/obj/libcxx-native")" == prefix ]]
  [[ "$(cat "${work}/build/obj/stamps/libcxx-native")" =~ ^[0-9a-f]{64}$ ]]
  [[ -z "$(ls -A "${store}/stage")" ]]
}

@test "a run with nothing changed builds nothing" {
  native_runtime
  : >"${LOG}"

  native_runtime

  [[ "${status}" -eq 0 ]]
  [[ ! -s "${LOG}" ]]
}

@test "a second work volume builds nothing: the store has the key" {
  native_runtime
  first="$(cat "${work}/build/obj/stamps/libcxx-native")"
  new_work_volume
  : >"${LOG}"

  native_runtime

  [[ "${status}" -eq 0 ]]
  [[ ! -s "${LOG}" ]]
  [[ "$(cat "${work}/build/obj/stamps/libcxx-native")" == "${first}" ]]
  [[ "$(cat "${work}/build/obj/libcxx-native/prefix/lib/libc++.so.1")" == "libc++ 1" ]]
}

@test "a changed build.mk misses, and builds again" {
  native_runtime
  first="$(cat "${work}/build/obj/stamps/libcxx-native")"
  printf '\nLIBCXX_NATIVE_OPTIONS += -DSTAND_IN=ON\n' >>"${work}/src/org.llvm.libcxx/build.mk"

  native_runtime

  [[ "${status}" -eq 0 ]]
  [[ "$(ran cmake)" -eq 2 ]]
  [[ "$(cat "${work}/build/obj/stamps/libcxx-native")" != "${first}" ]]
}

@test "a changed pin, in get.sh, misses" {
  native_runtime
  printf 'VERSION=2\n' >"${work}/vendor/libraries/org.llvm.libcxx/get.sh"
  printf '2\n' >"${work}/vendor/libraries/org.llvm.libcxx/src/.get-version"

  native_runtime

  [[ "$(ran cmake)" -eq 2 ]]
}

@test "a changed compiler misses, when the build is due" {
  native_runtime
  rm "${work}/build/obj/stamps/libcxx-native"

  FAKE_CLANG_VERSION=2 native_runtime

  [[ "$(ran cmake)" -eq 2 ]]
}

@test "an entry the store has lost is built again, and no other" {
  native_runtime
  rm -rf "${store}/builds"
  : >"${LOG}"

  native_runtime

  [[ "${status}" -eq 0 ]]
  [[ "$(ran cmake)" -eq 1 ]]
  [[ "$(cat "${work}/build/obj/libcxx-native/prefix/lib/libc++.so.1")" == "libc++ 1" ]]
}

@test "a failing build publishes nothing and fails the run" {
  printf '#!/bin/sh\nexit 3\n' >"${work}/bin/ninja"

  native_runtime

  [[ "${status}" -ne 0 ]]
  [[ ! -e "${store}/builds" ]]
  [[ -z "$(ls -A "${store}/stage")" ]]
  [[ ! -e "${work}/build/obj/stamps/libcxx-native" ]]
}

@test "a work volume of the base's layout, with a folder for a prefix, gets the link" {
  mkdir -p "${work}/build/obj/libcxx-native/prefix/lib" "${work}/build/obj/libcxx-native/CMakeFiles"
  echo old >"${work}/build/obj/libcxx-native/prefix/lib/libc++.so.1"

  native_runtime

  [[ "${status}" -eq 0 ]]
  [[ -L "${work}/build/obj/libcxx-native/prefix" ]]
  [[ "$(cat "${work}/build/obj/libcxx-native/prefix/lib/libc++.so.1")" == "libc++ 1" ]]
}

# Runs the given goals in the scratch checkout, with the stand-in Meson.
build_goals() {
  run make -C "${work}" "$@" "STORE=${store}" "MESON=${work}/bin/meson"
  [[ "${status}" -eq 0 ]] || printf '%s\n' "${output}" >&3
}

# Prints how many times the stand-in Meson set up the given library.
meson_runs() {
  grep -c "^meson $1\$" "${LOG}" || true
}

# Covers: shared-store R16, R19
@test "FreeType and HarfBuzz are built once each, FreeType first, and linked into the work volume" {
  build_goals _harfbuzz-native

  [[ "${status}" -eq 0 ]]
  [[ "$(meson_runs libfreetype.so.6)" -eq 1 ]]
  [[ "$(meson_runs libharfbuzz.so.0)" -eq 1 ]]
  [[ -L "${work}/build/obj/freetype-native/prefix" ]]
  [[ -L "${work}/build/obj/harfbuzz-native/prefix" ]]
  [[ "$(cat "${work}/build/obj/freetype-native/prefix/lib/libfreetype.so.6")" == "libfreetype.so.6 1" ]]
  [[ "$(ls -A "${work}/build/obj/freetype-native")" == prefix ]]
}

# Covers: shared-store R16, R19
@test "a second work volume builds neither FreeType nor HarfBuzz" {
  build_goals _harfbuzz-native
  new_work_volume
  : >"${LOG}"

  build_goals _harfbuzz-native

  [[ ! -s "${LOG}" ]]
  [[ -f "${work}/build/obj/harfbuzz-native/prefix/lib/libharfbuzz.so.0" ]]
}

# Covers: shared-store R19
@test "a change to FreeType's fragment builds FreeType and HarfBuzz, whose key follows FreeType's, and not libc++" {
  build_goals _harfbuzz-native
  : >"${LOG}"
  printf '\nFREETYPE_OPTIONS += -Dstand_in=true\n' >>"${work}/src/org.freetype/build.mk"

  build_goals _harfbuzz-native

  [[ "$(meson_runs libfreetype.so.6)" -eq 1 ]]
  [[ "$(meson_runs libharfbuzz.so.0)" -eq 1 ]]
  [[ "$(ran cmake)" -eq 0 ]]
}

# Covers: shared-store R19
@test "a change to HarfBuzz's fragment builds HarfBuzz alone" {
  build_goals _harfbuzz-native
  : >"${LOG}"
  printf '\nHARFBUZZ_OPTIONS += -Dstand_in=true\n' >>"${work}/src/io.github.harfbuzz/build.mk"

  build_goals _harfbuzz-native

  [[ "$(meson_runs libfreetype.so.6)" -eq 0 ]]
  [[ "$(meson_runs libharfbuzz.so.0)" -eq 1 ]]
}

# Covers: shared-store R16, R19
@test "libunibreak and SheenBidi are archives of the store, linked into the work volume, built once" {
  build_goals _unicode-native

  [[ -L "${work}/build/obj/libunibreak-native/prefix" ]]
  [[ -L "${work}/build/obj/sheenbidi-native/prefix" ]]
  [[ "$(ar t "${work}/build/obj/libunibreak-native/prefix/lib/libunibreak.a" | sort | tr '\n' ' ')" == "one.o two.o " ]]
  [[ "$(ar t "${work}/build/obj/sheenbidi-native/prefix/lib/libSheenBidi.a")" == SheenBidi.o ]]
  [[ "$(ls -A "${work}/build/obj/libunibreak-native")" == prefix ]]
}

# Covers: shared-store R16, R19
@test "a second work volume builds neither archive" {
  build_goals _unicode-native
  first="$(sha256sum "${work}/build/obj/libunibreak-native/prefix/lib/libunibreak.a")"
  new_work_volume

  build_goals _unicode-native

  [[ "$(sha256sum "${work}/build/obj/libunibreak-native/prefix/lib/libunibreak.a")" == "${first}" ]]
  [[ -z "$(ls -A "${store}/stage")" ]]
  [[ "$(find "${store}/builds" -mindepth 2 -maxdepth 2 | wc -l)" -eq 2 ]]
}

# Covers: shared-store R19
@test "a changed pin of libunibreak builds that archive and not SheenBidi's" {
  build_goals _unicode-native
  printf 'VERSION=2\n' >"${work}/vendor/libraries/io.github.adah1972.libunibreak/get.sh"
  printf '2\n' >"${work}/vendor/libraries/io.github.adah1972.libunibreak/src/.get-version"

  build_goals _unicode-native

  [[ "$(find "${store}/builds" -mindepth 2 -maxdepth 2 | wc -l)" -eq 3 ]]
}

# Covers: shared-store R16, R19
@test "the sandbox's native archive is keyed by its sources and flags, built with its own compiler" {
  build_goals _sandbox-native
  first="$(cat "${work}/build/obj/stamps/sandbox-native")"

  [[ -L "${work}/build/obj/sandbox-native/prefix" ]]
  [[ "$(ar t "${work}/build/obj/sandbox-native/prefix/lib/libsandbox.a" | wc -l)" -eq 4 ]]
  new_work_volume
  build_goals _sandbox-native
  [[ "$(cat "${work}/build/obj/stamps/sandbox-native")" == "${first}" ]]
  [[ "$(find "${store}/builds" -mindepth 2 -maxdepth 2 | wc -l)" -eq 1 ]]
  printf '\n#define SANDBOX_STAND_IN 1\n' >>"${work}/src/org.solibre.sandbox/sandbox.h"

  build_goals _sandbox-native

  [[ "$(cat "${work}/build/obj/stamps/sandbox-native")" != "${first}" ]]
}

# Covers: shared-store R19
@test "the sandbox's native archive is built with gcc whatever the test programs' compiler is" {
  run make -n -C "${work}" _sandbox-native TEST_CC=clang TEST_CXX=clang++ \
    "STORE=${store}"

  [[ "${status}" -eq 0 ]]
  local recipe
  recipe="--name sandbox-native${output#*--name sandbox-native}"
  [[ "${recipe}" == *"--tool gcc"* ]]
  [[ "${recipe}" == *"gcc src/org.solibre.sandbox/"* ]]
  [[ "${recipe}" != *clang* ]]
}

# Covers: shared-store R29
@test "pruning drops what the base's layout kept in a native build's folder, and keeps the prefix link" {
  native_runtime
  mkdir -p "${work}/build/obj/libcxx-native/CMakeFiles" "${work}/build/obj/freetype-native/build" \
    "${work}/build/obj/sandbox-native/core" "${work}/build/obj/libunibreak-native"
  touch "${work}/build/obj/libunibreak-native/libunibreak.a" "${work}/build/obj/sandbox-native/libsandbox.a"

  run make -C "${work}" _prune-tests TEST_OBJ=build/obj/tests/gate "STORE=${store}"

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${work}/build/obj/libcxx-native/CMakeFiles" ]]
  [[ ! -e "${work}/build/obj/freetype-native/build" ]]
  [[ ! -e "${work}/build/obj/sandbox-native" || -z "$(ls -A "${work}/build/obj/sandbox-native")" ]]
  [[ ! -e "${work}/build/obj/libunibreak-native/libunibreak.a" ]]
  [[ -L "${work}/build/obj/libcxx-native/prefix" ]]
}
