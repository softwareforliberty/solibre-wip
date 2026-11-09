#!/bin/sh
# Fetch a pinned Linux kernel release into src/ next to this script.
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

HERE=$(cd "$(dirname "$0")" && pwd)
SRC="${HERE}/src"
STAMP="${SRC}/.get-version"

mkdir -p "${SRC}"
if [ -f "${STAMP}" ] && [ "$(cat "${STAMP}")" = "${VERSION}" ]; then
  echo "linux ${VERSION} already present"
  exit 0
fi

# Refuse to extract onto a case-insensitive filesystem.
touch "${SRC}/.case-probe"
if [ -e "${SRC}/.CASE-PROBE" ]; then
  rm -f "${SRC}/.case-probe"
  echo "error: ${SRC} is on a case-insensitive filesystem; run this via 'make vendor'" >&2
  exit 1
fi
rm -f "${SRC}/.case-probe"

TMP=$(mktemp -d)
trap 'rm -rf "${TMP}"' EXIT

echo "fetching linux ${VERSION}"
curl -fL --retry 3 -o "${TMP}/linux.tar.xz" "${URL}"
echo "${SHA256}  ${TMP}/linux.tar.xz" | sha256sum -c -

# src/ may be a volume mountpoint, so empty it rather than removing it.
find "${SRC}" -mindepth 1 -delete
tar -xJf "${TMP}/linux.tar.xz" -C "${SRC}" --strip-components=1
echo "${VERSION}" >"${STAMP}"
echo "linux ${VERSION} extracted to ${SRC}"
