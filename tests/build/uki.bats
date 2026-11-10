# Covers: filesystem-hierarchy R16
#
# Needs `make build` first. Run in the build container with the repository
# at /os.

uki=build/obj/boot/dev.efi
# The UKI follows this stamp, whose rule holds the prerequisites and the
# recipe (filesystem-hierarchy R38).
stamp=build/obj/stamps/build-obj-boot-dev.efi

setup() {
  work="$(mktemp -d)"
}

teardown() {
  rm -rf "${work}"
}

# Writes the content of section $1 of the UKI to $2.
dump_section() {
  x86_64-linux-gnu-objcopy --dump-section "$1=$2" "${uki}" "${work}/unused"
}

@test "the UKI is an x86_64 EFI application" {
  run file "${uki}"

  [[ "${output}" == *"PE32+ executable (EFI application) x86-64"* ]]
}

@test "ukify lists the kernel, initramfs, command line and os-release" {
  run ukify inspect "${uki}"

  [[ "${status}" -eq 0 ]]
  for section in .linux .initrd .cmdline .osrel; do
    [[ "${output}" == *"${section}"* ]]
  done
}

@test "the kernel and initramfs are the built ones" {
  dump_section .linux "${work}/linux"
  dump_section .initrd "${work}/initrd"

  cmp "${work}/linux" build/bzImage
  cmp "${work}/initrd" build/initramfs.cpio
}

@test "the command line is the boot command line without a newline" {
  dump_section .cmdline "${work}/cmdline"
  printf '%s' "$(cat config/boot.cmdline)" >"${work}/expected"

  cmp "${work}/cmdline" "${work}/expected"
}

@test "the os-release holds exactly the three lines" {
  dump_section .osrel "${work}/osrel"

  [[ "$(cat "${work}/osrel")" == 'NAME="Solibre"
ID=solibre
PRETTY_NAME="Solibre dev"' ]]
}

@test "the boot files are the ones the disk will hold" {
  [[ "$(cat build/obj/boot/loader.conf)" == 'default dev.efi
timeout 0' ]]
  [[ "$(tr -d '\n' <config/boot.cmdline)" == "$(cat build/obj/boot/cmdline)" ]]
}

# Covers: filesystem-hierarchy R16, R20
@test "the UKI depends on the hashes of the stub and the ukify arguments" {
  run make --dry-run --print-data-base _compile

  grep -qE "^${uki}: ${stamp}" <<<"${output}"
  grep -qE "^${stamp}: .*/boot-tools" <<<"${output}"
  grep -qE "^${stamp}: .*/ukify-args" <<<"${output}"
}
