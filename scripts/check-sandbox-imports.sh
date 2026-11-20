#!/usr/bin/env bash
#
# Fail when the sandbox helper's objects reach beyond what it may use: its
# core calls nothing but memset, memcpy and the stack protector's handler, its
# edge nothing but its core, prctl, syscall and errno's location, and every
# symbol the library defines for others begins with sandbox_. So the helper
# prints nothing, allocates nothing and installs no signal handler.
#
# Usage: check-sandbox-imports.sh <nm> <core.o>[,<core.o>...] <edge.o> <library.a>
#
# The cores are a comma-separated list: each is held to the core's imports, and
# the edge may call any of them.
#
# Guides: languages/BASH
# Test: tests/scripts/check_sandbox_imports.bats

set -euo pipefail

readonly CORE_ALLOWED='^_*(memset|memcpy)$|^__stack_chk_fail$'
readonly EDGE_ALLOWED='^(prctl|syscall|__errno_location)$|^__stack_chk_fail$'

main() {
  if (($# != 4)); then
    printf 'usage: %s <nm> <core.o> <edge.o> <library.a>\n' "${0##*/}" >&2
    return 2
  fi
  local nm_tool="$1" library="$4" status=0 unprefixed
  local -a core
  IFS=, read -r -a core <<<"$2"
  "${0%/*}/check-step-imports.sh" "${nm_tool}" "${CORE_ALLOWED}" \
    "${core[@]}" -- || status=1
  "${0%/*}/check-step-imports.sh" "${nm_tool}" "${EDGE_ALLOWED}" "$3" \
    -- "${core[@]}" || status=1
  unprefixed="$("${nm_tool}" --extern-only --defined-only --format=posix \
    "${library}" | awk 'NF >= 3 && $1 !~ /^sandbox_/ { print $1 }')"
  if [[ -n "${unprefixed}" ]]; then
    printf '%s: defines %s\n' "${library}" "${unprefixed}" >&2
    status=1
  fi
  return "${status}"
}

main "$@"
