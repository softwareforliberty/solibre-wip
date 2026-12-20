# shellcheck shell=bash
#
# Task: scans the change for secrets with gitleaks
#
# The secrets scan: gitleaks over what is staged, or the whole tree.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH
# Gate check: secrets

# Scans for secrets: the whole tree in a full run, and otherwise the changed
# files only, copied with their paths into a scratch folder, so the config's
# allowlist reads the same paths (R5).
# Globals:
#   GATE_MODE
secrets_scan() {
  if [[ "${GATE_MODE}" == all ]]; then
    dev gitleaks dir --redact --no-banner .
    return
  fi
  local changed_list
  mapfile -t changed_list < <(changed_files)
  ((${#changed_list[@]} > 0)) || return 0
  # shellcheck disable=SC2016 # The container's shell expands these.
  dev sh -c 'scan="$(mktemp -d)" && cp --parents -- "$@" "${scan}" &&
    config="${PWD}/.gitleaks.toml" && cd "${scan}" &&
    gitleaks dir --redact --no-banner --config "${config}" .' \
    sh "${changed_list[@]}"
}

# Starts the secrets scan in the background, on every run: in a commit run it
# scans only the changed files.
check_secrets() {
  background 'secrets' secrets_scan
}
