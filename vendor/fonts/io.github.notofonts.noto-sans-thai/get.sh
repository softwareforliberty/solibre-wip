#!/bin/sh
# Fetch the pinned noto-sans-thai release into src/ next to this script
# (gui-toolchain R7).
#
# To upgrade: change VERSION and SHA256 (from the release you have checked).
set -eu

VERSION=2.002
SHA256=af889cc673fc714060ce5e4e088fbad32aa4c0571a19958efeaff128a22da485
URL="https://github.com/notofonts/thai/releases/download/NotoSansThai-v${VERSION}/NotoSansThai-v${VERSION}.zip"

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" noto-sans-thai "${VERSION}" \
  "${URL}" "${SHA256}"
