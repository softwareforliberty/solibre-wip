# shellcheck shell=bash
#
# Task: analyses the C and C++ sources with cppcheck
#
# cppcheck over the C sources and the C++ sources the native compile can
# build, keeping what it found in each file between runs.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: c static analysis
# Gate check: c++ static analysis

# Prints the folder where cppcheck keeps what it found in each file, so a run
# outside a full one analyses only the files that changed, and the
# whole-program checks still see every file (R2). The folder is under
# CPPCHECK_DIR, given its kind, c or cxx; the step that runs cppcheck makes
# it (two-instances R26), never this shell. A full run keeps nothing.
cppcheck_build_dir() {
  [[ "${GATE_MODE}" != all ]] || return 0
  printf '%s/%s\n' "${CPPCHECK_DIR}" "$1"
}

# Runs cppcheck over the C files with the same flags.
c_static_analysis() {
  (($# > 0)) || return 0
  local build_dir
  build_dir="$(cppcheck_build_dir c)"
  # shellcheck disable=SC2016 # The step's shell expands these.
  dev sh -c "${CPPCHECK_STRICT}${INIT_FLAGS}"'
    build_dir=""
    [ -z "${0}" ] || { mkdir -p -- "${0}" && build_dir="--cppcheck-build-dir=${0}"; }
    eval "cppcheck_strict ${build_dir} --std=c99 --quiet --enable=warning,portability,unusedFunction \
      --inline-suppr --error-exitcode=1 ${flags} \"\$@\""' "${build_dir}" "$@"
}

# Runs Cppcheck over the given C++ files, with the headers the build
# generates made afresh in a folder of the step's own, as the C files' are
# (INIT_FLAGS): in a plain step the checkout's build/obj is the host's, which
# the build tree's volume hides from every build, so it held the headers of
# six days before, and cppcheck refused code at a protocol message's member
# the protocol had dropped (2026-12-29). Making them takes 1.4 s, or 0.5 s
# when they are made.
cxx_static_analysis() {
  (($# > 0)) || return 0
  local build_dir
  build_dir="$(cppcheck_build_dir cxx)"
  # shellcheck disable=SC2016 # The step's shell expands these.
  dev sh -c "${CPPCHECK_STRICT}"'set -eu
    build_dir="$1"
    shift
    obj="$(mktemp -d)"
    make -s _headers _protogen OBJ="${obj}" >&2
    # Each include folder under build/obj becomes the same one under obj,
    # in its place.
    for arg; do
      shift
      case "${arg}" in
        -Ibuild/obj/*) arg="-I${obj}/${arg#-Ibuild/obj/}" ;;
        *) ;;
      esac
      set -- "$@" "${arg}"
    done
    if [ -n "${build_dir}" ]; then
      mkdir -p -- "${build_dir}"
      set -- "--cppcheck-build-dir=${build_dir}" "$@"
    fi
    status=0
    cppcheck_strict --std=c++20 --language=c++ --quiet \
      --enable=warning,portability,unusedFunction --inline-suppr \
      --error-exitcode=1 "$@" || status=$?
    rm -rf -- "${obj}"
    exit "${status}"' sh "${build_dir}" "${CXX_INCLUDES[@]}" "$@"
}

# Analyses the C sources, when the change touches what the C build reads.
check_c_static_analysis() {
  on_change 'c static analysis' check C_BUILD_INPUTS -- \
    c_static_analysis "$@"
}

# Analyses the C++ sources the native compile builds, when the change touches
# what the C++ build reads.
check_cxx_static_analysis() {
  on_change 'c++ static analysis' check CXX_BUILD_INPUTS -- \
    cxx_static_analysis "$@"
}
