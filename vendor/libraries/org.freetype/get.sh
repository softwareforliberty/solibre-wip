#!/bin/sh
# Fetch the pinned freetype release into src/ next to this script
# (gui-toolchain R7).
#
# To upgrade: change VERSION and SHA256 (from the release you have checked),
# and the key when the signer changes.
set -eu

VERSION=2.15.0
SHA256=93cd47eb719c325107f2d3cf087d06299e944c3b48a40b55537302304dea1dd5
FINGERPRINT="E30674707856409FF1948010BE6C3AAC63AD8E3F"
URL="https://download.savannah.gnu.org/releases/freetype/freetype-${VERSION}.tar.xz"
# shellcheck disable=SC2034 # tools/sbom reads it (vendor-sbom R2).
CPE="cpe:2.3:a:freetype:freetype:${VERSION}:*:*:*:*:*:*:*"

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" freetype "${VERSION}" \
  "${URL}" "${SHA256}" "${URL}.sig" "${FINGERPRINT}"
