# shellcheck shell=bash
#
# What sandbox.bats and shared.bats both check of a step's capabilities.
#
# Guides: languages/BASH

# Checks the output of a grep of the five Cap lines of /proc/self/status, in
# the order of Docker's default set: nothing inheritable or ambient, and the
# default set permitted, effective and bounding.
# shellcheck disable=SC2154 # bats' run sets lines.
expect_default_caps() {
  [[ "${lines[0]}" == CapInh:*0000000000000000 ]]
  [[ "${lines[1]}" == CapPrm:*00000000a80425fb ]]
  [[ "${lines[2]}" == CapEff:*00000000a80425fb ]]
  [[ "${lines[3]}" == CapBnd:*00000000a80425fb ]]
  [[ "${lines[4]}" == CapAmb:*0000000000000000 ]]
}
