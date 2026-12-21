#!/usr/bin/env bash
#
# The smoke test's pinned-places service steps (pinned-folders R20, R22, R51):
# a pin made through the probe after the config service's restart reaches the
# stored config, and the service's identity, sandbox, entries and idle CPU.
# Sourced by boot-smoke-test-qemu.sh, which has the session's helpers.
#
# When:    during the boot smoke test.
# How:     sourced.
# Started: on-audit/boot-smoke-test-qemu.sh.
#
# Guides: languages/BASH

# The probe, the stored config file and the service's entries.
readonly PINNED_PROBE='/system/current/services/org.solibre.pinned-places/pinned-places-probe'
readonly PINNED_FILE='/library/settings/editions/dev/org.solibre.pinned-places/1/pinned.kdl'
readonly PINNED_RUNTIME='/virtual/runtime/machine/org.solibre.pinned-places'
readonly PINNED_ENTRIES="${PINNED_RUNTIME} ${PINNED_RUNTIME}/socket"

#######################################
# Succeed when the status lines of the step's output give the service's
# identity: uid and gid 106, no group, no capability, and the sandbox.
# Arguments:
#   The step's output, with its carriage returns removed.
#######################################
pinned_identity_holds() {
  local out="$1" line
  for line in \
    '^Uid:[[:space:]]+106[[:space:]]+106[[:space:]]+106[[:space:]]+106$' \
    '^Gid:[[:space:]]+106[[:space:]]+106[[:space:]]+106[[:space:]]+106$' \
    '^Groups:[[:space:]]*$' '^CapPrm:[[:space:]]+0+$' \
    '^CapEff:[[:space:]]+0+$' '^CapAmb:[[:space:]]+0+$' \
    '^NoNewPrivs:[[:space:]]+1$' '^Seccomp:[[:space:]]+2$'; do
    grep -qE "${line}" <<<"${out}" || return 1
  done
}

# R20, R51: a pin made after the config service's restart reaches the stored
# config, which the sandbox lets the service reconnect to.
# shellcheck disable=SC2016 # The guest expands the variables.
step_pinned_places_reconnect() {
  local line="${PINNED_PROBE} pin /smoke/pinned; echo \"status \$?\";"
  line+=' for t in 1 2 3 4 5 6; do'
  line+=" grep -q /smoke/pinned ${PINNED_FILE} 2>/dev/null &&"
  line+=' { echo found; break; }; sleep 0.5; done;'
  line+=" ${PINNED_PROBE} unpin /smoke/pinned; echo \"status \$?\";"
  line+=" ${PINNED_PROBE} list; echo \"status \$?\""
  step_line "${line}" 30 || return 1
  ! step_has_part 'refused' && step_has_line 'found' \
    && ! step_has_line '/smoke/pinned' \
    && [[ "$(grep -c '^status 0$' <<<"${SESSION_OUT}")" == 3 ]]
}

# R19, R20, R22, R24: the service runs as `pinned-places` with no group, no
# capability and the sandbox, owns its entries, and uses no CPU while idle.
# shellcheck disable=SC2016 # The guest expands the variables.
step_pinned_places_service() {
  local line="${PIDOF}; p=\$(pidof_ pinned-places-s);"
  local out entry
  line+=" grep -E '^(Uid|Gid|Groups|CapPrm|CapEff|CapAmb|NoNewPrivs|Seccomp):'"
  line+=' /virtual/processes/$p/status;'
  line+=" for e in ${PINNED_ENTRIES}; do [ -e \$e ] &&"
  line+=" stat -c 'owner %u:%g %a %n' \$e; done;"
  line+=" a=\$(cut -d' ' -f14,15 /virtual/processes/\$p/stat); sleep 3;"
  line+=" b=\$(cut -d' ' -f14,15 /virtual/processes/\$p/stat);"
  line+=' echo "cpu $a | $b"'
  step_line "${line}" 25 || return 1
  out="$(tr -d '\r' <<<"${SESSION_OUT}")"
  pinned_identity_holds "${out}" || return 1
  for entry in \
    "owner 106:106 755 ${PINNED_RUNTIME}" \
    "owner 106:106 666 ${PINNED_RUNTIME}/socket"; do
    grep -qxF -- "${entry}" <<<"${out}" || return 1
  done
  smoke_cpu_idle "${out}"
}
