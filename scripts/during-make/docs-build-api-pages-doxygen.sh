#!/bin/sh
#
# Build the API pages of every bundle that has a docs/Doxyfile, with Doxygen,
# from the current folder (the top of the checkout). A Doxyfile names its
# inputs and its output folder, build/docs/<bundle-id>/, relative to it, and
# makes Doxygen fail on a warning, so an undocumented public declaration fails
# this script. It prints nothing when every page builds.
#
# When:    during make docs, and the commit gate's api docs check.
# How:     run (sh) in the dev container.
# Started: the Makefile's docs goal, scripts/check (api docs).
#
# Usage: docs-build-api-pages-doxygen.sh

set -eu

main() {
  for doxyfile in src/*/*/docs/Doxyfile; do
    [ -e "${doxyfile}" ] || continue
    # Doxygen makes only the last folder of its output path.
    mkdir -p build/docs
    doxygen "${doxyfile}"
  done
}

main "$@"
