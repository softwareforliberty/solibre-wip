#!/bin/sh
# Fetch the pinned libunibreak release into src/ next to this script
# (gui-toolchain R7).
#
# To upgrade: change VERSION and SHA256 (from the release you have checked).
set -eu

VERSION=6.1
SHA256=cc4de0099cf7ff05005ceabff4afed4c582a736abc38033e70fdac86335ce93f
URL="https://github.com/adah1972/libunibreak/releases/download/libunibreak_6_1/libunibreak-${VERSION}.tar.gz"
# No CPE: NVD has none for it (vendor-sbom research/scanners.md).

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" libunibreak "${VERSION}" \
  "${URL}" "${SHA256}"
