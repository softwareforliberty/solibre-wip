# shellcheck shell=bash
#
# Task: checks that the config library's misuses fail to compile
#
# The config library's compile-fail cases, each a use of its API that must not
# compile, through the Makefile's _compile-fail.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: config compile-fail cases

# Runs the compile-fail cases, when the change touches what the C++ build reads.
check_config_compile_fail() {
  on_change 'config compile-fail cases' check CXX_BUILD_INPUTS -- \
    dev_obj make -s _compile-fail
}
