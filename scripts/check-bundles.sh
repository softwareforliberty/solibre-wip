#!/usr/bin/env bash
#
# The layout checks of source-layout (its design, Bundle checks), each a rule
# of the gate: bundle kinds (R2, R31, R32), tests not in the image (R33) and
# library visibility (R26 to R29), the links of the apps and the desktop, and
# the links of the documents library (spreadsheet design, Boundary rules,
# Links). They read the kind map, the Makefile through its reader, the folders
# under src/ and the manifests, and run no Docker.
#
# Usage: check-bundles.sh kinds|tests-in-image|visibility|app-links|links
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

readonly USAGE='usage: check-bundles.sh kinds|tests-in-image|visibility|app-links|links'
readonly DOCUMENTS_MAP=src/libraries/org.solibre.documents/documents.map
readonly DOCUMENTS_EXPORTS='extern "C++" { solibre::documents::*; };'
readonly KINDS=' applications services commands libraries fonts internal '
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

# Prints each problem of the folders under src/ against the kind map: a folder
# that isn't a kind, a folder the map lacks, and a map entry with no folder.
folder_problems() {
  local name kind path id
  local -A present=()
  while read -r name; do
    [[ -z "${name}" || "${KINDS}" == *" ${name} "* ]] \
      || printf 'src/%s is not a kind\n' "${name}"
  done < <(files 'src/*' | cut -d/ -f2 | sort -u)
  while read -r path; do
    kind="${path%%/*}"
    [[ -n "${path}" && "${KINDS}" == *" ${kind} "* ]] || continue
    present["${path}"]=1
    grep -qxF "${kind} ${path#*/}" <<<"${KIND_ENTRIES}" \
      || printf 'src/%s is not in the kind map\n' "${path}"
  done < <(files 'src/*/*/*' | cut -d/ -f2,3 | sort -u)
  while read -r kind id; do
    path="${kind}/${id}"
    [[ -n "${present[${path}]:-}" ]] \
      || printf '%s has no folder under src/\n' "${id}"
  done <<<"${KIND_ENTRIES}"
}

# Prints each problem of the edition table against the kind map: a bundle
# staged under another kind than its folder's, internal code that is
# installed, and a bundle that isn't.
table_problems() {
  local kind id list folder_kind
  local -A staged=()
  while read -r kind id list; do
    staged["${id}"]=1
    folder_kind="$(map_kind "${id}")"
    if [[ "${folder_kind}" == internal ]]; then
      printf 'src/internal/%s is installed\n' "${id}"
    elif [[ -n "${folder_kind}" && "${folder_kind}" != "${kind}" ]]; then
      printf 'src/%s/%s installs as %s\n' "${folder_kind}" "${id}" "${kind}"
    fi
  done <<<"${EDITION}"
  while read -r kind id; do
    if [[ "${kind}" != internal ]]; then
      # Temporary: Spreadsheet's program and manifest come in the spreadsheet
      # task's batch 5, which removes this exception with the table entry it
      # adds.
      [[ -n "${staged[${id}]:-}" || "${id}" == org.solibre.spreadsheet ]] \
        || printf '%s is not installed\n' "${id}"
    elif [[ -n "$(files "src/internal/${id}/manifest.kdl")" ]]; then
      printf 'src/internal/%s is installed\n' "${id}"
    fi
  done <<<"${KIND_ENTRIES}"
}

# R2, R31, R32: the folders under src/ and the edition table against the kind
# map.
check_kinds() {
  local problems
  problems="$({
    folder_problems
    table_problems
  } | sort -u)"
  [[ -z "${problems}" ]] || {
    printf '%s\n' "${problems}"
    return 1
  }
}

# Succeeds when the path has a `tests` component, or is under the tests'
# build folder.
from_tests() {
  [[ "/$1" == */tests/* || "$1" == build/obj/tests/* ]]
}

# Prints each file of an image file list that has a `tests` component, as
# "<bundle id> ships <file> from tests", and remembers each list's files, in
# LISTS, for the rules.
list_problems() {
  local kind id list word file value
  local -a words=()
  while read -r kind id list; do
    [[ -n "${list}" ]] || continue
    LISTS["${id}"]=' '
    value="$(make_reader::value "${list}")" || return 2
    if [[ "${value}" == *\$\(* || "${value}" == *\$\{* ]]; then
      printf '%s: cannot read the image file list %s of %s\n' \
        "${0##*/}" "${list}" "${id}" >&2
      return 2
    fi
    read -ra words <<<"${value}"
    for word in "${words[@]}"; do
      file="${word%:*}"
      LISTS["${id}"]+="${file} "
      if from_tests "${file}"; then
        printf '%s ships %s from tests\n' "${id}" "${file}"
      fi
    done
  done <<<"${EDITION}"
}

# Prints each file of an image file list that a rule makes from a prerequisite
# under a tests folder, as "<bundle id> ships <file> from tests".
rule_problems() {
  local target prereqs prereq bundles rel id
  bundles="$(make_reader::value BUNDLES)"
  bundles="${bundles#"${PWD}/"}"
  while IFS=$'\t' read -r target prereqs; do
    rel="${target#"${bundles}/"}"
    id="${rel%%/*}"
    rel="${rel#*/}"
    [[ "${LISTS[${id}]:-}" == *" ${rel} "* ]] || continue
    for prereq in ${prereqs}; do
      if from_tests "${prereq}"; then
        printf '%s ships %s from tests\n' "${id}" "${rel}"
      fi
    done
  done <<<"${RULES}"
}

# R33: each file of an image file list that comes from a tests folder.
check_tests_in_image() {
  local problems
  local -A LISTS=()
  problems="$({
    list_problems || exit 2
    rule_problems
  } | sort -u)" || return 2
  [[ -z "${problems}" ]] || {
    printf '%s\n' "${problems}"
    return 1
  }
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

# The libraries the apps and the desktop link, which are all their programs
# need (the desktop design's Links): the toolkit and the C++ runtime, which
# bring libc.so with them.
readonly APP_LIBRARIES=' org.solibre.toolkit org.llvm.libcxx '

# Prints each link of an application, or of the desktop, to a library other
# than those the desktop design's Links allows them, so that its program
# needs only libc.so, libc++.so.1 and the toolkit.
app_link_problems() {
  local owner library kind
  while read -r owner library; do
    [[ -n "${owner}" ]] || continue
    kind="$(map_kind "${owner}")"
    [[ "${kind}" == applications || "${owner}" == org.solibre.desktop ]] \
      || continue
    [[ "${APP_LIBRARIES}" == *" ${library} "* ]] && continue
    # Text Editor and Spreadsheet also link the documents library, which
    # check_links holds to its own list.
    [[ "${library}" == org.solibre.documents &&
      "${owner}" == org.solibre.@(text-editor|spreadsheet) ]] && continue
    printf '%s links %s, which an app or the desktop may not\n' \
        "${owner}" "${library}"
  done <<<"${LINKS}"
}

# The desktop design's Links: the apps and the desktop link only the toolkit
# and the C++ runtime.
check_app_links() {
  local problems
  problems="$(app_link_problems | sort -u)"
  [[ -z "${problems}" ]] || {
    printf '%s\n' "${problems}"
    return 1
  }
}

# Prints the libraries a bundle may link, one a line, or nothing when the
# bundle has no list of its own. Spreadsheet and Text Editor link the C++
# runtime, the toolkit and the documents library; the documents library the
# first two.
allowed_links() {
  case "$1" in
    org.solibre.spreadsheet | org.solibre.text-editor)
      printf '%s\n' org.llvm.libcxx org.solibre.toolkit org.solibre.documents
      ;;
    org.solibre.documents)
      printf '%s\n' org.llvm.libcxx org.solibre.toolkit
      ;;
    *) ;;
  esac
}

# Prints each link of a bundle with a list of its own to a library outside
# it, and each link of the display's programs to the toolkit or the documents
# library, which they gain none of.
links_problems() {
  local owner library allowed
  local -A reported=()
  while read -r owner library; do
    [[ -z "${reported[${owner} / ${library}]:-}" ]] || continue
    reported["${owner}/${library}"]=1
    allowed="$(allowed_links "${owner}")"
    if [[ -n "${allowed}" ]] && ! grep -qxF "${library}" <<<"${allowed}"; then
      printf '%s links %s, which its NEEDED list lacks\n' "${owner}" "${library}"
    elif [[ "${owner}" == org.solibre.display &&
      "${library}" == org.solibre.@(toolkit|documents) ]]; then
      printf '%s links %s, which display programs never link\n' \
        "${owner}" "${library}"
    fi
  done <<<"${LINKS}"
}

# Prints a problem when the documents library's export list, once its
# comments are out, exports anything but solibre::documents. A library with
# no list yet is not checked.
export_problems() {
  local text global
  [[ -f "${DOCUMENTS_MAP}" ]] || return 0
  text="$(tr '\n' ' ' <"${DOCUMENTS_MAP}" \
    | sed -E 's#/\*([^*]|\*+[^*/])*\*+/##g; s/[[:space:]]+/ /g')"
  global="${text#*global: }"
  global="${global%% local:*}"
  global="${global% }"
  [[ "${text}" == *"global: "* && "${global}" == "${DOCUMENTS_EXPORTS}" ]] \
    || printf '%s exports more than solibre::documents\n' "${DOCUMENTS_MAP}"
}

# Links: each bundle's NEEDED list and the documents library's exports.
check_links() {
  local problems
  problems="$({
    links_problems
    export_problems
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
    kinds)
      make_reader::load
      EDITION="$(make_reader::edition)" || return 2
      check_kinds
      ;;
    tests-in-image)
      make_reader::load
      EDITION="$(make_reader::edition)" || return 2
      RULES="$(make_reader::rules)" || return 2
      check_tests_in_image
      ;;
    visibility)
      make_reader::load
      LINKS="$(make_reader::links)" || return 2
      check_visibility
      ;;
    app-links)
      make_reader::load
      LINKS="$(make_reader::links)" || return 2
      check_app_links
      ;;
    links)
      make_reader::load
      LINKS="$(make_reader::links)" || return 2
      check_links
      ;;
    *)
      printf '%s\n' "${USAGE}" >&2
      return 2
      ;;
  esac
}

main "$@"
