#!/usr/bin/env bash
#
# Task: checks the bundle rules: kinds, tests, visibility, links
#
# The layout checks of source-layout (its design, Bundle checks), each a rule
# of the gate: bundle kinds (R2, R31, R32), tests not in the image (R33) and
# library visibility (R26 to R29), and the links of the apps, the desktop and
# the display (spreadsheet design, Boundary rules, Links). They read the kind
# map, the Makefile through its reader, the folders under src/ and the
# manifests, and run no Docker.
#
# Usage: check-bundles.sh kinds|tests-in-image|visibility|app-links|links|
#            app-reach|library-reach
#
# Each problem is printed on its own line, in the spec's words. Exit status: 0
# when there is none, 1 when there is one, 2 for a usage error or when the
# Makefile reader can't resolve a line, word or reference.
#
# Guides: languages/BASH

set -euo pipefail

# shellcheck source=scripts/lib/kind-map.bash
source "${BASH_SOURCE[0]%/*}/../../../lib/kind-map.bash"
# shellcheck source=scripts/lib/make-reader.bash
source "${BASH_SOURCE[0]%/*}/../../../lib/make-reader.bash"

readonly USAGE='usage: check-bundles.sh kinds|tests-in-image|visibility|app-links|links|app-reach|library-reach'
readonly KINDS=' applications services commands libraries fonts icons internal '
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
      [[ -n "${staged[${id}]:-}" ]] || printf '%s is not installed\n' "${id}"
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
# need (the desktop design's Links): the toolkit, the C++ runtime, which
# brings libc.so with it, the undo library and the app framework
# (app-framework R1, R7) and the file-operations and file-chooser libraries
# (file-libraries R22).
readonly APP_LIBRARIES=' org.solibre.toolkit org.llvm.libcxx org.solibre.undo org.solibre.app-framework org.solibre.file-operations org.solibre.file-chooser '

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
# bundle has no list of its own. The demo and Files link the C++ runtime, the
# toolkit, the undo library and the two file libraries, never the app
# framework (app-framework R17, R18); Spreadsheet and Text Editor the C++
# runtime, the toolkit, the undo library and the app framework, never a file
# library (app-framework R16, R18); the toolkit links the C++ runtime and the
# undo library; the undo and file-operations libraries link the C++ runtime
# alone and the file-chooser library also the toolkit and file-operations; the
# app framework links the C++ runtime, the toolkit, the undo library and both
# file libraries (app-framework R7); the pinned-places service and probe link
# the C++ runtime alone (musl is the system's own, never a link).
allowed_links() {
  case "$1" in
    org.solibre.demo | org.solibre.files)
      printf '%s\n' org.llvm.libcxx org.solibre.toolkit org.solibre.undo \
        org.solibre.file-operations org.solibre.file-chooser
      ;;
    org.solibre.spreadsheet | org.solibre.text-editor)
      printf '%s\n' org.llvm.libcxx org.solibre.toolkit org.solibre.undo \
        org.solibre.app-framework
      ;;
    # The toolkit lays text out as the display does (file-tracking R44).
    org.solibre.toolkit)
      printf '%s\n' org.llvm.libcxx org.solibre.undo org.freetype \
        io.github.harfbuzz io.github.adah1972.libunibreak \
        io.github.tehreer.sheenbidi
      ;;
    org.solibre.undo | org.solibre.file-operations)
      printf '%s\n' org.llvm.libcxx
      ;;
    org.solibre.file-chooser)
      printf '%s\n' org.llvm.libcxx org.solibre.toolkit \
        org.solibre.file-operations
      ;;
    org.solibre.app-framework)
      printf '%s\n' org.llvm.libcxx org.solibre.toolkit org.solibre.undo \
        org.solibre.file-operations org.solibre.file-chooser
      ;;
    org.solibre.pinned-places)
      printf '%s\n' org.llvm.libcxx
      ;;
    *) ;;
  esac
}

# Prints each link of a bundle with a list of its own to a library outside
# it, and each link of the display's programs to the toolkit, which they gain
# none of.
links_problems() {
  local owner library allowed pair
  local -A reported=()
  while read -r owner library; do
    # A key of its own, as shfmt reads ${owner}/${library} in a subscript as
    # a division and spaces it, so the test and the store would differ.
    pair="${owner}/${library}"
    [[ -z "${reported[${pair}]:-}" ]] || continue
    reported["${pair}"]=1
    allowed="$(allowed_links "${owner}")"
    if [[ -n "${allowed}" ]] && ! grep -qxF "${library}" <<<"${allowed}"; then
      printf '%s links %s, which its NEEDED list lacks\n' "${owner}" "${library}"
    elif [[ "${owner}" == org.solibre.display &&
      "${library}" == org.solibre.toolkit ]]; then
      printf '%s links %s, which display programs never link\n' \
        "${owner}" "${library}"
    fi
  done <<<"${LINKS}"
}

# Links: each bundle's NEEDED list.
check_links() {
  local problems
  problems="$(links_problems | sort -u)"
  [[ -z "${problems}" ]] || {
    printf '%s\n' "${problems}"
    return 1
  }
}

# R20's one exception: the desktop's render test names Files' window_fakes.h.
readonly DESKTOP_VIEWS_TEST='src/services/org.solibre.desktop/tests/render/test_desktop_views.cc'

# Prints the ids of the bundles of a kind, separated by spaces.
bundle_ids_of() {
  local kind id ids=''
  while read -r kind id; do
    [[ "${kind}" != "$1" ]] || ids+="${ids:+ }${id}"
  done <<<"${KIND_ENTRIES}"
  printf '%s\n' "${ids}"
}

# Lists the C and C++ files the reach rules read: every source and test.
reach_sources() {
  files 'src/*.c' 'src/*.cc' 'src/*.h' 'tests/*.cc' 'tests/*.h'
}

# Prints each include of a source or test file that names the folder of a
# bundle whose id matches the regex, as `<file>:<line>:<text>`.
named_includes() {
  local -a sources=()
  mapfile -t sources < <(reach_sources)
  grep -nHE "^[[:space:]]*#[[:space:]]*include[[:space:]]+[<\"][^>\"]*$1/" \
    -- "${sources[@]}" || true
}

# Prints the id of the bundle a file is in, or nothing for one outside
# src/<kind>/<id>/.
bundle_of_file() {
  local rest="${1#src/}"
  [[ "${rest}" != "$1" ]] || return 0
  rest="${rest#*/}"
  printf '%s\n' "${rest%%/*}"
}

# Succeeds when an include of an app's folder, `<file>:<line>:<text>`, is one
# R20 lets through: the desktop's render test names Files' window_fakes.h.
include_excused() {
  local file="${1%%:*}"
  case "${file}:$1" in
    "${DESKTOP_VIEWS_TEST}":*tests/render/window_fakes.h*) return 0 ;;
    *) return 1 ;;
  esac
}

# Prints each include of an app's folder from a file in another bundle.
app_include_problems() {
  local regex hit own named line
  regex="($(bundle_ids_of applications))"
  regex="${regex// /|}"
  regex="${regex//./\\.}"
  while IFS= read -r hit; do
    [[ -n "${hit}" ]] || continue
    own="$(bundle_of_file "${hit%%:*}")"
    line="${hit#*:}"
    [[ "${line#*:}" =~ (org\.solibre\.[a-z-]+)/ ]] || continue
    named="${BASH_REMATCH[1]}"
    [[ "${named}" != "${own}" ]] || continue
    ! include_excused "${hit}" || continue
    printf '%s:%s: names the folder of %s\n' "${hit%%:*}" "${line%%:*}" \
      "${named}"
  done < <(named_includes "${regex}")
}

# Prints each Makefile line that names a folder or variable of an app that
# isn't its own bundle's.
app_makefile_problems() {
  local -a builds=()
  mapfile -t builds < <(files 'src/*/*/build.mk')
  awk -v mode=app -v "appids=$(bundle_ids_of applications)" \
    -v "libids=$(bundle_ids_of libraries)" -v 'excuse=' \
    -f "${BASH_SOURCE[0]%/*}/makefile-reach.awk" Makefile "${builds[@]}" \
    || true
}

# R20: an include or a Makefile line in one bundle that names another app's
# folder.
check_app_reach() {
  local problems
  problems="$({
    app_include_problems
    app_makefile_problems
  } | sort -u)"
  [[ -z "${problems}" ]] || {
    printf '%s\n' "${problems}"
    return 1
  }
}

# The public libraries' ids whose entry headers are the only includes allowed
# from outside.
readonly REACH_LIBRARIES='org.solibre.file-operations org.solibre.file-chooser org.solibre.memory org.solibre.undo org.solibre.app-framework'

# Prints each include of a library's folder from a file outside the library
# and, for the two file libraries, the toolkit, that isn't an entry-point
# header, or from a test, a test support file (R21).
library_include_problems() {
  local regex hit file own named line
  regex="(${REACH_LIBRARIES})"
  regex="${regex// /|}"
  regex="${regex//./\\.}"
  while IFS= read -r hit; do
    [[ -n "${hit}" ]] || continue
    file="${hit%%:*}"
    own="$(bundle_of_file "${file}")"
    line="${hit#*:}"
    [[ "${line#*:}" =~ ${regex}/ ]] || continue
    named="${BASH_REMATCH[1]}"
    [[ "${own}" != "${named}" ]] || continue
    [[ "${own}" != org.solibre.toolkit ||
      "${named}" == org.solibre.@(memory|undo|app-framework) ]] || continue
    if [[ "/${file}" == */tests/* && "${line#*:}" == *"${named}/tests/support/"* ]]; then
      continue
    fi
    printf '%s:%s: names the folder of %s, not its entry points\n' \
      "${file}" "${line%%:*}" "${named}"
  done < <(named_includes "${regex}")
}

# Prints each Makefile line owned by another bundle that names a library's
# folder but its include/.
library_makefile_problems() {
  local -a builds=()
  mapfile -t builds < <(files 'src/*/*/build.mk')
  awk -v mode=library -v "appids=$(bundle_ids_of applications)" \
    -v "libids=${REACH_LIBRARIES}" -v 'excuse=' \
    -f "${BASH_SOURCE[0]%/*}/makefile-reach.awk" Makefile "${builds[@]}" \
    || true
}

# R21: an include or a Makefile line that reaches into a library's folder.
check_library_reach() {
  local problems
  problems="$({
    library_include_problems
    library_makefile_problems
  } | sort -u)"
  [[ -z "${problems}" ]] || {
    printf '%s\n' "${problems}"
    return 1
  }
}

main() {
  if (($# != 1)); then
    printf '%s\n' "${USAGE}" >&2
    script_log_reason 'the arguments do not match the usage'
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
    app-reach) check_app_reach ;;
    library-reach) check_library_reach ;;
    *)
      printf '%s\n' "${USAGE}" >&2
      script_log_reason 'the arguments do not match the usage'
      return 2
      ;;
  esac
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../../../lib/script-log.sh"
script_log_start "$@"
main "$@"
