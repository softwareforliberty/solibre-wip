# shellcheck shell=bash
#
# Task: lints the Dockerfiles with hadolint
#
# hadolint over the Dockerfiles, to .hadolint.yaml.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: dockerfile lint

# The files this check reads besides the gate's own: the Dockerfiles and
# hadolint's config.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly DOCKERFILE_LINT_INPUTS=('*Dockerfile' '.hadolint.yaml')

# Lints the Dockerfiles.
check_dockerfile_lint() {
  on_change 'dockerfile lint' check DOCKERFILE_LINT_INPUTS -- \
    dev hadolint "$@"
}
