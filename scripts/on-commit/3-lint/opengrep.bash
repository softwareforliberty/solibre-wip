# shellcheck shell=bash
#
# Task: scans the tree with the project's opengrep rules
#
# opengrep over the tree with the rules in .opengrep/, which cover shell, C,
# C++, Dockerfiles, Python and YAML.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH

# The files this check reads besides the gate's own: its rules and the files of
# every language they cover.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly OPENGREP_INPUTS=('.opengrep/*' ':shell' '*.c' '*.h' '*.cc'
  '*Dockerfile' '*.py' '*.yaml' '*.yml')

# Scans the tree with the project's rules.
check_opengrep() {
  on_change 'opengrep' check OPENGREP_INPUTS -- \
    dev opengrep scan --config .opengrep/ --error --quiet .
}
