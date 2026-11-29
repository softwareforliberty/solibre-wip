"""Command line: ``python -m tools.icongen <png> <pam>``."""

from __future__ import annotations

import sys
from pathlib import Path

from tools.icongen import pam
from tools.imagecmp import png

_ARGUMENTS = 3


def main(argv: list[str]) -> int:
    """Write the PAM of the PNG, or print the failure and give 1."""
    if len(argv) != _ARGUMENTS:
        print("usage: python -m tools.icongen <png> <pam>", file=sys.stderr)
        return 2
    source = Path(argv[1])
    try:
        data = source.read_bytes()
    except OSError as error:
        print(f"icongen: {source}: {error.strerror}", file=sys.stderr)
        return 1
    try:
        width, height, rgba = png.decode_rgba(data)
    except ValueError:
        print(f"icongen: {source}: unsupported PNG", file=sys.stderr)
        return 1
    target = Path(argv[2])
    target.write_bytes(pam.encode(width, height, rgba))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
