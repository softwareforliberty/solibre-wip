#!/bin/sh
# Fetch the pinned SheenBidi release into src/ next to this script
# (gui-toolchain R7).
#
# To upgrade: change VERSION and SHA256 (from the release you have checked).
set -eu

VERSION=3.0.0
SHA256=86c56014034739ba39a24c23eb00323b0bf6f737354f665786015fca842af786
URL="https://github.com/Tehreer/SheenBidi/archive/refs/tags/v${VERSION}.tar.gz"
# No CPE: NVD has none for it (vendor-sbom research/scanners.md).

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" sheenbidi "${VERSION}" \
  "${URL}" "${SHA256}"
