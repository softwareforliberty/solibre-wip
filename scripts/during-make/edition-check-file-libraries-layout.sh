#!/bin/sh
#
# Task: checks the staged edition against the spec's Edition layout
#
# Compares what the build staged for the edition image with the paths, types
# and modes of file-libraries' Edition layout (R24), and checks that each of
# two libraries, and the undo library and the app framework too
# (app-framework R1, R7), defines no
# dynamic symbol outside its namespace (R13). The
# paths are read from the spec's own block, so the spec and the image can't
# drift apart: a layout line missing from the stage, a file in the icon theme,
# a library bundle or Files' icons folder that the layout doesn't list, and a
# symbol of another namespace each fail the build.
#
# Covers: file-libraries R13, R24
#
# When:    in the edition image's recipe, after its stage is made.
# How:     run (sh).
# Started: the Makefile's edition image rule.
#
# Usage: edition-check-file-libraries-layout.sh <spec> <stage> <nm>
#   <spec>   docs/specs/file-libraries/spec.md
#   <stage>  the staged edition's root, such as build/obj/edition
#   <nm>     the nm that reads the stage's libraries
#
# Guides: languages/SH

set -eu

readonly USAGE='usage: edition-check-file-libraries-layout.sh <spec> <stage> <nm>'
readonly ICON_THEME='icons/org.solibre.icons'
readonly FILES_ICONS='applications/files.app/icons'

# Whether any problem was found.
failed=0

# Reports one problem.
fail() {
  printf 'edition layout: %s\n' "$1" >&2
  failed=1
}

# Prints the layout's lines of the spec, each as a path, a type and a mode.
layout_of() {
  awk '
    /^### Edition layout/ { in_section = 1; next }
    /^### / { in_section = 0 }
    in_section && /^```text/ { in_block = 1; next }
    in_section && /^```/ { in_block = 0 }
    in_section && in_block && NF >= 3 { print $1, $(NF - 1), $NF }
  ' "$1"
}

# Prints the name of each kind icon the stage's theme holds.
icons_of() {
  for _icons_file in "$1/${ICON_THEME}"/*-1x.pam; do
    if [ -e "${_icons_file}" ]; then
      _icons_name=${_icons_file##*/}
      printf '%s\n' "${_icons_name%-1x.pam}"
    fi
  done
}

# Prints the layout with each `<icon>` line made a line for every icon of
# `$2`, the icons one a line; the layout is `$1`.
expand_icons() {
  printf '%s\n' "$1" | while read -r _expand_path _expand_type _expand_mode; do
    case ${_expand_path} in
      *'<icon>'*)
        for _expand_icon in $2; do
          _expand_named=$(printf '%s' "${_expand_path}" \
            | sed "s|<icon>|${_expand_icon}|")
          printf '%s %s %s\n' "${_expand_named}" "${_expand_type}" \
            "${_expand_mode}"
        done
        ;;
      *)
        printf '%s %s %s\n' "${_expand_path}" "${_expand_type}" \
          "${_expand_mode}"
        ;;
    esac
  done
}

# Checks that each line of the layout `$2` is in the stage `$1`, as its type
# with its mode.
check_lines() {
  while read -r _lines_path _lines_type _lines_mode; do
    _lines_full="$1/${_lines_path%/}"
    case ${_lines_type} in
      dir) [ -d "${_lines_full}" ] || fail "missing dir: ${_lines_path}" ;;
      file) [ -f "${_lines_full}" ] || fail "missing file: ${_lines_path}" ;;
      *) fail "unknown type ${_lines_type} for ${_lines_path}" ;;
    esac
    if [ -e "${_lines_full}" ]; then
      _lines_actual=$(stat -c %a "${_lines_full}")
      if [ "${_lines_actual}" != "${_lines_mode#0}" ]; then
        fail "mode of ${_lines_path} is ${_lines_actual}, not ${_lines_mode}"
      fi
    fi
  done <<EOF
$2
EOF
}

# Checks that the folder `$2` of the stage `$1` holds only what the layout
# `$3` lists in it.
check_only() {
  for _only_entry in "$1/$2"/* "$1/$2"/.[!.]*; do
    if [ -e "${_only_entry}" ]; then
      _only_relative="$2/${_only_entry##*/}"
      if ! printf '%s\n' "$3" | awk -v want="${_only_relative}" \
        '{ sub(/\/$/, "", $1); if ($1 == want) found = 1 } END { exit !found }'; then
        fail "${_only_relative} is in the stage, and the layout doesn't list it"
      fi
    fi
  done
}

# Checks that Files' icons folder in the stage `$1` holds only `files`'s two
# rasters (R24).
check_files_icons() {
  for _files_entry in "$1/${FILES_ICONS}"/*; do
    if [ -e "${_files_entry}" ]; then
      case ${_files_entry##*/} in
        files-1x.pam | files-2x.pam) ;;
        *) fail "${FILES_ICONS}/${_files_entry##*/} is a kind icon's" ;;
      esac
    fi
  done
  for _files_name in files-1x.pam files-2x.pam; do
    if [ ! -f "$1/${FILES_ICONS}/${_files_name}" ]; then
      fail "${FILES_ICONS}/${_files_name} is missing"
    fi
  done
}

# Checks that the library `$2` of the stage `$1` defines only names of the
# namespace `$4`, which is mangled as its length and its text, with the nm `$3`
# (R13). GNU ld lists a version node, such as SOLIBRE_UNDO_0, as an absolute
# symbol (type A): it names the library's ABI, not a function, so it is not
# a name outside the namespace.
check_symbols() {
  _symbols_library="$1/$2"
  if [ ! -f "${_symbols_library}" ]; then
    fail "$2 is missing"
    return
  fi
  if ! _symbols_table=$("$3" -D --defined-only "${_symbols_library}"); then
    fail "$3 can't read $2"
    return
  fi
  _symbols_outside=$(printf '%s\n' "${_symbols_table}" \
    | awk -v namespace="$4" '
        !($2 == "A" && $3 ~ /^SOLIBRE_[A-Z_]+_[0-9]+$/) &&
          index($3, namespace) == 0 { print $3 }')
  if [ -n "${_symbols_outside}" ]; then
    fail "$2 defines names outside its namespace: $(printf '%s' \
      "${_symbols_outside}" | tr '\n' ' ')"
  fi
}

main() {
  if [ "$#" -ne 3 ]; then
    printf '%s\n' "${USAGE}" >&2
    exit 2
  fi
  _main_layout=$(layout_of "$1")
  if [ -z "${_main_layout}" ]; then
    fail "no Edition layout block in $1"
    exit 1
  fi
  _main_icons=$(icons_of "$2")
  if [ -z "${_main_icons}" ]; then
    fail "the icon theme holds no icon"
  fi
  _main_expected=$(expand_icons "${_main_layout}" "${_main_icons}")
  check_lines "$2" "${_main_expected}"
  for _main_folder in icons "${ICON_THEME}" \
    libraries/org.solibre.file-operations \
    libraries/org.solibre.file-operations/0 \
    libraries/org.solibre.file-chooser libraries/org.solibre.file-chooser/0; do
    if [ -d "$2/${_main_folder}" ]; then
      check_only "$2" "${_main_folder}" "${_main_expected}"
    fi
  done
  check_files_icons "$2"
  check_symbols "$2" \
    libraries/org.solibre.file-operations/0/libsolibre-file-operations.so.0 \
    "$3" 7solibre14fileoperations
  check_symbols "$2" \
    libraries/org.solibre.file-chooser/0/libsolibre-file-chooser.so.0 \
    "$3" 7solibre11filechooser
  # The undo library, which the toolkit and the apps link (app-framework R1,
  # R21): its layout lines are console-shell's.
  check_symbols "$2" \
    libraries/org.solibre.undo/0/libsolibre-undo.so.0 \
    "$3" 7solibre4undo
  # The app framework, which the apps that open documents link (app-framework
  # R7, R21).
  check_symbols "$2" \
    libraries/org.solibre.app-framework/0/libsolibre-app-framework.so.0 \
    "$3" 7solibre12appframework
  exit "${failed}"
}

main "$@"
