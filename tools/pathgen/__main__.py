"""Command line: python -m tools.pathgen <input> <header> <fragment>."""

import sys
from collections.abc import Sequence
from pathlib import Path

from tools.kdlnodes.nodes import KdlInputError
from tools.kdlnodes.parse import parse
from tools.pathgen import render
from tools.pathgen.tree import PathgenError, build_entries

_USAGE = "usage: pathgen <input> <header> <fragment>"


def main(argv: Sequence[str]) -> int:
    """Generate the header and the make fragment from the paths file.

    Both outputs are rendered before either is written, so a broken input
    changes nothing.

    Returns:
        The exit status: 0 on success, 1 when the input breaks a rule, and
        2 for the wrong number of arguments.
    """
    if len(argv) != 3:
        print(_USAGE, file=sys.stderr)
        return 2
    source, header, fragment = argv[0], Path(argv[1]), Path(argv[2])
    try:
        text = Path(source).read_text(encoding="utf-8")
        entries = build_entries(parse(text))
        header_text = render.render_header(entries)
        fragment_text = render.render_make(entries)
    except (PathgenError, KdlInputError) as error:
        print(f"{source}: {error}", file=sys.stderr)
        return 1
    _write(header, header_text)
    _write(fragment, fragment_text)
    return 0


def _write(path: Path, text: str) -> None:
    temporary = path.with_name(path.name + ".tmp")
    try:
        temporary.write_text(text, encoding="utf-8")
        temporary.replace(path)
    finally:
        temporary.unlink(missing_ok=True)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
