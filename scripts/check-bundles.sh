#!/usr/bin/env bash
#
# The layout checks of source-layout (its design, Bundle checks), each a rule
# of the gate: library visibility (R26 to R29). They read the kind map, the
# Makefile through its reader and the manifests, and run no Docker.
#
# Usage: check-bundles.sh visibility
#
# Each problem is printed on its own line, in the spec's words. Exit status: 0
# when there is none, 1 when there is one, 2 for a usage error or when the
# Makefile reader can't resolve a line, word or reference.
#
# Guides: languages/BASH

set -euo pipefail

# shellcheck source=scripts/lib/kind-map.bash
source "${BASH_SOURCE[0]%/*}/lib/kind-map.bash"
# shellcheck source=scripts/lib/make-reader.bash
source "${BASH_SOURCE[0]%/*}/lib/make-reader.bash"

readonly USAGE='usage: check-bundles.sh visibility'
readonly COMMENT_OR_BLANK='^[[:space:]]*(//.*)?$'
readonly LIBRARY_NODE='^library( [a-z]+="[^"]*")*$'

# Lists the project's own files matching the given pathspecs, tracked or not,
# leaving out ignored ones.
files() {
  git ls-files --cached --others --exclude-standard -- "$@"
}

# Prints the kind the map gives a bundle id, or nothing.
map_kind() {
  local kind id
  while read -r kind id; do
    if [[ "${id}" == "$1" ]]; then
      printf '%s\n' "${kind}"
      return 0
    fi
  done <<<"${KIND_ENTRIES}"
}

# Prints each problem of one library manifest, in R28's words, and nothing for
# a manifest that holds a good node.
library_problems() {
  local manifest="$1" pair key value linker kind
  local -a nodes=() linkers=()
  local -A seen=()
  local visibility='' has_linkers=0
  mapfile -t nodes < <(grep -vE "${COMMENT_OR_BLANK}" -- "${manifest}" || true)
  if ((${#nodes[@]} == 0)); then
    printf 'missing library node\n'
    return 0
  elif ((${#nodes[@]} > 1)); then
    printf 'more than one library node\n'
    return 0
  elif [[ ! "${nodes[0]}" =~ ${LIBRARY_NODE} ]]; then
    printf 'malformed node\n'
    return 0
  fi
  while read -r pair; do
    key="${pair%%=*}"
    value="${pair#*=\"}"
    value="${value%\"}"
    case "${key}" in
      visibility) visibility="${value}" ;;
      linkers)
        has_linkers=1
        read -ra linkers <<<"${value}"
        ;;
      *) printf 'unknown property %s\n' "${key}" ;;
    esac
  done < <(grep -oE '[a-z]+="[^"]*"' <<<"${nodes[0]}")
  case "${visibility}" in
    public)
      ((has_linkers == 0)) || printf 'public library names linkers\n'
      ;;
    private)
      ((${#linkers[@]} > 0)) || printf 'private library names no linker\n'
      ;;
    *) printf 'invalid visibility %s\n' "${visibility}" ;;
  esac
  for linker in "${linkers[@]}"; do
    kind="$(map_kind "${linker}")"
    if [[ -z "${kind}" || "${kind}" == internal ]]; then
      printf 'linker %s is not a bundle\n' "${linker}"
    elif [[ -n "${seen[${linker}]:-}" ]]; then
      printf 'linker %s named twice\n' "${linker}"
    fi
    seen["${linker}"]=1
  done
}

# R26, R28: prints each problem of each manifest: a library's node, and a
# library node in any other bundle's manifest.
manifest_problems() {
  local manifest problem
  while read -r manifest; do
    [[ -n "${manifest}" ]] || continue
    while read -r problem; do
      [[ -z "${problem}" ]] || printf '%s: %s\n' "${manifest}" "${problem}"
    done < <(library_problems "${manifest}")
  done < <(files 'src/libraries/*/manifest.kdl')
  while read -r manifest; do
    [[ -n "${manifest}" ]] || continue
    if grep -vE "${COMMENT_OR_BLANK}" -- "${manifest}" \
      | grep -qE '^library( |$)'; then
      printf '%s: library node outside libraries\n' "${manifest}"
    fi
  done < <(files 'src/*/*/manifest.kdl' ':!src/libraries/*')
}

# Prints the linkers of a private library's manifest, one a line, and nothing
# for a public one.
linkers_of() {
  local value
  grep -qE '^library( [a-z]+="[^"]*")* visibility="private"' -- "$1" \
    || return 0
  value="$(grep -oE 'linkers="[^"]*"' -- "$1" | head -n 1 || true)"
  value="${value#linkers=\"}"
  tr ' ' '\n' <<<"${value%\"}"
}

# R27: prints each link to a private library from a bundle its linkers don't
# name.
link_problems() {
  local owner library folder pair
  local -a linkers=()
  local -A reported=()
  while read -r owner library; do
    folder="$(kind_map::folder "${library}")" || continue
    [[ "${folder}" == src/libraries/* && -f "${folder}/manifest.kdl" ]] \
      || continue
    mapfile -t linkers < <(linkers_of "${folder}/manifest.kdl")
    ((${#linkers[@]} > 0)) || continue
    [[ " ${linkers[*]} " != *" ${owner} "* ]] || continue
    pair="${owner}/${library}"
    [[ -z "${reported[${pair}]:-}" ]] || continue
    reported["${pair}"]=1
    printf '%s links private library %s, which allows only %s\n' \
      "${owner}" "${library}" "$(printf '%s, ' "${linkers[@]}" | sed 's/, $//')"
  done <<<"${LINKS}"
}

# R26 to R29: each library's node, and each link to a private library.
check_visibility() {
  local problems
  problems="$({
    manifest_problems
    link_problems
  } | sort -u)"
  [[ -z "${problems}" ]] || {
    printf '%s\n' "${problems}"
    return 1
  }
}

main() {
  if (($# != 1)); then
    printf '%s\n' "${USAGE}" >&2
    return 2
  fi
  KIND_ENTRIES="$(kind_map::entries)"
  case "$1" in
    visibility)
      make_reader::load
      LINKS="$(make_reader::links)" || return 2
      check_visibility
      ;;
    *)
      printf '%s\n' "${USAGE}" >&2
      return 2
      ;;
  esac
}

main "$@"
