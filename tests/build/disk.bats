# Covers: filesystem-hierarchy R17, R18, R19; display-core R57
#
# Needs `make build` first. Run in the build container with the repository
# at /os.

disk=build/solibre.img
boot_files=/opt/systemd-boot-x64
mib=1048576

setup() {
  work="$(mktemp -d)"
}

teardown() {
  rm -rf "${work}"
}

# Assembles a fresh disk at $1 with the arguments the build gave mkdisk.sh,
# which the manifest records on its last line. The built disk holds whatever
# earlier boots wrote to it (R20), so the main partition's initial contents
# (R18) are checked on a fresh one.
fresh_disk() {
  local args
  read -ra args <<<"$(tail -n 1 build/obj/solibre-img.sha256)"
  args[0]="$1"
  sh scripts/mkdisk.sh "${args[@]}"
}

# Copies the partition that starts at $1 MiB and is $2 MiB long to $3.
partition() {
  dd if="${disk}" of="$3" bs="${mib}" skip="$1" count="$2" status=none
}

@test "the boot partition holds exactly the three boot files" {
  run mdir -/ -b -i "${disk}@@1M" ::

  [[ "${status}" -eq 0 ]]
  [[ "$(sort <<<"${output}")" == "::/EFI/
::/EFI/BOOT/
::/EFI/BOOT/BOOTX64.EFI
::/EFI/Linux/
::/EFI/Linux/dev.efi
::/loader/
::/loader/loader.conf" ]]
}

@test "the boot files are the boot loader, the UKI and the loader config" {
  mcopy -i "${disk}@@1M" ::EFI/BOOT/BOOTX64.EFI "${work}/bootx64"
  mcopy -i "${disk}@@1M" ::EFI/Linux/dev.efi "${work}/uki"
  mcopy -i "${disk}@@1M" ::loader/loader.conf "${work}/loader.conf"

  cmp "${work}/bootx64" "${boot_files}/systemd-bootx64.efi"
  cmp "${work}/uki" build/obj/boot/dev.efi
  [[ "$(cat "${work}/loader.conf")" == "default dev.efi
timeout 0" ]]
}

@test "the boot partition is FAT32" {
  partition 1 128 "${work}/boot.img"

  run file "${work}/boot.img"

  [[ "${output}" == *"FAT (32 bit)"* ]]
}

@test "the main partition holds exactly the hierarchy folders and the image" {
  fresh_disk "${work}/fresh.img"
  disk="${work}/fresh.img" partition 129 512 "${work}/main.img"

  mkdir "${work}/restored"
  btrfs restore "${work}/main.img" "${work}/restored" >/dev/null
  run bash -c "cd '${work}/restored' && find . -mindepth 1 | sort"

  [[ "${output}" == "./applications
./components
./library
./library/settings
./library/settings/machine
./library/settings/machine/org.solibre.display
./library/settings/machine/org.solibre.display/display.kdl
./library/settings/machine/org.solibre.display/startup.kdl
./system
./system/boot
./system/current
./system/editions
./system/editions/dev.img
./users
./virtual
./virtual/devices
./virtual/kernel
./virtual/processes
./virtual/runtime
./volumes" ]]
}

@test "the edition image is a byte-for-byte copy" {
  fresh_disk "${work}/fresh.img"
  disk="${work}/fresh.img" partition 129 512 "${work}/main.img"

  mkdir "${work}/restored"
  btrfs restore "${work}/main.img" "${work}/restored" >/dev/null

  cmp "${work}/restored/system/editions/dev.img" \
    build/obj/editions/dev.img
}

@test "every entry is owned by uid and gid 0 with its mode" {
  fresh_disk "${work}/fresh.img"
  disk="${work}/fresh.img" partition 129 512 "${work}/main.img"

  run btrfs inspect-internal dump-tree "${work}/main.img"

  [[ "${status}" -eq 0 ]]
  # Every inode but the file has mode 040755, and none has another owner.
  [[ "${output}" != *" uid "[1-9]* ]]
  [[ "${output}" != *" gid "[1-9]* ]]
  [[ "$(grep -c 'mode 40755' <<<"${output}")" -ge 18 ]]
  [[ "$(grep -c 'mode 100644' <<<"${output}")" -eq 3 ]]
}

# Covers: display-core R57, scene-workers R57
@test "the display's settings are a copy of the source file, mode 0644, in folders 0755, all owned by uid and gid 0 (R57)" {
  fresh_disk "${work}/fresh.img"
  disk="${work}/fresh.img" partition 129 512 "${work}/main.img"
  local folder=library/settings/machine/org.solibre.display

  mkdir "${work}/restored"
  btrfs restore --metadata "${work}/main.img" "${work}/restored" >/dev/null

  cmp "${work}/restored/${folder}/display.kdl" src/org.solibre.display/display.kdl
  [[ "$(cat "${work}/restored/${folder}/display.kdl")" == "display scale=2" ]]
  [[ "$(stat -c '%a %u %g' "${work}/restored/${folder}/display.kdl")" == "644 0 0" ]]
  cmp "${work}/restored/${folder}/startup.kdl" src/org.solibre.display/startup.kdl
  # Its one node is the test client titled `Solibre` (R57, R63).
  [[ "$(grep -v '^//' "${work}/restored/${folder}/startup.kdl")" == 'test-client "Solibre"' ]]
  [[ "$(stat -c '%a %u %g' "${work}/restored/${folder}/startup.kdl")" == "644 0 0" ]]
  for path in library library/settings library/settings/machine "${folder}"; do
    [[ "$(stat -c '%a %u %g' "${work}/restored/${path}")" == "755 0 0" ]]
  done
}

@test "the disk is a GPT with the two partitions" {
  run sfdisk --dump "${disk}"

  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"label: gpt"* ]]
  [[ "${output}" == *"start=        2048, size=      262144, type=C12A7328-F81F-11D2-BA4B-00A0C93EC93B"*'name="solibre-boot"'* ]]
  [[ "${output}" == *"start=      264192, size=     1048576, type=0FC63DAF-8483-4772-8E79-3D69D8477DE4"*'name="solibre-main"'* ]]
}

@test "the disk is 642 MiB" {
  [[ "$(wc -c <"${disk}" | tr -d ' ')" -eq $((642 * mib)) ]]
}
