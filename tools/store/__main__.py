"""Run the store's command line: python -m tools.store."""

import sys

from tools.store.cli import main

if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
