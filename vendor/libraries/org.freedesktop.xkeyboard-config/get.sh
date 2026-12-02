#!/bin/sh
# Fetch the pinned xkeyboard-config release into src/ next to this script
# (gui-toolchain R7).
#
# To upgrade: change VERSION and SHA256 (from the release you have checked),
# and the key when the signer changes.
set -eu

VERSION=2.48
SHA256=b77041324f0109f77161ee43743fe04baa485866af8460d31e476ad3f7648fd5
FINGERPRINT="FFB4CCD275AAA422F5F9808E0661D98FC933A145"
URL="https://x.org/releases/individual/data/xkeyboard-config/xkeyboard-config-${VERSION}.tar.xz"
# No CPE: NVD has none for it (vendor-sbom research/scanners.md).

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" xkeyboard-config "${VERSION}" \
  "${URL}" "${SHA256}" "${URL}.sig" "${FINGERPRINT}"
