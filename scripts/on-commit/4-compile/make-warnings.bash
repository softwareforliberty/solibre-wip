# shellcheck shell=bash
#
# Task: checks that the Makefile reads with no warning
#
# The Makefile, read by make with its warnings turned into failures.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: make warnings

# Fails when GNU Make reports an undefined variable, which it only warns
# about.
make_warnings() {
  local output
  output="$(dev make --warn-undefined-variables --dry-run all 2>&1)"
  if [[ "${output}" == *"warning:"* ]]; then
    printf '%s\n' "${output}"
    return 1
  fi
}

# Checks that the Makefile reads with no warning, on every run: make reads files
# and runs scripts from across the tree as it reads itself.
check_make_warnings() {
  check 'make warnings' make_warnings
}
