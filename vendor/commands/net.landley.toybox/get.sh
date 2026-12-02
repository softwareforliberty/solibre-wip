#!/bin/sh
# Fetch the pinned toybox release into src/ next to this script (R1, R5).
# toybox publishes no signature or checksum (404 for .asc, .sig and .sha256
# next to the archive), so the pinned SHA-256 alone is the check.
#
# To upgrade: change VERSION and SHA256.
set -eu

VERSION=0.8.15
SHA256=44e2bab43dfe2c171743297631ce558c6d9ed38b87a66fd751cef617574b375e
URL="https://landley.net/toybox/downloads/toybox-${VERSION}.tar.gz"
# shellcheck disable=SC2034 # tools/sbom reads it (vendor-sbom R2).
CPE="cpe:2.3:a:toybox_project:toybox:${VERSION}:*:*:*:*:*:*:*"

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" toybox "${VERSION}" \
  "${URL}" "${SHA256}"
