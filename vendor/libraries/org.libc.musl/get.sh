#!/bin/sh
# Fetch the pinned musl release into src/ next to this script (R1, R5): the
# latest stable release, checked against musl's signing key and the SHA-256.
#
# To upgrade: change VERSION and SHA256 (from the release you have checked),
# and the key when musl's signer changes.
set -eu

VERSION=1.2.6
SHA256=d585fd3b613c66151fc3249e8ed44f77020cb5e6c1e635a616d3f9f82460512a
FINGERPRINT="836489290BB6B70F99FFDA0556BCDB593020450F"
URL="https://musl.libc.org/releases/musl-${VERSION}.tar.gz"
# shellcheck disable=SC2034 # tools/sbom reads it (vendor-sbom R2).
CPE="cpe:2.3:a:musl-libc:musl:${VERSION}:*:*:*:*:*:*:*"

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" musl "${VERSION}" \
  "${URL}" "${SHA256}" "${URL}.asc" "${FINGERPRINT}"
