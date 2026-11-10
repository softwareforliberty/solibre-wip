# Covers: console-shell R11, R24
#
# Needs the toybox vendor volume at vendor/commands/net.landley.toybox/src,
# mounted read-only: the checks run in a scratch copy of it.

# shellcheck source=tests/build/disabled_applets.bash
source tests/build/disabled_applets.bash

readonly SOURCE=vendor/commands/net.landley.toybox/src
readonly CONFIG=src/net.landley.toybox/config

setup() {
  work="$(mktemp -d)"
  cp -a "${SOURCE}" "${work}/toybox"
}

teardown() {
  rm -rf "${work}"
}

# Prints the symbols a config file enables, sorted.
enabled() {
  grep -oE '^CONFIG_[A-Z0-9_]+=y' "$1" | sed 's/=y//' | LC_ALL=C sort
}

# Prints the config symbol of each applet name on standard input, sorted.
symbols() {
  tr '[:lower:]' '[:upper:]' | sed 's/^/CONFIG_/' | LC_ALL=C sort
}

# Prints the symbols the release's own defconfig enables, from the copy.
defaults() {
  (cd "${work}/toybox" && make defconfig >/dev/null)
  enabled "${work}/toybox/.config"
}

@test "the config enables the release's defaults minus the disabled applets (R11, R24)" {
  local defaults
  defaults="$(defaults)"

  [[ "$(comm -23 <(printf '%s\n' "${defaults}") <(enabled "${CONFIG}"))" == "$(disabled_applets | symbols)" ]]
  [[ -z "$(comm -13 <(printf '%s\n' "${defaults}") <(enabled "${CONFIG}"))" ]]
}

@test "every disabled applet is one the release's defaults enable (R24)" {
  local defaults
  defaults="$(defaults)"

  [[ -z "$(comm -23 <(disabled_applets | symbols) <(printf '%s\n' "${defaults}"))" ]]
}

@test "no pending or example applet is enabled, and sh is off (R11)" {
  local unfinished
  unfinished="$(cd "${work}/toybox" && grep -h '^config ' toys/pending/*.c \
    toys/example/*.c | sed 's/^config /CONFIG_/' | LC_ALL=C sort)"

  [[ -n "${unfinished}" && -n "$(enabled "${CONFIG}")" ]]
  [[ -z "$(comm -12 <(printf '%s\n' "${unfinished}") <(enabled "${CONFIG}"))" ]]
  [[ "$(enabled "${CONFIG}")" != *CONFIG_SH$'\n'* ]]
}

@test "allnoconfig with the config enables exactly the symbols it lists (R11)" {
  local config="${PWD}/${CONFIG}"

  (cd "${work}/toybox" && KCONFIG_ALLCONFIG="${config}" make allnoconfig >/dev/null)

  [[ "$(enabled "${work}/toybox/.config")" == "$(enabled "${CONFIG}")" ]]
}

@test "the config has a comment for each disabled row, naming its applets (R24)" {
  local named
  named="$(grep '^# Disabled' "${CONFIG}" | sed 's/.*: //' | tr ' ' '\n' \
    | LC_ALL=C sort)"

  [[ "${named}" == "$(disabled_applets)" ]]
}
