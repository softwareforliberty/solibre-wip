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

# Runs Cppcheck over the given C++ files.
cxx_static_analysis() {
  (($# > 0)) || return 0
  local build_dir
  build_dir="$(cppcheck_build_dir cxx)"
  # shellcheck disable=SC2016 # The step's shell expands these.
  dev sh -c "${CPPCHECK_STRICT}"'build_dir="$1"
    shift
    if [ -n "${build_dir}" ]; then
      mkdir -p -- "${build_dir}" || exit
      set -- "--cppcheck-build-dir=${build_dir}" "$@"
    fi
    cppcheck_strict --std=c++20 --language=c++ --quiet \
      --enable=warning,portability,unusedFunction --inline-suppr \
      --error-exitcode=1 "$@"' sh "${build_dir}" "${CXX_INCLUDES[@]}" "$@"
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
