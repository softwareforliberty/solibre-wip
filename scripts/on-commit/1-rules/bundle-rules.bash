# shellcheck shell=bash
#
# Task: checks the bundles' ids, the init core's includes and the helpers' sizes
#
# Rules over the bundles as a whole: their ids, the headers the init's
# core may include, and how large the display's helpers may grow.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH

# Fails when a helper's sources hold more than HELPER_MAX_LINES lines of code,
# counted by scripts/lib/count-code-lines.sh, naming the helper, its count and
# its limit. $1 is `device` or `process`.
helper_size() {
  local kind="$1" sources lines unit
  local excludes=()
  for unit in transport sealed; do
    excludes+=(":(exclude)${DISPLAY_DIR}/shared/${unit}.h"
      ":(exclude)${DISPLAY_DIR}/shared/${unit}.cc")
  done
  mapfile -t sources < <(files "${DISPLAY_DIR}/${kind}-helper/*" \
    "${COMMON_DIR}/*" "${DISPLAY_DIR}/shared/*" "${excludes[@]}")
  lines="$(scripts/lib/count-code-lines.sh "${sources[@]}")"
  if ((lines > HELPER_MAX_LINES)); then
    printf 'the %s helper is %d lines of code, over %d\n' "${kind}" \
      "${lines}" "${HELPER_MAX_LINES}"
    return 1
  fi
}

# Checks both helpers' sizes, the process helper's even when the device
# helper's fails.
helper_sizes() {
  local status=0
  helper_size device || status=1
  helper_size process || status=1
  return "${status}"
}

# R2, source-layout R15: fails when a directory directly under a kind's
# folder or under src/internal/ isn't named by a bundle id, which is two or
# more reverse-domain labels.
bundle_ids() {
  local dir bad=()
  while read -r dir; do
    [[ "${dir##*/}" =~ ^${BUNDLE_LABEL}(\.${BUNDLE_LABEL})+$ ]] || bad+=("${dir}")
  done < <(files 'src/*/*/*' | cut -d/ -f2,3 | sort -u)
  if ((${#bad[@]} > 0)); then
    printf 'src/%s is not a bundle id\n' "${bad[@]}"
    return 1
  fi
}

# Fails when a core file includes anything but a C standard header or
# another core header.
core_includes() {
  (($# > 0)) || return 0
  local offending
  offending="$(grep -nHE '^[[:space:]]*#[[:space:]]*include' "$@" \
    | grep -vE "${CORE_INCLUDES}" || true)"
  if [[ -n "${offending}" ]]; then
    printf '%s\n' "${offending}"
    return 1
  fi
}
