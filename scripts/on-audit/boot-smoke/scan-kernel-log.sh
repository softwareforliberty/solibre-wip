# shellcheck shell=bash
# shellcheck disable=SC2016 # The guest expands the variables of the lines built.
#
# The smoke test's kernel log scans (smoke-speed R9, R10): the guest shell
# text of every read of /virtual/devices/kmsg from its start, built here and
# nowhere else. A row builds its line with `$(smoke::kmsg_find '<glob>')`,
# `$(smoke::kmsg_find_marked '<glob>')` (after a `$(smoke::kmsg_mark)` it
# sent) or `$(smoke::kmsg_absent '<glob>')`, sends it, and reads the lines
# the scan printed from SESSION_OUT. The builders print text and hold no
# state, so they can run in the command substitutions that build a row's
# line.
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
# Print a guest command that writes a mark entry to the kernel log, at level
# 7, with the guest's `$EPOCHREALTIME` in its text (smoke-speed R10), and
# keeps the time in the guest shell's variable `mark`, which a later scan
# reads. Writing is not reading, so this is not a scan.
# Outputs:
#   The command, ending in `;`.
#######################################
smoke::kmsg_mark() {
  printf '%s' 'mark=$EPOCHREALTIME; echo "<7>smoke: mark $mark" >/virtual/devices/kmsg;'
}

#######################################
# Print a guest command that reads the kernel log like `smoke::kmsg_find`, and
# also prints `kmsg-marked <entry>` for the entry of the mark an earlier
# `smoke::kmsg_mark` wrote in the same guest shell, so one scan gives both
# entries' timestamps (smoke-flakes R6). It reads on past the found entry
# until it has read the mark too, so an entry earlier than the mark is
# printed with it, not mistaken for a lost mark (R7).
# Arguments:
#   A `case` pattern for the entry, quoted for the guest's shell.
# Outputs:
#   The command.
#######################################
smoke::kmsg_find_marked() {
  printf '%s' 'exec 9</virtual/devices/kmsg;'
  printf ' %s' 'found=; seen=; while read -r -t 1 -u 9 entry; do'
  printf ' %s' 'case "$entry" in'
  printf ' %s' '*";smoke: mark $mark") echo "kmsg-marked $entry"; seen=1;;'
  printf ' %s)' "$1"
  printf ' %s' 'if [ -z "$found" ]; then echo "kmsg-found $entry"; fi; found=1;; esac;'
  printf ' %s' 'if [ -n "$found" ] && [ -n "$seen" ]; then break; fi;'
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
  smoke::kmsg_mark
  printf ' %s' 'exec 9</virtual/devices/kmsg;'
  printf ' %s' 'while read -r -t 5 -u 9 entry; do'
  printf ' %s' 'case "$entry" in *";smoke: mark $mark") echo kmsg-marked; break;;'
  printf ' %s) echo "kmsg-hit $entry";; esac;' "$1"
  printf ' %s' 'done; exec 9<&-'
}
