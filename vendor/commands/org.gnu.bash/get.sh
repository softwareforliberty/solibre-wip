#!/bin/sh
# Fetch the pinned Bash release into src/ next to this script (R1, R5): the
# bash-5.3 archive, with none of the upstream patches.
#
# To upgrade: change VERSION and SHA256, and the key when the signer changes.
set -eu

VERSION=5.3
SHA256=0d5cd86965f869a26cf64f4b71be7b96f90a3ba8b3d74e27e8e9d9d5550f31ba
FINGERPRINT="7C0135FB088AAF6C66C650B9BB5869F064EA74AB"
URL="https://ftp.gnu.org/gnu/bash/bash-${VERSION}.tar.gz"
# shellcheck disable=SC2034 # tools/sbom reads it (vendor-sbom R2).
CPE="cpe:2.3:a:gnu:bash:${VERSION}:*:*:*:*:*:*:*"

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" bash "${VERSION}" \
  "${URL}" "${SHA256}" "${URL}.sig" "${FINGERPRINT}"
