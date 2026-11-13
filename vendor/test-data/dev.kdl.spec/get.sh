#!/bin/sh
# Fetch the pinned kdl-org/kdl release into src/ next to this script: its
# tests/test_cases are the conformance data of the KDL parser (display-core
# R55). It is test data and is never built.
#
# The tag is unsigned (commit 6ceecd8), so the archive is pinned by its SHA-256
# alone.
#
# To upgrade: change VERSION and SHA256 (from the release you have checked).
set -eu

VERSION=2.0.0
SHA256=44b6b07b37baa306b6bbf03955b89086a6d9c5f5049e60191c36a7e4595e0352
URL="https://github.com/kdl-org/kdl/archive/refs/tags/${VERSION}.tar.gz"

HERE=$(cd "$(dirname "$0")" && pwd)
exec sh "${HERE}/../../../scripts/fetch-release.sh" "${HERE}" kdl-spec "${VERSION}" \
  "${URL}" "${SHA256}"
