#!/bin/sh
# Fetch the pinned noto-color-emoji release into src/ next to this script
# (gui-toolchain R7, R8): the COLRv1 font and its licence, each as a single
# file of the release's tag.
#
# To upgrade: change VERSION and the two SHA-256 values.
set -eu

VERSION=2026-09-24-unicode18_0
FONT_SHA256=b8e25ea68db82f9e4d0aee921f4420be2be39887bd5c893a2ad98710531f9d0c
LICENSE_SHA256=6a73f9541c2de74158c0e7cf6b0a58ef774f5a780bf191f2d7ec9cc53efe2bf2
BASE="https://raw.githubusercontent.com/googlefonts/noto-emoji/v${VERSION}/2D/fonts"

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" --files "${HERE}" noto-color-emoji \
  "${VERSION}" "${BASE}/Noto-COLRv1.ttf" "${FONT_SHA256}" \
  "${BASE}/LICENSE" "${LICENSE_SHA256}"
