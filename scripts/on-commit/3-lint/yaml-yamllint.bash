# shellcheck shell=bash
#
# Task: lints the YAML files with yamllint
#
# yamllint over the YAML files, strictly, to .yamllint.yaml.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: yaml lint

# The files this check reads besides the gate's own: the YAML files and
# yamllint's config.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly YAML_LINT_INPUTS=('*.yaml' '*.yml' '.yamllint.yaml')

# Lints the YAML files.
check_yaml_lint() {
  on_change 'yaml lint' check YAML_LINT_INPUTS -- \
    dev yamllint --strict "$@"
}
