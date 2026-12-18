# shellcheck shell=bash
# shellcheck disable=SC2016 # The guest expands the variables of the lines built.
#
# The smoke test's kernel log scans (smoke-speed R9, R10): the guest shell
# text of every read of /virtual/devices/kmsg from its start, built here and
# nowhere else. A row builds its line with `$(smoke::kmsg_find '<glob>')` or
# `$(smoke::kmsg_absent '<glob>')`, sends it, and reads the lines the scan
# printed from SESSION_OUT. The builders print text and hold no state, so
# they can run in the command substitutions that build a row's line.
#
# When:    during the boot smoke test.
# How:     sourced.
# Started: on-audit/boot-smoke-test-qemu.sh.
#
# Guides: languages/BASH

#######################################
# Print a guest command that reads the kernel log, with the 1 s idle limit
# every scan had, and prints `kmsg-found <entry>` for the first entry that
# matches the glob, then stops.
# Arguments:
#   A `case` pattern for the entry, quoted for the guest's shell, such as
#   '*"display-core: lost"*'.
# Outputs:
#   The command.
#######################################
smoke::kmsg_find() {
  printf '%s' 'exec 9</virtual/devices/kmsg;'
  printf ' %s' 'while read -r -t 1 -u 9 entry; do'
  printf ' case "$entry" in %s) echo "kmsg-found $entry"; break;; esac;' "$1"
  printf ' %s' 'done; exec 9<&-'
}

#######################################
# Print a guest command that checks no entry logged before it started matches
# the glob: it writes a mark entry of its own to the kernel log, at level 7,
# reads up to that entry with a 5 s idle limit, and prints `kmsg-hit <entry>`
# for each match and `kmsg-marked` at its mark. A scan that reads no mark
# prints no `kmsg-marked`, and its row fails.
# Arguments:
#   A `case` pattern for the entry, quoted for the guest's shell.
# Outputs:
#   The command.
#######################################
smoke::kmsg_absent() {
  printf '%s' 'mark=$EPOCHREALTIME; echo "<7>smoke: mark $mark" >/virtual/devices/kmsg;'
  printf ' %s' 'exec 9</virtual/devices/kmsg;'
  printf ' %s' 'while read -r -t 5 -u 9 entry; do'
  printf ' %s' 'case "$entry" in *";smoke: mark $mark") echo kmsg-marked; break;;'
  printf ' %s) echo "kmsg-hit $entry";; esac;' "$1"
  printf ' %s' 'done; exec 9<&-'
}
