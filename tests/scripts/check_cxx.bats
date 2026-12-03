# Covers: gui-toolchain Q2, Q5, R46
#
# The gate's C++ checks. Each runs the build image's tools in this container,
# in a scratch tree that holds the repository's real config files, on a file
# that is right and one that is wrong.

setup() {
  repo="${PWD}"
  export TIDY_CACHE="${BATS_TEST_TMPDIR}/tidy-cache"
  # The gate sets its own options and exit trap, which would hide a failure.
  exit_trap="$(trap -p EXIT)"
  # shellcheck source=/dev/null
  source scripts/check
  # Back to bats' own options, which the gate's would replace.
  set +u +o pipefail
  set -e
  eval "${exit_trap}"
  use_local_tools
  work="${BATS_TEST_TMPDIR}/tree"
  mkdir -p "${work}/src/org.solibre.udev" "${work}/build/obj/settings" \
    "${work}/scripts"
  cp "${repo}/scripts/tidy-cached.sh" "${work}/scripts/"
  cp "${repo}/.clang-tidy" "${work}/"
  cp -P "${repo}/src/org.solibre.udev/.clang-format" \
    "${work}/src/org.solibre.udev/"
  printf -- '-nostdinc++\n' >"${work}/build/obj/settings/native-cxx.cfg"
  cp -R "${repo}/Makefile" "${repo}/tools" "${repo}/config" "${repo}/src" \
    "${BATS_TEST_TMPDIR}/"
  cd "${work}" || return
  good="src/org.solibre.udev/good.cc"
  bad="src/org.solibre.udev/bad.cc"
}

# The Makefile's goals that need the volume, which is not here.
make() {
  printf '%s\n' "$*" >>"${BATS_TEST_TMPDIR}/goals"
  case "$*" in
    "-s _libcxx-native _headers _protogen") ;;
    "-s _harfbuzz-native _unicode-native _print-text-includes")
      # A library that is built first says so on stdout, as meson's ninja does.
      [[ -z "${BUILD_NOISE:-}" ]] || printf '%s\n' "${BUILD_NOISE}"
      command make -s -C "${BATS_TEST_TMPDIR}" _print-text-includes
      ;;
    "-s _print-cxx-flags")
      command make -s -C "${BATS_TEST_TMPDIR}" _print-cxx-flags
      ;;
    *) return 2 ;;
  esac
}

# The tools are in this container, so a "container" runs its command here.
use_local_tools() {
  real_dev_obj="$(declare -f dev_obj)"
  real_vendor_ready="$(declare -f vendor_ready)"
  # shellcheck disable=SC2329 # The gate's functions call this.
  vendor_ready() { :; }
  # shellcheck disable=SC2329 # The gate's functions call these.
  dev() { "$@"; }
  # shellcheck disable=SC2329 # The gate's functions call this.
  dev_obj() { "$@"; }
}

write_good() {
  cat >"${good}" <<'CODE'
// A clean file.
namespace solibre {

/// Adds two numbers.
int Add(int left, int right);

}  // namespace solibre
CODE
}

@test "no C++ file passes every C++ check" {
  run cxx_format
  [[ "${status}" -eq 0 ]]
  run cxx_lint
  [[ "${status}" -eq 0 ]]
  run cxx_static_analysis
  [[ "${status}" -eq 0 ]]
  run risky_functions
  [[ "${status}" -eq 0 ]]
}

@test "a clean C++ file passes format, lint, analysis and the risky functions" {
  write_good

  run cxx_format "${good}"
  [[ "${status}" -eq 0 ]]
  run cxx_lint "${good}"
  [[ "${status}" -eq 0 ]]
  run cxx_static_analysis "${good}"
  [[ "${status}" -eq 0 ]]
  run risky_functions "${good}"
  [[ "${status}" -eq 0 ]]
}

@test "badly formatted C++ fails the format check" {
  printf 'namespace solibre {\nint   Add(int left,int right) {return left+right;}\n}  // namespace solibre\n' \
    >"${bad}"

  run cxx_format "${bad}"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *bad.cc* ]]
}

@test "C++ that breaks the naming rules fails the lint" {
  printf 'namespace solibre {\nint GlobalCount = 0;\n}  // namespace solibre\n' \
    >"${bad}"

  run cxx_lint "${bad}"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *bad.cc* ]]
}

@test "a C++ bug the compiler misses fails the static analysis" {
  printf 'int Last() {\n  int values[2] = {0, 1};\n  return values[5];\n}\n' \
    >"${bad}"

  run cxx_static_analysis "${bad}"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *bad.cc* ]]
}

@test "a call to a risky C function fails the risky-function check" {
  printf '#include <cstring>\nvoid Copy(char *to, const char *from) { strcpy(to, from); }\n' \
    >"${bad}"

  run risky_functions "${bad}"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *bad.cc* ]]
}

@test "the lint reads the native runtime's config and the C++ flags" {
  write_good
  tidy() { printf '%s\n' "$@" >"${BATS_TEST_TMPDIR}/args"; }
  # The lint runs clang-tidy through env, sh -c and xargs, one process per
  # file, with the flags after the script.
  # shellcheck disable=SC2329 # The gate's lint calls this.
  dev_obj() {
    case "$1" in
      env)
        printf '%s\n' "$2" >"${BATS_TEST_TMPDIR}/sources"
        printf '%s\n' "$3" "$4" >"${BATS_TEST_TMPDIR}/cache"
        printf '%s\n' "$8" >"${BATS_TEST_TMPDIR}/shell"
        shift 9
        tidy "$@"
        ;;
      *) "$@" ;;
    esac
  }

  run cxx_lint "${good}"

  [[ "${status}" -eq 0 ]]
  grep -qx -e "SOURCES=${good}" "${BATS_TEST_TMPDIR}/sources"
  grep -q 'xargs -P .* sh scripts/tidy-cached.sh {} ' "${BATS_TEST_TMPDIR}/shell"
  grep -qx -e '--config=build/obj/settings/native-cxx.cfg' "${BATS_TEST_TMPDIR}/args"
  grep -qx -e '-fno-exceptions' "${BATS_TEST_TMPDIR}/args"
  grep -qx -e '-Wdocumentation' "${BATS_TEST_TMPDIR}/args"
  grep -qx -e '-Ibuild/obj/include' "${BATS_TEST_TMPDIR}/args"
  grep -qx -e '-Ibuild/obj/protogen' "${BATS_TEST_TMPDIR}/args"
  grep -qx -e '-s _libcxx-native _headers _protogen' "${BATS_TEST_TMPDIR}/goals"
}

# Covers: gate-speed R10
@test "a linked worktree's gate tests are in a folder named the same in every one; the main checkout's carries its id" {
  cd "${repo}"
  # shellcheck disable=SC2034 # The gate's function reads it.
  CHECKOUT_SUFFIX=-linked-0a1b2c
  [[ "$(gate_test_folder)" == build/obj/tests/gate ]]
  # shellcheck disable=SC2034 # The gate's function reads it.
  CHECKOUT_SUFFIX=''
  [[ "$(gate_test_folder)" == "build/obj/tests/gate-$(sh scripts/checkout-id.sh)" ]]
}

# Covers: shared-tidy-cache R1
@test "the gate's clang-tidy cache is the shared volume's" {
  # shellcheck disable=SC2016 # The inner shell expands these.
  run env -u TIDY_CACHE bash -c 'source "$1" && echo "${TIDY_CACHE}"' bash "${repo}/scripts/check"
  [[ "${output}" == /tidy-cache ]]
}

# Covers: shared-tidy-cache R2
@test "a checkout is its cache's owner by its suffix, or main" {
  CHECKOUT_SUFFIX=''
  [[ "$(tidy_owner)" == main ]]
  # shellcheck disable=SC2034 # tidy_owner reads it.
  CHECKOUT_SUFFIX='-gate-work-1a0345'
  [[ "$(tidy_owner)" == gate-work-1a0345 ]]
}

# Covers: shared-tidy-cache R2
@test "a full lint lists its owner's clean keys, and a lint with no owner lists none" {
  write_good
  cp "${repo}/scripts/tidy-cache-owners.sh" scripts/
  # shellcheck disable=SC2329 # The gate's lint calls this.
  dev_obj() { "$@"; }

  TIDY_OWNER=me run cxx_lint "${good}"

  [[ "${status}" -eq 0 ]]
  [[ "$(wc -l <"${TIDY_CACHE}/owners/me")" -eq 1 ]]
  [[ -e "${TIDY_CACHE}/$(<"${TIDY_CACHE}/owners/me")" ]]
  [[ ! -e "${TIDY_CACHE}/owners/me.run" ]]

  rm -rf "${TIDY_CACHE}/owners"
  TIDY_OWNER='' run cxx_lint "${good}"

  [[ "${status}" -eq 0 ]]
  [[ ! -e "${TIDY_CACHE}/owners" ]]
}

# Covers: gate-speed R2
@test "the lint keeps its clean results in the objects volume, and reads them outside a full run" {
  write_good
  # shellcheck disable=SC2329 # The gate's lint calls this.
  dev_obj() {
    case "$1" in
      env) printf '%s\n' "$3" "$4" >"${BATS_TEST_TMPDIR}/cache" ;;
      *) "$@" ;;
    esac
  }

  GATE_MODE=commit
  run cxx_lint "${good}"
  [[ "${status}" -eq 0 ]]
  grep -qx -e "TIDY_CACHE=${TIDY_CACHE}" "${BATS_TEST_TMPDIR}/cache"
  grep -qx 'TIDY_READ=1' "${BATS_TEST_TMPDIR}/cache"

  GATE_MODE=static
  run cxx_lint "${good}"
  grep -qx 'TIDY_READ=1' "${BATS_TEST_TMPDIR}/cache"

  # shellcheck disable=SC2034 # The gate's functions read it.
  GATE_MODE=all
  run cxx_lint "${good}"
  grep -qx -e "TIDY_CACHE=${TIDY_CACHE}" "${BATS_TEST_TMPDIR}/cache"
  grep -qx 'TIDY_READ=0' "${BATS_TEST_TMPDIR}/cache"
}

@test "the analysis reads the generated paths header" {
  [[ " ${CXX_INCLUDES[*]} " == *" -Ibuild/obj/include "* ]]
}

# Covers: scene-workers R2
@test "the analysis reads the generated protocol headers" {
  [[ " ${CXX_INCLUDES[*]} " == *" -Ibuild/obj/protogen "* ]]
}

# Covers: display-core Q6
@test "the analysis names the KDL and display folders its includes start from" {
  [[ " ${CXX_INCLUDES[*]} " == *" -Isrc/org.solibre.kdl "* ]]
  [[ " ${CXX_INCLUDES[*]} " == *" -Isrc/org.solibre.display "* ]]
}

# Covers: display-core Q6
@test "the KDL and display folders are C++ folders, with their .clang-format" {
  local folder
  for folder in src/org.solibre.kdl src/org.solibre.display \
    tests/org.solibre.kdl tests/org.solibre.display; do
    [[ " ${CXX_FOLDERS[*]} " == *" ${folder} "* ]]
    [[ -L "${repo}/${folder}/.clang-format" ]]
    [[ -e "${repo}/${folder}/.clang-format" ]]
  done
}

# Covers: display-core Q6
@test "the lint and analysis list leaves out the display's library edges only" {
  make_tree
  local display=src/org.solibre.display
  mkdir -p "${display}/display-core/core" "${display}/display-core/devices" \
    "${display}/display-core/sys" "${display}/text" \
    "${display}/device-helper/sys" "${display}/shared" src/org.solibre.kdl/core \
    "${display}/display-worker/sys" "${display}/test-client/sys"
  touch "${display}/display-core/core/c.cc" "${display}/display-core/devices/d.cc" \
    "${display}/display-core/devices/d.h" "${display}/display-core/sys/s.cc" \
    "${display}/text/t.cc" "${display}/display-core/display.cc" \
    "${display}/display-core/main.cc" "${display}/device-helper/main.cc" \
    "${display}/device-helper/sys/s.cc" "${display}/shared/p.cc" \
    "${display}/display-worker/main.cc" "${display}/display-worker/sys/s.cc" \
    "${display}/test-client/main.cc" "${display}/test-client/sys/s.cc" \
    src/org.solibre.kdl/core/lexer.cc

  run cxx_host_sources

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"${display}/display-core/core/c.cc"* ]]
  [[ "${output}" == *"${display}/display-core/sys/s.cc"* ]]
  [[ "${output}" == *"${display}/text/t.cc"* ]]
  [[ "${output}" == *"${display}/device-helper/main.cc"* ]]
  [[ "${output}" == *"${display}/device-helper/sys/s.cc"* ]]
  [[ "${output}" == *"${display}/shared/p.cc"* ]]
  [[ "${output}" == *src/org.solibre.kdl/core/lexer.cc* ]]
  [[ "${output}" != *display-core/devices* ]]
  [[ "${output}" != *display-core/display.cc* ]]
  [[ "${output}" != *display-core/main.cc* ]]
  [[ "${output}" == *"${display}/display-worker/sys/s.cc"* ]]
  [[ "${output}" == *"${display}/test-client/sys/s.cc"* ]]
  [[ "${output}" != *display-worker/main.cc* ]]
  [[ "${output}" != *test-client/main.cc* ]]
  run cxx_sources
  [[ "${output}" == *"${display}/display-core/devices/d.cc"* ]]
  [[ "${output}" == *"${display}/display-core/main.cc"* ]]
}

# Covers: display-core Q6
@test "the lint gives each display program the include folder it names layers from" {
  write_good
  mkdir -p src/org.solibre.display/display-core/core \
    src/org.solibre.display/display-worker/core \
    src/org.solibre.display/test-client/core
  local core=src/org.solibre.display/display-core/core/c.cc
  local worker=src/org.solibre.display/display-worker/core/w.cc
  local client=src/org.solibre.display/test-client/core/t.cc
  cp "${good}" "${core}"
  cp "${good}" "${worker}"
  cp "${good}" "${client}"
  # shellcheck disable=SC2329 # The gate's lint calls this.
  dev_obj() {
    case "$1" in
      env)
        printf '%s\n' "$2" >>"${BATS_TEST_TMPDIR}/sources"
        printf '%s\n' "${@:7}" >>"${BATS_TEST_TMPDIR}/args"
        printf -- '--\n' >>"${BATS_TEST_TMPDIR}/args"
        ;;
      *) "$@" ;;
    esac
  }

  run cxx_lint "${good}" "${core}" "${worker}" "${client}"

  [[ "${status}" -eq 0 ]]
  [[ "$(grep -c . "${BATS_TEST_TMPDIR}/sources")" -eq 4 ]]
  grep -qx "SOURCES=${worker}" "${BATS_TEST_TMPDIR}/sources"
  grep -qx "SOURCES=${client}" "${BATS_TEST_TMPDIR}/sources"
  grep -qx "SOURCES=${core}" "${BATS_TEST_TMPDIR}/sources"
  grep -qx "SOURCES=${good}" "${BATS_TEST_TMPDIR}/sources"
  # The groups run in the order: other files, display-core,
  # display-worker, test-client.
  [[ "$(grep -c -x -e '-Isrc/org.solibre.display/display-worker' \
    "${BATS_TEST_TMPDIR}/args")" -eq 1 ]]
  [[ "$(grep -c -x -e '-Isrc/org.solibre.display/test-client' \
    "${BATS_TEST_TMPDIR}/args")" -eq 1 ]]
  [[ "$(grep -c -x -e '-Isrc/org.solibre.display/display-core' \
    "${BATS_TEST_TMPDIR}/args")" -eq 1 ]]
  [[ "$(grep -c -x -e '-Isrc/org.solibre.display' "${BATS_TEST_TMPDIR}/args")" -eq 4 ]]
}

# Covers: config-server Q6
@test "the lint gives the config bundle and its tests the include folder they name layers from" {
  write_good
  mkdir -p src/org.solibre.config/core tests/org.solibre.config/core
  local library=src/org.solibre.config/core/c.cc
  local tests=tests/org.solibre.config/core/test_c.cc
  cp "${good}" "${library}"
  cp "${good}" "${tests}"
  # shellcheck disable=SC2329 # The gate's lint calls this.
  dev_obj() {
    case "$1" in
      env)
        printf '%s\n' "$2" >>"${BATS_TEST_TMPDIR}/sources"
        printf '%s\n' "${@:7}" >>"${BATS_TEST_TMPDIR}/args"
        printf -- '--\n' >>"${BATS_TEST_TMPDIR}/args"
        ;;
      *) "$@" ;;
    esac
  }

  run cxx_lint "${good}" "${library}" "${tests}"

  [[ "${status}" -eq 0 ]]
  [[ "$(grep -c . "${BATS_TEST_TMPDIR}/sources")" -eq 2 ]]
  grep -qx "SOURCES=${library} ${tests}" "${BATS_TEST_TMPDIR}/sources"
  grep -qx "SOURCES=${good}" "${BATS_TEST_TMPDIR}/sources"
  [[ "$(grep -c -x -e '-Isrc/org.solibre.config' \
    "${BATS_TEST_TMPDIR}/args")" -eq 1 ]]
}

# Covers: display-core R56; toolkit-demo R7
@test "the lint gives the display core, the display's text layer and the worker the native FreeType, HarfBuzz, libunibreak and SheenBidi include folders" {
  write_good
  mkdir -p src/org.solibre.display/text src/org.solibre.display/display-core/core \
    src/org.solibre.display/display-worker/sys
  local text=src/org.solibre.display/text/t.cc
  local core=src/org.solibre.display/display-core/core/c.cc
  local worker=src/org.solibre.display/display-worker/sys/w.cc
  cp "${good}" "${text}"
  cp "${good}" "${core}"
  cp "${good}" "${worker}"
  # shellcheck disable=SC2329 # The gate's lint calls this.
  dev_obj() {
    case "$1" in
      env) printf '%s\n' "${@:7}" >>"${BATS_TEST_TMPDIR}/args" ;;
      *) "$@" ;;
    esac
  }

  for source in "${text}" "${core}" "${worker}"; do
    rm -f "${BATS_TEST_TMPDIR}/args"
    run cxx_lint "${source}"

    [[ "${status}" -eq 0 ]]
    grep -qx -e '-s _harfbuzz-native _unicode-native _print-text-includes' "${BATS_TEST_TMPDIR}/goals"
    [[ "$(grep -c -x -e '-isystem' "${BATS_TEST_TMPDIR}/args")" -eq 4 ]]
    grep -qx -e '.*/include/freetype2' "${BATS_TEST_TMPDIR}/args"
    grep -qx -e '.*/include/harfbuzz' "${BATS_TEST_TMPDIR}/args"
    grep -qx -e '.*libunibreak/src/src' "${BATS_TEST_TMPDIR}/args"
    grep -qx -e '.*sheenbidi/src/Headers' "${BATS_TEST_TMPDIR}/args"
  done
}

# Covers: toolkit-demo R7
@test "the lint finds the native include folders when a library is rebuilt first and prints its progress" {
  write_good
  export BUILD_NOISE="ninja: Entering directory '/os/build/obj/freetype-native/build'"
  # shellcheck disable=SC2329 # The gate's lint calls this.
  dev_obj() {
    case "$1" in
      env) printf '%s\n' "${@:7}" >>"${BATS_TEST_TMPDIR}/args" ;;
      *) "$@" ;;
    esac
  }

  run cxx_lint "${good}"

  [[ "${status}" -eq 0 ]]
  [[ "$(grep -c -x -e '-isystem' "${BATS_TEST_TMPDIR}/args")" -eq 4 ]]
  run grep -c 'ninja' "${BATS_TEST_TMPDIR}/args"
  [[ "${output}" -eq 0 ]]
}

# A repository with the four C++ folders and a C header beside each kind.
make_tree() {
  git init -q "${BATS_TEST_TMPDIR}/git"
  cd "${BATS_TEST_TMPDIR}/git" || return
  mkdir -p src/org.solibre.udev/core tests/org.solibre.gui-check src/org.solibre.init tests/support
  touch src/org.solibre.udev/core/a.cc src/org.solibre.udev/core/a.h \
    tests/org.solibre.gui-check/t.cc src/org.solibre.init/i.c \
    src/org.solibre.init/i.h tests/support/check.h
}

@test "the C file lists leave out the C++ folders" {
  make_tree

  run c_format_sources

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *src/org.solibre.init/i.c* ]]
  [[ "${output}" == *src/org.solibre.init/i.h* ]]
  [[ "${output}" == *tests/support/check.h* ]]
  [[ "${output}" != *org.solibre.udev* ]]
  [[ "${output}" != *org.solibre.gui-check* ]]
}

@test "the C++ file list holds the sources and headers of the C++ folders only" {
  make_tree

  run cxx_sources

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *src/org.solibre.udev/core/a.cc* ]]
  [[ "${output}" == *src/org.solibre.udev/core/a.h* ]]
  [[ "${output}" == *tests/org.solibre.gui-check/t.cc* ]]
  [[ "${output}" != *org.solibre.init* ]]
  [[ "${output}" != *tests/support* ]]
}

# Covers: gui-toolchain Q1, Q2
@test "the lint and analysis list leaves out gui-check's files that need the target libraries" {
  make_tree
  mkdir -p src/org.solibre.gui-check/core src/org.solibre.gui-check/sys
  touch src/org.solibre.gui-check/core/c.cc src/org.solibre.gui-check/core/c.h \
    src/org.solibre.gui-check/sys/s.cc src/org.solibre.gui-check/sys/s.h \
    src/org.solibre.gui-check/commands.cc src/org.solibre.gui-check/commands.h \
    src/org.solibre.gui-check/cases.cc src/org.solibre.gui-check/main.cc \
    src/org.solibre.gui-check/settings.cc

  run cxx_host_sources

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *src/org.solibre.udev/core/a.cc* ]]
  [[ "${output}" == *src/org.solibre.gui-check/core/c.cc* ]]
  [[ "${output}" == *src/org.solibre.gui-check/core/c.h* ]]
  [[ "${output}" == *tests/org.solibre.gui-check/t.cc* ]]
  [[ "${output}" != *src/org.solibre.gui-check/sys* ]]
  [[ "${output}" != *src/org.solibre.gui-check/commands* ]]
  [[ "${output}" != *src/org.solibre.gui-check/cases* ]]
  [[ "${output}" != *src/org.solibre.gui-check/main* ]]
  [[ "${output}" != *src/org.solibre.gui-check/settings* ]]
  run cxx_sources
  [[ "${output}" == *src/org.solibre.gui-check/sys/s.cc* ]]
  [[ "${output}" == *src/org.solibre.gui-check/main.cc* ]]
}

# Covers: gui-toolchain Q2
@test "the top of gui-check, whatever its files are called, is held to the system-header rule" {
  make_tree
  mkdir -p src/org.solibre.gui-check/core src/org.solibre.gui-check/sys
  touch src/org.solibre.gui-check/core/c.cc src/org.solibre.gui-check/sys/s.cc \
    src/org.solibre.gui-check/main.cc src/org.solibre.gui-check/settings.cc \
    src/org.solibre.gui-check/settings.h

  run gui_check_top_files

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *src/org.solibre.gui-check/main.cc* ]]
  [[ "${output}" == *src/org.solibre.gui-check/settings.cc* ]]
  [[ "${output}" == *src/org.solibre.gui-check/settings.h* ]]
  [[ "${output}" != *gui-check/core* && "${output}" != *gui-check/sys* ]]
}

# Covers: parallel-checkouts R5, R6, R7; shared-store R10, R16, R24
@test "the gate's offline objects container mounts each vendor folder read-only" {
  cd "${repo}"
  eval "${real_dev_obj}"
  set_names
  suffix="$(sh scripts/checkout-suffix.sh)"
  # shellcheck disable=SC2329 # The gate's function calls this.
  docker() { printf '%s\n' "$@"; }

  run dev_obj true

  [[ "${status}" -eq 0 ]]
  local dirs=()
  for get in vendor/*/*/get.sh; do
    dirs+=("${get%/get.sh}")
  done
  while read -r mount; do
    grep -qxF -- "${mount}" <<<"${output}"
  done < <(sh scripts/vendor-folders.sh --mounts "${dirs[@]}")
  [[ "$(grep -c 'readonly$' <<<"${output}")" -eq "${#dirs[@]}" ]]
  [[ "${output}" != *myfoss-os-vendor* ]]
  grep -qx "myfoss-os-build-obj${suffix}:/os/build/obj" <<<"${output}"
  grep -qx "myfoss-os-store:/store" <<<"${output}"
  [[ "${output}" != *ccache* ]]
  grep -qx "myfoss-os-dev${suffix}" <<<"${output}"
}

# Covers: shared-store R47
@test "dev_obj makes the vendor folders ready first, as it makes the image ready" {
  cd "${repo}"
  eval "${real_dev_obj}"
  set_names
  # shellcheck disable=SC2329 # The gate's function calls this.
  docker() { printf '%s\n' "$@"; }
  # shellcheck disable=SC2329 # dev_obj calls it.
  vendor_ready() { echo ready >>"${BATS_TEST_TMPDIR}/order"; }
  # shellcheck disable=SC2329 # dev_obj calls it.
  image_ready() { echo image >>"${BATS_TEST_TMPDIR}/order"; }

  run dev_obj true

  [[ "${status}" -eq 0 ]]
  [[ "$(tr '\n' ' ' <"${BATS_TEST_TMPDIR}/order")" == "image ready " ]]
}

# Covers: shared-store R47
@test "a failed fill stops dev_obj before its container" {
  cd "${repo}"
  eval "${real_dev_obj}"
  set_names
  # shellcheck disable=SC2329 # The gate's function calls this.
  docker() { printf 'docker %s\n' "$*" >>"${BATS_TEST_TMPDIR}/docker"; }
  # shellcheck disable=SC2329 # dev_obj calls it.
  vendor_ready() { return 1; }

  run dev_obj true

  [[ "${status}" -ne 0 ]]
  [[ ! -e "${BATS_TEST_TMPDIR}/docker" ]]
}

# Covers: shared-store R47
@test "vendor_ready fills the checkout's pins once a run, whatever the mode, however often it is called" {
  cd "${repo}"
  eval "${real_vendor_ready}"
  set_names
  CLEANUP_DIR="${BATS_TEST_TMPDIR}/run"
  mkdir "${CLEANUP_DIR}"
  # shellcheck disable=SC2329 # The gate's functions call these.
  image_ready() { :; }
  # shellcheck disable=SC2329 # The gate's functions call this.
  fill_vendor() { printf '%s\n' "$*" >>"${BATS_TEST_TMPDIR}/fills"; }
  local mode
  for mode in commit all static; do
    rm -f "${CLEANUP_DIR}/vendor-ready" "${BATS_TEST_TMPDIR}/fills"
    GATE_MODE="${mode}"

    vendor_ready
    vendor_ready
    (vendor_ready)

    [[ "$(wc -l <"${BATS_TEST_TMPDIR}/fills")" -eq 1 ]]
    [[ "$(cat "${BATS_TEST_TMPDIR}/fills")" == "${IMAGE} vendor/"* ]]
  done
}

# Covers: shared-store R47
@test "vendor_ready passes fill-vendor the image and each package dir with its folder" {
  cd "${repo}"
  eval "${real_vendor_ready}"
  set_names
  CLEANUP_DIR="${BATS_TEST_TMPDIR}/run"
  mkdir "${CLEANUP_DIR}"
  # shellcheck disable=SC2329 # The gate's functions call these.
  image_ready() { :; }
  # shellcheck disable=SC2329 # The gate's functions call this.
  fill_vendor() { printf '%s\n' "$*" >"${BATS_TEST_TMPDIR}/fills"; }
  local dirs=()
  for get in vendor/*/*/get.sh; do
    dirs+=("${get%/get.sh}")
  done

  vendor_ready

  expected="${IMAGE} $(sh scripts/vendor-folders.sh "${dirs[@]}" | tr '
' ' ')"
  [[ "$(cat "${BATS_TEST_TMPDIR}/fills")" == "${expected% }" ]]
}

# Covers: shared-store R47
@test "a fill that fails fails vendor_ready, and the next call tries again" {
  cd "${repo}"
  eval "${real_vendor_ready}"
  set_names
  CLEANUP_DIR="${BATS_TEST_TMPDIR}/run"
  mkdir "${CLEANUP_DIR}"
  # shellcheck disable=SC2329 # The gate's functions call these.
  image_ready() { :; }
  # shellcheck disable=SC2329 # The gate's functions call this.
  fill_vendor() { return 1; }

  run vendor_ready

  [[ "${status}" -ne 0 ]]
  [[ ! -e "${CLEANUP_DIR}/vendor-ready" ]]
}

# Covers: parallel-checkouts R7
@test "the gate's names carry a linked worktree's suffix, and a main checkout's none" {
  for tree in linked main; do
    mkdir -p "${BATS_TEST_TMPDIR}/${tree}/scripts"
    cp "${repo}/scripts/checkout-suffix.sh" "${BATS_TEST_TMPDIR}/${tree}/scripts/"
  done
  printf 'gitdir: elsewhere\n' >"${BATS_TEST_TMPDIR}/linked/.git"
  mkdir "${BATS_TEST_TMPDIR}/main/.git"
  suffix="$(sh "${repo}/scripts/checkout-suffix.sh" "${BATS_TEST_TMPDIR}/linked")"

  main_names="$(cd "${BATS_TEST_TMPDIR}/main" && set_names && echo "${IMAGE} ${OBJ_VOLUME}")"
  linked_names="$(cd "${BATS_TEST_TMPDIR}/linked" && set_names && echo "${IMAGE} ${OBJ_VOLUME}")"

  [[ "${suffix}" == -linked-* ]]
  [[ "${main_names}" == "myfoss-os-dev myfoss-os-build-obj" ]]
  [[ "${linked_names}" == "myfoss-os-dev${suffix} myfoss-os-build-obj${suffix}" ]]
}

# Covers: parallel-checkouts R6
@test "a suffix helper that fails stops the gate before any name is set" {
  mkdir -p "${BATS_TEST_TMPDIR}/broken/scripts"
  printf '#!/bin/sh\nexit 1\n' >"${BATS_TEST_TMPDIR}/broken/scripts/checkout-suffix.sh"
  cd "${BATS_TEST_TMPDIR}/broken"

  run bash -c "set -e; source '${repo}/scripts/check'; set_names; echo named"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" != *named* ]]
}

# Covers: parallel-checkouts R25
@test "the gate's tests run with the job count JOBS gives, as an argument" {
  cd "${repo}"
  eval "${real_dev_obj}"
  set_names
  # shellcheck disable=SC2329 # The gate's function calls this.
  trim_store() { :; }
  # shellcheck disable=SC2329 # The gate's function calls this.
  docker() {
    [[ "$1" != image ]] || {
      echo sha256:fake-image
      return
    }
    printf '%s\n' "$@" END
  }

  JOBS=4 run unit_tests

  [[ "${status}" -eq 0 ]]
  # The script text holds no job count: the container's shell reads it, as
  # the arguments after its name.
  script="$(grep -F 'make ' <<<"${output}")"
  [[ "${script}" != *4* ]]
  mapfile -t args <<<"${output}"
  count="${#args[@]}"
  [[ "${args[count - 6]}" == sh ]]
  [[ "${args[count - 5]}" == -j4 ]]
  [[ "${args[count - 4]}" == "$(gate_test_folder)" ]]
  [[ -z "${args[count - 3]}" ]]
}

# Covers: gate-speed R4
@test "the gate's tests run every program in a full run, and only those due in any other" {
  cd "${repo}"
  eval "${real_dev_obj}"
  set_names
  # shellcheck disable=SC2329 # The gate's function calls this.
  trim_store() { :; }
  # shellcheck disable=SC2329 # The gate's function calls this.
  docker() {
    [[ "$1" != image ]] || {
      echo sha256:fake-image
      return
    }
    printf '%s\n' "$@" END
  }

  run unit_tests
  mapfile -t args <<<"${output}"
  [[ -z "${args[${#args[@]} - 3]}" ]]
  # shellcheck disable=SC2016 # The text is the container's script, as it is.
  grep -qF 'TEST_ALL="$3"' <<<"${output}"

  # shellcheck disable=SC2034 # The gate's functions read it.
  GATE_MODE=all
  run unit_tests
  mapfile -t args <<<"${output}"
  [[ "${args[${#args[@]} - 3]}" == 1 ]]
}

# Covers: shared-store R26
@test "the gate's tests name the build image's id, which a record names" {
  cd "${repo}"
  eval "${real_dev_obj}"
  set_names
  # shellcheck disable=SC2329 # The gate's function calls this.
  trim_store() { :; }
  # shellcheck disable=SC2329 # The gate's function calls this.
  docker() {
    [[ "$1" != image ]] || {
      echo sha256:fake-image
      return
    }
    printf '%s\n' "$@" END
  }

  run unit_tests

  [[ "${status}" -eq 0 ]]
  mapfile -t args <<<"${output}"
  [[ "${args[${#args[@]} - 2]}" == sha256:fake-image ]]
  # shellcheck disable=SC2016 # The text is the container's script, as it is.
  grep -qF 'SOLIBRE_IMAGE_ID="$4"' <<<"${output}"
}

# Covers: parallel-checkouts R25
@test "the gate's tests run with a job for each processor without JOBS" {
  cd "${repo}"
  eval "${real_dev_obj}"
  set_names
  # shellcheck disable=SC2329 # The gate's function calls this.
  trim_store() { :; }
  # shellcheck disable=SC2329 # The gate's function calls this.
  docker() {
    [[ "$1" != image ]] || {
      echo sha256:fake-image
      return
    }
    printf '%s\n' "$@" END
  }

  JOBS='' run unit_tests

  [[ "${status}" -eq 0 ]]
  [[ "${output}" != *-j[0-9]* ]]
  # The empty job count stays an argument, so the folder is not taken for it.
  mapfile -t args <<<"${output}"
  count="${#args[@]}"
  [[ "${args[count - 6]}" == sh ]]
  [[ -z "${args[count - 5]}" ]]
  [[ "${args[count - 4]}" == "$(gate_test_folder)" ]]
  # shellcheck disable=SC2016 # The text is the container's script, as it is.
  grep -qF 'make "${1:--j$(nproc)}" _test ' <<<"${output}"
}

# Covers: gui-toolchain Q1
@test "the gate's offline objects container may send to a netlink socket" {
  cd "${repo}"
  eval "${real_dev_obj}"
  set_names
  # shellcheck disable=SC2329 # The gate's function calls this.
  docker() { printf '%s\n' "$@"; }

  run dev_obj true

  grep -qx 'NET_ADMIN' <<<"${output}"
  grep -qx -e '--cap-add' <<<"${output}"
}

# Makes the folders of a helper-size tree and a file of the given number of
# code lines in each of the given paths, under src/org.solibre.display.
helper_lines() {
  local display=src/org.solibre.display path count
  while (($# > 0)); do
    path="${display}/$1"
    count="$2"
    mkdir -p "${path%/*}"
    seq 1 "${count}" | sed 's/.*/int v&;/' >"${path}"
    shift 2
  done
}

# Covers: seat-helper-split Q3
@test "the helper sizes pass at 2,000 lines of code for each helper, its own, the common and the shared" {
  make_tree
  mkdir -p scripts
  cp "${repo}/scripts/count-code-lines.sh" scripts/
  helper_lines device-helper/sys/a.cc 1400 process-helper/core/a.cc 1400 \
    helper-common/sys/c.cc 400 shared/s.cc 200

  run helper_sizes

  [[ "${status}" -eq 0 ]]
  [[ -z "${output}" ]]
}

# Covers: seat-helper-split Q3
@test "the helper sizes fail at 2,001 lines and name the device helper, its count and the limit" {
  make_tree
  mkdir -p scripts
  cp "${repo}/scripts/count-code-lines.sh" scripts/
  helper_lines device-helper/sys/a.cc 1401 helper-common/sys/c.cc 400 \
    shared/s.cc 200 process-helper/core/a.cc 10

  run helper_sizes

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == "the device helper is 2001 lines of code, over 2000" ]]
}

# Covers: seat-helper-split Q3
@test "the helper sizes fail at 2,001 lines and name the process helper, its count and the limit" {
  make_tree
  mkdir -p scripts
  cp "${repo}/scripts/count-code-lines.sh" scripts/
  helper_lines process-helper/sys/a.cc 1401 helper-common/sys/c.cc 400 \
    shared/s.cc 200 device-helper/core/a.cc 10

  run helper_sizes

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == "the process helper is 2001 lines of code, over 2000" ]]
}

# Covers: seat-helper-split Q3
@test "the helper sizes leave out the shared transport and sealed memory" {
  make_tree
  mkdir -p scripts
  cp "${repo}/scripts/count-code-lines.sh" scripts/
  local file
  for file in transport.h transport.cc sealed.h sealed.cc; do
    helper_lines "shared/${file}" 2500
  done
  helper_lines device-helper/a.cc 1 process-helper/a.cc 1 shared/unique_fd.h 1

  run helper_sizes

  [[ "${status}" -eq 0 ]]
}

# Covers: seat-helper-split Q3
@test "the helper sizes count the common code in both helpers" {
  make_tree
  mkdir -p scripts
  cp "${repo}/scripts/count-code-lines.sh" scripts/
  helper_lines helper-common/sys/c.cc 1000 device-helper/a.cc 1000 \
    process-helper/a.cc 1001

  run helper_sizes

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == "the process helper is 2001 lines of code, over 2000" ]]
}

# Covers: seat-helper-split Q3
@test "the helper sizes leave out the display core, the tests, the other bundles and the other helper" {
  make_tree
  mkdir -p scripts
  cp "${repo}/scripts/count-code-lines.sh" scripts/
  helper_lines display-core/core/c.cc 2500 device-helper/a.cc 1 process-helper/a.cc 1
  mkdir -p tests/org.solibre.display/device-helper
  seq 1 2500 | sed 's/.*/int t&;/' >tests/org.solibre.display/device-helper/t.cc
  seq 1 2500 | sed 's/.*/int u&;/' >src/org.solibre.udev/core/big.cc

  run helper_sizes

  [[ "${status}" -eq 0 ]]
}

# Covers: seat-helper-split Q5
@test "the lint gives each helper its own include folder, and the common code only the display's" {
  write_good
  local display=src/org.solibre.display
  mkdir -p "${display}/device-helper/core" "${display}/process-helper/core" \
    "${display}/helper-common/core"
  local device="${display}/device-helper/core/d.cc"
  local process="${display}/process-helper/core/p.cc"
  local common="${display}/helper-common/core/h.cc"
  cp "${good}" "${device}"
  cp "${good}" "${process}"
  cp "${good}" "${common}"
  # shellcheck disable=SC2329 # The gate's lint calls this.
  dev_obj() {
    case "$1" in
      env)
        printf '%s\n' "$2" >>"${BATS_TEST_TMPDIR}/sources"
        printf '%s\n' "${@:7}" >>"${BATS_TEST_TMPDIR}/args"
        printf -- '--\n' >>"${BATS_TEST_TMPDIR}/args"
        ;;
      *) "$@" ;;
    esac
  }

  run cxx_lint "${device}" "${process}" "${common}"

  [[ "${status}" -eq 0 ]]
  [[ "$(grep -c . "${BATS_TEST_TMPDIR}/sources")" -eq 3 ]]
  grep -qx "SOURCES=${device}" "${BATS_TEST_TMPDIR}/sources"
  grep -qx "SOURCES=${process}" "${BATS_TEST_TMPDIR}/sources"
  grep -qx "SOURCES=${common}" "${BATS_TEST_TMPDIR}/sources"
  [[ "$(grep -c -x -e "-I${display}/device-helper" "${BATS_TEST_TMPDIR}/args")" -eq 1 ]]
  [[ "$(grep -c -x -e "-I${display}/process-helper" "${BATS_TEST_TMPDIR}/args")" -eq 1 ]]
  [[ "$(grep -c -x -e "-I${display}/helper-common" "${BATS_TEST_TMPDIR}/args")" -eq 0 ]]
  [[ "$(grep -c -x -e "-I${display}" "${BATS_TEST_TMPDIR}/args")" -eq 3 ]]
}

# Stands in for Docker in the trim tests: it logs each container's command
# line, fails the tests' container (names `_test`) with TESTS_STATUS and the
# trim's with TRIM_STATUS.
stand_in_docker_for_trim() {
  # shellcheck disable=SC2329 # The gate's functions call it.
  docker() {
    [[ "$1" != image ]] || {
      echo sha256:fake-image
      return
    }
    printf '%s\n' "$*" >>"${BATS_TEST_TMPDIR}/docker.log"
    case "$*" in
      *" trim"*) return "${TRIM_STATUS:-0}" ;;
      *_test*) return "${TESTS_STATUS:-0}" ;;
      *) ;;
    esac
  }
}

# Covers: shared-store R34
@test "the gate's tests end by trimming the store, with the store writable" {
  cd "${repo}"
  eval "${real_dev_obj}"
  set_names
  stand_in_docker_for_trim

  run unit_tests

  [[ "${status}" -eq 0 ]]
  # The tests' own script spans lines, so the calls are the lines that start one.
  [[ "$(grep -c '^run ' "${BATS_TEST_TMPDIR}/docker.log")" -eq 2 ]]
  mapfile -t calls < <(grep '^run ' "${BATS_TEST_TMPDIR}/docker.log")
  [[ "${calls[0]}" == *" -v myfoss-os-store:/store "* ]]
  [[ "${calls[1]}" == *" -v myfoss-os-store:/store "* ]]
  [[ "${calls[1]}" != *myfoss-os-store:/store:ro* ]]
  [[ "${calls[1]}" == *" /opt/solibre-python/bin/python -m tools.store --store /store trim" ]]
  [[ "$(grep -n '_test' "${BATS_TEST_TMPDIR}/docker.log" | head -n1 | cut -d: -f1)" -lt "$(grep -n ' trim$' "${BATS_TEST_TMPDIR}/docker.log" | cut -d: -f1)" ]]
}

# Covers: shared-store R34
@test "the gate's tests trim the store when they fail, and keep their own status" {
  cd "${repo}"
  eval "${real_dev_obj}"
  set_names
  stand_in_docker_for_trim
  TESTS_STATUS=3

  run unit_tests

  [[ "${status}" -eq 3 ]]
  [[ "$(grep -c ' trim$' "${BATS_TEST_TMPDIR}/docker.log")" -eq 1 ]]
}

# Covers: shared-store R33, R34
@test "a trim that fails fails the gate's tests that passed, with the trim's status" {
  cd "${repo}"
  eval "${real_dev_obj}"
  set_names
  stand_in_docker_for_trim
  TRIM_STATUS=2

  run unit_tests

  [[ "${status}" -eq 2 ]]
}

# Covers: shared-store R33
@test "SOLIBRE_STORE_CAP_GB reaches the container, only when it is set" {
  cd "${repo}"
  eval "${real_dev_obj}"
  set_names
  stand_in_docker_for_trim

  unset SOLIBRE_STORE_CAP_GB
  run unit_tests
  [[ "$(cat "${BATS_TEST_TMPDIR}/docker.log")" != *SOLIBRE_STORE_CAP_GB* ]]

  : >"${BATS_TEST_TMPDIR}/docker.log"
  SOLIBRE_STORE_CAP_GB=7 run unit_tests
  [[ "$(grep -c ' -e SOLIBRE_STORE_CAP_GB ' "${BATS_TEST_TMPDIR}/docker.log")" -eq 2 ]]
}
