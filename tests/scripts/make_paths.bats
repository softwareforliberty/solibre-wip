# Covers: filesystem-hierarchy R6, R7
# shellcheck disable=SC2016 # The expressions in single quotes are make's.

setup() {
  work="$(mktemp -d)"
  cp -R Makefile tools config src "${work}/"
  outputs=(build/obj/include/solibre/paths.h build/obj/paths.mk)
}

teardown() {
  rm -rf "${work}"
}

break_paths_file() {
  printf 'dir "etc" id="etc"\n' >"${work}/config/paths.kdl"
  touch -t 203001010000 "${work}/config/paths.kdl"
}

@test "the paths rule writes both outputs from a good tree" {
  run make -C "${work}" _paths

  [[ "${status}" -eq 0 ]]
  [[ -s "${work}/${outputs[0]}" ]]
  [[ -s "${work}/${outputs[1]}" ]]
}

@test "a broken paths file fails the build with the message" {
  break_paths_file

  run make -C "${work}" _paths

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"config/paths.kdl: /etc: legacy directory not allowed"* ]]
  [[ ! -e "${work}/${outputs[0]}" ]]
  [[ ! -e "${work}/${outputs[1]}" ]]
}

@test "a broken paths file leaves both existing outputs unchanged" {
  make -C "${work}" _paths
  header="$(cat "${work}/${outputs[0]}")"
  fragment="$(cat "${work}/${outputs[1]}")"
  break_paths_file

  run make -C "${work}" _paths

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == *"config/paths.kdl: /etc: legacy directory not allowed"* ]]
  [[ "$(cat "${work}/${outputs[0]}")" == "${header}" ]]
  [[ "$(cat "${work}/${outputs[1]}")" == "${fragment}" ]]
}

@test "a missing output is regenerated" {
  make -C "${work}" _paths
  rm "${work}/${outputs[1]}"

  run make -C "${work}" _paths

  [[ "${status}" -eq 0 ]]
  [[ -s "${work}/${outputs[1]}" ]]
}

# Covers: filesystem-hierarchy R20
@test "every init object depends on the build-wide constants" {
  make -C "${work}" _paths

  run make -C "${work}" --dry-run --print-data-base _paths

  grep -qE '^build/obj/init/%\.key: .*build/obj/init-flags' <<<"${output}"
}

# Covers: filesystem-hierarchy R6
@test "the init object rule writes a phony target for each header" {
  run grep -c -e '"-MMD", "-MP", "-MF"' tools/store/units.py
  [[ "${output}" -eq 1 ]]
}

# Prints what a make expression expands to, read after the Makefile (make
# reads it twice when it generates the paths, so the last line is the one).
expand() {
  printf '$(info EXPANDED=%s)\n_probe:\n' "$1" >"${work}/probe.mk"
  make -C "${work}" -s -f Makefile -f probe.mk _paths \
    | sed -n 's/^EXPANDED=//p' | tail -n 1
}

# Covers: console-shell R17
@test "a command bundle's place is the hierarchy's commands folder" {
  run expand '$(call command_bundle,org.gnu.bash)'

  [[ "${output}" == /system/current/commands/org.gnu.bash ]]
}

# Covers: console-shell R17
@test "a library bundle's place holds the ABI major" {
  run expand '$(call library_bundle,org.libc.musl,1)'

  [[ "${output}" == /system/current/libraries/org.libc.musl/1 ]]
}

# Covers: console-shell R17
@test "a place in the edition image drops the current edition's folder" {
  run expand '$(call edition_relative,$(call library_bundle,org.libc.musl,1))'

  [[ "${output}" == libraries/org.libc.musl/1 ]]
}

# Covers: console-shell R17
@test "the init's folder in the image is its command bundle" {
  run expand '$(INIT_DIR)'

  [[ "${output}" == commands/org.solibre.init ]]
}

# Covers: console-shell R17
@test "the console shell's constants name the bundles and files" {
  run expand '$(MUSL_BUNDLE) $(BASH_BUNDLE) $(TOYBOX_BUNDLE) $(BASH_COMMAND) $(BASH_PROFILE) $(BASH_TERMCAP) $(SHELL_PATH_BUNDLES)'

  [[ "${output}" == "org.libc.musl org.gnu.bash net.landley.toybox bash profile termcap org.gnu.bash net.landley.toybox" ]]
}

# Covers: console-shell R17, R28
@test "the init is compiled with the shell's bundles, files and PATH" {
  run expand '$(INIT_CPPFLAGS)'

  [[ "${output}" == *"-DSOLIBRE_BASH_BUNDLE='\"org.gnu.bash\"'"* ]]
  [[ "${output}" == *"-DSOLIBRE_BASH_COMMAND='\"bash\"'"* ]]
  [[ "${output}" == *"-DSOLIBRE_BASH_PROFILE='\"profile\"'"* ]]
  [[ "${output}" == *"-DSOLIBRE_SHELL_PATH_BUNDLES='\"/system/current/commands/org.gnu.bash\",\"/system/current/commands/net.landley.toybox\"'"* ]]
}

# Covers: console-shell R17
@test "the edition image is built from the inputs named on one line" {
  run expand '$(EDITION_INPUTS)'
  [[ "${output}" == *"/init/init "*"manifest.kdl"* ]]

  run grep -cE '^ *\$\(EDITION_IMG\): \$\(EDITION_INPUTS\)$' "${work}/Makefile"
  [[ "${output}" -eq 1 ]]
}

# Covers: console-shell R17
@test "a bundle's file list gives the files its image depends on" {
  run expand '$(call bundle_inputs,org.a,f:0755 g.txt:0644)'

  [[ "${output}" == "build/obj/bundles/org.a/f build/obj/bundles/org.a/g.txt" ]]
}

# Covers: console-shell R17, gui-toolchain R37
@test "a bundle's file list gives the commands that stage it with their modes, a subfolder's file included" {
  run expand '$(call stage_bundle,/stage/org.a,org.a,f:0755 g.txt:0644 sub/h.quirks:0644)'

  [[ "${output}" == "install -d -m 0755 /stage/org.a && install -D -m 0755 \"build/obj/bundles/org.a/f\" \"/stage/org.a/f\" && install -D -m 0644 \"build/obj/bundles/org.a/g.txt\" \"/stage/org.a/g.txt\" && install -D -m 0644 \"build/obj/bundles/org.a/sub/h.quirks\" \"/stage/org.a/sub/h.quirks\" && true" ]]
}

# Covers: gui-toolchain R33
@test "a staged file's name with brackets and a comma is quoted for the shell" {
  run expand '$(call stage_bundle,/stage/f,f,Noto[wdth$(comma)wght].ttf:0644)'

  [[ "${output}" == 'install -d -m 0755 /stage/f && install -D -m 0644 "build/obj/bundles/f/Noto[wdth,wght].ttf" "/stage/f/Noto[wdth,wght].ttf" && true' ]]
}

# Covers: console-shell R22
@test "the shell's PATH joins its bundles' places with colons and nothing else" {
  run expand '$(SHELL_PATH)'

  [[ "${output}" == /system/current/commands/org.gnu.bash:/system/current/commands/net.landley.toybox ]]
}
