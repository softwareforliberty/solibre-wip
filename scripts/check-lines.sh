#!/usr/bin/env bash
#
# Check the lines of the given files against one rule, printing each match as
# <file>:<line number>:<line>. The patterns live here and nowhere else.
#
# Usage: check-lines.sh r9|r12|class-block|fetch|pid1-only|build-steps
#            [<file>...]
#
# Exit status: 0 when no line matches, 1 when a line does, 2 on a usage error
# or when a file can't be read, whatever else matches.
#
# Guides: languages/BASH
# Test: tests/scripts/check_lines.bats

set -euo pipefail

# The hierarchy paths that the Makefile must not spell out (R9 of the old
# spec). The first and last slash of a path belong to the pattern.
readonly R9_PATHS='(applications|components|library|system|users|virtual|volumes)'

# Prints the extended regex of r12: a recipe line (one that starts with a tab,
# so comments don't count) that needs privilege. The tab is literal because
# \t isn't portable in an extended regex. The optional group lets the word
# open the recipe.
r12_regex() {
  local tab=$'\t'
  local flags='--privileged|--cap-add|--device'
  local words='mount|losetup'
  local not_name='[^a-z_-]'
  printf '^%s(.*(%s)|(.*%s)?(%s)(%s|$))' \
    "${tab}" "${flags}" "${not_name}" "${words}" "${not_name}"
}

# Prints the extended regex of a rule, or fails for an unknown rule.
rule_regex() {
  case "$1" in
    r9)
      printf '/%s([^a-z0-9.-]|$)|(^|[^a-z0-9.-])%s/' \
        "${R9_PATHS}" "${R9_PATHS}"
      ;;
    r12) r12_regex ;;
    class-block) printf 'class/block' ;;
    # A get.sh holds a release's pins and hands them to the helper (R5).
    fetch) printf '(^|[[:space:];&|(])(curl|gpg|gpgv|sha256sum|tar)[[:space:]]' ;;
    # Only pid1.c may signal other processes, stop the machine or set the
    # console log level, so the native tests of the other edges can't
    # signal, stop or quiet the test host.
    pid1-only) printf '(^|[^a-z_])(kill|reboot|klogctl)[[:space:]]*\\(' ;;
    # The recipe lines that build or install the shell components or the
    # image: the expensive steps, a compile, and the components' work
    # folders (the slash keeps build/obj/toybox-applets out).
    build-steps)
      printf 'gen_init_cpio -t|ukify build|sha256sum|mkdisk.sh|mkfs.erofs| -c -o '
      printf '|build/obj/(musl|bash|toybox|kernel-headers)/'
      ;;
    *) return 1 ;;
  esac
}

main() {
  local regex
  if (($# < 1)) || ! regex="$(rule_regex "$1")"; then
    printf 'usage: %s r9|r12|class-block|fetch|pid1-only|build-steps [<file>...]\n' \
      "${0##*/}" >&2
    return 2
  fi
  shift

  local file matched=0 failed=0 status
  for file in "$@"; do
    status=0
    if [[ -f "${file}" ]]; then
      LC_ALL=C grep -nHE -e "${regex}" -- "${file}" 2>/dev/null || status=$?
    else
      status=2
    fi
    case "${status}" in
      0) matched=1 ;;
      1) ;;
      *)
        printf '%s: cannot read %s\n' "${0##*/}" "${file}" >&2
        failed=1
        ;;
    esac
  done
  ((failed == 0)) || return 2
  return "${matched}"
}

main "$@"
