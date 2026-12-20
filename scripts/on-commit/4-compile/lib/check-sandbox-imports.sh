#!/usr/bin/env bash
#
# Task: fails when the sandbox helper's objects call beyond what they may
#
# Fail when the sandbox helper's objects reach beyond what it may use: its
# core calls nothing but memset, memcpy and the stack protector's handler, its
# edge nothing but its core, prctl, syscall and errno's location, and every
# symbol the library defines for others begins with sandbox_. So the helper
# prints nothing, allocates nothing and installs no signal handler.
#
# Usage: check-sandbox-imports.sh <nm> <core.o>[,<core.o>...]
#            <edge.o>[,<edge.o>...] <library.a>
#
# The cores and the edges are comma-separated lists: each core is held to the
# core's imports, and each edge to the edge's, which may call any core.
#
# Guides: languages/BASH
# Gate check: sandbox imports

set -euo pipefail

readonly CORE_ALLOWED='^_*(memset|memcpy)$|^__stack_chk_fail$'
readonly EDGE_ALLOWED='^(prctl|syscall|__errno_location)$|^__stack_chk_fail$'

main() {
  if (($# != 4)); then
    printf 'usage: %s <nm> <core.o> <edge.o> <library.a>\n' "${0##*/}" >&2
    script_log_reason 'the arguments do not match the usage'
    return 2
  fi
  local nm_tool="$1" library="$4" status=0 unprefixed
  local -a core edge
  IFS=, read -r -a core <<<"$2"
  IFS=, read -r -a edge <<<"$3"
  "${0%/*}/check-step-imports.sh" "${nm_tool}" "${CORE_ALLOWED}" \
    "${core[@]}" -- || status=1
  "${0%/*}/check-step-imports.sh" "${nm_tool}" "${EDGE_ALLOWED}" "${edge[@]}" \
    -- "${core[@]}" || status=1
  unprefixed="$("${nm_tool}" --extern-only --defined-only --format=posix \
    "${library}" | awk 'NF >= 3 && $1 !~ /^sandbox_/ { print $1 }')"
  if [[ -n "${unprefixed}" ]]; then
    printf '%s: defines %s\n' "${library}" "${unprefixed}" >&2
    status=1
  fi
  return "${status}"
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../../../lib/script-log.sh"
script_log_start "$@"
main "$@"
