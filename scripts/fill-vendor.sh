#!/bin/sh
#
# Fill the vendor folders the store lacks (shared-store R11, R13, R47;
# two-instances R7). A vendor folder is in the store once a fill has renamed
# its stage into place, so a folder another checkout has filled is never
# written again, and in a checkout whose folders are all in the store nothing
# is downloaded or written.
#
# Usage: fill-vendor.sh
#
# Instance does the work, as it does before any step that sees the vendor
# folders: a `vendor` step opens the checkout's instance, asks the store which
# folders of the tree's pins it lacks, and has the shared instance, which alone
# has a network, fill each in a stage under the store's lock for it, so two
# fills of one folder at once both succeed. A fill that stops before the end
# publishes nothing, so the next fill starts from empty. The step itself runs
# `true`, and its status is this script's.
#
# Guides: languages/SH
# Test: tests/scripts/fill_vendor.bats

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE
readonly USAGE='usage: fill-vendor.sh'

main() {
  if [ "$#" -ne 0 ]; then
    printf '%s\n' "${USAGE}" >&2
    exit 2
  fi
  exec "${HERE}/instance" step vendor -- true
}

main "$@"
