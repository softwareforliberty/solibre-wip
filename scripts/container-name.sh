# shellcheck shell=sh
#
# The name of a container the project starts, which says why it exists
# (gate-speed R15): myfoss-os-<tool>-<purpose>-<detail>-p<pid><suffix>. A
# script sources this file and calls container_name.
#
# Guides: languages/SH
# Test: tests/scripts/container_name.bats

#######################################
# Prints a container's name. The tool, purpose and detail are lower case,
# with + as p and any run of other characters than letters, digits, _ and .
# as one -, and an empty purpose or detail is left out. The p before the
# pid keeps a main checkout's name from ending like a worktree's suffix,
# which prune-checkouts.sh would take for a gone worktree's.
# Arguments:
#   The tool, such as check; the purpose, such as the check's name; the
#   detail, such as a bats file and its shard; the pid of the process that
#   starts it; the checkout's suffix (checkout-suffix.sh), empty for the
#   main checkout.
# Outputs:
#   Writes the name to stdout.
#######################################
container_name() {
  _container_name_words=$(printf '%s %s %s\n' "$1" "$2" "$3" \
    | LC_ALL=C tr '+[:upper:]' 'p[:lower:]' \
    | sed -e 's/[^a-z0-9_.][^a-z0-9_.]*/-/g' -e 's/^-//' -e 's/-$//')
  printf 'myfoss-os-%s-p%s%s\n' "${_container_name_words}" "$4" "$5"
}
