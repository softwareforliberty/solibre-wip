# shellcheck shell=bash
#
# The step kinds (two-instances design, "Kinds"): each names one of today's
# containers, as the options of `step-sandbox run` that make it. The sandbox
# enforces what no kind may change; a kind only says what its step sees and
# holds. This is the one table, so a new kind is one row.
#
# Guides: languages/BASH

# The nine capabilities the read-only containers keep (scripts/on-audit/audit.bash's
# KEPT_CAPS), as the sandbox spells a list.
readonly _INSTANCE_KEPT_CAPS='chown,setuid,setgid,dac_override,fowner,net_admin,mknod,setpcap,kill'

# The most processes and threads a mutation step has, and its processors.
readonly _INSTANCE_MUTATION_PIDS=4096
readonly _INSTANCE_MUTATION_CPUS=4

#######################################
# Prints the options of `step-sandbox run` that make a step kind, one a line,
# for mapfile. The kind's vendor folders are not among them: the step adds
# those for the kinds that have them (_instance::kind_has_vendor).
# Globals:
#   INSTANCE_H, INSTANCE_TREE_DIR (read, by the kinds that name them)
# Arguments:
#   The kind.
# Returns:
#   1 for a kind that is not in the table.
#######################################
_instance::kind_options() {
  case "$1" in
    plain) printf '%s\n' --os rw ;;
    obj)
      printf '%s\n' --os rw --obj rw --store rw --tidy --caps default+net_admin
      ;;
    make) printf '%s\n' --os rw --obj rw --store rw ;;
    vendor) printf '%s\n' --os rw ;;
    tree) printf '%s\n' --os ro --obj rw ;;
    store) printf '%s\n' --os ro --store rw ;;
    read-only)
      printf '%s\n' --os ro --caps "${_INSTANCE_KEPT_CAPS}" --no-new-privs
      ;;
    scorer)
      printf '%s\n' --os ro --obj rw --store rw --work-bind reports=/report \
        --caps "${_INSTANCE_KEPT_CAPS}" --no-new-privs
      ;;
    mutation | mutation-2)
      # The second lane's program builds in a folder of its own
      # (mutation-speed R3).
      local mutants=mutants
      [[ "$1" != mutation-2 ]] || mutants='mutants-2'
      printf '%s\n' --os ro --obj rw --store rw --work-bind reports=/report \
        --work-bind "${mutants}=/os/build/obj/tests/mull" \
        --caps "${_INSTANCE_KEPT_CAPS}" --no-new-privs \
        --pids "${_INSTANCE_MUTATION_PIDS}" --cpus "${_INSTANCE_MUTATION_CPUS}"
      ;;
    helper)
      printf '%s\n' --os ro --obj ro --store ro --caps setuid,setgid,setpcap
      ;;
    device) printf '%s\n' --os ro --obj ro --store ro --caps chown ;;
    display)
      printf '%s\n' --os ro --obj ro --store ro --caps none --no-new-privs \
        --user "$(_instance::display_ids)"
      ;;
    amd64)
      printf '%s\n' --os rw --obj rw --store ro --root "amd64:${INSTANCE_H:?}"
      ;;
    compare) printf '%s\n' --os ro --tree-bind build/smoke/scratch=/scratch ;;
    receive) printf '%s\n' --os rw ;;
    seed) printf '%s\n' --os rw --store rw --root memory ;;
    *) return 1 ;;
  esac
}

# Succeeds for a kind that sees the checkout's vendor folders read-only. The
# read-only kind has them for the audit's description of the programs' builds,
# whose make reads the vendor pins (mutation-scope-narrow R3).
# Arguments:
#   The kind.
_instance::kind_has_vendor() {
  case "$1" in
    obj | make | vendor | read-only | scorer | mutation | mutation-2) return 0 ;;
    *) return 1 ;;
  esac
}

#######################################
# Prints the uid and gid of the display identity, as `<uid>:<gid>`, from the
# tree's config/identities.kdl.
# Globals:
#   INSTANCE_TREE_DIR
#######################################
_instance::display_ids() {
  sed -n 's/^identity "display" uid=\([0-9]*\) gid=\([0-9]*\).*/\1:\2/p' \
    "${INSTANCE_TREE_DIR:?}/config/identities.kdl"
}
