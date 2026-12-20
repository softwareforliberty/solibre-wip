# shellcheck shell=bash
#
# Task: finds duplicated code with jscpd
#
# jscpd over every format its config names: Make, C, C++, shell, Dockerfiles,
# YAML, Python and TOML.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: duplication

# The files this check reads besides the gate's own: its config and the files of
# every format it reads.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly DUPLICATION_INPUTS=('.jscpd.json' 'Makefile' '*.mk' '*.c' '*.h' '*.cc'
  ':shell' '*Dockerfile' '*.yaml' '*.yml' '*.py' '*.toml')

# Starts the duplication check in the background.
check_duplication() {
  on_change 'duplication' background DUPLICATION_INPUTS -- dev jscpd .
}
