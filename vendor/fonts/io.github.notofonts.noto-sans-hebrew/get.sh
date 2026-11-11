#!/bin/sh
# Fetch the pinned noto-sans-hebrew release into src/ next to this script
# (gui-toolchain R7).
#
# To upgrade: change VERSION and SHA256 (from the release you have checked).
set -eu

VERSION=3.001
SHA256=df0a71814b4e63644cf40fcc4529111b61266b7a2dafbe95068b29a7520cc3cb
URL="https://github.com/notofonts/hebrew/releases/download/NotoSansHebrew-v${VERSION}/NotoSansHebrew-v${VERSION}.zip"

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" noto-sans-hebrew "${VERSION}" \
  "${URL}" "${SHA256}"
