# Covers: filesystem-hierarchy R13

setup() {
  work="$(mktemp -d)"
  cat >"${work}/fragment" <<'FRAGMENT'
# A comment, then a blank line.

CONFIG_EROFS_FS=y
# CONFIG_DEVTMPFS_MOUNT is not set
FRAGMENT
}

teardown() {
  rm -rf "${work}"
}

@test "passes when every setting is in the merged config" {
  printf 'CONFIG_A=y\nCONFIG_EROFS_FS=y\n# CONFIG_DEVTMPFS_MOUNT is not set\n' \
    >"${work}/config"

  run "${TEST_SHELL:-sh}" scripts/check-kconfig.sh \
    "${work}/fragment" "${work}/config"

  [[ "${status}" -eq 0 ]]
}

@test "fails and names a setting that did not take" {
  printf 'CONFIG_EROFS_FS=m\n# CONFIG_DEVTMPFS_MOUNT is not set\n' \
    >"${work}/config"

  run "${TEST_SHELL:-sh}" scripts/check-kconfig.sh \
    "${work}/fragment" "${work}/config"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"'CONFIG_EROFS_FS=y'"* ]]
}

@test "fails for a disabled option that the config turned on" {
  printf 'CONFIG_EROFS_FS=y\nCONFIG_DEVTMPFS_MOUNT=y\n' >"${work}/config"

  run "${TEST_SHELL:-sh}" scripts/check-kconfig.sh \
    "${work}/fragment" "${work}/config"

  [[ "${status}" -eq 1 ]]
  [[ "${output}" == *"# CONFIG_DEVTMPFS_MOUNT is not set"* ]]
}

@test "the real fragment sets every R13 option" {
  for option in CONFIG_EROFS_FS=y CONFIG_EROFS_FS_ZIP=y \
    CONFIG_EROFS_FS_ZIP_ZSTD=y CONFIG_EROFS_FS_BACKED_BY_FILE=y \
    CONFIG_BTRFS_FS=y CONFIG_VFAT_FS=y CONFIG_EFI_STUB=y \
    CONFIG_EFIVAR_FS=y CONFIG_DEVTMPFS=y \
    '# CONFIG_DEVTMPFS_MOUNT is not set'; do
    grep -qxF -- "${option}" config/kernel.config
  done
}

# Covers: process-identities R16
@test "the real fragment sets the seccomp and 32-bit emulation options" {
  for option in CONFIG_SECCOMP=y CONFIG_SECCOMP_FILTER=y \
    CONFIG_IA32_EMULATION=y; do
    grep -qxF -- "${option}" config/kernel.config
  done
}

# Covers: gui-toolchain R38
@test "the real fragment sets the input options R38 names" {
  for option in CONFIG_INPUT_MISC=y CONFIG_INPUT_EVDEV=y \
    CONFIG_INPUT_UINPUT=y; do
    grep -qxF -- "${option}" config/kernel.config
  done
}

# Covers: display-core R38
@test "the real fragment sets the display's GPU, xHCI and USB HID options" {
  for option in CONFIG_DRM_VIRTIO_GPU=y CONFIG_USB_XHCI_HCD=y \
    CONFIG_USB_XHCI_PCI=y CONFIG_USB_HID=y CONFIG_HID_GENERIC=y; do
    grep -qxF -- "${option}" config/kernel.config
  done
}

# Covers: display-core R59
@test "the real fragment turns every SysRq function off, in hex as the merged config writes it" {
  grep -qxF -- CONFIG_MAGIC_SYSRQ_DEFAULT_ENABLE=0x0 config/kernel.config
}

# Covers: seat-helper-split R36
@test "the real fragment turns Landlock on and writes the whole CONFIG_LSM line with it first" {
  grep -qxF 'CONFIG_SECURITY_LANDLOCK=y' config/kernel.config
  run grep -x 'CONFIG_LSM=.*' config/kernel.config
  [[ "${status}" -eq 0 ]]
  [[ "${#lines[@]}" -eq 1 ]]
  [[ "${output}" == 'CONFIG_LSM="landlock,'* ]]
}
