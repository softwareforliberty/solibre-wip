# shellcheck shell=bash
#
# Task: compiles the C sources with every warning and the analyzer
#
# Every C source compiled alone with the build's flags, every warning an
# error, and GCC's -fanalyzer.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: c compile

# Compiles each C file with every warning as an error, under GCC's static
# analyzer.
c_compile() {
  (($# > 0)) || return 0
  # As many files at once as the container has processors. The file name is
  # expanded only when eval runs, so it is never parsed as code.
  # shellcheck disable=SC2016 # The container's shell expands these.
  dev sh -c "${INIT_FLAGS}"'
    export flags
    printf "%s\n" "$@" | xargs -P "$(nproc)" -I{} sh -c \
      '"'"'eval "x86_64-linux-gnu-gcc ${0} ${flags} -c -o /dev/null \"\$1\""'"'"' \
      "${0}" {}' "-std=c99 ${C_FLAGS[*]}" "$@"
}

# Compiles the C sources, when the change touches what the C build reads.
check_c_compile() {
  on_change 'c compile' check C_BUILD_INPUTS -- c_compile "$@"
}
