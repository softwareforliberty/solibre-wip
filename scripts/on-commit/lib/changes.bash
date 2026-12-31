# shellcheck shell=bash
#
# Task: lists the files a run checks and the files the change touches
#
# The tracked files a check takes, by pattern, and the files the change
# touches, which a step that names its inputs skips itself by.
#
# When:    on every commit, and in --all and --static runs.
# How:     sourced by scripts/on-commit/gate.bash, which runs it.
# Used by: scripts/on-commit/gate.bash.
#
# Guides: languages/BASH

# The change's lists, as remember_changes found them: set once a run has
# them, so each check that asks reads them rather than asking git again.
CHANGES_KNOWN=''
CHANGED_LIST=''
DELETED_LIST=''

# Keeps the change's lists for the rest of the run: the tree a run checks
# holds still while it runs. Run it in the top of the checkout.
# Globals:
#   CHANGES_KNOWN, CHANGED_LIST, DELETED_LIST (set)
remember_changes() {
  CHANGED_LIST="$(changed_files)" || return
  DELETED_LIST="$(deleted_files)" || return
  CHANGES_KNOWN=1
}

# Prints the files that differ from HEAD and still exist: staged, unstaged,
# or untracked and not ignored.
# Globals:
#   CHANGES_KNOWN, CHANGED_LIST
changed_files() {
  local file
  if [[ -n "${CHANGES_KNOWN}" ]]; then
    [[ -z "${CHANGED_LIST}" ]] || printf '%s\n' "${CHANGED_LIST}"
    return 0
  fi
  {
    git -c core.quotePath=false diff --name-only HEAD
    git -c core.quotePath=false ls-files --others --exclude-standard
  } | sort -u | while IFS= read -r file; do
    [[ ! -f "${file}" ]] || printf '%s\n' "${file}"
  done
}

# Prints the files deleted since HEAD, staged or not, a moved file's old path
# included, unquoted as changed_files prints them.
# Globals:
#   CHANGES_KNOWN, DELETED_LIST
deleted_files() {
  if [[ -n "${CHANGES_KNOWN}" ]]; then
    [[ -z "${DELETED_LIST}" ]] || printf '%s\n' "${DELETED_LIST}"
    return 0
  fi
  git -c core.quotePath=false diff --no-renames --name-only --diff-filter=D \
    HEAD
}

# Prints a path without its . and .. parts, as ShellCheck reads it.
normalized_path() {
  local part kept=() IFS=/
  for part in $1; do
    case "${part}" in
      '' | .) ;;
      ..) ((${#kept[@]} == 0)) || unset 'kept[-1]' ;;
      *) kept+=("${part}") ;;
    esac
  done
  printf '%s\n' "${kept[*]}"
}

# Fails, saying why, when git lists no file in a folder for a pathspec that
# also excludes some, as Apple's git 2.54 (Apple Git-157) does: every rule
# over such a listing (files, source_files) then read no file and passed,
# and rules-bite missed seven breaches on that Mac (2026-12-31). A file in a
# folder, as a top-level one lists right; one git call, a few ms. Run it in
# the top of the checkout.
git_lists_with_excludes() {
  local probe='scripts/on-commit/gate.bash'
  [[ "$(git ls-files -- "${probe}" ':(exclude)no-such-path/*')" == "${probe}" ]] \
    && return 0
  printf '%s\n' "this git ($(command -v git), $(git --version)) lists no" \
    "file in a folder for a pathspec with an exclude, so the gate's rules" \
    "would check nothing: install Homebrew's git (brew install git) and put" \
    '/opt/homebrew/bin before /usr/bin on PATH.' >&2
  return 1
}

# Lists the project's own files matching the given pathspecs, tracked or
# not, leaving out ignored ones such as the vendor sources.
files() {
  git ls-files --cached --others --exclude-standard -- "$@"
}

# Lists the project's own files matching the given pathspecs, as files does,
# leaving out the tests of each bundle, which sit in the bundle's tests/
# folder and are no source of it (source-layout R10, Q1).
source_files() {
  files "$@" ':(exclude)src/*/*/tests/*'
}

# Succeeds when the change touches a file that matches one of the patterns:
# a file changed, added or deleted since HEAD, a moved file's two paths too.
# The patterns are bash patterns over the path from the root, where a *
# matches a slash too, and the pattern :shell matches a shell file as shfmt
# finds them: one named *.sh or *.bash, or whose first line starts with #!. A step that names its inputs this way skips itself on
# a commit that touches none of them, so they must hold every file the step
# reads, its own scripts and configs included (the Dockerfile stands for the
# image). A run of every check (--all, the audit) or of one (--only) touches
# them all; `--only quick` runs its checks over the change, as a commit does
# (W91). Arguments: the patterns.
# Globals:
#   GATE_MODE, ONLY_CHECK
change_touches() {
  local file touched=1
  [[ "${GATE_MODE}" != all &&
    (-z "${ONLY_CHECK}" || "${ONLY_CHECK}" == quick) ]] || return 0
  # Reads the whole list, so changed_files' pipe never breaks.
  while IFS= read -r file; do
    ! path_matches "${file}" "$@" || touched=0
  done < <(
    changed_files
    deleted_files
  )
  return "${touched}"
}

# Prints the files the change touches that still exist and match one of the
# patterns, as change_touches matches them. Arguments: the patterns.
changed_matching() {
  local file
  while IFS= read -r file; do
    ! path_matches "${file}" "$@" || printf '%s\n' "${file}"
  done < <(changed_files)
}

# Succeeds when a path matches one of the patterns change_touches takes.
# Arguments: the path, then the patterns.
path_matches() {
  local file="$1" pattern
  shift
  for pattern; do
    # shellcheck disable=SC2053 # The patterns are patterns.
    if [[ "${pattern}" == :shell ]]; then
      ! is_shell_path "${file}" || return 0
    elif [[ "${file}" == ${pattern} ]]; then
      return 0
    fi
  done
  return 1
}

# Succeeds when a path may be a shell file, as shfmt -f finds them: it is
# named *.sh or *.bash, or its first line starts with #!. A deleted file with
# no dot in its name may have been one, so it counts too.
is_shell_path() {
  local line='' name="${1##*/}"
  case "${name}" in
    *.sh | *.bash) return 0 ;;
    *) ;;
  esac
  if [[ ! -f "$1" ]]; then
    [[ "${name}" != *.* ]]
    return
  fi
  IFS= read -r line <"$1" || true
  [[ "${line}" == '#!'* ]]
}

# What the C build reads: the sources, the Makefile and the scripts its
# recipes run, the generators of the headers it includes, their configs, and
# the vendor libraries.
# shellcheck disable=SC2034 # The steps name it to on_change.
readonly C_BUILD_INPUTS=('*.c' '*.h' 'Makefile' '*.mk' 'scripts/during-make/*'
  'tools/*' 'config/*' 'vendor/*')
# What the C++ build reads: as the C build, and every source folder, since
# the KDL files the protocol headers are generated from sit there.
# shellcheck disable=SC2034 # The steps name it to on_change.
readonly CXX_BUILD_INPUTS=('src/*' 'tests/support/*' 'Makefile' '*.mk'
  'scripts/during-make/*' 'tools/*' 'config/*' 'vendor/*')
