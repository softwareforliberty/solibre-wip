# Covers: filesystem-hierarchy R33, R34

setup() {
  work="$(mktemp -d)"
  mkdir -p "${work}/bin" "${work}/prefix/share/qemu"
  cat >"${work}/bin/brew" <<FAKE
#!/bin/sh
echo "${work}/prefix"
FAKE
  # A fake QEMU that records its arguments, one per line.
  cat >"${work}/bin/qemu-system-x86_64" <<FAKE
#!/bin/sh
printf '%s\n' "\$@" >"${work}/argv"
FAKE
  chmod +x "${work}/bin/brew" "${work}/bin/qemu-system-x86_64"
  PATH="${work}/bin:${PATH}"
  firmware="${work}/prefix/share/qemu/edk2-x86_64-code.fd"
  template="${work}/prefix/share/qemu/edk2-i386-vars.fd"
  printf 'code' >"${firmware}"
  printf 'template' >"${template}"
  vars="${work}/build/vars.fd"
  disk="${work}/build/solibre.img"
  printf 'console=ttyS0 solibre.edition=dev\n' >"${work}/cmdline"
}

teardown() {
  rm -rf "${work}"
}

# Fails unless the recorded arguments hold the given words in a row.
has_args() {
  local recorded
  recorded="$(tr '\n' ' ' <"${work}/argv")"
  [[ "${recorded}" == *" $* "* || "${recorded}" == "$* "* ]]
}

# Prints the argument after the given flag.
arg_after() {
  grep -x -A1 -- "$1" "${work}/argv" | tail -n 1
}

# Fails when the recorded arguments contain the given text.
lacks() {
  ! grep -q -- "$1" "${work}/argv"
}

@test "uefi mode runs the machine, the disk and the firmware" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}"

  [[ "${status}" -eq 0 ]]
  has_args -machine q35
  has_args -cpu max
  has_args -smp 2
  has_args -m 2G
  grep -qx -- '-no-reboot' "${work}/argv"
  has_args -drive "file=${disk},if=none,id=disk,format=raw"
  has_args -device virtio-blk-pci,drive=disk
  has_args -drive "if=pflash,format=raw,unit=0,readonly=on,file=${firmware}"
  has_args -drive "if=pflash,format=raw,unit=1,file=${vars}"
  lacks -kernel
}

# Covers: console-shell R36, display-core R51
@test "uefi mode opens a cocoa window with serial on the terminal, with the monitor behind Ctrl-A" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}"

  has_args -vga none
  has_args -device virtio-gpu-pci,xres=2560,yres=1600
  has_args -display cocoa,show-cursor=off
  has_args -serial mon:stdio
}

@test "QEMU_RES sets the size of the window" {
  QEMU_RES=1920x1200 run scripts/qemu.sh uefi "${disk}" --vars "${vars}"

  has_args -device virtio-gpu-pci,xres=1920,yres=1200
}

@test "uefi mode copies the vars from the template when missing" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}"

  [[ "$(cat "${vars}")" == template ]]
}

@test "uefi mode stops before QEMU starts when the template is missing" {
  rm "${template}"

  run scripts/qemu.sh uefi "${disk}" --vars "${vars}"

  [[ "${status}" -ne 0 ]]
  [[ "${output}" == "error: UEFI firmware not found: looked for "*"edk2-i386-vars.fd" ]]
  [[ ! -e "${work}/argv" ]]
}

@test "uefi mode keeps vars that exist and never changes the firmware" {
  mkdir -p "${work}/build"
  printf 'saved' >"${vars}"

  run scripts/qemu.sh uefi "${disk}" --vars "${vars}"

  [[ "$(cat "${vars}")" == saved ]]
  [[ "$(cat "${firmware}")" == code ]]
}

@test "direct mode boots the kernel with the command line from the file" {
  run scripts/qemu.sh direct "${disk}" --kernel "${work}/bzImage" \
    --initrd "${work}/initramfs.cpio" --cmdline-file "${work}/cmdline"

  [[ "${status}" -eq 0 ]]
  has_args -kernel "${work}/bzImage"
  has_args -initrd "${work}/initramfs.cpio"
  [[ "$(arg_after -append)" == "console=ttyS0 solibre.edition=dev" ]]
  has_args -display cocoa,show-cursor=off
  has_args -serial mon:stdio
  lacks pflash
}

@test "direct mode adds the append words after the command line" {
  run scripts/qemu.sh direct "${disk}" --kernel "${work}/bzImage" \
    --initrd "${work}/initramfs.cpio" --cmdline-file "${work}/cmdline" \
    --append poweroff

  [[ "$(arg_after -append)" == "console=ttyS0 solibre.edition=dev poweroff" ]]
}

@test "serial runs headless with the serial port in a file" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}" \
    --serial "${work}/serial.log"

  has_args -display none
  has_args -serial "file:${work}/serial.log"
  has_args -monitor none
  lacks cocoa
}

# Covers: console-shell R36, R37
@test "serial-pipe runs headless with the serial port on the two FIFOs" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}" \
    --serial-pipe "${work}/serial"

  [[ "${status}" -eq 0 ]]
  has_args -serial "pipe:${work}/serial"
  has_args -display none
  has_args -monitor none
  lacks cocoa
  lacks stdio
  lacks file:
}

# Covers: console-shell R37
@test "serial-pipe also works with the direct boot" {
  run scripts/qemu.sh direct "${disk}" --kernel "${work}/bzImage" \
    --initrd "${work}/initramfs.cpio" --cmdline-file "${work}/cmdline" \
    --serial-pipe "${work}/serial"

  [[ "${status}" -eq 0 ]]
  has_args -serial "pipe:${work}/serial"
  has_args -kernel "${work}/bzImage"
}

# Covers: console-shell R36
@test "the window and the serial option keep their arguments with serial-pipe unused" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}"
  has_args -serial mon:stdio
  has_args -display cocoa,show-cursor=off
  lacks pipe:

  run scripts/qemu.sh uefi "${disk}" --vars "${vars}" --serial "${work}/s.log"
  has_args -serial "file:${work}/s.log"
  lacks pipe:
}

# Covers: display-core R39
@test "every boot gets a USB tablet on an xHCI controller" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}"
  has_args -device qemu-xhci -device usb-tablet

  run scripts/qemu.sh uefi "${disk}" --vars "${vars}" \
    --serial-pipe "${work}/serial"
  has_args -device qemu-xhci -device usb-tablet

  run scripts/qemu.sh direct "${disk}" --kernel "${work}/bzImage" \
    --initrd "${work}/initramfs.cpio" --cmdline-file "${work}/cmdline"
  has_args -device qemu-xhci -device usb-tablet
}

# Covers: display-core R40
@test "the window hides the host pointer, and the headless boots have no window" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}"
  has_args -display cocoa,show-cursor=off

  run scripts/qemu.sh uefi "${disk}" --vars "${vars}" \
    --serial-pipe "${work}/serial" --screen 1280x800
  lacks cocoa
}

# Covers: display-core R39
@test "screen adds virtio-gpu named gpu0 at that size with no window" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}" \
    --serial-pipe "${work}/serial" --screen 1280x800

  [[ "${status}" -eq 0 ]]
  has_args -vga none
  has_args -device virtio-gpu-pci,id=gpu0,xres=1280,yres=800
  has_args -display none
  has_args -serial "pipe:${work}/serial"
}

# Covers: display-core R39
@test "without screen the serial-pipe boot has no graphics device" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}" \
    --serial-pipe "${work}/serial"

  lacks virtio-gpu
}

# Covers: display-core R39
@test "qmp adds a monitor on the FIFOs that start with the base" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}" \
    --serial-pipe "${work}/serial" --qmp "${work}/qmp"

  [[ "${status}" -eq 0 ]]
  has_args -chardev "pipe,id=qmp,path=${work}/qmp"
  has_args -mon chardev=qmp,mode=control
}

# Covers: display-core R39
@test "without qmp there is no monitor chardev" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}"

  lacks chardev
}

# Covers: display-core R39
@test "the usage line names screen and qmp" {
  run scripts/qemu.sh bogus

  [[ "${status}" -eq 2 ]]
  [[ "${output}" == *"[--screen <width>x<height>] [--qmp <base>]"* ]]
}

# Covers: parallel-checkouts R21
@test "title adds a name to the UEFI boot and the direct boot" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}" --title "Solibre - one"
  [[ "${status}" -eq 0 ]]
  has_args -name "guest=Solibre - one"

  run scripts/qemu.sh direct "${disk}" --kernel "${work}/bzImage" \
    --initrd "${work}/initramfs.cpio" --cmdline-file "${work}/cmdline" \
    --title "Solibre - two"
  [[ "${status}" -eq 0 ]]
  has_args -name "guest=Solibre - two"
}

# Covers: parallel-checkouts R21
@test "a comma in the title is doubled in -name, as QEMU reads it" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}" --title "a,b=c"

  [[ "${status}" -eq 0 ]]
  has_args -name "guest=a,,b=c"
}

# Covers: parallel-checkouts R21
@test "a comma in the disk path is doubled in -drive, as QEMU reads it" {
  touch "${work}/x,y.img"

  run scripts/qemu.sh uefi "${work}/x,y.img" --vars "${vars}"

  [[ "${status}" -eq 0 ]]
  grep -qxF "file=${work}/x,,y.img,if=none,id=disk,format=raw" "${work}/argv"
}

# Covers: parallel-checkouts R21
@test "a comma in the variable store's path is doubled in -drive" {
  printf 'saved' >"${work}/x,y.fd"

  run scripts/qemu.sh uefi "${disk}" --vars "${work}/x,y.fd"

  [[ "${status}" -eq 0 ]]
  grep -qxF "if=pflash,format=raw,unit=1,file=${work}/x,,y.fd" "${work}/argv"
}

# Covers: parallel-checkouts R21
@test "a comma in the firmware code's path is doubled in -drive" {
  mkdir -p "${work}/p,q/share/qemu"
  cp "${firmware}" "${template}" "${work}/p,q/share/qemu/"
  printf '#!/bin/sh\necho "%s"\n' "${work}/p,q" >"${work}/bin/brew"

  run scripts/qemu.sh uefi "${disk}" --vars "${vars}"

  [[ "${status}" -eq 0 ]]
  grep -qxF "if=pflash,format=raw,unit=0,readonly=on,file=${work}/p,,q/share/qemu/edk2-x86_64-code.fd" "${work}/argv"
}

# Covers: parallel-checkouts R21
@test "without a title there is no name" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}"

  lacks -name
}

# Covers: parallel-checkouts R21
@test "a title with no value is a usage error" {
  run scripts/qemu.sh uefi "${disk}" --vars "${vars}" --title

  [[ "${status}" -eq 2 ]]
  [[ "${output}" == *"usage: qemu.sh"* ]]
}

# Covers: parallel-checkouts R21
@test "the usage line names title" {
  run scripts/qemu.sh bogus

  [[ "${status}" -eq 2 ]]
  [[ "${output}" == *"[--title <text>]"* ]]
}
