#!/bin/sh
# Fetch the pinned inter release into src/ next to this script
# (gui-toolchain R7).
#
# To upgrade: change VERSION and SHA256 (from the release you have checked).
set -eu

VERSION=4.1
SHA256=9883fdd4a49d4fb66bd8177ba6625ef9a64aa45899767dde3d36aa425756b11e
URL="https://github.com/rsms/inter/releases/download/v${VERSION}/Inter-${VERSION}.zip"

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" inter "${VERSION}" \
  "${URL}" "${SHA256}"
