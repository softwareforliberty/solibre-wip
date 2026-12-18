#!/bin/sh
#
# Task: fills the vendor folders the store lacks
#
# Fill the vendor folders the store lacks (shared-store R11, R13, R47;
# two-instances R7). A vendor folder is in the store once a fill has renamed
# its stage into place, so a folder another checkout has filled is never
# written again, and in a checkout whose folders are all in the store nothing
# is downloaded or written.
#
# When:    by hand, through make vendor; a build's own step fills them too.
# How:     run (sh).
# Started: the Makefile's vendor goal.
#
# Usage: vendor-fill-missing-folders.sh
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

set -eu

HERE=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
readonly HERE
readonly USAGE='usage: vendor-fill-missing-folders.sh'

main() {
  if [ "$#" -ne 0 ]; then
    printf '%s\n' "${USAGE}" >&2
    script_log_reason 'the arguments do not match the usage'
    script_fail 'it takes no arguments' 2
  fi
  exec "${HERE}/../instance" step vendor -- true
}

# shellcheck source=scripts/lib/script-log.sh
. "$(dirname -- "$0")/../lib/script-log.sh"
script_log_start "$@"
main "$@"
