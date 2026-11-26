"""Command line: python -m tools.imagecmp compare | decode | encode."""

from __future__ import annotations

import sys
from collections.abc import Sequence
from pathlib import Path

from tools.imagecmp import png, ppm
from tools.imagecmp.compare import Rect, screen_match

_USAGE = (
    "usage: imagecmp compare <image> <reference> [--region x,y,w,h]... "
    "[--only x,y,w,h]... [--ignore x,y,w,h]...\n"
    "       imagecmp decode <png> <ppm>\n"
    "       imagecmp encode <ppm> <png>"
)


class _UsageError(Exception):
    """The command line is not one of the commands."""


def _rect(text: str) -> Rect:
    parts = text.split(",")
    if len(parts) != 4 or not all(p.lstrip("-").isdigit() for p in parts):
        raise _UsageError
    x, y, width, height = (int(p) for p in parts)
    return x, y, width, height


def _read(path: str) -> ppm.Image:
    data = Path(path).read_bytes()
    return png.decode(data) if data.startswith(b"\x89PNG") else ppm.parse(data)


def _compare(args: Sequence[str]) -> int:
    if len(args) < 2:
        raise _UsageError
    regions: list[Rect] = []
    only: list[Rect] = []
    ignore: list[Rect] = []
    flags = {"--region": regions, "--only": only, "--ignore": ignore}
    options = list(args[2:])
    while options:
        flag = options.pop(0)
        if flag not in flags or not options:
            raise _UsageError
        flags[flag].append(_rect(options.pop(0)))
    path = ""
    try:
        path = args[0]
        image = _read(path)
        path = args[1]
        reference = _read(path)
    except (OSError, ValueError) as error:
        print(f"{path}: {error}", file=sys.stderr)
        return 1
    result = screen_match(image, reference, regions, only, ignore)
    print(f"{result.share * 100:.1f}% match")
    return 0 if result.matched else 1


def _convert(args: Sequence[str], decode: bool) -> int:
    if len(args) != 2:
        raise _UsageError
    path = args[0]
    try:
        data = Path(path).read_bytes()
        out = ppm.serialize(png.decode(data)) if decode else png.encode(ppm.parse(data))
    except (OSError, ValueError) as error:
        print(f"{path}: {error}", file=sys.stderr)
        return 1
    Path(args[1]).write_bytes(out)
    return 0


def main(argv: Sequence[str]) -> int:
    """Run one command.

    Returns:
        The exit status: 0 on success (a match, for compare), 1 on a
        mismatch or an unreadable file, 2 for a wrong command line.
    """
    try:
        match list(argv):
            case ["compare", *args]:
                return _compare(args)
            case ["decode", *args]:
                return _convert(args, decode=True)
            case ["encode", *args]:
                return _convert(args, decode=False)
        raise _UsageError
    except _UsageError:
        print(_USAGE, file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
