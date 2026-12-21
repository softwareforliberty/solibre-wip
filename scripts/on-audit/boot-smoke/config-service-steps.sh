#!/usr/bin/env bash
#
# The smoke test's config service steps (config-service R61, Q3): the service's
# identity, sandbox and idle CPU, a fresh config's defaults, a value that
# survives a restart, a config that heals, a hand edit's change event, and a
# migration. Sourced by boot-smoke-test-qemu.sh, which has the session's
# helpers.
#
# When:    during the boot smoke test.
# How:     sourced.
# Started: on-audit/boot-smoke-test-qemu.sh.
#
# Guides: languages/BASH

# The probe, the probe's settings folder and the service's entries.
readonly CONFIG_PROBE='/system/current/services/org.solibre.config/config-probe'
readonly CONFIG_FOLDER='/library/settings/editions/dev/org.solibre.config-probe'
readonly CONFIG_FILE="${CONFIG_FOLDER}/1/probe.kdl"
readonly CONFIG_RUNTIME='/virtual/runtime/machine/org.solibre.config'
readonly CONFIG_ENTRIES="/library/settings/editions/dev /library/settings/machine ${CONFIG_RUNTIME} ${CONFIG_RUNTIME}/socket"
# A shell function that runs its arguments and says how many milliseconds they
# took (Q3).
# shellcheck disable=SC2016 # The guest expands the variables.
readonly CONFIG_TIMED='cfg() { local t0=${EPOCHREALTIME/./}; "$@"; local s=$?; echo "ms $(( (${EPOCHREALTIME/./} - t0) / 1000 ))"; return $s; }'
# Q3: each probe run ends within this many milliseconds.
readonly CONFIG_PROBE_MS=3000
# The seven defaults of version 1 (the spec's Probe), in order.
readonly CONFIG_DEFAULTS='count 1
title "probe"
tool "brush"
view/zoom 1.0
view/tint "#ff0000"
tags "a"
enabled #true'
# What `config heals` shows: the defaults, but for the tool `config survives
# restart` set.
readonly CONFIG_HEALED='count 1
title "probe"
tool "pen"
view/zoom 1.0
view/tint "#ff0000"
tags "a"
enabled #true'

#######################################
# Succeed when every "ms <n>" line of the step's output has n within Q3.
# Globals:
#   CONFIG_PROBE_MS
#   SESSION_OUT
#######################################
config_within_q3() {
  local ms
  while IFS= read -r ms; do
    if ((ms >= CONFIG_PROBE_MS)); then
      return 1
    fi
  done < <(sed -n 's/^ms \([0-9][0-9]*\)$/\1/p' <<<"${SESSION_OUT}")
}

#######################################
# Print the lines of the step's output that are config values, in order.
# Globals:
#   SESSION_OUT
#######################################
config_value_lines() {
  grep -E '^(count|title|tool|view/|tags|enabled|rejected)' \
    <<<"${SESSION_OUT}" || true
}

#######################################
# Print everything the probe's show printed, standard error included: the
# lines between the guest line's `show begin` and its `status`, but for the
# timing line of `cfg`, so that a stray line is seen as one.
# Globals:
#   SESSION_OUT
#######################################
config_show_output() {
  sed -n -e '/^show begin$/,/^status /p' <<<"${SESSION_OUT}" \
    | sed -e '1d' -e '$d' -e '/^ms [0-9][0-9]*$/d'
}

#######################################
# Succeed when the status lines of the step's output give the service's
# identity: uid and gid 104, no group, no capability, and the sandbox.
# Arguments:
#   The step's output, with its carriage returns removed.
#######################################
config_identity_holds() {
  local out="$1" line
  for line in \
    '^Uid:[[:space:]]+104[[:space:]]+104[[:space:]]+104[[:space:]]+104$' \
    '^Gid:[[:space:]]+104[[:space:]]+104[[:space:]]+104[[:space:]]+104$' \
    '^Groups:[[:space:]]*$' '^CapPrm:[[:space:]]+0+$' \
    '^CapEff:[[:space:]]+0+$' '^CapAmb:[[:space:]]+0+$' \
    '^NoNewPrivs:[[:space:]]+1$' '^Seccomp:[[:space:]]+2$'; do
    grep -qE "${line}" <<<"${out}" || return 1
  done
}

#######################################
# Succeed when the step's `cpu <a> | <b>` line shows the same utime and stime
# before and after the wait: the service used no CPU while idle.
# Arguments:
#   The step's output, with its carriage returns removed.
#######################################
smoke_cpu_idle() {
  local -r cpu='^cpu ([0-9]+ [0-9]+) \| ([0-9]+ [0-9]+)$'
  [[ "$(grep -E '^cpu ' <<<"$1")" =~ ${cpu} ]] \
    && [[ "${BASH_REMATCH[1]}" == "${BASH_REMATCH[2]}" ]]
}

# R49 to R51, R53, R55: the service runs as `config` with no group, no
# capability and the sandbox, owns its entries, and uses no CPU while idle.
# shellcheck disable=SC2016 # The guest expands the variables.
step_config_service() {
  local line="${PIDOF}; p=\$(pidof_ config-service);"
  local out entry
  line+=" grep -E '^(Uid|Gid|Groups|CapPrm|CapEff|CapAmb|NoNewPrivs|Seccomp):'"
  line+=' /virtual/processes/$p/status;'
  line+=" for e in ${CONFIG_ENTRIES}; do [ -e \$e ] &&"
  line+=" stat -c 'owner %u:%g %a %n' \$e; done;"
  line+=" a=\$(cut -d' ' -f14,15 /virtual/processes/\$p/stat); sleep 3;"
  line+=" b=\$(cut -d' ' -f14,15 /virtual/processes/\$p/stat);"
  line+=' echo "cpu $a | $b"'
  step_line "${line}" 25 || return 1
  out="$(tr -d '\r' <<<"${SESSION_OUT}")"
  config_identity_holds "${out}" || return 1
  for entry in \
    'owner 104:104 755 /library/settings/editions/dev' \
    'owner 104:104 755 /library/settings/machine' \
    "owner 104:104 755 ${CONFIG_RUNTIME}" \
    "owner 104:104 666 ${CONFIG_RUNTIME}/socket"; do
    grep -qxF -- "${entry}" <<<"${out}" || return 1
  done
  smoke_cpu_idle "${out}"
}

# R24, R25, R33: a fresh config is made from the defaults, owned by `config`.
step_config_fresh_defaults() {
  local line="${CONFIG_TIMED}; cfg ${CONFIG_PROBE} show 1; echo \"status \$?\";"
  line+=" for t in 1 2 3 4 5 6; do [ -e ${CONFIG_FILE} ] && break; sleep 0.5;"
  line+=" done; stat -c '%u %g %a' ${CONFIG_FILE}"
  step_line "${line}" 20 || return 1
  [[ "$(config_value_lines)" == "${CONFIG_DEFAULTS}" ]] \
    && step_has_line 'status 0' && step_has_line '104 104 644' \
    && config_within_q3
}

# R21, R52: a value survives a restart of the service, which ends on SIGTERM.
# shellcheck disable=SC2016 # The guest expands the variables.
step_config_survives_restart() {
  local line="${PIDOF}; ${CONFIG_TIMED};"
  line+=" cfg ${CONFIG_PROBE} set 1 count=7 tool=\\\"pen\\\"; echo \"status \$?\";"
  line+=' old=$(pidof_ config-service); kill -TERM $old;'
  line+=' for t in 1 2 3 4 5 6 7 8 9 10; do sleep 0.5;'
  line+=' new=$(pidof_ config-service);'
  line+=' [ -n "$new" ] && [ "$new" != "$old" ] && break; done;'
  line+=' echo "pids $([ -n "$new" ] && [ "$new" != "$old" ] && echo changed)";'
  line+=" cfg ${CONFIG_PROBE} show 1; echo \"status \$?\""
  step_line "${line}" 30 || return 1
  ! step_has_part 'rejected' && step_has_line 'pids changed' \
    && step_has_line 'count 7' && step_has_line 'tool "pen"' \
    && [[ "$(grep -c '^status 0$' <<<"${SESSION_OUT}")" == 2 ]] \
    && config_within_q3
}

# R24 to R26: a file with a missing key, an invalid value and no mode, in a
# folder with the wrong mode, heals without the client noticing.
# shellcheck disable=SC2016 # The guest expands the variables.
step_config_heals() {
  local line="${CONFIG_TIMED}; F=${CONFIG_FILE}; P=${CONFIG_FOLDER};"
  line+=" c=\$(sed -e '/^ *title /d' -e 's/^\\( *count\\).*/\\1 \"lots\"/' \$F);"
  line+=' printf "%s\n" "$c" >$F; chmod 0 $F; chmod 777 $P/1;'
  line+=" echo 'show begin'; cfg ${CONFIG_PROBE} show 1 2>&1;"
  line+=" echo \"status \$?\";"
  line+=' for t in 1 2 3 4 5 6; do grep -q "^ *title " $F && break; sleep 0.5;'
  line+=' done; echo "mode $(stat -c %a $P/1) $(stat -c %a $F)"; cat $F;'
  line+=" $(smoke::kmsg_find "*'invalid value'*")"
  step_line "${line}" 30 || return 1
  [[ "$(config_show_output)" == "${CONFIG_HEALED}" ]] \
    && step_has_line 'status 0' && step_has_line 'mode 755 644' \
    && step_has_part 'count "lots"' && step_has_part 'title "probe"' \
    && step_has_part ': count: invalid value; serving the default' \
    && config_within_q3
}

# R30, R24, Q3: a hand edit makes a change event, and the file is `config`'s
# again afterwards.
# shellcheck disable=SC2016 # The guest expands the variables.
step_config_hand_edit() {
  local line="${CONFIG_TIMED}; F=${CONFIG_FILE}; o=\$TMPDIR/watch.out; : >\$o;"
  line+=" ( ${CONFIG_PROBE} watch 1 10; echo \"status \$?\" ) >\$o 2>&1 & j=\$!;"
  line+=' for t in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20;'
  line+=' do grep -q "^watching" $o && break; sleep 0.25; done;'
  line+=' t0=${EPOCHREALTIME/./}; sed -i "s/count \"lots\"/count 9/" $F; wait $j;'
  line+=' echo "ms $(( (${EPOCHREALTIME/./} - t0) / 1000 ))"; cat $o;'
  line+=" stat -c '%u %g %a' \$F"
  step_line "${line}" 30 || return 1
  step_has_line 'changed count' && step_has_line 'count 9' \
    && step_has_line 'status 0' && step_has_line '104 104 644' \
    && config_within_q3
}

# R32 to R36: version 2 is made from version 1, which is left as it was.
# shellcheck disable=SC2016 # The guest expands the variables.
step_config_migrates() {
  local line="${CONFIG_TIMED}; F=${CONFIG_FILE};"
  line+=" sha256sum \$F; cfg ${CONFIG_PROBE} show 2; sha256sum \$F;"
  line+=" echo \$(ls ${CONFIG_FOLDER})"
  step_line "${line}" 20 || return 1
  # The sum is printed twice, and both must be there and equal: one line alone
  # would be a file the open of version 2 moved aside or removed.
  local sums found
  found="$(grep -oE '[0-9a-f]{64}  /library' <<<"${SESSION_OUT}")"
  sums="$(sort -u <<<"${found}" | wc -l | tr -d ' ')"
  step_has_line 'count 9' && step_has_line 'view/tool "pen"' \
    && step_has_line 'view/grid #false' && [[ "${sums}" == 1 ]] \
    && [[ "$(wc -l <<<"${found}" | tr -d ' ')" == 2 ]] \
    && step_has_line '1 2' && config_within_q3
}
