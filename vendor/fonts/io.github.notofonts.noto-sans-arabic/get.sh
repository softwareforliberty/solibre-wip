#!/bin/sh
# Fetch the pinned noto-sans-arabic release into src/ next to this script
# (gui-toolchain R7).
#
# To upgrade: change VERSION and SHA256 (from the release you have checked).
set -eu

VERSION=2.013
SHA256=1301aceaea84c501cf2e6dcfb3182e2328c8eae5725817fcb239672bda7154f1
URL="https://github.com/notofonts/arabic/releases/download/NotoSansArabic-v${VERSION}/NotoSansArabic-v${VERSION}.zip"

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" noto-sans-arabic "${VERSION}" \
  "${URL}" "${SHA256}"
