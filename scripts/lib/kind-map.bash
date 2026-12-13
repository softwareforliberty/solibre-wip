# shellcheck shell=bash
#
# The kind map's Bash reader (source-layout design, Kind map readers): turns a
# bundle id into its source folder. The gate's and the audit's scripts source
# this file and never open the kind map themselves; they use only
# kind_map::folder and kind_map::entries.
#
# Source it from Bash 4.4 or later. It reads the map once, when sourced.
#
# Guides: languages/BASH

# Sourcing the file again, as a script and a library it sources may both do,
# changes nothing.
[[ -z "${_KIND_MAP_LOADED:-}" ]] || return 0
_KIND_MAP_LOADED=1

# The kind map, a line `<kind>/<id>` for each folder under src/.
readonly _KIND_MAP_FILE="${BASH_SOURCE[0]%/*}/../../config/kind-map.txt"
declare -a _KIND_MAP_LINES
mapfile -t _KIND_MAP_LINES <"${_KIND_MAP_FILE}"

#######################################
# Print the source folder of a bundle, or fail when the map lacks its id.
# Until the bundles move under their kinds, the folder is src/<id>.
# Arguments:
#   The bundle id.
# Outputs:
#   The folder on standard output; on standard error, for an id the map
#   lacks, "<id> is not in config/kind-map.txt".
# Returns:
#   0, or 1 for an id the map lacks.
#######################################
kind_map::folder() {
  local id="$1" line
  for line in "${_KIND_MAP_LINES[@]}"; do
    if [[ "${line##*/}" == "${id}" ]]; then
      printf 'src/%s\n' "${id}"
      return 0
    fi
  done
  printf '%s is not in config/kind-map.txt\n' "${id}" >&2
  return 1
}

#######################################
# Print the map's entries, as "<kind> <id>" lines in the map's order.
# Arguments:
#   Optionally a kind, to print only the entries of that kind.
#######################################
kind_map::entries() {
  local kind="${1:-}" line
  for line in "${_KIND_MAP_LINES[@]}"; do
    if [[ -z "${kind}" || "${line%%/*}" == "${kind}" ]]; then
      printf '%s %s\n' "${line%%/*}" "${line#*/}"
    fi
  done
}
