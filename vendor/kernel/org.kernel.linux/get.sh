#!/bin/sh
# Fetch a pinned Linux kernel release into src/ next to this script (R5, R6).
#
# Runs inside the build container (`make vendor`), where src/ is a Docker volume
# on a case-sensitive filesystem — the kernel tree has filenames that differ
# only by case, which a default macOS volume would silently merge.
#
# To upgrade: change VERSION and SHA256 (from the sha256sums.asc file in the
# same cdn.kernel.org directory as the tarball), then run `make vendor`.
set -eu

VERSION=7.3.3
SHA256=79c66dde66cd96877fcde8f7d36aec946b1f423d2b97b5a7b1751b75c764f3d1
URL="https://cdn.kernel.org/pub/linux/kernel/v${VERSION%%.*}.x/linux-${VERSION}.tar.xz"
# No CPE: the scan checks the kernel by its stable series instead (vendor-sbom R5).

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" linux "${VERSION}" \
  "${URL}" "${SHA256}"
