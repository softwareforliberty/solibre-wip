#!/bin/sh
# Fetch the pinned noto-sans release into src/ next to this script
# (gui-toolchain R7).
#
# To upgrade: change VERSION and SHA256 (from the release you have checked).
set -eu

VERSION=2.015
SHA256=0c34df072a3fa7efbb7cbf34950e1f971a4447cffe365d3a359e2d4089b958f5
URL="https://github.com/notofonts/latin-greek-cyrillic/releases/download/NotoSans-v${VERSION}/NotoSans-v${VERSION}.zip"

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" noto-sans "${VERSION}" \
  "${URL}" "${SHA256}"
