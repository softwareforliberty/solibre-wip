"""Run the scope tool: python -m tools.mutationscope."""

import sys

from tools.mutationscope.cli import run

if __name__ == "__main__":
    sys.exit(run())
