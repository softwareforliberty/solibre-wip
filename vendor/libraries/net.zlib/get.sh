#!/bin/sh
# Fetch the pinned zlib release into src/ next to this script
# (gui-toolchain R7, image-editor R40).
#
# To upgrade: change VERSION and SHA256 (from the release you have checked),
# and the key when the signer changes. The signature is DSA-1024 over SHA-1,
# which some strict verifiers refuse and gpgv accepts.
set -eu

VERSION=1.4
SHA256=4f11c512053d7bab8d9e9b89bde3575add3e4c50a383b42ef6cb837035fc5a7c
FINGERPRINT="5ED46A6721D365587791E2AA783FCD8E58BCAFBA" # gitleaks:allow
URL="https://zlib.net/zlib-${VERSION}.tar.xz"
# shellcheck disable=SC2034 # tools/sbom reads it (vendor-sbom R2).
CPE="cpe:2.3:a:zlib:zlib:${VERSION}:*:*:*:*:*:*:*"

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" zlib "${VERSION}" \
  "${URL}" "${SHA256}" "${URL}.asc" "${FINGERPRINT}"
