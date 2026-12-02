#!/bin/sh
# Fetch the pinned llvm release into src/ next to this script
# (gui-toolchain R7).
#
# To upgrade: change VERSION and SHA256 (from the release you have checked),
# and the key when the signer changes.
set -eu

VERSION=18.1.8
SHA256=0b58557a6d32ceee97c8d533a59b9212d87e0fc4d2833924eb6c611247db2f2a
FINGERPRINT="474E22316ABF4785A88C6E8EA2C794A986419D8A"
URL="https://github.com/llvm/llvm-project/releases/download/llvmorg-${VERSION}/llvm-project-${VERSION}.src.tar.xz"
# NVD has no CPE of libc++ itself; LLVM's covers it (vendor-sbom research).
# shellcheck disable=SC2034 # tools/sbom reads it (vendor-sbom R2).
CPE="cpe:2.3:a:llvm:llvm:${VERSION}:*:*:*:*:*:*:*"

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" llvm "${VERSION}" \
  "${URL}" "${SHA256}" "${URL}.sig" "${FINGERPRINT}"
