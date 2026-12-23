#!/usr/bin/env bash
#
# Task: runs the gate's quick checks over the change before a commit
#
# Run the checks that take seconds, and every boundary rule, over everything
# that differs from HEAD, staged or not: scripts/on-commit/gate.bash --only
# quick (W91). vibes' builder runs it once before each commit when
# .vibes-entry-points names it as the quick job, rather than picking checks
# from the last gate log by hand (W98). A job there names a script, not a
# command with arguments, hence this file.
#
# Usage: scripts/on-commit/quick.bash
#
# Guides: languages/BASH

set -euo pipefail

exec "$(dirname -- "${BASH_SOURCE[0]}")/gate.bash" --only quick "$@"
