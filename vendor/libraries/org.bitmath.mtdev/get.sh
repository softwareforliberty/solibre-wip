#!/bin/sh
# Fetch the pinned mtdev release into src/ next to this script
# (gui-toolchain R7).
#
# To upgrade: change VERSION and SHA256 (from the release you have checked).
set -eu

VERSION=1.1.7
SHA256=a107adad2101fecac54ac7f9f0e0a0dd155d954193da55c2340c97f2ff1d814e
URL="https://bitmath.se/org/code/mtdev/mtdev-${VERSION}.tar.bz2"
# No CPE: NVD has none for it (vendor-sbom research/scanners.md).

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" mtdev "${VERSION}" \
  "${URL}" "${SHA256}"
