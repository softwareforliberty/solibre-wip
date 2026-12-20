# shellcheck shell=bash
#
# Task: checks the tree's configuration for misconfigurations with trivy
#
# trivy config over the tree: the Dockerfiles, and any YAML, JSON, TOML or
# Terraform file it reads as configuration.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: dockerfile security

# The files this check reads besides the gate's own: every kind of file trivy
# config scans, and its settings.
# shellcheck disable=SC2034 # The step names it to on_change.
readonly DOCKERFILE_SECURITY_INPUTS=('*Dockerfile' '*.yaml' '*.yml' '*.json'
  '*.toml' '*.tf' 'trivy.yaml' '.trivyignore')

# Checks the configuration for misconfigurations.
check_dockerfile_security() {
  on_change 'dockerfile security' check DOCKERFILE_SECURITY_INPUTS -- \
    dev trivy config --quiet --skip-check-update .
}
