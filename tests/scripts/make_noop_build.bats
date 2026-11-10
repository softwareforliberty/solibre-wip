# Covers: filesystem-hierarchy R14, R16, R20, R38
#
# Builds the init, the initramfs, the UKI and the disk image in a scratch tree
# with a stand-in for the kernel's output (the kernel's own build is its
# business), then checks which steps a second build runs. Needs the build
# image's tools, so it runs in the container.

setup_file() {
  template="$(mktemp -d)"
  mkdir -p "${template}/scripts"
  cp scripts/install-if-changed.sh scripts/mkdisk.sh "${template}/scripts/"
  cp -R Makefile tools config src "${template}/"
  kernel="${template}/build/obj/kernel"
  mkdir -p "${kernel}/arch/x86/boot" "${kernel}/usr"
  # Just enough of a kernel image for ukify to read its version from.
  {
    head -c 514 /dev/zero
    printf 'HdrS'
    head -c 8 /dev/zero
    printf '\000\001'
    head -c 240 /dev/zero
    printf '1.0.0 (solibre@test) #1\000'
    head -c 100000 /dev/zero
  } >"${kernel}/arch/x86/boot/bzImage"
  # The stand-in for gen_init_cpio puts the file list and /init in its output.
  # shellcheck disable=SC2016 # The stand-in's shell expands $3.
  printf '#!/bin/sh\ncat "$3" build/obj/init/early-boot\n' \
    >"${kernel}/usr/gen_init_cpio"
  chmod +x "${kernel}/usr/gen_init_cpio"
  touch "${kernel}/.config"
  (cd "${template}" && build) >/dev/null 2>&1
  export template
}

teardown_file() {
  rm -rf "${template}"
}

setup() {
  work="$(mktemp -d)"
  cp -a "${template}/." "${work}/"
  cd "${work}" || return 1
}

teardown() {
  cd /
  rm -rf "${work}"
}

# The kernel's build is a stand-in: its outputs are treated as up to date.
build() {
  local kernel=build/obj/kernel
  make _compile -o "${kernel}/.config" \
    -o "${kernel}/arch/x86/boot/bzImage" -o "${kernel}/usr/gen_init_cpio" \
    "$@" 2>&1
}

# The steps whose repeat is wasted work.
expensive='gen_init_cpio -t|ukify build|sha256sum|mkdisk.sh|mkfs.erofs| -c -o '

@test "a build with nothing changed runs none of the build steps" {
  run build

  [[ "${status}" -eq 0 ]]
  [[ ! "${output}" =~ ${expensive} ]]
}

@test "touching inputs without changing their content leaves the disk alone" {
  touch build/obj/init/early-boot build/bzImage build/initramfs.cpio \
    config/paths.kdl scripts/mkdisk.sh src/org.solibre.init/core/words.c
  disk="$(sha256sum build/solibre.img)"

  run build
  [[ "${status}" -eq 0 ]]
  [[ ! "${output}" =~ sh\ scripts/mkdisk.sh ]]
  [[ "$(sha256sum build/solibre.img)" == "${disk}" ]]

  run build
  [[ ! "${output}" =~ ${expensive} ]]
}

@test "an edited init source rebuilds its object, initramfs, UKI and disk" {
  printf 'const char solibre_probe[] = "probe";\n' \
    >>src/org.solibre.init/core/words.c
  disk="$(sha256sum build/solibre.img)"

  run build

  [[ "${status}" -eq 0 ]]
  [[ "$(grep -c ' -c -o ' <<<"${output}")" -eq 1 ]]
  [[ "${output}" == *"-c -o build/obj/init/core/words.o "* ]]
  [[ "$(grep -c 'gen_init_cpio -t' <<<"${output}")" -eq 1 ]]
  [[ "$(grep -c 'ukify build' <<<"${output}")" -eq 1 ]]
  [[ "$(grep -c 'sh scripts/mkdisk.sh' <<<"${output}")" -eq 1 ]]
  [[ "$(sha256sum build/solibre.img)" != "${disk}" ]]

  run build
  [[ ! "${output}" =~ ${expensive} ]]
}

@test "a deleted initramfs, UKI or manifest is built again" {
  rm build/initramfs.cpio build/obj/boot/dev.efi build/obj/solibre-img.sha256

  run build

  [[ "${status}" -eq 0 ]]
  [[ -s build/initramfs.cpio && -s build/obj/boot/dev.efi ]]
  [[ -s build/obj/solibre-img.sha256 ]]
}

# Covers: filesystem-hierarchy R20
@test "a boot file of the image that changes in content, whatever its time, rebuilds the UKI and the disk" {
  cp -R /opt/systemd-boot-x64 boot-x64
  build BOOT_X64="${PWD}/boot-x64" >/dev/null
  run build BOOT_X64="${PWD}/boot-x64"
  [[ ! "${output}" =~ ${expensive} ]]
  disk="$(sha256sum build/solibre.img)"

  # Different content under a time from long ago, as a layer switch leaves.
  chmod u+w boot-x64/*
  printf 'changed' >>boot-x64/systemd-bootx64.efi
  printf 'changed' >>boot-x64/linuxx64.efi.stub
  touch -d 2000-01-01 boot-x64/systemd-bootx64.efi boot-x64/linuxx64.efi.stub
  run build BOOT_X64="${PWD}/boot-x64"

  [[ "$(grep -c 'ukify build' <<<"${output}")" -eq 1 ]]
  [[ "$(grep -c 'sh scripts/mkdisk.sh' <<<"${output}")" -eq 1 ]]
  [[ "$(sha256sum build/solibre.img)" != "${disk}" ]]

  run build BOOT_X64="${PWD}/boot-x64"
  [[ ! "${output}" =~ ${expensive} ]]
}
