#!/bin/sh
# Fetch the pinned libpng release into src/ next to this script
# (gui-toolchain R7, image-editor R40).
#
# To upgrade: change VERSION and SHA256 (from the release you have checked).
# The release tarballs carry no signature: only the git tag is signed, so the
# pin is the SHA-256 alone, as harfbuzz's, sheenbidi's and libunibreak's are.
set -eu

VERSION=1.6.59
SHA256=d80dd2a38a37f803cb9b6ac7b14bd6e74ddc3b654780a8380bdf93523fdb4389
URL="https://download.sourceforge.net/libpng/libpng-${VERSION}.tar.xz"
# shellcheck disable=SC2034 # tools/sbom reads it (vendor-sbom R2).
CPE="cpe:2.3:a:libpng:libpng:${VERSION}:*:*:*:*:*:*:*"

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" libpng "${VERSION}" \
  "${URL}" "${SHA256}"
