# Runs inside the build image, so the audit runs it in both architectures.
# mkfs.erofs and mkfs.vfat have no version option, so their usage text stands in.
# Covers: filesystem-hierarchy R10; test-scaffolding R22; gui-toolchain R16

readonly BOOT_X64=/opt/systemd-boot-x64
readonly PYTHON=/opt/solibre-python/bin/python

@test "mkfs.erofs runs" {
  run mkfs.erofs --help
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"Generate EROFS image"* ]]
}

@test "fsck.erofs runs" {
  run fsck.erofs -V
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"1.7"* ]]
}

@test "mkfs.btrfs runs" {
  run mkfs.btrfs --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"v6.6"* ]]
}

@test "btrfs runs" {
  run btrfs --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"v6.6"* ]]
}

@test "mkfs.vfat runs" {
  run mkfs.vfat --help
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"Usage: mkfs.vfat"* ]]
}

@test "mcopy runs" {
  run mcopy --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"4.0"* ]]
}

@test "mdir runs" {
  run mdir --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"4.0"* ]]
}

@test "sfdisk runs" {
  run sfdisk --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"2.39"* ]]
}

@test "ukify runs" {
  run ukify --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"255"* ]]
}

@test "the x86_64 systemd-boot binary is an x86-64 EFI application" {
  run file --brief "${BOOT_X64}/systemd-bootx64.efi"
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"EFI application"*"x86-64"* ]]
}

@test "the x86_64 UKI stub is an x86-64 EFI application" {
  run file --brief "${BOOT_X64}/linuxx64.efi.stub"
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"EFI application"*"x86-64"* ]]
}

@test "ckdl 1.0 is installed in the Python venv" {
  run "${PYTHON}" -c 'import importlib.metadata as m; print(m.version("ckdl"))'
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "1.0" ]]
}

@test "kcov runs" {
  run kcov --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "kcov 43" ]]
}

@test "mull-runner runs" {
  run mull-runner --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"0.37.0"* ]]
}

# Covers: desktop R44
@test "rsvg-convert runs, and is librsvg 2.58.0" {
  run rsvg-convert --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "rsvg-convert version 2.58.0" ]]
}

# Covers: console-shell R16
@test "gpg runs" {
  run gpg --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "gpg (GnuPG) 2.4.4"* ]]
}

# Covers: console-shell R16
@test "gpgv runs" {
  run gpgv --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "gpgv (GnuPG) 2.4.4"* ]]
}

# Covers: console-shell R16
@test "infocmp reads the linux and vt100 entries" {
  run infocmp -C linux vt100
  [[ "${status}" -eq 0 ]]
}

@test "clang-tidy-18 runs" {
  run clang-tidy-18 --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == *"LLVM version 18.1.3"* ]]
}

@test "llvm-config-18 runs" {
  run llvm-config-18 --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "18.1.3" ]]
}

@test "cmake runs" {
  run cmake --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "cmake version 3.28.3"* ]]
}

@test "ninja runs" {
  run ninja --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "1.11.1" ]]
}

@test "pkgconf runs" {
  run pkgconf --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "1.8.1" ]]
}

@test "unzip runs" {
  run unzip -v
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "UnZip 6.00"* ]]
}

@test "meson 1.12.1 is installed in the Python venv" {
  run /opt/solibre-python/bin/meson --version
  [[ "${status}" -eq 0 ]]
  [[ "${output}" == "1.12.1" ]]
}
