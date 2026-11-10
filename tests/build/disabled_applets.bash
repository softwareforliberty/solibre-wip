# shellcheck shell=bash
#
# The toybox applets the spec disables, for the tests that check the config
# (R11, R24) and the image (R20). Source it from the repository's root.

readonly DISABLED_SPEC=docs/specs/console-shell/spec.md

# Prints the applets of the spec's Disabled applets table, one per line,
# sorted: the backticked names in the first cell of each row.
# shellcheck disable=SC2016 # The backtick is in awk's pattern, not the shell's.
disabled_applets() {
  awk '/^### Disabled applets/ { on = 1; next } /^### / { on = 0 }
    on && /^\| `/ { print }' "${DISABLED_SPEC}" \
    | cut -d'|' -f2 | grep -oE '`[a-z0-9_]+`' | tr -d '`' | LC_ALL=C sort
}
