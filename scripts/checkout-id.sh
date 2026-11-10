#!/bin/sh
#
# Print a short id for the checkout in the current directory, the same on
# every run and different for each path, so that the folders of the shared
# build volume that hold test objects can be kept per checkout.
#
# Usage: checkout-id.sh

set -eu

main() {
  pwd -P | cksum | cut -d' ' -f1
}

main "$@"
