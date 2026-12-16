#!/usr/bin/env bash
#
# Task: checks each app bundle's manifest against the manifest rules
#
# Check each app bundle's manifest by the Manifest rules (desktop R5): one
# `app` node with no argument or child, the properties id, name and entry, and
# icon, opens (a list of `text` and `csv`), rights and the About values
# (version, build, developer, summary, copyright, website, support, issues,
# license and credits, toolkit-parts R31) as options, each as the rules say;
# and that the Makefile
# builds the bundle's entry and the bundle holds the SVG of its icon. A manifest that
# holds only comments belongs to a bundle that isn't an app, and is left
# alone.
#
# Usage: check-app-manifests.sh [<manifest.kdl>...]
#
# Each problem is printed as <manifest>: <problem>. Exit status: 0 when every
# manifest passes, 1 when one doesn't.
#
# Guides: languages/BASH

set -euo pipefail

readonly LABEL='[a-z0-9]+(-[a-z0-9]+)*'
readonly NODE='^app( [a-z]+="[^"]*")+$'
readonly COMMENT_OR_BLANK='^[[:space:]]*(//.*)?$'
readonly MOST_ENTRY=255
readonly MOST_NAME=64
readonly MOST_URL=255
readonly HTTPS='https://'

# Succeeds when the file name is a legal entry or icon: 1 to 255 bytes, not
# `.` or `..`, with no `/`.
legal_file_name() {
  local name="$1"
  ((${#name} >= 1 && ${#name} <= MOST_ENTRY)) \
    && [[ "${name}" != . && "${name}" != .. && "${name}" != */* ]]
}

# Succeeds when the value is a list of one or more of `text` and `csv`
# separated by single spaces, none twice (spreadsheet R31).
valid_opens() {
  local -a words=()
  local word seen=' '
  [[ "$1" =~ ^[a-z]+(\ [a-z]+)*$ ]] || return 1
  read -ra words <<<"$1"
  for word in "${words[@]}"; do
    [[ "${word}" == text || "${word}" == csv ]] || return 1
    [[ "${seen}" != *" ${word} "* ]] || return 1
    seen+="${word} "
  done
}

# The most bytes of each About value (toolkit-parts R31).
declare -rA ABOUT_MOST=(
  [version]=32 [build]=32 [developer]=64 [summary]=255 [copyright]=128
  [license]=64 [credits]=512
)

# Prints `invalid <key>` for an About value that is not display text of 1 to
# its most bytes, and for a URL (`website`, `support`, `issues`) that does not
# start with `https://` or is over 255 bytes.
about_problem() {
  local key="$1" value="$2"
  case "${key}" in
    website | support | issues)
      if ((${#value} < ${#HTTPS} + 1 || ${#value} > MOST_URL)) \
        || [[ "${value}" != "${HTTPS}"* ]]; then
        printf 'invalid %s\n' "${key}"
      fi
      ;;
    *)
      if ((${#value} < 1 || ${#value} > ABOUT_MOST[${key}])); then
        printf 'invalid %s\n' "${key}"
      fi
      ;;
  esac
}

# Prints the problems of the entry and the icon: the Manifest's rule for
# each, that the Makefile builds the entry, and that the icon's SVG is there.
file_problems() {
  local bundle="$1" entry="$2" icon="$3"
  if [[ -n "${entry}" ]]; then
    legal_file_name "${entry}" || printf 'invalid entry\n'
    if ! grep -qE "^[[:space:]]+[A-Z_]+_COMMAND[[:space:]]+:=[[:space:]]+${entry}$" Makefile; then
      printf 'entry %s is not built by the Makefile\n' "${entry}"
    fi
  fi
  if [[ -n "${icon}" ]]; then
    legal_file_name "${icon}" || printf 'invalid icon\n'
    if [[ ! -f "${bundle}/icons/${icon}.svg" ]]; then
      printf 'icon %s has no SVG in %s/icons\n' "${icon}" "${bundle}"
    fi
  fi
}

# Prints each problem of the manifest on its own line, and nothing when it
# has none.
problems_of() {
  local manifest="$1" bundle line id='' name='' entry='' icon='' opens=text
  local rights=theme
  local pair key value
  local -a pairs=()
  bundle="$(dirname -- "${manifest}")"
  line="$(grep -vE "${COMMENT_OR_BLANK}" -- "${manifest}")"
  if [[ ! "${line}" =~ ${NODE} ]]; then
    printf 'malformed node\n'
    return 0
  fi
  mapfile -t pairs < <(grep -oE '[a-z]+="[^"]*"' <<<"${line}")
  for pair in "${pairs[@]}"; do
    key="${pair%%=*}"
    value="${pair#*=\"}"
    value="${value%\"}"
    case "${key}" in
      id) id="${value}" ;;
      name) name="${value}" ;;
      entry) entry="${value}" ;;
      icon) icon="${value}" ;;
      opens) opens="${value}" ;;
      rights) rights="${value}" ;;
      version | build | developer | summary | copyright | license | credits | \
        website | support | issues) about_problem "${key}" "${value}" ;;
      *) printf 'unknown property %s\n' "${key}" ;;
    esac
  done
  [[ -n "${id}" ]] || printf 'missing id\n'
  [[ -n "${name}" ]] || printf 'missing name\n'
  [[ -n "${entry}" ]] || printf 'missing entry\n'
  if [[ -n "${id}" && ! "${id}" =~ ^${LABEL}(\.${LABEL})+$ ]]; then
    printf 'invalid id\n'
  fi
  if ((${#name} > MOST_NAME)); then
    printf 'invalid name\n'
  fi
  if ! valid_opens "${opens}"; then
    printf 'invalid opens\n'
  fi
  if [[ "${rights}" != theme ]]; then
    printf 'invalid rights\n'
  fi
  file_problems "${bundle}" "${entry}" "${icon}"
}

main() {
  local manifest problem status=0
  for manifest; do
    if ! grep -qvE "${COMMENT_OR_BLANK}" -- "${manifest}"; then
      continue
    fi
    while read -r problem; do
      printf '%s: %s\n' "${manifest}" "${problem}"
      status=1
    done < <(problems_of "${manifest}")
  done
  return "${status}"
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../../../lib/script-log.sh"
script_log_start "$@"
main "$@"
