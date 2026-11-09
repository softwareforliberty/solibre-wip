# Covers: filesystem-hierarchy R35

setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/bin" "${work}/prefix/share/qemu"
  # A fake brew: prints the prefix, or fails when FAKE_BREW_FAILS is set.
  cat >"${work}/bin/brew" <<FAKE
#!/bin/sh
[ -z "\${FAKE_BREW_FAILS:-}" ] || exit 1
echo "${work}/prefix"
FAKE
  chmod +x "${work}/bin/brew"
  PATH="${work}/bin:${PATH}"
  firmware="${work}/prefix/share/qemu/edk2-x86_64-code.fd"
}

teardown() {
  rm -rf "${work}"
}

@test "firmware prints the path of the code file" {
  : >"${firmware}"
  : >"${work}/prefix/share/qemu/edk2-i386-vars.fd"

  run scripts/qemu.sh firmware

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "${firmware}" ]]
}

@test "firmware names the file it looked for when it is missing" {
  run scripts/qemu.sh firmware

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "error: UEFI firmware not found: looked for ${firmware}" ]]
}

@test "firmware names the variable template when only it is missing" {
  : >"${firmware}"

  run scripts/qemu.sh firmware

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "error: UEFI firmware not found: looked for ${work}/prefix/share/qemu/edk2-i386-vars.fd" ]]
}

@test "firmware prints one error line when brew fails" {
  FAKE_BREW_FAILS=1 run scripts/qemu.sh firmware

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "error: UEFI firmware not found: "* ]]
  [[ "${output}" == *"brew --prefix qemu"* ]]
  [[ "${#lines[@]}" -eq 1 ]]
}

@test "uefi mode prints one error line when brew fails" {
  FAKE_BREW_FAILS=1 run scripts/qemu.sh uefi "${work}/disk.img" \
    --vars "${work}/vars.fd"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "error: UEFI firmware not found: "* ]]
  [[ "${#lines[@]}" -eq 1 ]]
}

@test "an unknown mode prints a usage line and exits 2" {
  run scripts/qemu.sh sideways

  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "usage: "* ]]
}

@test "no arguments print a usage line and exit 2" {
  run scripts/qemu.sh

  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "usage: "* ]]
}

@test "direct mode without its three files prints a usage line" {
  run scripts/qemu.sh direct "${work}/disk.img" --kernel "${work}/k" \
    --initrd "${work}/i"

  [[ "${status}" -eq 2 ]]
  [[ "${output}" == "usage: "* ]]
}

@test "uefi mode names the variable template it looked for when it is missing" {
  printf 'code' >"${firmware}"

  run scripts/qemu.sh uefi "${work}/disk.img" --vars "${work}/vars.fd"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == "error: UEFI firmware not found: looked for "*"edk2-i386-vars.fd" ]]
  [[ ! -e "${work}/vars.fd" ]]
}

# Runs only where /bin/bash is older than 4.4 (the macOS host, not the build
# image the gate uses).
@test "an older Bash than 4.4 stops with the install hint" {
  if /bin/bash -c '((BASH_VERSINFO[0] > 4 || (BASH_VERSINFO[0] == 4 && BASH_VERSINFO[1] >= 4)))'; then
    skip "/bin/bash is 4.4 or later"
  fi

  for script in qemu.sh smoke-test.sh; do
    run /bin/bash "scripts/${script}" firmware

    [[ "${status}" -eq 1 ]]
    [[ "${output}" == "error: Bash 4.4 or later is required (brew install bash)" ]]
  done
}
