"""Command line: python -m tools.imagecmp compare | decode | encode | serve."""

from __future__ import annotations

import sys
from collections.abc import Iterable, Sequence
from pathlib import Path

from tools.imagecmp import png, ppm
from tools.imagecmp.compare import Rect, matches, screen_match

_USAGE = (
    "usage: imagecmp compare <image> <reference> [--region x,y,w,h]... "
    "[--only x,y,w,h]... [--ignore x,y,w,h]...\n"
    "       imagecmp decode <png> <ppm>\n"
    "       imagecmp encode <ppm> <png>\n"
    "       imagecmp serve"
)

# A served PNG's decoded image, keyed by path and checked by (size, mtime_ns).
_Cache = dict[str, tuple[tuple[int, int], ppm.Image]]


class _UsageError(Exception):
    """The command line is not one of the commands."""


def _rect(text: str) -> Rect:
    parts = text.split(",")
    if len(parts) != 4 or not all(p.lstrip("-").isdigit() for p in parts):
        raise _UsageError
    x, y, width, height = (int(p) for p in parts)
    return x, y, width, height


def _read(path: str, cache: _Cache | None) -> ppm.Image:
    """Read an image; a PNG is kept in ``cache`` while the file is unchanged."""
    if cache is None:
        return _decode(Path(path).read_bytes())
    stat = Path(path).stat()
    key = (stat.st_size, stat.st_mtime_ns)
    if path in cache and cache[path][0] == key:
        return cache[path][1]
    data = Path(path).read_bytes()
    image = _decode(data)
    if data.startswith(b"\x89PNG"):
        cache[path] = (key, image)
    return image


def _decode(data: bytes) -> ppm.Image:
    return png.decode(data) if data.startswith(b"\x89PNG") else ppm.parse(data)


def _compare(args: Sequence[str], cache: _Cache | None = None) -> int:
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
        image = _read(path, cache)
        path = args[1]
        reference = _read(path, cache)
    except (OSError, ValueError) as error:
        print(f"{path}: {error}", file=sys.stderr)
        return 1
    if cache is not None:
        return 0 if matches(image, reference, regions, only, ignore) else 1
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


def _run(argv: Sequence[str], cache: _Cache | None) -> int:
    """Run one command; a ``cache`` makes it a served request."""
    try:
        match list(argv):
            case ["compare", *args]:
                return _compare(args, cache)
            case ["decode", *args]:
                return _convert(args, decode=True)
            case ["encode", *args]:
                return _convert(args, decode=False)
        raise _UsageError
    except _UsageError:
        print(_USAGE, file=sys.stderr)
        return 2


def _serve(lines: Iterable[str]) -> int:
    """Answer each request line with its status line, flushed."""
    cache: _Cache = {}
    for line in lines:
        words = line.rstrip("\n").split(" ")
        status = 2 if words[0] == "" else _run(words, cache)
        print(status, flush=True)
    return 0


def main(argv: Sequence[str]) -> int:
    """Run one command, or with ``serve`` the requests on standard input.

    Returns:
        The exit status: 0 on success (a match, for compare), 1 on a
        mismatch or an unreadable file, 2 for a wrong command line.
    """
    if list(argv) == ["serve"]:
        return _serve(sys.stdin)
    return _run(argv, None)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
