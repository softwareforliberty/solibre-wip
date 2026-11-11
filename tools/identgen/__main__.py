"""Command line: python -m tools.identgen <input> <header>."""

import sys
from collections.abc import Sequence
from pathlib import Path

from tools.identgen.identities import IdentityError, check, render_header
from tools.kdlnodes.nodes import KdlInputError
from tools.kdlnodes.parse import parse

_USAGE = "usage: identgen <input> <header>"


def main(argv: Sequence[str]) -> int:
    """Generate the header from the identities file.

    The header is rendered before anything is written, so a broken input
    changes nothing.

    Returns:
        The exit status: 0 on success, 1 when the input breaks a rule or is
        not KDL, and 2 for the wrong number of arguments.
    """
    if len(argv) != 2:
        print(_USAGE, file=sys.stderr)
        return 2
    source, header = argv[0], Path(argv[1])
    try:
        text = Path(source).read_text(encoding="utf-8")
        header_text = render_header(source, check(parse(text)))
    except (IdentityError, KdlInputError, UnicodeDecodeError) as error:
        print(f"{source}: {error}", file=sys.stderr)
        return 1
    header.write_text(header_text, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
