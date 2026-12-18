#!/bin/sh
#
# Task: builds the GPT disk image: FAT32 boot and btrfs main partitions
#
# Build the GPT disk image from files, with no root, loop device or mount: a
# FAT32 boot partition (mtools), a btrfs main partition (mkfs.btrfs --rootdir)
# and the partition table (sfdisk).
#
# When:    during make, when the disk image's inputs changed.
# How:     run (sh) in the dev container.
# Started: the Makefile's disk image goal (make disk, make run, the audit's
#          boot).
#
# Usage: disk-build-gpt-image.sh <out> <boot-partname> <main-partname>
# <esp-file-map>
#                  <main-file-map> <edition-image> <edition-dest> <dir>...
#
# Each file map has a "<source> <destination>" line per file of its partition:
# the main partition's files get mode 0644. The edition image is copied to
# <edition-dest> in the main partition, and each <dir> is made there, with
# mode 0755. Both are relative to the partition's root.
# The disk is written to <out>.tmp and renamed, so <out> is only ever a
# complete disk.

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE

# shellcheck source=scripts/lib/remove-what-a-run-made.sh
. "${HERE}/../lib/remove-what-a-run-made.sh"

# The layout of the disk (see the spec's Disk image section). The ids are
# fixed, so the layout alone decides them.
readonly MIB=1048576
readonly SECTORS_PER_MIB=2048
readonly BOOT_START_MIB=1
readonly BOOT_SIZE_MIB=128
readonly MAIN_START_MIB=129
readonly MAIN_SIZE_MIB=512
readonly DISK_SIZE_MIB=642
readonly EFI_TYPE=C12A7328-F81F-11D2-BA4B-00A0C93EC93B
readonly LINUX_TYPE=0FC63DAF-8483-4772-8E79-3D69D8477DE4
readonly DISK_ID=5011B1B0-0000-4000-8000-000000000001
readonly BOOT_ID=5011B1B0-0000-4000-8000-000000000002
readonly MAIN_ID=5011B1B0-0000-4000-8000-000000000003
readonly BOOT_FAT_ID=50B1B000
readonly MAIN_FS_ID=5011B1B0-0000-4000-8000-000000000004

#######################################
# Write the boot partition's file system.
# Globals:
#   tmp
# Arguments:
#   Path of the partition file to write.
#   Path of the file map, with a "<source> <destination>" line per file.
#######################################
make_esp() {
  _make_esp_stage="${tmp}/boot-stage"
  mkdir "${_make_esp_stage}"
  while read -r _make_esp_source _make_esp_dest; do
    mkdir -p -- "${_make_esp_stage}/${_make_esp_dest%/*}"
    cp -- "${_make_esp_source}" "${_make_esp_stage}/${_make_esp_dest}"
  done <"$2"
  truncate -s "$((BOOT_SIZE_MIB * MIB))" "$1"
  mkfs.vfat -F 32 -i "${BOOT_FAT_ID}" -n SOLIBREBOOT "$1" >/dev/null
  mcopy -i "$1" -s "${_make_esp_stage}"/* ::
}

#######################################
# Write the main partition's file system.
# Globals:
#   tmp
# Arguments:
#   Path of the partition file to write.
#   Path of the file map, with a "<source> <destination>" line per file.
#   Path of the edition image.
#   Destination of the edition image in the partition.
#   The folders to make in the partition.
#######################################
make_btrfs() {
  _make_btrfs_img="$1"
  _make_btrfs_map="$2"
  _make_btrfs_edition="$3"
  _make_btrfs_dest="$4"
  shift 4
  _make_btrfs_stage="${tmp}/main-stage"
  mkdir "${_make_btrfs_stage}"
  for _make_btrfs_dir in "$@"; do
    install -d -m 0755 "${_make_btrfs_stage}/${_make_btrfs_dir}"
  done
  install -m 0644 "${_make_btrfs_edition}" \
    "${_make_btrfs_stage}/${_make_btrfs_dest}"
  while read -r _make_btrfs_source _make_btrfs_place; do
    install -m 0644 -- "${_make_btrfs_source}" \
      "${_make_btrfs_stage}/${_make_btrfs_place}"
  done <"${_make_btrfs_map}"
  truncate -s "$((MAIN_SIZE_MIB * MIB))" "${_make_btrfs_img}"
  mkfs.btrfs --quiet -f -U "${MAIN_FS_ID}" --rootdir "${_make_btrfs_stage}" \
    "${_make_btrfs_img}"
}

#######################################
# Write the partition table.
# Arguments:
#   Path of the disk file to write.
#   Name of the boot partition.
#   Name of the main partition.
#######################################
make_table() {
  truncate -s "$((DISK_SIZE_MIB * MIB))" "$1"
  sfdisk --quiet "$1" <<TABLE
label: gpt
label-id: ${DISK_ID}
start=$((BOOT_START_MIB * SECTORS_PER_MIB)), size=$((BOOT_SIZE_MIB * SECTORS_PER_MIB)), type=${EFI_TYPE}, uuid=${BOOT_ID}, name="$2"
start=$((MAIN_START_MIB * SECTORS_PER_MIB)), size=$((MAIN_SIZE_MIB * SECTORS_PER_MIB)), type=${LINUX_TYPE}, uuid=${MAIN_ID}, name="$3"
TABLE
}

main() {
  out="$1"
  boot_name="$2"
  main_name="$3"
  map="$4"
  main_map="$5"
  edition_image="$6"
  edition_dest="$7"
  shift 7
  umask 022
  # The scratch folder and the half-written disk go on every exit.
  # shellcheck disable=SC2119 # No suffix: no containers here.
  cleanup_init
  cleanup_path "${out}.tmp"
  tmp="${CLEANUP_DIR}"

  make_esp "${tmp}/boot.img" "${map}"
  make_btrfs "${tmp}/main.img" "${main_map}" "${edition_image}" \
    "${edition_dest}" "$@"
  make_table "${out}.tmp" "${boot_name}" "${main_name}"
  dd if="${tmp}/boot.img" of="${out}.tmp" bs="${MIB}" \
    seek="${BOOT_START_MIB}" conv=notrunc status=none
  dd if="${tmp}/main.img" of="${out}.tmp" bs="${MIB}" \
    seek="${MAIN_START_MIB}" conv=notrunc status=none
  mv "${out}.tmp" "${out}"
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../lib/script-log.sh"
script_log_start "$@"
main "$@"
