# shellcheck shell=bash
#
# Task: checks the Dockerfiles' format with dockerfmt
#
# The Dockerfiles' format, as dockerfmt writes them.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: dockerfile format

# The files this check reads besides the gate's own: the Dockerfiles and the
# editor settings dockerfmt reads.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly DOCKERFILE_FORMAT_INPUTS=('*Dockerfile' '.editorconfig')

# Checks the Dockerfiles' format.
check_dockerfile_format() {
  on_change 'dockerfile format' check DOCKERFILE_FORMAT_INPUTS -- \
    dev dockerfmt --check "$@"
}
