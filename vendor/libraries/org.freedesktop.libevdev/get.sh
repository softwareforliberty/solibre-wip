#!/bin/sh
# Fetch the pinned libevdev release into src/ next to this script
# (gui-toolchain R7).
#
# To upgrade: change VERSION and SHA256 (from the release you have checked),
# and the key when the signer changes.
set -eu

VERSION=1.14.0
SHA256=5a0966c7110648665983848bad696c7acba614a2160d2865d535397101007332
FINGERPRINT="3C2C43D9447D5938EF4551EBE23B7E70B467F0BF"
URL="https://www.freedesktop.org/software/libevdev/libevdev-${VERSION}.tar.xz"
# No CPE: NVD has none for it (vendor-sbom research/scanners.md).

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" libevdev "${VERSION}" \
  "${URL}" "${SHA256}" "${URL}.sig" "${FINGERPRINT}"
