#!/bin/sh
# Fetch the pinned noto-sans-devanagari release into src/ next to this script
# (gui-toolchain R7).
#
# To upgrade: change VERSION and SHA256 (from the release you have checked).
set -eu

VERSION=2.007
SHA256=820c7da45b1e63562cb41c0a8cac5d9a4202312043a3a040ed1325857ef469b1
URL="https://github.com/notofonts/devanagari/releases/download/NotoSansDevanagari-v${VERSION}/NotoSansDevanagari-v${VERSION}.zip"

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" noto-sans-devanagari "${VERSION}" \
  "${URL}" "${SHA256}"
