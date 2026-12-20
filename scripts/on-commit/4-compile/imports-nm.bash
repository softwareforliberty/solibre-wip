# shellcheck shell=bash
#
# Task: checks what the init's steps and the sandbox import, with nm
#
# The symbols the early-boot steps and the sandbox's core and edges import from
# libc, through the Makefile's _step-imports and _sandbox-imports.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: step imports
# Gate check: sandbox imports

# Checks the steps' imports, when the change touches what the C build reads.
check_step_imports() {
  # shellcheck disable=SC2016 # The container's shell expands mktemp.
  on_change 'step imports' check C_BUILD_INPUTS -- \
    dev_obj sh -c 'make -s _step-imports TESTDIR="$(mktemp -d)"'
}

# Checks the sandbox's imports, when the change touches what the C build reads.
check_sandbox_imports() {
  on_change 'sandbox imports' check C_BUILD_INPUTS -- \
    dev_obj make -s _sandbox-imports
}
