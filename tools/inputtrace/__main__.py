"""Run the inputs recorder: python -m tools.inputtrace."""

import sys

from tools.inputtrace.cli import run

if __name__ == "__main__":
    sys.exit(run())
