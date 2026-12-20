# shellcheck shell=bash
#
# Task: checks the Dockerfile with docker build --check
#
# The dev image's Dockerfile, through the image builder's own check.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: dockerfile build checks

# Runs the Dockerfile's build checks, through the image builder, which makes no
# image of it and is the one place that runs docker build.
# Globals:
#   SCRIPTS_DIR
build_check() {
  sh "${SCRIPTS_DIR}/image-build/build-dev-image.sh" --check
}

# The files this check reads besides the gate's own: the Dockerfiles, what the
# image is built from and the image builder.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly DOCKERFILE_BUILD_INPUTS=('*Dockerfile' 'docker/*' '.dockerignore'
  'scripts/image-build/*')

# Runs the Dockerfile build checks.
check_dockerfile_build() {
  on_change 'dockerfile build checks' check DOCKERFILE_BUILD_INPUTS -- build_check
}
